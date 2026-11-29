#include "infra/SweepConfig.h"

#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace sweeper::infra {

namespace {

using nlohmann::json;

constexpr std::size_t kMaxFileBytes = 1U * 1024U * 1024U;

bool readBool(json const& node, char const* key, bool fallback) {
    auto it = node.find(key);
    return it != node.end() && it->is_boolean() ? it->get<bool>() : fallback;
}

int readInt(json const& node, char const* key, int fallback) {
    auto it = node.find(key);
    return it != node.end() && it->is_number_integer() ? it->get<int>() : fallback;
}

} // namespace

core::NormalizedConfig SweepConfigFile::load() {
    core::SweepConfig raw;
    raw.whitelist = {"minecraft:villager", "minecraft:iron_golem", "minecraft:wandering_trader"};

    std::ifstream file(mPath, std::ios::binary);
    if (!file) {
        core::NormalizedConfig fresh = core::normalize(raw);
        save(fresh);
        if (mLog) mLog->info("未找到 " + mPath.string() + "，已写出默认配置（300 秒清一次掉落物）");
        return fresh;
    }

    std::error_code ec;
    auto const      size = std::filesystem::file_size(mPath, ec);
    if (!ec && size > kMaxFileBytes) {
        if (mLog) mLog->error("配置文件过大，回退默认：" + mPath.string());
        return core::normalize(raw);
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    json doc = json::parse(buffer.str(), nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        if (mLog) mLog->error("配置文件不是合法 JSON，回退默认：" + mPath.string());
        return core::normalize(raw);
    }

    raw.enabled              = readBool(doc, "enabled", raw.enabled);
    raw.intervalSeconds      = readInt(doc, "intervalSeconds", raw.intervalSeconds);
    raw.maxItemsPerDimension = readInt(doc, "maxItemsPerDimension", raw.maxItemsPerDimension);
    raw.maxMobsPerDimension  = readInt(doc, "maxMobsPerDimension", raw.maxMobsPerDimension);
    raw.cleanMobs            = readBool(doc, "cleanMobs", raw.cleanMobs);
    raw.keepNameTagged       = readBool(doc, "keepNameTagged", raw.keepNameTagged);
    raw.keepTamed            = readBool(doc, "keepTamed", raw.keepTamed);
    raw.announce             = readBool(doc, "announce", raw.announce);

    if (auto it = doc.find("whitelist"); it != doc.end() && it->is_array()) {
        raw.whitelist.clear();
        for (auto const& entry : *it) {
            if (entry.is_string()) raw.whitelist.push_back(entry.get<std::string>());
        }
    }
    if (auto it = doc.find("dimensions"); it != doc.end() && it->is_array()) {
        raw.dimensions.clear();
        for (auto const& entry : *it) {
            if (entry.is_number_integer()) raw.dimensions.push_back(entry.get<int>());
        }
    }

    core::NormalizedConfig normalized = core::normalize(raw);
    if (mLog) {
        for (auto const& warning : normalized.warnings) mLog->warn(warning);
    }
    return normalized;
}

void SweepConfigFile::save(core::NormalizedConfig const& config) {
    json doc;
    auto const& c            = config.config;
    doc["enabled"]             = c.enabled;
    doc["intervalSeconds"]     = c.intervalSeconds;
    doc["maxItemsPerDimension"]= c.maxItemsPerDimension;
    doc["maxMobsPerDimension"] = c.maxMobsPerDimension;
    doc["cleanMobs"]           = c.cleanMobs;
    doc["keepNameTagged"]      = c.keepNameTagged;
    doc["keepTamed"]           = c.keepTamed;
    doc["announce"]            = c.announce;
    doc["whitelist"]           = c.whitelist;
    doc["dimensions"] = json::array();
    for (auto dim : c.dimensions) doc["dimensions"].push_back(dim);
    std::ofstream out(mPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (mLog) mLog->error("写配置失败：" + mPath.string());
        return;
    }
    out << doc.dump(4) << '\n';
}

} // namespace sweeper::infra
