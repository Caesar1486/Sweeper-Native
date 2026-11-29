#include <cstdio>
#include <string>
#include "core/SweepRules.h"
using namespace sweeper::core;
int main() {
    int checks = 0, fails = 0;
    auto check = [&](bool c, char const* what) { ++checks; if (!c) { ++fails; std::printf("FAIL: %s\n", what); } };

    check(overflow(200, 200) == 0, "刚好等于上限不清");
    check(overflow(260, 200) == 60, "超出 60 个");

    SweepConfig raw;
    raw.intervalSeconds = 1;
    raw.maxItemsPerDimension = -5;
    auto n = normalize(raw);
    check(n.config.intervalSeconds == 10, "间隔钳到 10");
    check(n.config.maxItemsPerDimension == 0, "负数上限钳到 0");
    check(!n.warnings.empty(), "钳制要留 warning");

    check(isProtected(true, true, false, false, false), "命名生物受保护");
    check(!isProtected(false, true, false, false, false), "关掉命名保护就不算保护");
    check(isProtected(true, false, true, true, false), "驯服生物受保护");
    check(isProtected(true, false, false, false, true), "白名单受保护");

    std::vector<Candidate> cands = {{0, 100.0, false}, {1, 10.0, false}, {2, 500.0, false}, {3, 900.0, true}};
    auto picked = pickRemovals(cands, 2);
    check(picked.size() == 2, "清 2 个");
    check(picked[0] == 2 && picked[1] == 0, "从最远开始且跳过受保护");

    check(dimensionAllowed({}, 0), "空维度表 = 全部允许");
    check(!dimensionAllowed({0, 2}, 1), "下界被排除");

    std::printf("core: %d checks, %d failures\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
