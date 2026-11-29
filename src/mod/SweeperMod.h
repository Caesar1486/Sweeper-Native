#pragma once

#include <memory>

#include "ll/api/mod/NativeMod.h"

#include "domain/Sweeper.h"
#include "entry/SweepEntry.h"
#include "infra/Log.h"

namespace sweeper {

class SweeperMod {
public:
    static SweeperMod& getInstance();

    SweeperMod();

    [[nodiscard]] ll::mod::NativeMod& getSelf() const { return mSelf; }

    bool load();
    bool enable();
    bool disable();

private:
    ll::mod::NativeMod& mSelf;
    std::unique_ptr<infra::Log>            mLog;
    std::unique_ptr<domain::Sweeper>       mSweeper;
    std::unique_ptr<entry::SweepEntry>     mEntry;
};

} // namespace sweeper
