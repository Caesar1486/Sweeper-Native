#pragma once
#include <string>
#include <string_view>
#include <vector>
#include "mc/world/actor/Actor.h"
class Player : public Actor {
public:
    std::vector<std::string> messages;
    bool isPlayer() const override { return true; }
    void sendMessage(std::string_view msg) const { const_cast<Player*>(this)->messages.emplace_back(std::string(msg)); }
};
