#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "domain/Sweeper.h"
#include "ll/api/service/Bedrock.h"

namespace ll::service {
Level*& currentLevel() { static Level* level = nullptr; return level; }
}

using sweeper::domain::Sweeper;

namespace {

int checks = 0, fails = 0;
void check(bool ok, char const* what) {
    ++checks;
    if (!ok) { ++fails; std::printf("FAIL: %s\n", what); }
}

std::filesystem::path const kRoot = std::filesystem::temp_directory_path() / "sweeper_domain_test";

void writeConfig(std::string const& text) {
    std::filesystem::create_directories(kRoot);
    std::ofstream out(kRoot / "config.json", std::ios::trunc);
    out << text;
}

Actor* makeItem(float x, int dim = 0) {
    auto* a  = new Actor();
    a->category = ActorCategory::Item;
    a->typeName = "minecraft:item";
    a->pos      = Vec3{x, 64.0f, 0.0f};
    a->dim      = dim;
    return a;
}

Actor* makeMob(float x, char const* type, bool named = false, bool tamed = false, int dim = 0) {
    auto* a   = new Actor();
    a->category = ActorCategory::Mob;
    a->typeName = type;
    a->nameTag  = named ? "Bob" : "";
    a->tame     = tamed;
    a->pos      = Vec3{x, 64.0f, 0.0f};
    a->dim      = dim;
    return a;
}

int aliveCount(std::vector<Actor*> const& list) {
    int n = 0;
    for (auto* a : list) if (a->alive) ++n;
    return n;
}

} // namespace

