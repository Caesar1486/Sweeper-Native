#pragma once
#include <string>
#include <vector>
#include "mc/world/actor/ActorCategory.h"
struct Vec3 { float x{}, y{}, z{}; };
class Actor {
public:
    virtual ~Actor() = default;
    Vec3         pos{};
    ActorCategory category{};
    std::string  typeName{"minecraft:pig"};
    std::string  nameTag;
    bool         tame{false};
    int          dim{0};
    bool         alive{true};
    Actor*       vehicle{nullptr};
    std::vector<Actor*> passengers;

    virtual bool isPlayer() const { return false; }
    [[nodiscard]] Vec3 const& getPosition() const { return pos; }
    [[nodiscard]] bool hasCategory(ActorCategory c) const {
        return (static_cast<unsigned>(category) & static_cast<unsigned>(c)) == static_cast<unsigned>(c);
    }
    [[nodiscard]] std::string const& getTypeName() const { return typeName; }
    [[nodiscard]] std::string const& getNameTag() const { return nameTag; }
    [[nodiscard]] bool isTame() const { return tame; }
    [[nodiscard]] int getDimensionId() const { return dim; }
    [[nodiscard]] Actor* getVehicle() const { return vehicle; }
    [[nodiscard]] bool hasPassenger() const { return !passengers.empty(); }
    [[nodiscard]] Actor* getFirstPassenger() const { return passengers.empty() ? nullptr : passengers.front(); }
    virtual void despawn() { alive = false; }
};
