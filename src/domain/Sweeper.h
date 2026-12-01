#pragma once

#include <filesystem>
#include <string>

#include "core/SweepRules.h"
#include "infra/Log.h"
#include "infra/SweepConfig.h"

namespace sweeper::domain {

struct SweepReport {
    int itemCount{0};      // 清理前扫到的掉落物总数（含被保护的）
    int mobCount{0};       // 清理前扫到的生物总数（含被保护的）
    int removedItems{0};
    int removedMobs{0};
    int remainingItems{0}; // 清完之后还剩下多少掉落物
    int dimensions{0};     // 本次实际参与清理的维度数
    bool announced{false}; // 是否真的广播出去了（没有玩家时不会广播）
};

// 唯一执行入口：定时器和 /sweep now 走同一段逻辑。
class Sweeper {
public:
    Sweeper(std::filesystem::path root, infra::Log* log) : mRoot(std::move(root)), mLog(log), mConfigFile(mRoot / "config.json", log) {}

    void reload();
    [[nodiscard]] core::SweepConfig const& config() const { return mConfig.config; }

    // 清一次，返回统计；不抛异常、不阻塞（只是遍历实体列表）。
    SweepReport run();

private:
    std::filesystem::path  mRoot;
    infra::Log*            mLog;
    infra::SweepConfigFile mConfigFile;
    core::NormalizedConfig mConfig;
};

} // namespace sweeper::domain
