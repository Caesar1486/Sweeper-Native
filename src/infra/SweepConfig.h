#pragma once

#include <filesystem>
#include <vector>

#include "core/SweepRules.h"
#include "infra/Log.h"

namespace sweeper::infra {

// config.json：手写安全解析，坏值逐个回退，不抛异常。
class SweepConfigFile {
public:
    SweepConfigFile(std::filesystem::path path, Log* log) : mPath(std::move(path)), mLog(log) {}

    [[nodiscard]] core::NormalizedConfig load();

    void save(core::NormalizedConfig const& config);

private:
    std::filesystem::path mPath;
    Log*                  mLog;
};

} // namespace sweeper::infra
