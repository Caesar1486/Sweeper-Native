#pragma once
#include <functional>
#include <vector>
#include "mc/world/actor/player/Player.h"
class Level {
public:
    std::vector<Actor*>  actorList;
    std::vector<Player*> players;
    [[nodiscard]] std::vector<Actor*> getRuntimeActorList() const { return actorList; }
    void forEachPlayer(std::function<bool(Player&)> cb) {
        for (auto* p : players) { if (!cb(*p)) break; }
    }
};
