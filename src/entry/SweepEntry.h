#pragma once

#include <string>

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
    domain::Sweeper& mSweeper;
    infra::Log&        mLog;
    bool             mRegistered{false};
    ll::event::ListenerPtr mTickListener;
    int                    mTicks{0};
};

} // namespace sweeper::entry
