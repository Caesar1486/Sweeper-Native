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
            output.success(
                "enabled={} interval={}s items<={}/dim mobs<={}/dim cleanMobs={}",
                config.enabled,
                config.intervalSeconds,
                config.maxItemsPerDimension,
                config.maxMobsPerDimension,
                config.cleanMobs
            );
        }
    );

    command.overload<EmptyParams>().text("now").execute(
        [this](CommandOrigin const&, CommandOutput& output, EmptyParams const&) {
            auto report = mSweeper.run();
            output.success(
                "清场完成：掉落物 -{}，生物 -{}，维度 {} 个",
                report.removedItems,
                report.removedMobs,
                report.dimensions
            );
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
