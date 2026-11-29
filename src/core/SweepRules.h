#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace sweeper::core {

struct SweepConfig {
    bool                     enabled{true};
    int                      intervalSeconds{300};
    int                      maxItemsPerDimension{200};
    int                      maxMobsPerDimension{120};
    bool                     cleanMobs{false};      // 默认只清掉落物，生物要服主显式打开
    bool                     keepNameTagged{true};  // 有名字牌的生物保留（宠物、村民交易点）
    bool                     keepTamed{true};       // 已驯服的保留
    bool                     announce{true};        // 清场时是否广播
    std::vector<std::string> whitelist;             // 生物类型名白名单，如 "minecraft:villager"
    std::vector<int>         dimensions;            // 参与清理的维度 id（0 主世界 / 1 下界 / 2 末地），空 = 全部
};

struct NormalizedConfig {
    SweepConfig              config;
    std::vector<std::string> warnings;
};

struct Candidate {
    std::size_t index;
    double      distance; // 到最近玩家的距离，越大越先清
    bool        protectedFromRemoval;
};

// 纯逻辑：配置归一 + “超出多少就清多少” + “从最远的开始挑，跳过受保护的”。
[[nodiscard]] NormalizedConfig normalize(SweepConfig input);

[[nodiscard]] int overflow(int count, int cap);

[[nodiscard]] bool isProtected(bool keepNameTagged, bool hasNameTag, bool keepTamed, bool tamed,
                               bool whitelisted);

// 返回要移除的条目下标（按 distance 降序，最多 need 个）。
[[nodiscard]] std::vector<std::size_t> pickRemovals(std::vector<Candidate> const& candidates, int need);

[[nodiscard]] bool dimensionAllowed(std::vector<int> const& allowedDimensions, int dimensionId);

} // namespace sweeper::core
