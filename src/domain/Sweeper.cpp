#include "domain/Sweeper.h"

#include <map>
#include <vector>

#include "ll/api/service/Bedrock.h"

#include "mc/world/actor/Actor.h"
#include "mc/world/actor/ActorCategory.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/level/Level.h"

namespace sweeper::domain {

namespace {

struct KindBucket {
    std::vector<::Actor*>        actors;
    std::vector<core::Candidate> candidates;
};

struct DimBucket {
    std::vector<::Vec3>   playerPositions;
    KindBucket            items;
    KindBucket            mobs;
};

double squaredDistanceToNearestPlayer(::Vec3 const& pos, std::vector<::Vec3> const& players) {
    double best = 1e18;
    for (auto const& player : players) {
        double const dx = pos.x - player.x;
        double const dy = pos.y - player.y;
        double const dz = pos.z - player.z;
        double const d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best) best = d2;
    }
    return best;
}

} // namespace

void Sweeper::reload() {
    mConfig = mConfigFile.load();
    if (mLog) {
        mLog->info("扫地机配置已加载：间隔 " + std::to_string(mConfig.config.intervalSeconds) + " 秒，掉落物上限 " +
                   std::to_string(mConfig.config.maxItemsPerDimension) + " / 维度，生物清理 " +
                   (mConfig.config.cleanMobs ? "开" : "关"));
    }
}

SweepReport Sweeper::run() {
    SweepReport report;
    auto        level = ll::service::getLevel();
    if (!level) return report;

    auto const            actors = level->getRuntimeActorList();
    std::map<int, DimBucket> buckets;

    for (auto* actor : actors) {
        if (actor == nullptr || !actor->isPlayer()) continue;
        auto& player = *static_cast<::Player*>(actor);
        buckets[static_cast<int>(player.getDimensionId())].playerPositions.push_back(player.getPosition());
    }

    for (auto* actor : actors) {
        if (actor == nullptr || actor->isPlayer()) continue;
        int const dim = static_cast<int>(actor->getDimensionId());
        if (!core::dimensionAllowed(mConfig.config.dimensions, dim)) continue;

        bool const isItem = actor->hasCategory(::ActorCategory::Item);
        bool const isMob  = actor->hasCategory(::ActorCategory::Mob);
        if (!isItem && !isMob) continue;
        if (isMob && !mConfig.config.cleanMobs) continue;

        auto& dimBucket = buckets[dim];
        auto& kind      = isItem ? dimBucket.items : dimBucket.mobs;

        bool whitelisted = false;
        if (isMob) {
            std::string const type = actor->getTypeName();
            for (auto const& allowed : mConfig.config.whitelist) {
                if (allowed == type) {
                    whitelisted = true;
                    break;
                }
            }
        }
        bool const hasNameTag = isMob && !actor->getNameTag().empty();
        bool const tamed      = isMob && actor->isTame();

        core::Candidate candidate;
        candidate.index                 = kind.actors.size();
        candidate.distance              = squaredDistanceToNearestPlayer(actor->getPosition(), dimBucket.playerPositions);
        candidate.protectedFromRemoval  = core::isProtected(
            mConfig.config.keepNameTagged,
            hasNameTag,
            mConfig.config.keepTamed,
            tamed,
            whitelisted
        );
        kind.actors.push_back(actor);
        kind.candidates.push_back(candidate);

        if (isItem) ++report.itemCount;
        else ++report.mobCount;
    }

    for (auto& [dim, bucket] : buckets) {
        if (bucket.items.actors.empty() && bucket.mobs.actors.empty()) continue;
        ++report.dimensions;

        // 两批候选互不混用：掉落物只清掉落物，生物只清生物。
        auto const itemRemovals =
            core::pickRemovals(bucket.items.candidates, core::overflow(static_cast<int>(bucket.items.actors.size()),
                                                                        mConfig.config.maxItemsPerDimension));
        for (auto index : itemRemovals) bucket.items.actors[index]->despawn();

        if (mConfig.config.cleanMobs) {
            auto const mobRemovals =
                core::pickRemovals(bucket.mobs.candidates, core::overflow(static_cast<int>(bucket.mobs.actors.size()),
                                                                          mConfig.config.maxMobsPerDimension));
            for (auto index : mobRemovals) {
                bucket.mobs.actors[index]->despawn();
                ++report.removedMobs;
            }
        }
        report.removedItems += static_cast<int>(itemRemovals.size());
    }

    if (mLog && (report.removedItems > 0 || report.removedMobs > 0)) {
        mLog->info("清场完成：掉落物 -" + std::to_string(report.removedItems) + "，生物 -" +
                   std::to_string(report.removedMobs) + "，当前掉落物 " + std::to_string(report.itemCount));
    }
    return report;
}

} // namespace sweeper::domain