int main() {
    Level level;
    ll::service::currentLevel() = &level;

    // ---- 1. 超量清理：cap=10，20 个物品，3 个在玩家 16 格内
    {
        writeConfig(R"({"enabled":true,"intervalSeconds":300,"maxItemsPerDimension":10,
                        "maxMobsPerDimension":0,"protectRadius":16,"announce":true})");
        Sweeper sweeper(kRoot, nullptr);
        sweeper.reload();

        Player player;
        player.pos = Vec3{0, 64, 0};
        level.players = {&player};

        std::vector<Actor*> items;
        for (int i = 0; i < 20; ++i) items.push_back(makeItem(static_cast<float>(i)));
        level.actorList.clear();
        level.actorList.push_back(&player);
        for (auto* a : items) level.actorList.push_back(a);

        auto report = sweeper.run();
        check(report.itemCount == 20, "扫到 20 个掉落物");
        check(report.removedItems == 4, "只有保护圈外的 4 个可清");
        check(report.remainingItems == 16, "剩余 = 20-4");
        check(report.removedMobs == 0, "生物开关关着时不动生物");

        // 近处 0..15 的物品在保护圈内，必须全活；被清的应该是最远的那些
        for (int i = 0; i <= 15; ++i) check(items[static_cast<size_t>(i)]->alive, "保护圈内的掉落物没被清");
        for (int i = 16; i < 20; ++i) check(!items[static_cast<size_t>(i)]->alive, "圈外最远的先被清");
        check(!player.messages.empty(), "announce 打开时玩家收到广播");

        for (auto* a : items) delete a;
    }

    // ---- 2. cap 写 0 = 不清（旧版会清光，这是回归点）
    {
        writeConfig(R"({"maxItemsPerDimension":0,"maxMobsPerDimension":0,"protectRadius":0})");
        Sweeper sweeper(kRoot, nullptr);
        sweeper.reload();

        std::vector<Actor*> items;
        for (int i = 0; i < 30; ++i) items.push_back(makeItem(static_cast<float>(i + 100)));
        level.actorList.clear();
        for (auto* a : items) level.actorList.push_back(a);

        auto report = sweeper.run();
        check(report.removedItems == 0, "上限 0 时一个都不清");
        check(aliveCount(items) == 30, "30 个掉落物全在");

        for (auto* a : items) delete a;
    }

    // ---- 3. 没有在线玩家：仍然按上限清，但不广播
    {
        writeConfig(R"({"maxItemsPerDimension":5,"maxMobsPerDimension":0,"protectRadius":16,"announce":true})");
        Sweeper sweeper(kRoot, nullptr);
        sweeper.reload();
        level.players.clear();

        std::vector<Actor*> items;
        for (int i = 0; i < 12; ++i) items.push_back(makeItem(static_cast<float>(i)));
        level.actorList.clear();
        for (auto* a : items) level.actorList.push_back(a);

        auto report = sweeper.run();
        check(report.removedItems == 7, "12 个、上限 5，清 7 个");
        check(!report.announced, "没有玩家时不广播");

        for (auto* a : items) delete a;
    }

    // ---- 4. 打开生物清理：命名/驯服/白名单都留下
    {
        writeConfig(R"({"cleanMobs":true,"maxItemsPerDimension":0,"maxMobsPerDimension":2,
                        "protectRadius":0,"whitelist":["minecraft:villager"]})");
        Sweeper sweeper(kRoot, nullptr);
        sweeper.reload();

        auto* normal   = makeMob(10.0f, "minecraft:zombie");
        auto* named    = makeMob(20.0f, "minecraft:zombie", true);
        auto* tamed    = makeMob(30.0f, "minecraft:wolf", false, true);
        auto* villager = makeMob(40.0f, "minecraft:villager");
        auto* normal2  = makeMob(50.0f, "minecraft:skeleton");
        std::vector<Actor*> mobs = {normal, named, tamed, villager, normal2};
        level.actorList.clear();
        for (auto* a : mobs) level.actorList.push_back(a);

        auto report = sweeper.run();
        check(report.mobCount == 5, "扫到 5 只生物");
        check(report.removedMobs == 2, "上限 2 就清 2 只");
        check(named->alive, "命名生物保留");
        check(tamed->alive, "驯服生物保留");
        check(villager->alive, "白名单生物保留");
        check(!normal->alive && !normal2->alive, "普通僵尸和骷髅被清");

        for (auto* a : mobs) delete a;
    }

    // ---- 5. dimensions 限定：只清下界，主世界不动
    {
        writeConfig(R"({"maxItemsPerDimension":0,"maxMobsPerDimension":0,"protectRadius":0,
                        "dimensions":[1]})");
        Sweeper sweeper(kRoot, nullptr);
        sweeper.reload();

        auto* overworld = makeItem(0.0f, 0);
        auto* nether    = makeItem(0.0f, 1);
        level.actorList.clear();
        level.actorList.push_back(overworld);
        level.actorList.push_back(nether);

        auto report = sweeper.run();
        check(report.itemCount == 1, "只扫到下界的 1 个");
        check(overworld->alive, "主世界掉落物没被碰");

        delete overworld;
        delete nether;
    }

    // ---- 6. 玩家骑着/坐着的实体不清，没人用的载具照清
    {
        writeConfig(R"({"cleanMobs":true,"maxItemsPerDimension":0,"maxMobsPerDimension":1,"protectRadius":0})");
        Sweeper sweeper(kRoot, nullptr);
        sweeper.reload();

        Player rider;
        auto*  horse    = makeMob(500.0f, "minecraft:horse");
        auto*  boat     = makeMob(600.0f, "minecraft:boat");
        auto*  minecart = makeMob(700.0f, "minecraft:minecart");
        auto*  zombie   = makeMob(701.0f, "minecraft:zombie");
        horse->passengers.push_back(&rider); // 玩家骑在马上
        zombie->vehicle = minecart;          // 僵尸坐在车里

        level.players = {&rider};
        level.actorList.clear();
        level.actorList.push_back(&rider);
        for (auto* a : {horse, boat, minecart, zombie}) level.actorList.push_back(a);

        auto report = sweeper.run();
        check(report.mobCount == 4, "扫到 4 只（玩家不算）");
        check(horse->alive, "玩家骑着的马不清");
        check(zombie->alive, "坐在车里的生物不清");
        check(!boat->alive && !minecart->alive, "空载具照清");

        level.players.clear();
        for (auto* a : {horse, boat, minecart, zombie}) delete a;
    }

    // ---- 7. 白名单对掉落物也生效（特殊掉落物不想被清）
    {
        writeConfig(R"({"maxItemsPerDimension":1,"maxMobsPerDimension":0,"protectRadius":0,
                        "whitelist":["minecraft:nether_star"]})");
        Sweeper sweeper(kRoot, nullptr);
        sweeper.reload();
        level.players.clear();

        auto* star = makeItem(900.0f);
        star->typeName = "minecraft:nether_star";
        auto* dirt = makeItem(901.0f);
        level.actorList.clear();
        level.actorList.push_back(star);
        level.actorList.push_back(dirt);

        auto report = sweeper.run();
        check(report.removedItems == 1, "上限 1、两个物品，清一个");
        check(star->alive, "白名单里的下界之星保留");
        check(!dirt->alive, "普通掉落物被清");

        delete star;
        delete dirt;
    }

    std::printf("domain: %d checks, %d failures\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
