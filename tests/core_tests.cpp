#include <cstdio>
#include <string>
#include "core/SweepRules.h"
using namespace sweeper::core;
int main() {
    int checks = 0, fails = 0;
    auto check = [&](bool c, char const* what) { ++checks; if (!c) { ++fails; std::printf("FAIL: %s\n", what); } };

    check(overflow(200, 200) == 0, "刚好等于上限不清");
    check(overflow(260, 200) == 60, "超出 60 个");
    check(overflow(260, 0) == 0, "上限写 0 等于不清，不是清光");
    check(overflow(260, -3) == 0, "上限写负数也不清");

    SweepConfig raw;
    raw.intervalSeconds = 1;
    raw.maxItemsPerDimension = -5;
    auto n = normalize(raw);
    check(n.config.intervalSeconds == 10, "间隔钳到 10");
    check(n.config.maxItemsPerDimension == 0, "负数上限钳到 0");
    check(!n.warnings.empty(), "钳制要留 warning");

    SweepConfig radiusCase;
    radiusCase.protectRadius = -8.0;
    check(normalize(radiusCase).config.protectRadius == 0.0, "负半径钳到 0（等于关闭）");
    SweepConfig hugeRadius;
    hugeRadius.protectRadius = 9999.0;
    check(normalize(hugeRadius).config.protectRadius == 256.0, "半径上限 256");
    check(normalize(SweepConfig{}).config.protectRadius == 16.0, "默认保护半径 16 格");

    SweepConfig badDim;
    badDim.dimensions = {0, 7, 2, -1, 0};
    auto badDimOut = normalize(badDim);
    check(badDimOut.config.dimensions.size() == 2, "越界/重复维度被丢掉");
    check(badDimOut.config.dimensions[0] == 0 && badDimOut.config.dimensions[1] == 2, "只留 0 和 2");

    check(isProtected(true, true, false, false, false), "命名生物受保护");
    check(!isProtected(false, true, false, false, false), "关掉命名保护就不算保护");
    check(isProtected(true, false, true, true, false), "驯服生物受保护");
    check(isProtected(true, false, false, false, true), "白名单受保护");

    // 保护半径按平方距离比较：16 格 → 256 平方格
    check(withinProtection(255.0, 16.0), "15.9 格在保护圈内");
    check(!withinProtection(257.0, 16.0), "16.03 格在保护圈外");
    check(!withinProtection(1.0, 0.0), "半径 0 等于不保护");
    check(!withinProtection(1e18, 16.0), "没有玩家可参照时不算保护");

    std::vector<Candidate> cands = {{0, 100.0, false}, {1, 10.0, false}, {2, 500.0, false}, {3, 900.0, true}};
    auto picked = pickRemovals(cands, 2);
    check(picked.size() == 2, "清 2 个");
    check(picked[0] == 2 && picked[1] == 0, "从最远开始且跳过受保护");
    check(pickRemovals(cands, 0).empty(), "need=0 一个都不挑");
    check(pickRemovals(cands, 10).size() == 3, "要 10 个但只有 3 个可挑");

    check(dimensionAllowed({}, 0), "空维度表 = 全部允许");
    check(!dimensionAllowed({0, 2}, 1), "下界被排除");

    // 村民实体的 id 带 _v2，配置里多半写的是不带后缀的那个
    check(matchesWhitelist("minecraft:villager_v2", {"minecraft:villager"}), "村民 _v2 也认得不带后缀的写法");
    check(matchesWhitelist("minecraft:villager", {"minecraft:villager_v2"}), "反过来写带后缀的也认");
    check(!matchesWhitelist("minecraft:zombie", {"minecraft:villager"}), "僵尸不在白名单里");
    check(!matchesWhitelist("minecraft:villager_v2", {}), "空白名单谁都不保护");
    check(normalizeEntityType("Minecraft:Villager_V2") == "minecraft:villager", "大小写和后缀一起归一");
    check(normalizeEntityType("minecraft:item") == "minecraft:item", "没后缀的原样返回");

    // 白名单只写类型名、不写命名空间，也得认
    check(matchesWhitelist("minecraft:iron_golem", {"iron_golem"}), "缺 minecraft: 前缀也认得");
    check(!matchesWhitelist("minecraft:zombie", {"iron_golem"}), "缺前缀也不会串味");

    std::printf("core: %d checks, %d failures\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
