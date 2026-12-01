// 模拟世界的整场戏：造一批玩家和实体，跑一遍 Sweeper::run()，数清完剩多少。
// 单测验的是规则，这里验的是规则在“一整片场地”上叠起来还是不是那个意思。
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "domain/Sweeper.h"
#include "ll/api/service/Bedrock.h"

namespace ll::service {
Level*& currentLevel() {
    static Level* level = nullptr;
    return level;
}
}

using sweeper::domain::Sweeper;

namespace {

int checks = 0, fails = 0;
void check(bool ok, std::string const& what) {
    ++checks;
    if (!ok) {
        ++fails;
        std::printf("  FAIL: %s\n", what.c_str());
    }
}

std::filesystem::path const kRoot = std::filesystem::temp_directory_path() / "sweeper_scenario";

void writeConfig(std::string const& text) {
    std::filesystem::create_directories(kRoot);
    std::ofstream out(kRoot / "config.json", std::ios::trunc);
    out << text;
}

struct World {
    std::vector<std::unique_ptr<Actor>> owned;
    Level                               level;

    World() { ll::service::currentLevel() = &level; }

    Player* addPlayer(float x, float z = 0.0f, int dim = 0) {
        auto  p     = std::make_unique<Player>();
        p->category = ActorCategory::Mob;
        p->pos      = Vec3{x, 64.0f, z};
        p->dim      = dim;
        auto* raw   = p.get();
        level.actorList.push_back(raw);
        level.players.push_back(raw);
        owned.push_back(std::move(p));
        return raw;
    }

    Actor* addItem(float x, float z = 0.0f, int dim = 0) {
        auto  a     = std::make_unique<Actor>();
        a->category = ActorCategory::Item;
        a->typeName = "minecraft:item";
        a->pos      = Vec3{x, 64.0f, z};
        a->dim      = dim;
        auto* raw   = a.get();
        level.actorList.push_back(raw);
        owned.push_back(std::move(a));
        return raw;
    }

    Actor* addMob(std::string const& type, float x, float z = 0.0f, int dim = 0) {
        auto  a     = std::make_unique<Actor>();
        a->category = ActorCategory::Mob;
        a->typeName = type;
        a->pos      = Vec3{x, 64.0f, z};
        a->dim      = dim;
        auto* raw   = a.get();
        level.actorList.push_back(raw);
        owned.push_back(std::move(a));
        return raw;
    }

    [[nodiscard]] int aliveItems() const {
        int n = 0;
        for (auto const& a : owned) {
            if (a->category == ActorCategory::Item && a->alive) ++n;
        }
        return n;
    }

