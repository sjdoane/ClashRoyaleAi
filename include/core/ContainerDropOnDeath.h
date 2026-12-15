#pragma once
#include "DeathEffect.h"
#include "PeriodicEffect.h"
#include "Board.h"
#include "AreaSpell.h"
#include <memory>
#include <string>

// Patch 0092 (P0088 switch "skbarrel"): the Skeleton Barrel's container falls
// where the barrel dies (fuse = fall time - 1, so it lands SKB_CONTAINER_FALL_TICKS
// after the death), deals its area damage with knockback, and releases the
// skeletons on landing through AreaSpell::spawnOnDetonate. Used only by the
// registry rows that the switch selects; with the switch off nothing builds one.
class ContainerDropOnDeath : public IDeathEffect {
    float radius;
    int damage;
    int fuseTicks;
    float knockback;
    int sourceCardId;
    std::string name;
    std::shared_ptr<IPeriodicEffect> spawn;
    bool groundOnly;
public:
    ContainerDropOnDeath(float radius, int damage, int fuseTicks, float knockback, int sourceCardId,
            std::string name, std::shared_ptr<IPeriodicEffect> spawn, bool groundOnly = true)
        : radius(radius), damage(damage), fuseTicks(fuseTicks), knockback(knockback),
          sourceCardId(sourceCardId), name(std::move(name)), spawn(std::move(spawn)),
          groundOnly(groundOnly) {}

    float getRadius() const { return radius; }
    int getDamage() const { return damage; }
    int getFuseTicks() const { return fuseTicks; }

    void apply(Board& board, const Vector2D& position, int team) const override {
        auto c = std::make_shared<AreaSpell>(board.allocateId(), position.x, position.y, team, radius, damage,
            fuseTicks, '*', nullptr, groundOnly, 1, 0, false, 1.0f, 0, knockback, spawn);
        c->name = name;
        c->cardId = sourceCardId;
        board.addEntity(c);
    }
};
