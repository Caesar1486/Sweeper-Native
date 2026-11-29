#include "mod/SweeperMod.h"

#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/service/Bedrock.h"

namespace sweeper {

SweeperMod& SweeperMod::getInstance() {
    static SweeperMod instance;
    return instance;
}

SweeperMod::SweeperMod() : mSelf(*ll::mod::NativeMod::current()) {}

bool SweeperMod::load() {
    mLog     = std::make_unique<infra::Log>(getSelf().getLogger());
    mSweeper = std::make_unique<domain::Sweeper>(getSelf().getConfigDir().parent_path(), mLog.get());
    mEntry   = std::make_unique<entry::SweepEntry>(*mSweeper, *mLog);
    mSweeper->reload();
    return true;
}

bool SweeperMod::enable() {
    if (!ll::service::getLevel()) {
        mLog->error("未检测到服务器世界，拒绝启用 Sweeper");
        return false;
    }
    if (!mEntry->registerCommands()) return false;
    if (!mEntry->subscribeTicker()) return false;
    mLog->info("Sweeper 已启用");
    return true;
}

bool SweeperMod::disable() {
    if (mEntry) mEntry->unsubscribeTicker();
    if (mLog) mLog->info("Sweeper 已停用");
    return true;
}

} // namespace sweeper

LL_REGISTER_MOD(sweeper::SweeperMod, sweeper::SweeperMod::getInstance());
