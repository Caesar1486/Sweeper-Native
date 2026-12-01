#pragma once

#include <chrono>

#include "ll/api/event/EventBus.h"

#include "domain/Sweeper.h"
#include "infra/Log.h"

namespace sweeper::entry {

class SweepEntry {
public:
    SweepEntry(domain::Sweeper& sweeper, infra::Log& log) : mSweeper(sweeper), mLog(log) {}

    bool registerCommands();
    bool subscribeTicker();
    void unsubscribeTicker();

private:
    void record(domain::SweepReport const& report);

    domain::Sweeper&       mSweeper;
    infra::Log&            mLog;
    bool                   mRegistered{false};
    ll::event::ListenerPtr mTickListener;

    // 计时用墙钟，不数 tick。ServerLevelTickEvent 挂在 ServerLevel::_subTick 上，
    // 主世界、下界、末地各 tick 一次，同一帧要进来三趟；按 tick 数会缩成三分之一间隔。
    std::chrono::steady_clock::time_point mNextSweep{};
    int                                   mIntervalSec{-1};

    std::chrono::steady_clock::time_point mLastRun{};
    bool                                  mHasRun{false};
    domain::SweepReport                   mLastReport{};
};

} // namespace sweeper::entry
