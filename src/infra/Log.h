#pragma once

#include <chrono>
#include <string>
#include <unordered_map>

#include "ll/api/io/Logger.h"

namespace starterkit::infra {

// 日志出口：分级 + 同文案限流 + 敏感字段掩码。
// 限流不是为了省磁盘，是因为假人反复生成失败时会每 tick 刷屏，把真正的原因埋掉。
class Log {
public:
    explicit Log(ll::io::Logger& logger) : mLogger(logger) {}

    void debug(std::string message);
    void info(std::string message);
    void warn(std::string message);
    void error(std::string message);

private:
    void emit(int level, std::string const& message);

    ll::io::Logger& mLogger;
    std::unordered_map<std::string, std::chrono::steady_clock::time_point> mLastEmit;
};

// 把 16 位以上的十六进制串、10 位以上纯数字串打码，避免 XUID / IP 段直接进日志。
[[nodiscard]] std::string maskSecrets(std::string text);

} // namespace starterkit::infra
