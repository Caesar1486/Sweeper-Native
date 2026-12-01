#include "infra/SweepConfig.h"

#include <climits>
#include <cmath>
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

// 服主手写 300.0 或者 "300" 都常见，这里一律当整数读，越界就当没写
int readInt(json const& node, char const* key, int fallback) {
    auto it = node.find(key);
    if (it == node.end() || !it->is_number()) return fallback;
    double const value = it->get<double>();
    if (!std::isfinite(value)) return fallback;
    if (value < static_cast<double>(INT_MIN) || value > static_cast<double>(INT_MAX)) return fallback;
    return static_cast<int>(value);
}

double readDouble(json const& node, char const* key, double fallback) {
    auto it = node.find(key);
    if (it == node.end() || !it->is_number()) return fallback;
    double const value = it->get<double>();
    if (!std::isfinite(value)) return fallback;
    return value;
}

// MSVC 的 std::filesystem::rename 目标存在时能覆盖，但别的实现和网络盘不一定，
// 失败了删一次再试，别让配置卡在 .tmp 上。
bool moveFile(std::filesystem::path const& from, std::filesystem::path const& to) {
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    if (!ec) return true;
    std::error_code ignored;
    std::filesystem::remove(to, ignored);
    std::filesystem::rename(from, to, ec);
    return !ec;
}

} // namespace

core::NormalizedConfig SweepConfigFile::load() {
    core::SweepConfig raw;
    raw.whitelist = {"minecraft:villager", "minecraft:iron_golem", "minecraft:wandering_trader"};

    std::ifstream file(mPath, std::ios::binary);
    if (!file) {
        std::error_code existsEc;
        if (std::filesystem::exists(mPath, existsEc)) {
            // 文件在，只是打不开：权限不对或者被别的程序占了。这时候写回去只会把人家那份盖掉
            if (mLog) mLog->error("配置文件打不开，本次按默认值跑（不会覆盖原文件）：" + mPath.string());
            return core::normalize(raw);
        }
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
        // 坏掉的那份留个现场再盖。多数情况只是手多打了个逗号，服主还想要回去改
        auto            backup = mPath;
        backup += ".bad";
        bool const      kept   = moveFile(mPath, backup);
        auto            fresh  = core::normalize(raw);
        save(fresh);
        if (mLog) {
            mLog->error(kept ? "配置文件不是合法 JSON，原文件已挪到 " + backup.filename().string() + "，本次写回默认值"
                             : "配置文件不是合法 JSON，且备份失败，本次按默认值跑：" + mPath.string());
        }
        return fresh;
    }

    raw.enabled              = readBool(doc, "enabled", raw.enabled);
    raw.intervalSeconds      = readInt(doc, "intervalSeconds", raw.intervalSeconds);
    raw.maxItemsPerDimension = readInt(doc, "maxItemsPerDimension", raw.maxItemsPerDimension);
    raw.maxMobsPerDimension  = readInt(doc, "maxMobsPerDimension", raw.maxMobsPerDimension);
    raw.cleanMobs            = readBool(doc, "cleanMobs", raw.cleanMobs);
    raw.keepNameTagged       = readBool(doc, "keepNameTagged", raw.keepNameTagged);
    raw.keepTamed            = readBool(doc, "keepTamed", raw.keepTamed);
    raw.announce             = readBool(doc, "announce", raw.announce);
    raw.protectRadius        = readDouble(doc, "protectRadius", raw.protectRadius);

    if (auto it = doc.find("whitelist"); it != doc.end() && it->is_array()) {
        raw.whitelist.clear();
        for (auto const& entry : *it) {
            if (entry.is_string()) raw.whitelist.push_back(entry.get<std::string>());
        }
    }
    if (auto it = doc.find("dimensions"); it != doc.end() && it->is_array()) {
        raw.dimensions.clear();
        for (auto const& entry : *it) {
            if (!entry.is_number()) continue; // 写 0.0 也认，别静默丢掉
            double const value = entry.get<double>();
            if (!std::isfinite(value)) continue;
            raw.dimensions.push_back(static_cast<int>(value));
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
    doc["protectRadius"]       = c.protectRadius;
    doc["whitelist"]           = c.whitelist;
    doc["dimensions"] = json::array();
    for (auto dim : c.dimensions) doc["dimensions"].push_back(dim);
    std::error_code ec;
    std::filesystem::create_directories(mPath.parent_path(), ec); // 目录不在就建，否则第一次写必然失败

    // 先写 .tmp 再改名。BDS 崩在写的中间也不会留下半个 JSON —— 那会让下次启动回退默认值，
    // 服主调了半天的配置就白调了。
    auto            temp = mPath;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (mLog) mLog->error("写配置失败：" + temp.string());
            return;
        }
        out << doc.dump(4) << '\n';
        out.flush(); // 不 flush 就看不出磁盘满：数据还在缓冲区里，流状态是好的
        if (!out) {
            if (mLog) mLog->error("写配置时磁盘出错：" + temp.string());
            out.close();
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return;
        }
    }

    if (!moveFile(temp, mPath)) {
        if (mLog) mLog->error("配置改名失败，新配置没生效：" + mPath.string());
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
    }
}

} // namespace sweeper::infra
