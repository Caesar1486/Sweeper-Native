#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace sweeper::core {

struct SweepConfig {
    bool   enabled{true};
    int    intervalSeconds{300};
    // 上限按维度计。写 0 表示这一类干脆不清，不是"清到 0"
    int    maxItemsPerDimension{200};
    int    maxMobsPerDimension{120};
    // 玩家周围这个半径内一律不动，单位格；0 关掉
    double protectRadius{16.0};
    bool   cleanMobs{false};      // 默认只清掉落物，生物要服主显式打开
    bool   keepNameTagged{true};  // 有名字牌的生物保留（宠物、村民交易点）
    bool   keepTamed{true};       // 已驯服的保留
    bool   announce{true};        // 清完是否在游戏里广播一条
    std::vector<std::string> whitelist;  // 生物类型名白名单，如 "minecraft:villager"
    std::vector<int>         dimensions; // 参与清理的维度 id（0 主世界 / 1 下界 / 2 末地），空 = 全部
};

struct NormalizedConfig {
    SweepConfig              config;
    std::vector<std::string> warnings;
};

struct Candidate {
    std::size_t index;
    double      distance; // 到最近玩家的平方距离，越大越先清
    bool        protectedFromRemoval;
};

// 纯逻辑：配置归一 + “超出多少就清多少” + “从最远的开始挑，跳过受保护的”。
[[nodiscard]] NormalizedConfig normalize(SweepConfig input);

// cap <= 0 一律返回 0：上限写 0 意思是"不要清"，而不是"清光"
[[nodiscard]] int overflow(int count, int cap);

[[nodiscard]] bool isProtected(bool keepNameTagged, bool hasNameTag, bool keepTamed, bool tamed,
                               bool whitelisted);

// 是否落在玩家保护半径内（比较平方距离，省一次开方）
[[nodiscard]] bool withinProtection(double squaredDistance, double radius);

// 返回要移除的条目下标，最多 need 个，取距离最大的那些。先后顺序不保证（调用方只是挨个 despawn）。
[[nodiscard]] std::vector<std::size_t> pickRemovals(std::vector<Candidate> const& candidates, int need);

[[nodiscard]] bool dimensionAllowed(std::vector<int> const& allowedDimensions, int dimensionId);

// 基岩版同一个东西经常带 _v2 后缀（村民就是 minecraft:villager_v2）。
// 配置里写成哪种都该认，否则默认白名单第一条就是摆设。
[[nodiscard]] std::string normalizeEntityType(std::string_view typeId);
[[nodiscard]] bool matchesWhitelist(std::string_view typeId, std::vector<std::string> const& whitelist);

} // namespace sweeper::core
