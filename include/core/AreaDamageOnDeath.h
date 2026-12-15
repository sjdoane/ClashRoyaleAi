#pragma once
#include "DeathEffect.h"
#include "Board.h"
#include "CombatEntity.h"
#include "OnHitEffect.h"
#include <memory>

// Area damage on death (Giant Skeleton's bomb; Golem, Ice Golem and Balloon
// explosions). No DamageDealtEvent: the dying entity is gone, so there is no
// attacker to attribute.
//
// `onHit` is the optional slot AreaSpell also has; Ice Golem's death explosion
// slows what it hits. nullptr leaves behaviour unchanged.
class AreaDamageOnDeath : public IDeathEffect {
    float radius;
    int damage;
    std::shared_ptr<IOnHitEffect> onHit;

public:
    AreaDamageOnDeath(float radius, int damage, std::shared_ptr<IOnHitEffect> onHit = nullptr)
        : radius(radius), damage(damage), onHit(std::move(onHit)) {}
    // Read-only, for get_card_stats (card-stats audit, patch 0003).
    float getRadius() const { return radius; }
    int getDamage() const { return damage; }
    const std::shared_ptr<IOnHitEffect>& getOnHit() const { return onHit; }

    void apply(Board& board, const Vector2D& position, int team) const override {
        for (const auto& entity : board.getEntities()) {
            if (entity->team == team || !entity->isAlive() || !entity->takesAreaDamage()) continue;
            // Patch 0093 (CR_P0088=areasize): to the body's surface.
            const float reach = radius + (P0088::areaSize() ? CombatEntity::effectiveRadiusOf(*entity) : 0.0f);
            if (position.distanceTo(entity->position) > reach) continue;
            entity->takeDamage(damage);
            if (onHit) {
                if (auto combatTarget = std::dynamic_pointer_cast<CombatEntity>(entity)) {
                    onHit->apply(combatTarget);
                }
            }
        }
    }
};
