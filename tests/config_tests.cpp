#include <cstdio>
#include <fstream>
#include <string>
#include "infra/SweepConfig.h"

using sweeper::infra::SweepConfigFile;

int main() {
    int checks = 0, fails = 0;
    auto check = [&](bool c, char const* what) { ++checks; if (!c) { ++fails; std::printf("FAIL: %s\n", what); } };

    // 1) 文件不存在 -> 写出默认配置
    std::filesystem::path p = std::filesystem::temp_directory_path() / "sweeper_cfg_test" / "config.json";
    std::filesystem::create_directories(p.parent_path());
    std::filesystem::remove(p);
    {
        SweepConfigFile f(p, nullptr);
        auto c = f.load();
        check(c.config.maxItemsPerDimension == 200, "缺文件时用默认 200");
        check(c.config.protectRadius == 16.0, "缺文件时保护半径 16");
        check(std::filesystem::exists(p), "缺文件时会写出一份");
    }

    // 2) 浮点写法要被接受
    {
        std::ofstream out(p);
        out << R"({"intervalSeconds":300.0,"maxItemsPerDimension":50.5,"protectRadius":8.5,"cleanMobs":true})";
    }
    {
        SweepConfigFile f(p, nullptr);
        auto c = f.load();
        check(c.config.intervalSeconds == 300, "300.0 当成 300");
        check(c.config.maxItemsPerDimension == 50, "50.5 截断成 50");
        check(c.config.protectRadius == 8.5, "保护半径 8.5 保留");
        check(c.config.cleanMobs, "cleanMobs 读到 true");
    }

    // 3) 0 上限 = 关闭清理，而不是清光
    {
        std::ofstream out(p);
        out << R"({"maxItemsPerDimension":0,"maxMobsPerDimension":0})";
    }
    {
        SweepConfigFile f(p, nullptr);
        auto c = f.load();
        check(c.config.maxItemsPerDimension == 0, "0 保留成 0");
        check(!c.warnings.empty(), "两个 0 要有提示");
    }

    // 4) 坏 JSON 回退默认，不崩
    {
        std::ofstream out(p);
        out << "{ this is not json ";
    }
    {
        SweepConfigFile f(p, nullptr);
        auto c = f.load();
        check(c.config.maxItemsPerDimension == 200, "坏 JSON 回退默认");
    }

    // 5) 越界半径被钳制
    {
        std::ofstream out(p);
        out << R"({"protectRadius":-5})";
    }
    {
        SweepConfigFile f(p, nullptr);
        auto c = f.load();
        check(c.config.protectRadius == 0.0, "负半径钳到 0");
    }

    // 6) save 之后能原样读回
    {
        SweepConfigFile f(p, nullptr);
        auto c = f.load();
        c.config.protectRadius = 24.0;
        c.config.maxMobsPerDimension = 80;
        f.save(c);
        auto again = f.load();
        check(again.config.protectRadius == 24.0, "save/load 半径一致");
        check(again.config.maxMobsPerDimension == 80, "save/load 生物上限一致");
    }

    // 7) dimensions 写 0.0 也要认；越界值丢掉
    {
        std::ofstream out(p);
        out << R"({"dimensions":[0.0,2,7]})";
    }
    {
        SweepConfigFile f(p, nullptr);
        auto c = f.load();
        check(c.config.dimensions.size() == 2, "0.0 被识别，7 被丢掉");
        check(c.config.dimensions[0] == 0 && c.config.dimensions[1] == 2, "留下的是 0 和 2");
    }

    // 8) 目标目录不存在时 save 自己建；写完不留 .tmp，内容完整
    {
        std::filesystem::path deep = std::filesystem::temp_directory_path() / "sweeper_cfg_test" / "a" / "b" / "config.json";
        std::filesystem::remove_all(deep.parent_path());
        SweepConfigFile f(deep, nullptr);
        auto c = f.load();
        c.config.protectRadius = 32.0;
        f.save(c);
        check(std::filesystem::exists(deep), "save 自动建了父目录");
        check(!std::filesystem::exists(deep.string() + ".tmp"), "没留下 .tmp 半成品");
        auto again = f.load();
        check(again.config.protectRadius == 32.0, "深路径写进去能读回来");
    }

    std::printf("config: %d checks, %d failures\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
