#include "entry/SweepEntry.h"

#include "ll/api/command/CommandHandle.h"
#include "ll/api/command/CommandRegistrar.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"

#include "mc/server/commands/CommandOrigin.h"
#include "mc/server/commands/CommandOutput.h"
#include "mc/server/commands/CommandPermissionLevel.h"

namespace sweeper::entry {

struct EmptyParams {};

bool SweepEntry::registerCommands() {
    if (mRegistered) return true;

    auto& command = ll::command::CommandRegistrar::getInstance(false).getOrCreateCommand(
        "sweep",
        "扫地机：清理超量掉落物/生物",
        CommandPermissionLevel::GameDirectors
    );

    command.overload<EmptyParams>().execute(
        [this](CommandOrigin const&, CommandOutput& output, EmptyParams const&) {
            output.success("/sweep status  查看计数与阈值");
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
        }
    );

    command.overload<EmptyParams>().text("now").execute(
        [this](CommandOrigin const&, CommandOutput& output, EmptyParams const&) {
            auto report = mSweeper.run();
            // 手动清过就把计时归零，否则间隔快到点时手动一按，几秒后自动又来一次，同样的东西清两遍
            mTicks = 0;
            output.success(
                "清场完成：掉落物 -{}，生物 -{}，剩余掉落物 {}，维度 {} 个",
                report.removedItems,
                report.removedMobs,
                report.remainingItems,
                report.dimensions
            );
            if (!report.announced && (report.removedItems > 0 || report.removedMobs > 0)) {
                output.success("（没有玩家在线，广播没发出去）");
            }
        }
    );

    command.overload<EmptyParams>().text("reload").execute(
        [this](CommandOrigin const&, CommandOutput& output, EmptyParams const&) {
            mSweeper.reload();
            output.success("配置已重载");
        }
    );

    mRegistered = true;
    mLog.info("命令 /sweep 已注册");
    return true;
}

bool SweepEntry::subscribeTicker() {
    if (mTickListener) return true;

    mTickListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerLevelTickEvent>(
        [this](ll::event::ServerLevelTickEvent&) noexcept {
            auto const& config = mSweeper.config();
            if (!config.enabled) {
                mTicks = 0;
                return;
            }
            if (++mTicks < config.intervalSeconds * 20) return;
            mTicks = 0;
            mSweeper.run();
        }
    );
    if (!mTickListener) {
        mLog.error("ServerLevelTickEvent 订阅失败，自动清场不会生效");
        return false;
    }
    mLog.info("自动清场已启动");
    return true;
}

void SweepEntry::unsubscribeTicker() {
    if (!mTickListener) return;
    (void)ll::event::EventBus::getInstance().removeListener(mTickListener);
    mTickListener.reset();
}

} // namespace sweeper::entry
