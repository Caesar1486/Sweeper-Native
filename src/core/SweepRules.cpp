#include "core/SweepRules.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace sweeper::core {

namespace {

constexpr int    kMaxInterval = 86400;
constexpr int    kMaxCap      = 20000;
constexpr double kMaxRadius   = 256.0;
constexpr double kDefaultRadius = 16.0;

std::string trimLower(std::string value) {
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), [](unsigned char c) { return !std::isspace(c); }));
    value.erase(std::find_if(value.rbegin(), value.rend(), [](unsigned char c) { return !std::isspace(c); }).base(), value.end());
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

} // namespace

NormalizedConfig normalize(SweepConfig input) {
    NormalizedConfig out;
    out.config.enabled                 = input.enabled;
    out.config.intervalSeconds         = std::clamp(input.intervalSeconds, 10, kMaxInterval);
    out.config.maxItemsPerDimension    = std::clamp(input.maxItemsPerDimension, 0, kMaxCap);
    out.config.maxMobsPerDimension     = std::clamp(input.maxMobsPerDimension, 0, kMaxCap);
    out.config.cleanMobs               = input.cleanMobs;
    out.config.keepNameTagged          = input.keepNameTagged;
    out.config.keepTamed               = input.keepTamed;
    out.config.announce                = input.announce;

    // NaN / inf 会让 clamp 失效，先兜回默认值
    double radius = input.protectRadius;
    if (!std::isfinite(radius)) radius = kDefaultRadius;
    out.config.protectRadius = std::clamp(radius, 0.0, kMaxRadius);

    for (auto const& raw : input.whitelist) {
        std::string const id = trimLower(raw);
        if (id.empty()) continue;
        if (std::find(out.config.whitelist.begin(), out.config.whitelist.end(), id) == out.config.whitelist.end()) {
            out.config.whitelist.push_back(id);
        }
    }
    for (int id : input.dimensions) {
        if (id < 0 || id > 2) continue; // BDS 只有 0/1/2，别的写进来是打错字，丢掉并提示
        if (std::find(out.config.dimensions.begin(), out.config.dimensions.end(), id) == out.config.dimensions.end()) {
            out.config.dimensions.push_back(id);
        }
    }

    if (out.config.maxItemsPerDimension == 0 && out.config.maxMobsPerDimension == 0) {
        out.warnings.push_back("两个上限都写成了 0，等同于关掉自动清理；要恢复请改成非 0");
    }
    if (out.config.intervalSeconds != input.intervalSeconds) {
        out.warnings.push_back("intervalSeconds 超出 10..86400，已钳制");
    }
    if (out.config.protectRadius != input.protectRadius) {
        out.warnings.push_back("protectRadius 超出 0..256，已钳制");
    }
    return out;
}

int overflow(int count, int cap) {
    if (cap <= 0) return 0;
    return count > cap ? count - cap : 0;
}

bool isProtected(bool keepNameTagged, bool hasNameTag, bool keepTamed, bool tamed, bool whitelisted) {
    if (whitelisted) return true;
    if (keepNameTagged && hasNameTag) return true;
    if (keepTamed && tamed) return true;
    return false;
}

bool withinProtection(double squaredDistance, double radius) {
    if (!(radius > 0.0)) return false;
    if (!std::isfinite(squaredDistance)) return false; // 没有玩家可参照，不算保护
    return squaredDistance < radius * radius;
}

std::vector<std::size_t> pickRemovals(std::vector<Candidate> const& candidates, int need) {
    if (need <= 0) return {};

    std::vector<std::size_t> pool;
    pool.reserve(candidates.size());
    for (auto const& candidate : candidates) {
        if (!candidate.protectedFromRemoval) pool.push_back(candidate.index);
    }

    auto const wanted = static_cast<std::size_t>(need);
    if (pool.size() <= wanted) return pool; // 能动的全得动，挑都不用挑

    // 只要最远的那 wanted 个，没必要把整个列表排干净：nth_element 平均 O(n)，sort 是 O(n log n)。
    // 掉落物上限通常只比实际多几十个，n 上百时这一步从几千次比较降到几百次。
    std::nth_element(pool.begin(), pool.begin() + static_cast<std::ptrdiff_t>(wanted), pool.end(),
                     [&](std::size_t lhs, std::size_t rhs) {
                         return candidates[lhs].distance > candidates[rhs].distance;
                     });
    pool.resize(wanted);
    return pool;
}

bool dimensionAllowed(std::vector<int> const& allowedDimensions, int dimensionId) {
    if (allowedDimensions.empty()) return true;
    return std::find(allowedDimensions.begin(), allowedDimensions.end(), dimensionId) != allowedDimensions.end();
}

std::string normalizeEntityType(std::string_view typeId) {
    std::string out(typeId);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    constexpr std::string_view kVersionSuffix = "_v2";
    if (out.size() > kVersionSuffix.size() && out.compare(out.size() - kVersionSuffix.size(), kVersionSuffix.size(), kVersionSuffix) == 0) {
        out.resize(out.size() - kVersionSuffix.size());
    }
    return out;
}

bool matchesWhitelist(std::string_view typeId, std::vector<std::string> const& whitelist) {
    if (whitelist.empty() || typeId.empty()) return false;
    std::string const id = normalizeEntityType(typeId);
    for (auto const& entry : whitelist) {
        std::string const candidate = normalizeEntityType(entry);
        if (candidate == id) return true;
        // 表里只写 "villager" 的人不少，缺命名空间时按原版补上再比一次
        if (candidate.find(':') == std::string::npos && id == "minecraft:" + candidate) return true;
    }
    return false;
}

} // namespace sweeper::core
