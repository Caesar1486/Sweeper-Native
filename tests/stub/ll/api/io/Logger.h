#pragma once
#include <string_view>
namespace ll::io {
class Logger {
public:
    void debug(std::string_view) {}
    void info(std::string_view) {}
    void warn(std::string_view) {}
    void error(std::string_view) {}
};
}
