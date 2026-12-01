#include "infra/Log.h"

#include <algorithm>
#include <cctype>

namespace sweeper::infra {

namespace {

constexpr auto  kThrottleWindow = std::chrono::milliseconds(500);
constexpr std::size_t kMaxTracked = 128; // 限流表上限，防止长期运行越攒越多

bool isHex(char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }
bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }

} // namespace

// 只挡住两类真敏感的串：16 位以上的纯数字（XUID）和 32 位以上的十六进制（哈希/密钥）。
// 早先 10 位数字、16 位 hex 就打码，把时间戳和种子也盖掉了，排障时反而看不见。
std::string maskSecrets(std::string text) {
    std::string out;
    out.reserve(text.size());
    size_t i{};
    while (i < text.size()) {
        size_t run = i;
        bool   hex = isHex(text[i]);
        while (run < text.size() && (hex ? isHex(text[run]) : isDigit(text[run]))) {
            ++run;
        }
        const size_t length     = run - i;
        bool const   allDigits  = std::all_of(text.begin() + static_cast<long>(i), text.begin() + static_cast<long>(run), isDigit);
        if ((allDigits && length >= 16) || (hex && length >= 32)) {
            out.append(text, i, 4);
            out += "****";
            i = run;
            continue;
        }
        out.push_back(text[i]);
        ++i;
    }
    return out;
}

void Log::debug(std::string message) { emit(0, message); }
void Log::info(std::string message) { emit(1, message); }
void Log::warn(std::string message) { emit(2, message); }
void Log::error(std::string message) { emit(3, message); }

void Log::emit(int level, std::string const& message) {
    const std::string text = maskSecrets(message);
    auto              now  = std::chrono::steady_clock::now();
    auto              it   = mLastEmit.find(text);
    if (it != mLastEmit.end() && now - it->second < kThrottleWindow) {
        return; // 窗口内重复，直接丢；下一次放行时自然能看到最新状态
    }
    mLastEmit[text] = now;
    if (mLastEmit.size() > kMaxTracked) {
        // 文案里带数字的日志（"掉落物 -37"）每次都是新键，不清就只涨不降
        mLastEmit.erase(mLastEmit.begin());
    }

    switch (level) {
    case 0:
        mLogger.debug(text);
        break;
    case 1:
        mLogger.info(text);
        break;
    case 2:
        mLogger.warn(text);
        break;
    default:
        mLogger.error(text);
        break;
    }
}

} // namespace sweeper::infra
