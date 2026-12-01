#include "entry/SweepEntry.h"

#include <exception>
#include <string>

#include "ll/api/command/CommandHandle.h"
#include "ll/api/command/CommandRegistrar.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"

#include "mc/server/commands/CommandOrigin.h"
#include "mc/server/commands/CommandOutput.h"
#include "mc/server/commands/CommandPermissionLevel.h"

namespace sweeper::entry {

namespace {

struct EmptyParams {};

using Clock = std::chrono::steady_clock;

// 服主问"到底跑没跑"，得有个能看的时间。只说"300 秒一次"没用，他总不能掐表。
std::string agoText(Clock::duration elapsed) {
    auto const sec = std::chrono::duration_cast<std::chrono::seconds>(elapsed).count();
    if (sec < 0) return "刚刚";
    if (sec < 60) return std::to_string(sec) + " 秒前";
    if (sec < 3600) return std::to_string(sec / 60) + " 分钟前";
    if (sec < 86400) return std::to_string(sec / 3600) + " 小时前";
    return std::to_string(sec / 86400) + " 天前";
}

} // namespace

void SweepEntry::record(domain::SweepReport const& report) {
    mLastRun  = Clock::now();
    mHasRun   = true;
    mLastReport = report;
}

bool SweepEntry::registerCommands() {
    if (mRegistered) return true;

    auto& command = ll::command::CommandRegistrar::getInstance(false).getOrCreateCommand(
        "sweep",
        "扫地机：清理超量掉落物/生物",
        CommandPermissionLevel::GameDirectors
    );

    command.overload<EmptyParams>().execute(
        [this](CommandOrigin const&, CommandOutput& output, EmptyParams const&) {
            output.success("/sweep status  查看阈值、保护规则和上次清理");
            output.success("/sweep now     立刻清一次");
            output.success("/sweep reload  重载 config.json");
        }
    );

    command.overload<EmptyParams>().text("status").execute(
        [this](CommandOrigin const&, CommandOutput& output, EmptyParams const&) {
            auto const& config = mSweeper.config();

            std::string dimText;
            for (auto dim : config.dimensions) {
                if (!dimText.empty()) dimText += ',';
                dimText += std::to_string(dim);
            }
            if (dimText.empty()) dimText = "全部";

            output.success(
                "enabled={} interval={}s items<={}/dim mobs<={}/dim cleanMobs={} protect={}格 dimensions={}",
                config.enabled,
                config.intervalSeconds,
                config.maxItemsPerDimension,
                config.maxMobsPerDimension,
                config.cleanMobs,
                config.protectRadius,
                dimText
            );

            // 顺手把保护规则也列出来，省得服主为了确认一项去开 config.json
            output.success(
                "保护规则：命名牌 {} / 驯服 {} / 白名单 {} 项 / 广播 {}",
                config.keepNameTagged ? "留" : "清",
                config.keepTamed ? "留" : "清",
                config.whitelist.size(),
                config.announce ? "开" : "关"
            );

            if (!mHasRun) {
                output.success("上次清理：还没跑过，等够一个间隔或手动 /sweep now");
            } else {
                output.success(
                    "上次清理：{}，掉落物 -{}，生物 -{}，剩余掉落物 {}",
                    agoText(Clock::now() - mLastRun),
                    mLastReport.removedItems,
                    mLastReport.removedMobs,
                    mLastReport.remainingItems
                );
            }
        }
    );

    command.overload<EmptyParams>().text("now").execute(
        [this](CommandOrigin const&, CommandOutput& output, EmptyParams const&) {
            auto report = mSweeper.run();
            // 手动清完就把下一次往后推，否则间隔快到点时手动一按，几秒后自动又来一次，同样的东西清两遍
            mNextSweep = Clock::now() + std::chrono::seconds(mSweeper.config().intervalSeconds);
            mIntervalSec = mSweeper.config().intervalSeconds;
            record(report);
            output.success(
                "清场完成：掉落物 -{}，生物 -{}，剩余掉落物 {}，扫过 {} 个维度",
                report.removedItems,
                report.removedMobs,
                report.remainingItems,
                report.dimensions
            );
            if (report.removedItems > 0 || report.removedMobs > 0) {
                if (!mSweeper.config().announce) {
                    output.success("（announce 关着，没往游戏里播）");
                } else if (!report.announced) {
                    output.success("（没人在线，广播没发出去）");
                }
            }
        }
    );

    command.overload<EmptyParams>().text("reload").execute(
        [this](CommandOrigin const&, CommandOutput& output, EmptyParams const&) {
            mSweeper.reload();
            // 间隔改了就从现在重新排，别让人一边改了 30 秒一边干等五分钟
            mIntervalSec = mSweeper.config().intervalSeconds;
            mNextSweep   = Clock::now() + std::chrono::seconds(mIntervalSec);
            output.success("配置已重载，下次清理在 {} 秒后", mIntervalSec);
        }
    );

    mRegistered = true;
    mLog.info("命令 /sweep 已注册");
    return true;
}

bool SweepEntry::subscribeTicker() {
    if (mTickListener) return true;

    mIntervalSec = mSweeper.config().intervalSeconds;
    mNextSweep   = Clock::now() + std::chrono::seconds(mIntervalSec);

    mTickListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerLevelTickEvent>(
        [this](ll::event::ServerLevelTickEvent&) noexcept {
            // 这个回调声明成 noexcept，里面漏出去一个异常就是 std::terminate，整个服跟着倒。
            // 清场要遍历全服实体、开几个 vector，bad_alloc 这种不能说绝无可能，兜一层不亏。
            try {
                auto const& config = mSweeper.config();
                auto const  now    = Clock::now();

                if (!config.enabled) {
                    // 关着的时候把下一次往后滚，重新打开不会立刻来一次
                    mNextSweep   = now + std::chrono::seconds(config.intervalSeconds);
                    mIntervalSec = config.intervalSeconds;
                    return;
                }
                if (config.intervalSeconds != mIntervalSec) {
                    mIntervalSec = config.intervalSeconds;
                    mNextSweep   = now + std::chrono::seconds(mIntervalSec);
                    return;
                }
                if (now < mNextSweep) return;

                mNextSweep = now + std::chrono::seconds(config.intervalSeconds);
                record(mSweeper.run());
            } catch (std::exception const& e) {
                mLog.error(std::string("自动清场这一轮出错了，跳过：") + e.what());
            } catch (...) {
                mLog.error("自动清场这一轮出错，跳过（说不清的异常）");
            }
        }
    );
    if (!mTickListener) {
        mLog.error("ServerLevelTickEvent 订阅失败，自动清场不会生效");
        return false;
    }
    mLog.info("自动清场已启动，每 " + std::to_string(mIntervalSec) + " 秒一次");
    return true;
}

void SweepEntry::unsubscribeTicker() {
    if (!mTickListener) return;
    (void)ll::event::EventBus::getInstance().removeListener(mTickListener);
    mTickListener.reset();
}

} // namespace sweeper::entry
