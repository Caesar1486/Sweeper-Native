#include <cstdio>
#include <fstream>
#include <sstream>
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

    // 4b) 坏掉的那份得留现场再盖，不然服主下次启动还是接到同样的错
    {
        std::filesystem::path backup = p;
        backup += ".bad";
        std::filesystem::remove(backup);

        std::ofstream out(p);
        out << "{ broken again ";

        SweepConfigFile f(p, nullptr);
        auto c = f.load();
        check(c.config.maxItemsPerDimension == 200, "第二次坏 JSON 也回退默认");
        check(std::filesystem::exists(backup), "坏文件被挪到 .bad 留现场");

        std::ifstream written(p);
        std::stringstream dump;
        dump << written.rdbuf();
        check(dump.str().find("\"maxItemsPerDimension\"") != std::string::npos, "坏的被换成了新默认");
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

    // 9) 日志打码：只有真敏感的串要盖，别的原样留着
    {
        using sweeper::infra::maskSecrets;
        check(maskSecrets("2535423456789012345") == "2535****", "19 位 XUID 打码");
        check(maskSecrets("1735689600") == "1735689600", "10 位时间戳不动");
        check(maskSecrets("123456789012345") == "123456789012345", "15 位数字整段留下");
        check(maskSecrets("a3f9c2d1b8e7f6a5c4d3b2a1f0e9d8c7") == "a3f9****", "32 位 hex 打码");
        check(maskSecrets("deadbeef") == "deadbeef", "8 位 hex 不动");
        check(maskSecrets("掉落物 -37 个") == "掉落物 -37 个", "中文和短数字不碰");
        check(maskSecrets("") == "", "空串不出事");
        check(maskSecrets("id 1234 abcd") == "id 1234 abcd", "短串混排不乱");
    }

    std::printf("config: %d checks, %d failures\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
