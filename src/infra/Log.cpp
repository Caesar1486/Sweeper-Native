#include "infra/Log.h"

#include <cctype>

namespace starterkit::infra {

namespace {

constexpr auto kThrottleWindow = std::chrono::milliseconds(500);

bool isHex(char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }
bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }

} // namespace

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
        const size_t length = run - i;
        if ((hex && length >= 16) || (!hex && length >= 10)) {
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

} // namespace starterkit::infra
