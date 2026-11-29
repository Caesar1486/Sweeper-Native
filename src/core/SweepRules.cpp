#include "core/SweepRules.h"

#include <algorithm>
#include <cctype>

namespace sweeper::core {

namespace {

constexpr int kMaxInterval = 86400;
constexpr int kMaxCap      = 20000;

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

    for (auto const& raw : input.whitelist) {
        std::string const id = trimLower(raw);
        if (id.empty()) continue;
        if (std::find(out.config.whitelist.begin(), out.config.whitelist.end(), id) == out.config.whitelist.end()) {
            out.config.whitelist.push_back(id);
        }
    }
    for (int id : input.dimensions) {
        if (id < 0) continue;
        if (std::find(out.config.dimensions.begin(), out.config.dimensions.end(), id) == out.config.dimensions.end()) {
            out.config.dimensions.push_back(id);
        }
    }

    if (out.config.maxItemsPerDimension == 0 && out.config.maxMobsPerDimension == 0) {
        out.warnings.push_back("两个上限都是 0，等于什么都不清；已回退为 200/120");
        out.config.maxItemsPerDimension = 200;
        out.config.maxMobsPerDimension  = 120;
    }
    if (out.config.intervalSeconds != input.intervalSeconds) {
        out.warnings.push_back("intervalSeconds 超出 10..86400，已钳制");
    }
    return out;
}

int overflow(int count, int cap) { return count > cap ? count - cap : 0; }

bool isProtected(bool keepNameTagged, bool hasNameTag, bool keepTamed, bool tamed, bool whitelisted) {
    if (whitelisted) return true;
    if (keepNameTagged && hasNameTag) return true;
    if (keepTamed && tamed) return true;
    return false;
}

std::vector<std::size_t> pickRemovals(std::vector<Candidate> const& candidates, int need) {
    std::vector<std::size_t> removable;
    removable.reserve(candidates.size());
    for (auto const& candidate : candidates) {
        if (!candidate.protectedFromRemoval) removable.push_back(candidate.index);
    }
    std::sort(removable.begin(), removable.end(), [&](std::size_t lhs, std::size_t rhs) {
        return candidates[lhs].distance > candidates[rhs].distance;
    });
    if (need <= 0) return {};
    if (static_cast<int>(removable.size()) > need) removable.resize(static_cast<std::size_t>(need));
    return removable;
}

bool dimensionAllowed(std::vector<int> const& allowedDimensions, int dimensionId) {
    if (allowedDimensions.empty()) return true;
    return std::find(allowedDimensions.begin(), allowedDimensions.end(), dimensionId) != allowedDimensions.end();
}

} // namespace sweeper::core
