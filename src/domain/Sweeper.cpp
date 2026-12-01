#include "domain/Sweeper.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "ll/api/service/Bedrock.h"

#include "mc/world/actor/Actor.h"
#include "mc/world/actor/ActorCategory.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/level/Level.h"

namespace sweeper::domain {

namespace {

// BDS 就主世界/下界/末地三个维度。用定长数组代替 std::map：不清一次场就建一堆树节点，
// 还要为每个实体算一次哈希，纯粹是浪费。
constexpr int kDimensionSlots = 3;

// 该维度一个玩家都没有时的"最近距离"。用 inf 而不是 1e18，配合 withinProtection 的 isfinite 判断，
// 语义上就是"没有可见的玩家，不享受保护"。
constexpr double kNoPlayerNearby = std::numeric_limits<double>::infinity();

struct KindBucket {
    std::vector<::Actor*>        actors;
    std::vector<core::Candidate> candidates;
};

struct DimState {
    std::vector<::Player*> players;
    KindBucket             items;
    KindBucket             mobs;
};

double squaredDistanceToNearestPlayer(::Vec3 const& pos, std::vector<::Player*> const& players) {
    double best = kNoPlayerNearby;
    for (auto const* player : players) {
        auto const&    at = player->getPosition();
        double const   dx = static_cast<double>(pos.x) - static_cast<double>(at.x);
        double const   dy = static_cast<double>(pos.y) - static_cast<double>(at.y);
        double const   dz = static_cast<double>(pos.z) - static_cast<double>(at.z);
        double const   d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best) best = d2;
    }
    return best;
}

bool isWhitelisted(std::string const& type, std::vector<std::string> const& whitelist) {
    return std::find(whitelist.begin(), whitelist.end(), type) != whitelist.end();
}

// 玩家正坐着或骑着的实体，清掉会让人从半空掉下来，物品栏里的东西还可能跟着没。算"在用"。
bool inUseByPlayer(::Actor& actor) {
    if (actor.getVehicle() != nullptr) return true; // 自己是被骑的那个（船、矿车、马上的玩家不算，玩家本来就不在候选里）
    if (!actor.hasPassenger()) return false;
    auto* rider = actor.getFirstPassenger();
    return rider != nullptr && rider->isPlayer();
}

core::Candidate makeCandidate(std::size_t           index,
                              ::Actor&              actor,
                              DimState const&       dim,
                              core::SweepConfig const& config,
                              bool                  isMob) {
    core::Candidate candidate;
    candidate.index    = index;
    candidate.distance = squaredDistanceToNearestPlayer(actor.getPosition(), dim.players);

    // 类型层面的保护：白名单（两类实体都认）、命名牌、已驯服（后两个只对生物有意义，
    // 对掉落物调 isTame() 也行，但没必要，干脆不调）
    bool typeLevel = isWhitelisted(actor.getTypeName(), config.whitelist);
    if (!typeLevel && isMob) {
        typeLevel = (config.keepNameTagged && !actor.getNameTag().empty()) || (config.keepTamed && actor.isTame());
    }

    // 三条互相独立的理由，命中任意一条就不动它
    candidate.protectedFromRemoval = typeLevel
                                  || core::withinProtection(candidate.distance, config.protectRadius)
                                  || (isMob && inUseByPlayer(actor));
    return candidate;
}

std::string describeRadius(double radius) {
    char text[24] = {0};
    std::snprintf(text, sizeof(text), "%.0f", radius);
    return text;
}

} // namespace

void Sweeper::reload() {
    mConfig = mConfigFile.load();
    if (!mLog) return;

    auto const& config = mConfig.config;
    mLog->info("扫地机配置已加载：间隔 " + std::to_string(config.intervalSeconds) + " 秒，掉落物上限 " +
               std::to_string(config.maxItemsPerDimension) + " / 维度，生物清理 " + (config.cleanMobs ? "开" : "关") +
               (config.protectRadius > 0.0 ? "，玩家 " + describeRadius(config.protectRadius) + " 格内不动"
                                           : "，玩家保护已关闭"));
}

