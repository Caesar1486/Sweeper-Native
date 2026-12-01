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

// BDS 就主世界/下界/末地三个维度。定长数组替 std::map：省掉每个实体一次哈希和一树的节点分配。
constexpr int kDimensionSlots = 3;

// 该维度一个玩家都没有时的"最近距离"。用 inf 而不是 1e18，配合 withinProtection 的 isfinite 判断，
// 语义上就是"没人看着，不享受保护"。
constexpr double kNoPlayerNearby = std::numeric_limits<double>::infinity();

struct DimState {
    std::vector<::Player*> players;
    std::vector<::Actor*>  items;
    std::vector<::Actor*>  mobs;
};

double squaredDistanceToNearestPlayer(::Vec3 const& pos, std::vector<::Player*> const& players) {
    double best = kNoPlayerNearby;
    for (auto const* player : players) {
        auto const&  at = player->getPosition();
        double const dx = static_cast<double>(pos.x) - static_cast<double>(at.x);
        double const dy = static_cast<double>(pos.y) - static_cast<double>(at.y);
        double const dz = static_cast<double>(pos.z) - static_cast<double>(at.z);
        double const d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best) best = d2;
    }
    return best;
}

bool isWhitelisted(std::string_view type, std::vector<std::string> const& whitelist) {
    return core::matchesWhitelist(type, whitelist);
}

// 玩家骑着或坐着的实体，清掉会让人从半空掉下来，物品栏里的东西还可能跟着没。算"在用"。
bool inUseByPlayer(::Actor& actor) {
    if (actor.getVehicle() != nullptr) return true; // 自己是乘客，比如坐在船里
    if (!actor.hasPassenger()) return false;
    auto* rider = actor.getFirstPassenger(); // 自己是被骑的，比如玩家骑着马
    return rider != nullptr && rider->isPlayer();
}

core::Candidate makeCandidate(std::size_t              index,
                              ::Actor&                 actor,
                              std::vector<::Player*> const& players,
                              core::SweepConfig const& config,
                              bool                     isMob) {
    core::Candidate candidate;
    candidate.index    = index;
    candidate.distance = squaredDistanceToNearestPlayer(actor.getPosition(), players);

    // 类型层面的保护：白名单两类实体都认；命名牌和驯服只对生物有意义，掉落物不去问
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

// 清掉这一类里超出的部分，返回实际清掉的个数。
// 提前返回很关键：大多数时候实体并没有超过上限，那时连距离都不该算。
int sweepKind(std::vector<::Actor*> const&  targets,
              std::vector<::Player*> const& players,
              core::SweepConfig const&      config,
              bool                          isMob) {
    int const cap  = isMob ? config.maxMobsPerDimension : config.maxItemsPerDimension;
    int const need = core::overflow(static_cast<int>(targets.size()), cap);
    if (need <= 0) return 0;

    std::vector<core::Candidate> candidates;
    candidates.reserve(targets.size());
    for (std::size_t i = 0; i < targets.size(); ++i) {
        candidates.push_back(makeCandidate(i, *targets[i], players, config, isMob));
    }

    // 先挑后删：挑的过程只看快照，despawn 不会让后面的下标错位
    auto const picks = core::pickRemovals(candidates, need);
    for (auto index : picks) targets[index]->despawn();
    return static_cast<int>(picks.size());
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

    // 一趟走完：玩家进名单，实体按维度和类别归堆。这里只做位运算和入队，不碰距离。
    for (auto* actor : actors) {
        if (actor == nullptr) continue;

        int const dim = static_cast<int>(actor->getDimensionId());
        if (dim < 0 || dim >= kDimensionSlots) continue;

        if (actor->isPlayer()) {
            dims[dim].players.push_back(static_cast<::Player*>(actor));
            continue;
        }
        if (!core::dimensionAllowed(config.dimensions, dim)) continue;

        bool const isItem = actor->hasCategory(::ActorCategory::Item);
        bool const isMob  = actor->hasCategory(::ActorCategory::Mob);
        if (isItem == isMob) continue; // 两类都不沾（经验球、画、船），或者都沾，都不归这里管
        if (isMob && !config.cleanMobs) continue;

        if (isItem) {
            dims[dim].items.push_back(actor);
            ++report.itemCount;
        } else {
            dims[dim].mobs.push_back(actor);
            ++report.mobCount;
        }
    }

    for (int dim = 0; dim < kDimensionSlots; ++dim) {
        auto& state = dims[dim];
        if (state.items.empty() && state.mobs.empty()) continue;
        ++report.dimensions;

        report.removedItems += sweepKind(state.items, state.players, config, false);
        report.removedMobs += sweepKind(state.mobs, state.players, config, true);
    }

    report.remainingItems = std::max(0, report.itemCount - report.removedItems);

    if (mLog && (report.removedItems > 0 || report.removedMobs > 0)) {
        mLog->info("清场完成：掉落物 -" + std::to_string(report.removedItems) + "，生物 -" +
                   std::to_string(report.removedMobs) + "，剩余掉落物 " + std::to_string(report.remainingItems));
    }

    // 广播直接用第一趟收的玩家名单，不再让 Level 重新遍历一遍：同一次快照，也省一次回调
    if (config.announce && (report.removedItems > 0 || report.removedMobs > 0)) {
        // 只清生物的时候别播成"清理掉落物 0 个"
        std::string parts;
        if (report.removedItems > 0) parts += "掉落物 " + std::to_string(report.removedItems) + " 个";
        if (report.removedMobs > 0) {
            if (!parts.empty()) parts += "、";
            parts += "生物 " + std::to_string(report.removedMobs) + " 只";
        }
        std::string const text = "扫地机：清了 " + parts;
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