    [[nodiscard]] int aliveMobs() const {
        int n = 0;
        for (auto const& a : owned) {
            if (a->category == ActorCategory::Mob && !a->isPlayer() && a->alive) ++n;
        }
        return n;
    }
};

// 1. 地下室倒了 500 组腐肉，玩家站在门口
void junkHeap() {
    std::printf("\n[场景 1] 500 个掉落物，玩家脚边 30 个\n");
    writeConfig(R"({"intervalSeconds":300,"maxItemsPerDimension":200,"protectRadius":16,"announce":true})");

    World world;
    auto* player = world.addPlayer(0.0f);
    std::vector<Actor*> nearItems;
    std::vector<Actor*> farItems;
    for (int i = 0; i < 30; ++i) nearItems.push_back(world.addItem(static_cast<float>(i) * 0.5f));
    for (int i = 0; i < 470; ++i) farItems.push_back(world.addItem(20.0f + static_cast<float>(i)));

    Sweeper sweeper{kRoot, nullptr};
    sweeper.reload();
    auto const report = sweeper.run();

    std::printf("  清之前 %d 个，上限 %d，报告清掉 %d 个，剩 %d 个\n",
                report.itemCount, 200, report.removedItems, report.remainingItems);
    check(report.removedItems == 300, "500 个超 200，正好清 300");
    check(report.remainingItems == 200, "剩下 200");
    check(world.aliveItems() == 200, "地上真的还剩 200 个");

    int keptNear = 0;
    for (auto* item : nearItems) keptNear += item->alive ? 1 : 0;
    check(keptNear == 30, "玩家 16 格内的 30 个一个没少");

    int keptFar = 0;
    for (auto* item : farItems) keptFar += item->alive ? 1 : 0;
    check(keptFar == 170, "远的 470 个里清掉 300，剩 170");
    check(player->messages.size() == 1 && player->messages[0].find("掉落物 300 个") != std::string::npos,
          "广播了一条，报的是 300 个掉落物");
}

// 2. 刷怪塔漏怪：300 只僵尸混着村民、命名怪、驯服马
void mobFlood() {
    std::printf("\n[场景 2] 300 只僵尸 + 5 个村民 + 3 只有名字的 + 2 匹驯服的马 + 1 匹被骑的\n");
    writeConfig(R"({"maxMobsPerDimension":120,"cleanMobs":true,"protectRadius":16,"announce":true})");

    World world;
    world.addPlayer(0.0f);
    for (int i = 0; i < 300; ++i) world.addMob("minecraft:zombie", 30.0f + static_cast<float>(i));

    std::vector<Actor*> villagers;
    for (int i = 0; i < 5; ++i) villagers.push_back(world.addMob("minecraft:villager_v2", 400.0f + static_cast<float>(i)));

    std::vector<Actor*> named;
    for (int i = 0; i < 3; ++i) {
        auto* m = world.addMob("minecraft:zombie", 450.0f + static_cast<float>(i));
        m->nameTag = "看门的";
        named.push_back(m);
    }

    std::vector<Actor*> tamed;
    for (int i = 0; i < 2; ++i) {
        auto* m = world.addMob("minecraft:horse", 470.0f + static_cast<float>(i));
        m->tame = true;
        tamed.push_back(m);
    }

    auto* ridden = world.addMob("minecraft:horse", 480.0f);
    world.addPlayer(480.0f);
    auto* rider = world.level.players.back();
    ridden->passengers.push_back(rider);

    Sweeper sweeper{kRoot, nullptr};
    sweeper.reload();
    auto const report = sweeper.run();

    std::printf("  清之前 %d 只，上限 120，清掉 %d 只，剩 %d 只\n", report.mobCount, report.removedMobs, world.aliveMobs());
    check(world.aliveMobs() == 120, "清完正好压在 120");
    check(report.removedMobs == 191, "311 只超 120，清 191 只");

    int keptVillager = 0, keptNamed = 0, keptTamed = 0;
    for (auto* m : villagers) keptVillager += m->alive ? 1 : 0;
    for (auto* m : named) keptNamed += m->alive ? 1 : 0;
    for (auto* m : tamed) keptTamed += m->alive ? 1 : 0;
    check(keptVillager == 5, "村民一个没动（白名单认 _v2）");
    check(keptNamed == 3, "有名字的一个没动");
    check(keptTamed == 2, "驯服的马没动");
    check(ridden->alive, "玩家正骑着的那匹马没动");
}

// 3. 远远没到上限，一个都不该动
void underLimit() {
    std::printf("\n[场景 3] 150 个掉落物，上限 200\n");
    writeConfig(R"({"maxItemsPerDimension":200})");

    World world;
    world.addPlayer(0.0f);
    for (int i = 0; i < 150; ++i) world.addItem(50.0f + static_cast<float>(i));

    Sweeper sweeper{kRoot, nullptr};
    sweeper.reload();
    auto const report = sweeper.run();

    std::printf("  清之前 %d 个，清了 %d 个，剩 %d 个\n", report.itemCount, report.removedItems, world.aliveItems());
    check(report.removedItems == 0, "没超上限就不清");
    check(world.aliveItems() == 150, "150 个原地不动");
    check(world.level.players[0]->messages.empty(), "没清东西就不广播");
}

// 4. 三个维度各堆各的，上限按维度算
void multiDimension() {
    std::printf("\n[场景 4] 主世界 300 / 下界 100 / 末地 50，上限 200\n");
    writeConfig(R"({"maxItemsPerDimension":200,"protectRadius":0})");

    World world;
    world.addPlayer(0.0f, 0.0f, 0);
    for (int i = 0; i < 300; ++i) world.addItem(20.0f + static_cast<float>(i), 0.0f, 0);
    for (int i = 0; i < 100; ++i) world.addItem(20.0f + static_cast<float>(i), 0.0f, 1);
    for (int i = 0; i < 50; ++i) world.addItem(20.0f + static_cast<float>(i), 0.0f, 2);

    Sweeper sweeper{kRoot, nullptr};
    sweeper.reload();
    auto const report = sweeper.run();

    std::printf("  三个维度合起来 %d 个，清了 %d 个，扫了 %d 个维度\n", report.itemCount, report.removedItems, report.dimensions);
    check(report.removedItems == 100, "只有主世界超了，清 100");
    check(world.aliveItems() == 350, "300+100+50-100 = 350");
}

// 5. 保护半径的边界：15.9 格留着，16.1 格放开
// 上限故意设成 1，让这两个成为唯一的候选：超出的那一个必须被清，里面那个必须留着。
void radiusBoundary() {
    std::printf("\n[场景 5] 保护半径 16 格的正反两面\n");
    writeConfig(R"({"maxItemsPerDimension":1,"protectRadius":16})");

    World world;
    world.addPlayer(0.0f);
    auto* inside  = world.addItem(15.9f);
    auto* outside = world.addItem(16.1f);

    Sweeper sweeper{kRoot, nullptr};
    sweeper.reload();
    auto const report = sweeper.run();

    std::printf("  两个掉落物，上限 1，清了 %d 个\n", report.removedItems);
    check(inside->alive, "15.9 格算在保护里");
    check(!outside->alive, "16.1 格算在外面，会被清");
}

} // namespace

int main() {
    std::printf("模拟世界：把规则放进一整片场地跑\n");
    junkHeap();
    mobFlood();
    underLimit();
    multiDimension();
    radiusBoundary();
    std::printf("\nscenario: %d checks, %d failures\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