SweepReport Sweeper::run() {
    SweepReport report;
    auto        level = ll::service::getLevel();
    if (!level) return report;

    auto const& config = mConfig.config;
    auto const  actors = level->getRuntimeActorList();

    std::array<DimState, kDimensionSlots> dims{};

    // 第一趟只收玩家。世界再大玩家也就几十个，先把位置拿全，第二趟算距离时不用反复回查。
    for (auto* actor : actors) {
        if (actor == nullptr || !actor->isPlayer()) continue;
        auto&     player = static_cast<::Player&>(*actor);
        int const dim    = static_cast<int>(player.getDimensionId());
        if (dim < 0 || dim >= kDimensionSlots) continue;
        dims[dim].players.push_back(&player);
    }

    // 第二趟分类算候选。这一趟只读不写，实体列表还是刚拿到的快照，不会边遍历边变。
    for (auto* actor : actors) {
        if (actor == nullptr || actor->isPlayer()) continue;

        int const dim = static_cast<int>(actor->getDimensionId());
        if (dim < 0 || dim >= kDimensionSlots) continue;
        if (!core::dimensionAllowed(config.dimensions, dim)) continue;

        bool const isItem = actor->hasCategory(::ActorCategory::Item);
        bool const isMob  = actor->hasCategory(::ActorCategory::Mob);
        if (isItem == isMob) continue; // 两类都不沾（经验球、画、矿车），或者都沾，都不归这里管
        if (isMob && !config.cleanMobs) continue;

        auto&      bucket = isItem ? dims[dim].items : dims[dim].mobs;
        auto const index  = bucket.actors.size();
        bucket.actors.push_back(actor);
        bucket.candidates.push_back(makeCandidate(index, *actor, dims[dim], config, isMob));

        if (isItem) ++report.itemCount;
        else ++report.mobCount;
    }

    for (int dim = 0; dim < kDimensionSlots; ++dim) {
        auto& state = dims[dim];
        if (state.items.actors.empty() && state.mobs.actors.empty()) continue;
        ++report.dimensions;

        auto const itemRemovals = core::pickRemovals(
            state.items.candidates,
            core::overflow(static_cast<int>(state.items.actors.size()), config.maxItemsPerDimension)
        );
        for (auto index : itemRemovals) state.items.actors[index]->despawn();
        report.removedItems += static_cast<int>(itemRemovals.size());

        // 收集阶段已经按 cleanMobs 过滤过，没打开这里就是空的
        auto const mobRemovals = core::pickRemovals(
            state.mobs.candidates,
            core::overflow(static_cast<int>(state.mobs.actors.size()), config.maxMobsPerDimension)
        );
        for (auto index : mobRemovals) {
            state.mobs.actors[index]->despawn();
            ++report.removedMobs;
        }
    }

    report.remainingItems = std::max(0, report.itemCount - report.removedItems);

    if (mLog && (report.removedItems > 0 || report.removedMobs > 0)) {
        mLog->info("清场完成：掉落物 -" + std::to_string(report.removedItems) + "，生物 -" +
                   std::to_string(report.removedMobs) + "，剩余掉落物 " + std::to_string(report.remainingItems));
    }

    // 广播走第一趟收的玩家名单，不再让 Level 重新遍历一遍：同一次快照，也省一次回调。
    if (config.announce && (report.removedItems > 0 || report.removedMobs > 0)) {
        std::string text = "扫地机：清理掉落物 " + std::to_string(report.removedItems) + " 个";
        if (report.removedMobs > 0) text += "，生物 " + std::to_string(report.removedMobs) + " 只";
        for (auto const& state : dims) {
            for (auto* player : state.players) {
                player->sendMessage(text);
                report.announced = true;
            }
        }
    }
    return report;
}

} // namespace sweeper::domain
