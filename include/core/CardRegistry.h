#pragma once
#include "P0088.h"
#include <string>
#include <functional>
#include <unordered_map>
#include <vector>
#include <memory>
#include <cctype>
#include "Board.h"
#include "CardStats.h"
#include "CardFactories.h"
#include "CrownTowerDamage.h"
#include "FreezeOnHit.h"
#include "SpawnOnDeath.h"
#include "AreaDamageOnDeath.h"
#include "DelayedAreaDamageOnDeath.h"
#include "MoveSlowOnHit.h"
#include "CompositeDeathEffect.h"
#include "PeriodicSpawnEffect.h"
#include "ContainerDropOnDeath.h"
#include "CurseOnHit.h"
#include "AreaBuffOnDeath.h"
#include "AreaStunEffect.h"
#include "ElixirGrantEffect.h"
#include "EnemyElixirGrantOnDeath.h"
#include "OwnElixirGrantOnDeath.h"
#include "SpawnOnDeathForEnemyTeam.h"
#include "ProximityGatedPeriodicSpawnEffect.h"
#include "CursedHogOnHit.h"
#include "MightyMinerEscapeEffect.h"
#include "GoldenKnightDashEffect.h"
#include "SkeletonKingSoulSummonEffect.h"
#include "ArcherQueenCloakEffect.h"
#include "MonkDeflectEffect.h"
#include "SpawnOnAbility.h"
#include "GoblinsteinLightningLinkEffect.h"
#include "BossBanditGetawayGrenadeEffect.h"
#include "CappedSpawnOnHitEffect.h"
#include "PoisonOnHit.h"
#include "PeriodicFreezeNearestEffect.h"
#include "DarkGuardOnDamageEffect.h"
#include "HeroMiniPekkaBoostEffect.h"
#include "HeroKnightTauntEffect.h"
#include "HeroWizardFieryFlightEffect.h"
#include "HeroGiantHurlEffect.h"
#include "HeroMegaMinionWarpEffect.h"
#include "HeroMagicArcherTripleThreatEffect.h"
#include "HeroIceGolemSnowstormEffect.h"
#include "HeroBarbarianBarrelRerollEffect.h"
#include "EvolutionSelfEffects.h"
#include "HeroAbilityEffects.h"

// A registered card. spawnEntity is one of the archetype factories in
// CardFactories.h bound to the card's CardStats.
struct CardDefinition {
    int id;
    std::string name;
    float cost;
    bool isSpell;
    // True only for DefensiveBuilding cards. Towers are not registered, and
    // neither are spawned helper bodies, so "not in the registry" never means
    // "a tower" (see DamageDealtEvent::targetIsTower).
    bool isBuilding;
    // The footprint isValidPlacement keeps clear of existing buildings
    // (CardFactories::placementRadius). Unused for spells.
    float placementRadius;
    // Rolling-sweep shape (The Log, Barbarian Barrel; 0 otherwise), emitted in
    // GameLogger's cardMeta so the viewer, which cannot derive engine geometry,
    // draws it from the replay.
    float rollWidth;
    float rollRange;
    // Miner, Goblin Drill: placeable anywhere (GameManager::isValidPlacement).
    bool deployAnywhere;
    // Barbarian Barrel: a spell cast on its own side only, as a troop is
    // (GameManager::isValidPlacement). False for every other card.
    bool castOwnSideOnly = false;
    // Surfaced at registry level so deck contents can be inspected before
    // anything is placed.
    bool isChampion;
    // Champion-slot code checks `isChampion || isHero` throughout.
    bool isHero = false;
    // At registry level because Hero Goblins' post-death ability fires when
    // nothing is alive to read them from. 0 / nullptr for every card without a
    // post-death ability.
    float abilityElixirCost = 0.0f;
    int abilityUsableAfterDeathTicks = 0;
    std::shared_ptr<IPeriodicEffect> postDeathAbilityEffect;
    // Display metadata for GameLogger's cardMeta block, not used by gameplay
    // (spawnEntity captures CardStats). hp is 0 for spells.
    int hp = 0;
    char symbol = '?';
    bool isFlying = false;
    std::function<void(float x, float y, int team, Board& board)> spawnEntity;

    // Evolution slots (addEvolution, PlayerState::playCard). Cost and placement
    // come from the base stats, since an Evolution changes neither;
    // spawnEvolvedEntity is the only extra.
    bool isEvolution = false;
    int evolutionCycleThreshold = 0;
    int evolvedUsesGranted = 0;
    std::function<void(float x, float y, int team, Board& board)> spawnEvolvedEntity;

    // Card-stats audit (patch 0003): the CardStats the spawn lambdas capture,
    // kept so get_card_stats can report them. Read-only; gameplay still goes
    // through spawnEntity / spawnEvolvedEntity. evolvedStats is null unless
    // isEvolution.
    std::shared_ptr<const CardStats> stats;
    std::shared_ptr<const CardStats> evolvedStats;
};

// Exclusive upper bound on card ids: [0, CARD_ID_COUNT). Kept a few ids above
// the highest registered one (188, patch 0014), so a new card does not change
// the observation size. Defined here, next to the ids it bounds, so
// ClashEnv (NUM_CARD_IDS, bound to Python) and GameManager share one
// definition.
inline constexpr int CARD_ID_COUNT = 195;

class CardRegistry {
private:
    std::unordered_map<int, CardDefinition> cards;

    static CardStats troop(int id, std::string name, float cost, Archetype archetype,
        int hp, float speed, float attackRange, int damage, int attackCooldown, char symbol) {
        CardStats s;
        s.id = id; s.name = std::move(name); s.cost = cost; s.archetype = archetype;
        // `speed` arrives in the engine's original units; MOVEMENT_SPEED_SCALE
        // converts it (CardStats.h).
        s.hp = hp; s.speed = speed * MOVEMENT_SPEED_SCALE; s.attackRange = attackRange;
        s.damage = damage; s.attackCooldown = attackCooldown; s.symbol = symbol;
        return s;
    }

    static CardStats building(int id, std::string name, float cost,
        int hp, char symbol, float attackRange, int damage, int attackCooldown) {
        CardStats s;
        s.id = id; s.name = std::move(name); s.cost = cost; s.archetype = Archetype::DefensiveBuilding;
        s.hp = hp; s.symbol = symbol; s.attackRange = attackRange;
        s.damage = damage; s.attackCooldown = attackCooldown;
        return s;
    }

    static CardStats spell(int id, std::string name, float cost,
        float radius, int damage, int delayTicks, char symbol) {
        CardStats s;
        s.id = id; s.name = std::move(name); s.cost = cost; s.archetype = Archetype::Spell;
        s.spellRadius = radius; s.damage = damage; s.spellDelayTicks = delayTicks; s.symbol = symbol;
        return s;
    }

    // Skeleton Army's 15 skeletons, on a 4-wide grid spaced 0.6.
    static std::vector<Vector2D> skeletonArmyOffsets() {
        std::vector<Vector2D> offsets;
        for (int i = 0; i < 15; ++i) {
            float ox = (static_cast<float>(i % 4) - 1.5f) * 0.6f;
            float oy = (static_cast<float>(i / 4) - 1.0f) * 0.6f;
            offsets.push_back({ ox, oy });
        }
        return offsets;
    }
    // Skeleton Army Evolution: the same grid plus its last cell, 16 total (the
    // 15 plus the Skeleton General).
    static std::vector<Vector2D> skeletonArmyEvolvedOffsets() {
        std::vector<Vector2D> offsets = skeletonArmyOffsets();
        offsets.push_back({ 0.9f, 1.2f });
        return offsets;
    }

    // Golemite: spawned only by a Golem's death, never registered.
    static CardStats golemiteStats() {
        // SPEED_SLOW, the tier of the Golem it splits from.
        return troop(-1, "Golemite", 0.0f, Archetype::MeleeBuildingTargeter, 1039, SPEED_SLOW, 0.25f, 84, 25, 'q')
            .withOffsets({ {-0.3f, 0.0f}, {0.3f, 0.0f} }).withSightRange(7.0f);
    }

    // Child units spawned by death, periodic and spell effects. They reuse the
    // stats of an already-registered card where one exists, and use negative
    // ids clear of -1 (Golemite) and the tower ids -2/-3.
    //
    // A child whose unit is also a playable card takes that card's SPEED_*
    // tier, never a literal; pinned by "every spawned unit moves at the speed
    // of its own playable card" in tests/core/test_card_registry.cpp.
    static CardStats battleRamBarbarianStats() {
        return troop(-10, "Barbarians", 0.0f, Archetype::MeleeSquad, 716, SPEED_MEDIUM, 0.7f, 192, 14, 'B')
            .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} });
    }
    static CardStats skeletonBarrelSkeletonStats() {
        return troop(-11, "Skeletons", 0.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k')
            .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} });
    }
    // Patch 0092 skbarrel: seven Skeletons on a 1.48 ring (owner's frame, the
    // first toward the enemy), released when the container lands. Literal
    // offsets (no sin/cos on the gameplay path).
    static CardStats skeletonBarrelRingSkeletonStats() {
        return troop(-11, "Skeletons", 0.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k')
            .withOffsets({ {0.000f, 1.480f}, {1.157f, 0.923f}, {1.443f, -0.329f}, {0.642f, -1.333f},
                           {-0.642f, -1.333f}, {-1.443f, -0.329f}, {-1.157f, 0.923f} })
            .withDeployTime(P0088::SKB_SKELETON_DEPLOY_TICKS);
    }
    static std::shared_ptr<IDeathEffect> skeletonBarrelContainer(int damage) {
        return std::make_shared<ContainerDropOnDeath>(P0088::SKB_DEATH_RADIUS, damage,
            P0088::SKB_CONTAINER_FALL_TICKS - 1, P0088::SKB_KNOCKBACK, 89, "Skeleton Barrel container",
            std::make_shared<PeriodicSpawnEffect>(skeletonBarrelRingSkeletonStats()));
    }
    // With skbarrel off: exactly the old death spawn (offPath). With it on: the
    // barrel breaks on reaching its target and the container falls; the
    // Evolution also drops one at 75% hp.
    static CardStats& skeletonBarrelDeath(CardStats& s, std::shared_ptr<IDeathEffect> offPath,
                                          int damage, bool dropAt75) {
        if (!P0088::skBarrel()) return s.withDeathEffect(std::move(offPath));
        s.withPopsOnReach().withDeathEffect(skeletonBarrelContainer(damage));
        if (dropAt75) s.withHpThresholdDrop(0.75f, skeletonBarrelContainer(damage));
        return s;
    }
    // Patch 0092 egreflect: the published reflect replaces the periodic area
    // stun that stood in for it. Off: exactly the old periodic stun.
    static CardStats& electroGiantShock(CardStats& s) {
        if (P0088::egReflect())
            return s.withReflect(P0088::EG_REFLECT_RADIUS, P0088::EG_REFLECT_DAMAGE,
                                 P0088::EG_REFLECT_TOWER_DAMAGE, P0088::EG_REFLECT_STUN_TICKS);
        return s.withPeriodicEffect(50, std::make_shared<AreaStunEffect>(2.5f, 5));
    }
    // The death spawn is one Bat, not three.
    static CardStats nightWitchBatStats() {
        // SPEED_VERY_FAST, matching playable card 78 (the same unit).
        return troop(-12, "Bats", 0.0f, Archetype::MeleeSquad, 81, SPEED_VERY_FAST, 0.5f, 81, 12, 't')
            .withFlying().withTargetsAir();
    }

    // Periodic-spawn children (Witch, Night Witch, Furnace, Barbarian Hut,
    // Goblin Hut, Goblin Drill). Goblin Hut's count and the intervals are not
    // sourced.
    static CardStats witchSkeletonStats() {
        return troop(-13, "Skeletons", 0.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k')
            .withOffsets({ {-0.4f, -0.4f}, {0.4f, -0.4f}, {-0.4f, 0.4f}, {0.4f, 0.4f} });
    }
    static CardStats nightWitchPeriodicBatStats() {
        // SPEED_VERY_FAST, as the -12 Bats.
        return troop(-14, "Bats", 0.0f, Archetype::MeleeSquad, 81, SPEED_VERY_FAST, 0.5f, 81, 12, 't')
            .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} })
            .withFlying().withTargetsAir();
    }
    // The Furnace's spirit is the playable Fire Spirit (card 73): one kamikaze
    // hit of area damage, then gone. Without withDieAfterFirstHit it was a
    // permanent 207-per-second turret (UPSTREAM_REQUESTS.md item 32b).
    static CardStats furnaceFireSpiritStats() {
        return troop(-15, "Fire Spirit", 0.0f, Archetype::RangedSquad, 215, SPEED_VERY_FAST, 2.5f, 215, 10, '<')
            .withTargetsAir()
            .withSplash(2.3f)
            .withDieAfterFirstHit();
    }
    static CardStats barbarianHutBarbarianStats() {
        return troop(-16, "Barbarians", 0.0f, Archetype::MeleeSquad, 716, SPEED_MEDIUM, 0.7f, 192, 14, 'B')
            .withOffsets({ {0.0f, 0.0f}, {-0.5f, -0.5f}, {0.5f, -0.5f} });
    }
    // The playable Spear Goblins (card 23), air included (UPSTREAM_REQUESTS.md
    // item 30), deploying in 0.5 s rather than 1 (official August 2025 notes:
    // "Spear Goblin Deploy Delay: 1sec -> 0.5sec").
    static CardStats goblinHutSpearGoblinStats() {
        return troop(-17, "Spear Goblins", 0.0f, Archetype::RangedSquad, 133, SPEED_VERY_FAST, 5.0f, 81, 16, 'S')
            .withTargetsAir()
            .withDeployTime(5);
    }
    static CardStats goblinDrillGoblinStats() {
        return troop(-18, "Goblins", 0.0f, Archetype::MeleeSquad, 202, SPEED_VERY_FAST, 0.5f, 125, 11, 'g');
    }
    // Phoenix's one-time revive: a second Phoenix with no death effect of its
    // own. The real card leaves a vulnerable egg for ~4 s; this revives
    // immediately at full hp.
    static CardStats phoenixReviveStats() {
        return troop(-19, "Phoenix", 0.0f, Archetype::MeleeSquad, 1052, SPEED_MEDIUM, 1.0f, 217, 10, '7')
            .withFlying().withTargetsAir();
    }
    // Spell-spawn children (Goblin Barrel, Royal Delivery, Graveyard).
    // The Goblin Barrel's triangle (patch 0037): one Goblin half a tile beyond
    // the target point and two half a tile short of it, half a tile to either
    // side (published spawn offsets x 0 / 500 / -500, y 500 apart). On a
    // Princess Tower that is one behind the tower and one on each river-side
    // corner, as every barrel in the 2026-11-20 recording lands; the tower
    // pushes them out to its edge, and the corner pair then stand out of the
    // other Princess Tower's reach. It was two beside and one on the river
    // side (0.4 tiles), unmirrored, so the other tower shot at team 1's.
    static CardStats goblinBarrelGoblinStats() {
        return troop(-20, "Goblins", 0.0f, Archetype::MeleeSquad, 202, SPEED_VERY_FAST, 0.5f, 125, 11, 'g')
            .withOffsets({ {0.0f, 0.5f}, {0.5f, -0.5f}, {-0.5f, -0.5f} });
    }
    // Patch 0091 evogb: royalesim units.GoblinDummy (HP 32 -> 81, Damage 26 ->
    // 66 at level 11, HitSpeed 1100, LoadTime 700, Range 0.5, Speed 120 =
    // the Goblin's). Named "Goblins" so it takes the Goblin's load-time,
    // body and mass rows (the dummy's own body is not in the data). Offsets:
    // the real barrel's with x negated (EVO_BARREL_DECOY_POINTS).
    static CardStats goblinDummyStats() {
        return troop(-53, "Goblins", 0.0f, Archetype::MeleeSquad, 81, SPEED_VERY_FAST, 0.5f, 66, 11, 'g')
            .withOffsets({ {-0.0f, 0.5f}, {-0.5f, -0.5f}, {0.5f, -0.5f} });
    }
    static CardStats graveyardSkeletonStats() {
        return troop(-21, "Skeletons", 0.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k');
    }
    static CardStats royalDeliveryRecruitStats() {
        return troop(-22, "Royal Recruits", 0.0f, Archetype::MeleeSquad, 547, SPEED_MEDIUM, 1.0f, 133, 13, '@')
            .withShield(240); // Royal Recruits' shield
    }
    static CardStats barbarianBarrelBarbarianStats() {
        return troop(-23, "Barbarians", 0.0f, Archetype::MeleeSquad, 716, SPEED_MEDIUM, 0.7f, 192, 14, 'B');
    }
    // Hero Barbarian Barrel makes the spawned Barbarian the Hero (the barrel
    // spell has no persistent entity): barbarianBarrelBarbarianStats plus
    // "Rowdy Reroll" -- a 3-tile reroll (May 2026) down the barrel's own 2.6
    // corridor, as much as the barrel (215 since the 6 Oct 2026 nerf, which
    // the notes apply to Hero forms too), healing half the damage it deals.
    // withAbilitySlotCard(174): this body spawns ~17 ticks after the play, as
    // a -47 helper, so the slot must be told whose ability it carries.
    static CardStats heroBarbarianBarrelBarbarianStats() {
        return troop(-47, "Hero Barbarian Barrel", 0.0f, Archetype::MeleeSquad, 716, SPEED_MEDIUM, 0.7f, 192, 14, 'B')
            .withHeroAbility(1.0f, 0, std::make_shared<HeroBarbarianBarrelRerollEffect>(3.0f, 1.3f, 215, 716), 1)
            .withAbilitySlotCard(174);
    }
    // Compound-card secondary units (Goblin Machine's turret, Ram Rider's
    // crossbow, Goblin Giant's Spear Goblins, the ranged halves of Goblin Gang
    // and Rascals), spawned via CardStats::secondaryUnit at the same point and
    // targeting independently.
    //
    // Goblin Machine's rocket: 304 per shot on a 35-tick cooldown (DPS 86),
    // against the arms' 212 / 12 ticks.
    static CardStats goblinMachineTurretStats() {
        return troop(-24, "Goblin Machine", 0.0f, Archetype::RangedSquad, 2265, 0.5f, 5.0f, 304, 50, '3').withLoadTicks(0)
            .withSplash(1.5f).withTargetsAir();
    }
    // The crossbow: 104 per shot on 11 ticks (DPS 94), against the Ram's 250 /
    // 17. withIgnoresRiver matches the Ram, or the crossbow is left on the near
    // bank.
    static CardStats ramRiderCrossbowStats() {
        return troop(-25, "Ram Rider", 0.0f, Archetype::RangedSquad, 1766, 0.5f, 5.0f, 104, 11, '"')
            .withTargetsAir()
            .withTargetsTroopsOnly() // game data, RamRider: TargetOnlyTroops (patch 0046)
            .withIgnoresRiver();
    }
    static CardStats goblinGiantSpearGoblinsStats() {
        return troop(-26, "Spear Goblins", 0.0f, Archetype::RangedSquad, 133, SPEED_VERY_FAST, 5.0f, 81, 16, 'S')
            .withOffsets({ {-0.4f, 0.3f}, {0.4f, 0.3f} }).withTargetsAir();
    }

    // Further death-spawn children, from a later research pass. Ids continue
    // from -29.
    static CardStats lavaHoundPupStats() {
        return troop(-29, "Lava Pups", 0.0f, Archetype::MeleeSquad, 217, 0.5f, 1.6f, 81, 17, 'y')
            .withOffsets({ {-0.8f, 0.0f}, {0.8f, 0.0f}, {-0.5f, 0.7f}, {0.5f, 0.7f}, {-0.5f, -0.7f}, {0.5f, -0.7f} })
            .withFlying().withTargetsAir();
    }
    static CardStats suspiciousBushGoblinStats() {
        // Patch 0091 bushpop: royalesim BushGoblin Speed 60 = Medium (1.2 tiles/s
        // with "speed"); 0.5 was not sourced.
        return troop(-30, "Bush Goblins", 0.0f, Archetype::MeleeSquad, 304, P0088::bushPop() ? SPEED_MEDIUM : 0.5f, 0.8f, 256, 14, 'g')
            .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} });
    }
    static CardStats goblinCageBrawlerStats() {
        return troop(-31, "Goblin Brawler", 0.0f, Archetype::MeleeSquad, 1121, 0.7f, 0.8f, 337, 11, 'o');
    }
    // Elixir Golem's split chain: Golem -> 2 Golemites -> 2 Blobs each. Each
    // tier spawns the next and grants the OPPONENT elixir: 1.0 from the Golem,
    // 0.5 from each Golemite and each Blob, 4.0 in total. The Blob is the base
    // case.
    static CardStats elixirBlobStats() {
        return troop(-33, "Elixir Blob", 0.0f, Archetype::MeleeBuildingTargeter, 360, 0.7f, 0.5f, 64, 11, 'e')
            .withDeathEffect(std::make_shared<EnemyElixirGrantOnDeath>(0.5f)).withSightRange(7.5f);
    }
    static CardStats elixirGolemiteStats() {
        return troop(-32, "Elixir Golemite", 0.0f, Archetype::MeleeBuildingTargeter, 762, 0.5f, 1.0f, 128, 11, 'e')
            .withDeathEffect(std::make_shared<CompositeDeathEffect>(
                std::vector<std::shared_ptr<IDeathEffect>>{
                    std::make_shared<SpawnOnDeath>(
                        elixirBlobStats().withOffsets({ {-0.3f, 0.0f}, {0.3f, 0.0f} })),
                    std::make_shared<EnemyElixirGrantOnDeath>(0.5f)
                })).withSightRange(7.5f);
    }
    // Mother Witch's Cursed Hog, spawned for the opposite team via
    // SpawnOnDeathForEnemyTeam (see CursedHogOnHit).
    static CardStats cursedHogStats() {
        return troop(-34, "Cursed Hog", 0.0f, Archetype::MeleeBuildingTargeter, 629, 1.0f, 0.75f, 53, 12, 'h');
    }
    // The single Barbarian released when the Hut dies; the periodic spawn's
    // stats.
    static CardStats barbarianHutDeathBarbarianStats() {
        return troop(-35, "Barbarians", 0.0f, Archetype::MeleeSquad, 716, SPEED_MEDIUM, 0.7f, 192, 14, 'B');
    }
    // Goblin Drill's death spawn: two Goblins (three before a 2021 balance
    // patch).
    static CardStats goblinDrillDeathGoblinStats() {
        return troop(-36, "Goblins", 0.0f, Archetype::MeleeSquad, 202, SPEED_VERY_FAST, 0.5f, 125, 11, 'g')
            .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} });
    }
    // Goblin Demolisher's transformed form: a Very Fast, building-only kamikaze
    // with a 2.5-radius, 404-damage burst on its first hit, spawned when the
    // ranged form kills itself at <= 50% hp (CombatEntity::transformKillsSelf).
    // Reuses the ranged form's 1300 hp (not sourced). The real 10 s lifetime
    // cap is not modelled; dieAfterFirstHit bounds it in practice.
    static CardStats goblinDemolisherKamikazeStats() {
        return troop(-37, "Kamikaze Goblin Demolisher", 0.0f, Archetype::MeleeBuildingTargeter,
            1300, 1.0f, 0.5f, 404, 10, '&')
            .withSplash(2.5f).withDieAfterFirstHit();
    }
    // Skeleton King's summoned skeletons, spawned one at a time in a loop by
    // SkeletonKingSoulSummonEffect.
    static CardStats skeletonKingSummonedSkeletonStats() {
        return troop(-38, "Skeletons", 0.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k');
    }
    // Little Prince's Royal Rescue: the Guardienne. Her spawn-in dash and
    // knockback are not modelled.
    static CardStats guardienneStats() {
        return troop(-39, "Guardienne", 0.0f, Archetype::MeleeSquad, 1600, 0.5f, 1.2f, 217, 12, 'u')
            .withCharge(3.0f, 2.0f);
    }
    // Hero Musketeer's "Trusty Turret": a short-range turret that
    // self-destructs after 10 s. withHpTransform with a fraction of exactly 1.0
    // makes the HP-threshold mechanism a plain lifetime timer.
    // becomesStationary stays false: the archetype is already stationary, and
    // that branch's freeze would silence the turret. hp and damage are not
    // sourced.
    // --- Hero ability bodies added in patch 0017 ---
    // Hero Balloon's Skeletrooper (wiki Balloon/Hero, level 11): 473 hp, 204
    // damage every 1.1 s, Very Fast, Melee: Short, ground only, -90% to Crown
    // Towers.
    static CardStats heroBalloonSkeletrooperStats() {
        return troop(-49, "Skeletrooper", 0.0f, Archetype::MeleeSquad, 473, SPEED_VERY_FAST, 0.8f, 204, 11, 'r')
            .withCrownTowerHitMultiplier(0.1f);
    }
    // Hero Dark Prince's Rhino (wiki Dark Prince/Hero, level 11): 1356 hp,
    // 179 damage every 1.6 s, Melee: Short (0.8), Medium, buildings only; a
    // charge after 2.5 tiles at Very Fast doubles the hit (358, the wiki's
    // Rhino Charge Damage).
    static CardStats heroDarkPrinceRhinoStats() {
        return troop(-50, "Rhino", 0.0f, Archetype::MeleeBuildingTargeter, 1356, SPEED_MEDIUM, 0.8f, 179, 16, 'h')
            .withCharge(2.5f, 2.0f).withChargeSpeed(2.0f);
    }
    // Hero Ice Wizard's Snowman: ~425 hp and a ~5 s life (community-measured,
    // provisional); it does not attack. Enemies can hit it.
    static CardStats heroIceWizardSnowmanStats() {
        return building(-51, "Snowman", 0.0f, 425, '8', 0.0f, 0, 100).withLifetime(50);
    }
    // Hero Tombstone's Tomb Queen (wiki Tombstone/Hero; official 4 Aug 2026
    // notes): 4224 hp, 422 damage, sight 7, a building-targeting win
    // condition with no skeleton spawn (removed 6 Jul 2026). Hit speed, speed
    // and range are not published: 1.5 s, Medium, melee 1.2 assumed.
    static CardStats heroTombstoneQueenStats() {
        return troop(-52, "Tomb Queen", 0.0f, Archetype::MeleeBuildingTargeter, 4224, SPEED_MEDIUM, 1.2f, 422, 15, 'q')
            .withSightRange(7.0f);
    }

    static CardStats heroMusketeerTurretStats() {
        // Card-stats audit (patch 0003), wiki Musketeer/Hero, level 11: 1536 hp
        // (the table prints 721, a typo: 153.6 hp lost/s x 10 s), 140 damage
        // every 0.5 s (280 DPS), range 4.0, air and ground, 10 s lifetime
        // (Building decay, replacing the hp-transform timer), 2 s deploy
        // (History 12/1/2026). The lifetime clock runs through the deploy.
        // Patch 0088 (CR_P0088=turret): 148 a hit, the tower-health step
        // read 15 times in the live recordings (140 never).
        return building(-45, "Trusty Turret", 0.0f, 1536, 't', 4.0f, P0088::turret() ? 148 : 140, 5)
            .withTargetsAir()
            .withDeployTime(20)
            .withLifetime(100);
    }
    // Hero Magic Archer's decoy: soaks hits and draws aggro but deals no
    // damage; a zero-damage, stationary unit. hp and lifetime are not sourced.
    static CardStats heroMagicArcherDecoyStats() {
        return troop(-46, "Decoy", 0.0f, Archetype::MeleeSquad, 100, 0.0f, 1.0f, 0, 100, 'd');
    }
    // Lumberjack Evolution's death-spawn ghost. The real one is invincible
    // while inside its own Rage zone; here it is just invisible.
    static CardStats lumberjackGhostStats() {
        return troop(-44, "Lumberjack Ghost", 0.0f, Archetype::MeleeSquad, 400, 1.0f, 0.7f, 256, 8, 'l')
            .withInvisibility(10);
    }
    static CardStats runnerStats() {
        // Wall Breakers Evolution's Runner. hp scaled to level 11 from level-6
        // data (103 * 1.1^5 ~= 166); damage 175 is the sourced 50% of Wall
        // Breakers' 350. Modelled as an ordinary building-targeter that keeps
        // attacking, not a single detonation, and without the real reduced
        // damage against Crown Towers.
        return troop(-41, "Runner", 0.0f, Archetype::MeleeBuildingTargeter, 166, 1.2f, 0.6f, 175, 8, 'g');
    }
    // Battle Ram Evolution's death spawn: a stronger pair of Barbarians.
    static CardStats battleRamEvolvedBarbarianStats() {
        return troop(-10, "Barbarians", 0.0f, Archetype::MeleeSquad, 830, SPEED_MEDIUM, 0.7f, 230, 14, 'B')
            .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} });
    }
    // Evolved Skeletons' "Never-ending Horde" child. Reuses id 24 on purpose:
    // CappedSpawnOnHitEffect counts by cardId, so the three originals and every
    // child form one population capped at the sourced 8. Children carry no
    // spawn-on-hit of their own, so growth has at most three sources.
    static CardStats evolvedSkeletonChildStats() {
        return troop(24, "Skeletons", 0.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k');
    }
    // Skeleton Army Evolution's death-spawn shadow. The real shadows have
    // unlimited hp and are targetable only by spells; here a targetable 500-hp
    // unit.
    static CardStats skeletonArmyShadowStats() {
        return troop(-43, "Skeleton Shadow", 0.0f, Archetype::MeleeSquad, 500, 1.0f, 0.5f, 81, 11, 'k');
    }
    // Royal Ghost Evolution's on-hit Souldier: 51% of her damage (133) and 6.7%
    // of her hp (81), per the sourced table.
    static CardStats royalGhostSouldierStats() {
        return troop(-42, "Souldier", 0.0f, Archetype::MeleeSquad, 81, 0.7f, 1.2f, 133, 18, 'Q');
    }

    void add(const CardStats& registered) {
        // Published Crown Tower reductions (CrownTowerDamage.h, patch 0047).
        const CardStats stats = CrownTowerDamage::applied(registered);
        CardDefinition def;
        def.id = stats.id;
        def.name = stats.name;
        def.cost = stats.cost;
        def.isSpell = (stats.archetype == Archetype::Spell);
        def.isBuilding = (stats.archetype == Archetype::DefensiveBuilding);
        def.placementRadius = CardFactories::placementRadius(stats.archetype);
        def.rollWidth = stats.spellRollWidth;
        def.rollRange = stats.spellRollRange;
        def.deployAnywhere = stats.deployAnywhere;
        def.castOwnSideOnly = stats.spellOwnSideOnly;
        def.isChampion = stats.isChampion;
        def.isHero = stats.isHero;
        def.abilityElixirCost = stats.abilityElixirCost;
        def.abilityUsableAfterDeathTicks = stats.abilityUsableAfterDeathTicks;
        def.postDeathAbilityEffect = stats.postDeathAbilityEffect;
        def.hp = stats.hp;
        def.symbol = stats.symbol;
        def.isFlying = stats.isFlying;
        def.spawnEntity = [stats](float x, float y, int team, Board& board) {
            CardFactories::spawn(stats, x, y, team, board, true);
        };
        def.stats = std::make_shared<const CardStats>(stats);
        cards[stats.id] = std::move(def);
    }

    // Registers an Evolution slot: `evolutionId` is what a deck holds instead
    // of the base card's id. Cost, spell/building flags, footprint and
    // deployAnywhere come from baseStats, since an Evolution changes only
    // combat behaviour. The slot is played cycleThreshold times un-evolved,
    // then evolvedUses times evolved, repeating all match (see
    // PlayerState::EvolutionSlotState).
    void addEvolution(int evolutionId, CardStats baseStats, CardStats evolvedStats,
            int cycleThreshold, int evolvedUses) {
        CrownTowerDamage::apply(baseStats);
        CrownTowerDamage::apply(evolvedStats);
        CardDefinition def;
        def.id = evolutionId;
        def.name = baseStats.name;
        def.cost = baseStats.cost;
        def.isSpell = (baseStats.archetype == Archetype::Spell);
        def.isBuilding = (baseStats.archetype == Archetype::DefensiveBuilding);
        def.placementRadius = CardFactories::placementRadius(baseStats.archetype);
        def.rollWidth = baseStats.spellRollWidth;
        def.rollRange = baseStats.spellRollRange;
        def.deployAnywhere = baseStats.deployAnywhere;
        def.castOwnSideOnly = baseStats.spellOwnSideOnly;
        def.isChampion = baseStats.isChampion;
        def.isHero = baseStats.isHero;
        def.abilityElixirCost = baseStats.abilityElixirCost;
        def.abilityUsableAfterDeathTicks = baseStats.abilityUsableAfterDeathTicks;
        def.postDeathAbilityEffect = baseStats.postDeathAbilityEffect;
        def.hp = baseStats.hp;
        def.symbol = baseStats.symbol;
        def.isFlying = baseStats.isFlying;
        def.spawnEntity = [baseStats](float x, float y, int team, Board& board) {
            CardFactories::spawn(baseStats, x, y, team, board, true);
        };
        def.isEvolution = true;
        def.evolutionCycleThreshold = cycleThreshold;
        def.evolvedUsesGranted = evolvedUses;
        def.spawnEvolvedEntity = [evolvedStats](float x, float y, int team, Board& board) {
            CardFactories::spawn(evolvedStats, x, y, team, board, true);
        };
        def.stats = std::make_shared<const CardStats>(baseStats);
        def.evolvedStats = std::make_shared<const CardStats>(evolvedStats);
        cards[evolutionId] = std::move(def);
    }

    CardRegistry() {
        // Stats are level-11 tournament-standard data (cost, hp, damage, hit
        // speed, range, count). Speeds are the SPEED_* tiers (CardStats.h).

        // === Melee troops ===
        add(troop(0, "Knight", 3.0f, Archetype::MeleeSquad, 1766, SPEED_MEDIUM, 1.2f, 202, 12, 'K'));

        add(troop(4, "Goblins", 2.0f, Archetype::MeleeSquad, 202, SPEED_VERY_FAST, 0.5f, 125, 11, 'g')
            .withOffsets({ {-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f} }) /* audit 0003: wiki Goblins, level 11 */);

        add(troop(5, "Mini PEKKA", 4.0f, Archetype::MeleeSquad, 1390, SPEED_FAST, 0.8f, 755, 16, 'M'));

        add(troop(8, "Barbarians", 5.0f, Archetype::MeleeSquad, 716, SPEED_MEDIUM, 0.7f, 192, 14, 'B')
            .withOffsets({ {0.0f, 0.0f}, {-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f} }));

        add(troop(10, "Valkyrie", 4.0f, Archetype::MeleeSquad, 1907, SPEED_MEDIUM, 1.2f, 266, 15, 'V')
            .withSplash(2.0f) /* audit 0003: wiki Valkyrie, level 11 */); // 360-degree swing

        add(troop(12, "Skeleton Army", 3.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 's')
            .withOffsets(skeletonArmyOffsets()));

        add(troop(13, "P.E.K.K.A.", 7.0f, Archetype::MeleeSquad, 3760, SPEED_SLOW, 1.2f, 842, 18, 'E').withSightRange(5.0f));

        // Prince jumps the river (withIgnoresRiver). The charge distance and
        // damage are not sourced; the charge speed is (2x, the game files'
        // charge_speed_multiplier 200; UPSTREAM_REQUESTS.md item 35).
        add(troop(14, "Prince", 5.0f, Archetype::MeleeSquad, 1920, SPEED_MEDIUM, 1.6f, 391, 14, 'p')
            .withCharge(3.0f, 2.0f).withChargeSpeed(2.0f)
            .withIgnoresRiver());

        add(troop(17, "Elite Barbarians", 6.0f, Archetype::MeleeSquad, 1341, SPEED_FAST, 1.2f, 384, 14, 'e')
            .withSightRange(6.0f)   /* published AngryBarbarian SightRange 6000 (patch 0045) */
            .withOffsets({ {-0.5f, 0.0f}, {0.5f, 0.0f} }));

        // The death-potion radius, multiplier and duration are not sourced.
        add(troop(21, "Lumberjack", 4.0f, Archetype::MeleeSquad, 1282, SPEED_VERY_FAST, 0.7f, 256, 8, 'l')
            .withDeathEffect(std::make_shared<AreaBuffOnDeath>(2.5f, 1.75f, 55)));

        add(troop(24, "Skeletons", 1.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k')
            .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f} }));

        // Giant Skeleton, after the 2026-05-04 rework: a death bomb that lands
        // where he dies and explodes 3.0 s later (fuse 29: see
        // DelayedAreaDamageOnDeath) in a 3-tile radius, the same against a
        // Crown Tower since the rework removed its 2x. Release 15.535.13 (4 Aug
        // 2026) already holds the reworked values: hp 3361 = floor(1313 x 2.56)
        // and bomb 688 = floor(269 x 2.56), the level-1 numbers of the official
        // 4 May notes (1413 -> 1313, 209 -> 269). Patch 0048: the earlier row
        // applied the -7% / +29% a second time (3126 / 886). The bomb's knockback (1.0, Fireball's) is not sourced.
        // UPSTREAM_REQUESTS.md item 32c.
        add(troop(39, "Giant Skeleton", 6.0f, Archetype::MeleeSquad, 3361, SPEED_MEDIUM, 0.8f, 276, 13, 'J')
            .withDeathEffect(std::make_shared<DelayedAreaDamageOnDeath>(3.0f, 688, 29, 1.0f, 39, "Giant Skeleton Bomb"))
            .withSightRange(5.0f));

        // Electro Wizard: the zap has no travel time, so the archetype is
        // MeleeSquad (archetypes describe how damage lands here, not range).
        // Splits to the 2 closest enemies (each takes damage/2; full damage if
        // only one is in range). Each hit and the deploy zap (radius 3) stun
        // for 0.5 s.
        add(troop(35, "Electro Wizard", 4.0f, Archetype::MeleeSquad, 714, SPEED_FAST, 5.0f, 117, 18, 'z')
            .withTargetsAir()
            .withSplitTargets(2)
            .withOnHit(std::make_shared<FreezeOnHit>(5, 0.0f))
            .withSpawnEffect(3.0f, 118, std::make_shared<FreezeOnHit>(5, 0.0f)) /* audit 0003: wiki Electro Wizard, level 11 */);

        // Flying troops. Minions and Minion Horde are one unit at two squad
        // sizes; Mega Minion is a single heavier flier. All hit air and ground.
        add(troop(41, "Minions", 3.0f, Archetype::MeleeSquad, 230, SPEED_FAST, 2.5f, 107, 12, 'm')
            .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f} })
            .withFlying().withTargetsAir());

        add(troop(42, "Minion Horde", 5.0f, Archetype::MeleeSquad, 230, SPEED_FAST, 2.5f, 107, 12, 'h')
            .withOffsets({ {-0.6f, -0.3f}, {0.0f, -0.3f}, {0.6f, -0.3f},
                           {-0.6f, 0.3f}, {0.0f, 0.3f}, {0.6f, 0.3f} })
            .withFlying().withTargetsAir() /* audit 0003: wiki Minion Horde, level 11 */);

        add(troop(43, "Mega Minion", 3.0f, Archetype::MeleeSquad, 837, SPEED_MEDIUM, 1.6f, 312, 15, 'F')
            .withFlying().withTargetsAir());

        // === Ranged troops ===
        // Each needs its own confirmed Target field before .withTargetsAir();
        // "ranged" does not imply it.
        add(troop(1, "Archers", 3.0f, Archetype::RangedSquad, 304, SPEED_MEDIUM, 5.0f, 112, 9, 'A')
            .withOffsets({ {0.0f, 0.0f}, {1.0f, 0.0f} })
            .withTargetsAir());

        add(troop(6, "Musketeer", 4.0f, Archetype::RangedSquad, 721, SPEED_MEDIUM, 6.0f, 217, 10, 'U')
            .withTargetsAir().withSightRange(6.0f));
        // Bomber is ground-only; so are Bowler, Sparky and Cannon Cart.
        add(troop(9, "Bomber", 2.0f, Archetype::RangedSquad, 304, SPEED_MEDIUM, 4.5f, 212, 18, 'b').withSplash(1.5f) /* audit 0003: wiki Bomber, level 11 */);
        add(troop(11, "Wizard", 5.0f, Archetype::RangedSquad, 755, SPEED_MEDIUM, 5.5f, 304, 14, 'W')
            .withTargetsAir().withSplash(1.5f) /* audit 0003: wiki Wizard, level 11 */);
        add(troop(20, "Dart Goblin", 3.0f, Archetype::RangedSquad, 261, SPEED_VERY_FAST, 6.5f, 143, 8, 'd')
            .withTargetsAir().withSightRange(7.0f));
        // A piercing line: 11.0 total (4.0 range + 7.0 projectile range since
        // the 4 Aug 2026 notes, 7.5 before), half-width 1.8. Sight is the
        // published 5.5 (patch 0048; it was pinned to the 4.0 range).
        // Knockback is not modelled on the troop attack path.
        add(troop(22, "Bowler", 5.0f, Archetype::RangedSquad, 2081, SPEED_SLOW, 4.0f, 289, 25, 'w')
            .withSplash(1.8f).withLineSplash(11.0f));

        add(troop(23, "Spear Goblins", 2.0f, Archetype::RangedSquad, 133, SPEED_VERY_FAST, 5.0f, 81, 16, 'S')
            .withTargetsAir()
            .withOffsets({ {0.0f, 0.0f}, {0.7f, 0.0f}, {-0.7f, 0.0f} }));

        // Ice Wizard fires a projectile; the slow lands on arrival.
        add(troop(34, "Ice Wizard", 3.0f, Archetype::RangedSquad, 689, SPEED_MEDIUM, 5.5f, 90, 17, 'i')
            .withTargetsAir()
            .withOnHit(std::make_shared<FreezeOnHit>(25, 0.65f) /* published: IceWizardSlowDown 2500 ms (was 30 ticks) */)
            .withSplash(1.5f) /* audit 0003: wiki Ice Wizard, level 11 */);

        // Executioner's axe hits on arrival and again 1.5 s later on the
        // return. The real axe pierces everything along its path both ways;
        // here it hits its one target twice (Projectile's returnsToSender).
        add(troop(36, "Executioner", 5.0f, Archetype::RangedSquad, 1280, SPEED_MEDIUM, 4.5f, 179, 24, 'x')
            .withTargetsAir()
            .withBoomerang(15));

        add(troop(44, "Baby Dragon", 4.0f, Archetype::RangedSquad, 1152, SPEED_FAST, 3.5f, 168, 15, 'y')
            .withFlying().withTargetsAir()
            .withSplash(1.5f));

        // === Building targeters ===
        add(troop(2, "Giant", 5.0f, Archetype::MeleeBuildingTargeter, 3968, SPEED_SLOW, 1.2f, 253, 15, 'G').withSightRange(7.5f));

        add(troop(15, "Hog Rider", 4.0f, Archetype::MeleeBuildingTargeter, 1697, SPEED_VERY_FAST, 0.8f, 317, 16, 'H')
            .withIgnoresRiver().withSightRange(9.5f));

        // Golem splits into two Golemites and deals a death explosion: two
        // death effects composed, since deathEffect is a single slot.
        add(troop(19, "Golem", 8.0f, Archetype::MeleeBuildingTargeter, 5120, SPEED_SLOW, 0.75f, 312, 25, 'L')
            .withDeathEffect(std::make_shared<CompositeDeathEffect>(
                std::vector<std::shared_ptr<IDeathEffect>>{
                    std::make_shared<SpawnOnDeath>(golemiteStats()),
                    std::make_shared<AreaDamageOnDeath>(2.5f, 200) }))
            .withSightRange(7.5f).withDeployTime(30) /* audit 0003: wiki Golem, level 11 */);

        // Ice Golem: the slow is on the death explosion, as in the real card;
        // there is no on-attack slow. The 30 ticks / 0.65 are not sourced.
        // Release 15.535.13: 84 damage and 84 death damage (the wiki's 92 was a
        // stale row); hp 1228 since the official 8 Sep 2026 notes (1315 -> 1228,
        // slow duration 2 -> 2.5 s). Patch 0048.
        add(troop(40, "Ice Golem", 2.0f, Archetype::MeleeBuildingTargeter, 1228, SPEED_SLOW, 0.75f, 84, 25, 'c')
            .withDeathEffect(std::make_shared<AreaDamageOnDeath>(
                2.0f, 84, std::make_shared<FreezeOnHit>(25, 0.70f))).withSightRange(7.0f));

        // Balloon: flying and building-only, point-blank range; building
        // targeters never consider air, so no withTargetsAir. The real death
        // bomb drops only if shot down before bombing; here it always does.
        add(troop(45, "Balloon", 5.0f, Archetype::MeleeBuildingTargeter, 1676, SPEED_MEDIUM, 0.1f, 640, 20, 'a')
            .withFlying()
            // Patch 0093 (CR_P0088=balloonfuse): the bomb lands 3.0 s after the death (E24, E25).
            .withDeathEffect(P0088::balloonFuse()
                ? std::shared_ptr<IDeathEffect>(std::make_shared<DelayedAreaDamageOnDeath>(1.5f, 240, P0088::BALLOON_FUSE_TICKS, 0.0f, 45, "Balloon Bomb"))
                : std::shared_ptr<IDeathEffect>(std::make_shared<AreaDamageOnDeath>(1.5f, 240))).withSightRange(7.7f));

        // === Ranged building targeter ===
        add(troop(18, "Royal Giant", 6.0f, Archetype::RangedBuildingTargeter, 3164, SPEED_SLOW, 5.0f, 307, 18, 'Y').withSightRange(7.5f));
        // Minion Giant (patch 0014; Rare, released 5 Sep 2026): a flying,
        // building-targeting spitter. Wiki Minion Giant, level 11: 1817 hp,
        // range 4, Medium speed, 1 s deploy; damage and hit speed from the
        // official notes (Sep 2026 189 -> 168; 6 Oct hit speed 1.5 -> 1.7 s;
        // 19 Oct 168 -> 153). Sight range 7.5 as Royal Giant (assumed, not
        // published). The first-hit time is "Unknown" on the wiki, so it has
        // no LoadTimes row.
        add(troop(176, "Minion Giant", 4.0f, Archetype::RangedBuildingTargeter, 1817, SPEED_MEDIUM, 4.0f, 153, 17, '~')
            .withFlying().withSightRange(7.5f));

        // === Defensive structures ===
        add(building(25, "Cannon", 3.0f, 824, 'C', 5.5f, 202, 10));
        add(building(26, "Tesla", 4.0f, 1182, 'T', 5.5f, 220, 11).withTargetsAir().withLifetime(250).withHidesWhenIdle(8) /* audit 0003: wiki Tesla, level 11 */);
        // withSightRange(6.0f) is not redundant with the 5.5 default: with
        // attackRange 6.0, the default would let it attack what it cannot see.
        // Pinned by test_sight_range.cpp.
        // Its bombs splash (1.5 tiles: the game files' BombTowerProjectile
        // radius 1500), and when it is destroyed it drops a bomb that explodes
        // 3.0 s later (fuse 29: see DelayedAreaDamageOnDeath) in 3 tiles for
        // its own damage (BombTowerBomb: death_damage 105 at level 1, radius
        // 3000, deploy 3000 ms). It had neither: a single-target tower. Both
        // stay on the ground, as the tower does: the splash follows its
        // targetsAir, the bomb is groundOnly. UPSTREAM_REQUESTS.md item 35.
        add(building(27, "Bomb Tower", 4.0f, 1356, 'D', 6.0f, 222, 18).withSightRange(6.0f)
            .withSplash(1.5f)
            .withDeathEffect(std::make_shared<DelayedAreaDamageOnDeath>(3.0f, 222, 29, 0.0f, 27, "Bomb Tower Bomb",
                                                                        /*groundOnly=*/true)));
        // Inferno Tower: 5% of max damage for the first 2 s, 18.75% for the
        // next 2 s, then full, reset by a target switch or a stun. `damage` is
        // the fully ramped max; getCurrentDamage() scales it.
        add(building(28, "Inferno Tower", 5.0f, 1748, 'I', 6.0f, 847, 4)
            .withTargetsAir()
            .withDamageRamp(20, 40, 0.05f, 0.1875f).withSightRange(6.0f));

        // === Spells ===
        // Thrown spells (withThrownFromKingTower: Arrows, Fireball, Rocket,
        // Giant Snowball, Goblin Barrel) leave the caster's King Tower and land
        // after a flight that grows with the distance; the number is the
        // published projectile speed and CardFactories::thrownSpellFlightTicks
        // holds the measurements and the conversion. Their delayTicks argument
        // is no longer read: it is the fixed delay each had before (Fireball
        // 1.0 s and Goblin Barrel 0.8 s from anywhere; a real Fireball takes
        // 0.6 s to 2.0 s, a real Barrel 2.8 s to an enemy Princess Tower).
        // Arrows: 3 volleys of 123, not one 369 hit. The flight is to the
        // first volley; its speed is published only (not measured here).
        add(spell(3, "Arrows", 3.0f, 3.5f, 123, 10, '*').withRepeats(3, 2) /* audit 0003: wiki Arrows, level 11; Crown Tower damage: CrownTowerDamage.h */
            .withThrownFromKingTower(1100));
        add(spell(7, "Fireball", 4.0f, 2.5f, 689, 10, 'O')
            .withKnockback(1.0f)
            // audit 0003: wiki Fireball, level 11; Crown Tower damage: CrownTowerDamage.h
            .withThrownFromKingTower(600));
        add(spell(29, "Zap", 2.0f, 2.5f, 192, 3, 'Z')
            .withSpellOnHit(std::make_shared<FreezeOnHit>(5, 0.0f)) /* published: ZapFreeze 500 ms */
            /* audit 0003: wiki Zap, level 11; Crown Tower damage: CrownTowerDamage.h */);
        add(spell(30, "Rocket", 6.0f, 2.0f, 1485, 15, 'r')
            .withKnockback(1.8f) /* published RocketSpell Pushback 1800 (was 1.0) */ /* audit 0003: wiki Rocket, level 11; Crown Tower damage: CrownTowerDamage.h */
            .withThrownFromKingTower(350));
        add(spell(31, "Lightning", 6.0f, 3.5f, 1057, 5, 'j')
            .withSpellOnHit(std::make_shared<FreezeOnHit>(5, 0.0f)) /* published: ZapFreeze 500 ms */
            /* audit 0003: wiki Lightning, level 11; Crown Tower damage: CrownTowerDamage.h */);
        // Poison: 92 damage every second for 8 s; whoever stands in it takes
        // each pulse. A Crown Tower takes 21 per pulse (168 in all: official
        // June 2026 notes, fixed in game on 26 Aug), and enemy troops inside
        // move 15% slower -- movement only, refreshed by each pulse.
        // UPSTREAM_REQUESTS.md items 29 and 32k.
        add(spell(32, "Poison", 4.0f, 3.5f, 92, 0, 'n').withRepeats(8, 10)
            .withCrownTowerDamage(21)
            .withSpellOnHit(std::make_shared<MoveSlowOnHit>(10, 0.85f)));
        // The Log: ground-only, a rolling sweep of published width 3.9 and
        // range 10.1. The radius argument is unused for rollers and kept at 3.9
        // to match. From the bridge the 10.1 reaches an enemy Princess Tower's
        // near edge (9.00 away) but not its centre (10.50); test_area_spell.cpp
        // pins this against ArenaLayout. Speed 0.34 tiles/tick (3.4 tiles/s,
        // the 10.1 roll takes ~3.0 s) is measured from match footage: 19 full
        // rolls in 3 videos took 2.96 s median motion start to stop, and the
        // moving-phase slope was 3.47 screen tiles/s (UPSTREAM_REQUESTS.md
        // item 43). It agrees with the published speed 200 read as 60 = 1
        // tile/s (3.33). Knockback 0.7 tiles is the published pushback (700; 0.7
        // tiles since the 7/2/2023 balance update), on the scale that gives
        // Fireball its 1.0. It was an unsourced 0.8.
        // The body is 1.2 tiles long (published projectile_radius_y 600, each
        // way): what lands in the corridor after it has rolled by is not hit,
        // so a Log cast as a Goblin Barrel is thrown rolls past under it.
        add(spell(33, "The Log", 2.0f, 3.9f, 269, P0088::log() ? 5 : 8 /* patch 0088: royalesim first contact 0.2-0.3 s sooner */, 'o')
            .withGroundOnly()
            .withRollingSweep(10.1f, 3.9f, 0.34f, 0.7f)
            .withRollBodyDepth(1.2f)); // audit 0003: wiki The Log, level 11; Crown Tower damage: CrownTowerDamage.h

        // --- the 2026 roster expansion (ids 46+) ---
        // Every remaining non-Champion, non-Evolution, non-Tower-Troop card,
        // from the same data. Mechanics without a hook here are noted per card;
        // cards built entirely around one are listed as excluded at the end of
        // this file.
        //
        // Symbols are cosmetic (combat keys everything off cardId) and the
        // printable ASCII range is exhausted, so later cards reuse symbols.

        // === Melee troops (expansion) ===
        // Dark Prince jumps the river.
        add(troop(46, "Dark Prince", 4.0f, Archetype::MeleeSquad, 1200, SPEED_MEDIUM, 1.2f, 266, 14, 'N')
            .withShield(240) // sourced
            .withCharge(3.0f, 2.0f) // +100% on a charging hit
            .withChargeSpeed(2.0f)  // and runs at 2x (item 35)
            .withIgnoresRiver().withSplash(1.1f) /* audit 0003: wiki Dark Prince, level 11 */);
        // Royal Ghost jumps the river.
        // Invisibility returns 1.8 s after the last attack (published
        // buff_when_not_attacking_time 1800 ms, patch 0040): with a hit every
        // 1.8 s the Ghost stays visible for as long as it keeps attacking.
        // Patch 0091 ghostcloak / ghostsplash (P0088.h): 2.3 s and 1.0; off = 18 and 0.
        add(troop(47, "Royal Ghost", 3.0f, Archetype::MeleeSquad, 1152, SPEED_FAST, 1.2f, 263, 18, 'Q')
            .withInvisibility(P0088::ghostRevealTicks())
            .withSplash(P0088::ghostSplashRadius())
            .withIgnoresRiver());
        // Mega Knight: the deploy slam is the spawn-effect burst (published
        // radius 2.2, 430; the area hit's radius is 1.3: patch 0048). The periodic jump closes 3.5-5 tiles instantly with a 2.0x,
        // 2.2-radius splash hit (sourced 537 vs 268). The jump can carry him
        // over the river; with no "mid-jump" state, he ignores the river
        // always, as Bandit does. Stats are an exact level-11 row (hp 3993,
        // area 268, spawn 429).
        add(troop(48, "Mega Knight", 7.0f, Archetype::MeleeSquad, 3993, SPEED_MEDIUM, 1.2f, 268, 17, 'X')
            .withSplash(1.3f)
            .withSpawnEffect(2.2f, 430)
            .withJump(3.5f, 5.0f, 2.0f, 2.2f)
            .withIgnoresRiver());
        // The real heal is 4 pulses of 25.5 (102) per attack cycle, applied
        // here as one 102 heal per landed hit. The larger deploy heal (202) is
        // not modelled (spawn effects only damage). Battle Healer jumps the
        // river.
        add(troop(49, "Battle Healer", 4.0f, Archetype::MeleeSquad, 1920, SPEED_MEDIUM, 1.6f, 268, 20, 'f')
            .withHealAura(3.0f, 102)
            .withIgnoresRiver() /* audit 0003: wiki Battle Healer, level 11 */);
        // Bandit crosses the river only by dashing; with no separate dash
        // state, she always ignores it.
        add(troop(50, "Bandit", 3.0f, Archetype::MeleeSquad, 906, SPEED_FAST, 0.75f, 194, 10, 'u')
            .withCharge(3.0f, 2.0f)
            .withChargeInvulnerability() // invulnerable while charging
            .withSightRange(6.0f)
            .withIgnoresRiver() /* audit 0003: wiki Bandit, level 11 */);
        // Berserker: a flat 0.6 s hit speed, Fast, Melee: Short (0.8). There is
        // no rage: the self-heal and hit-speed bonuses the wiki lists are event
        // Modifiers, not the card (UPSTREAM_REQUESTS.md item 32d).
        add(troop(51, "Berserker", 2.0f, Archetype::MeleeSquad, 896, SPEED_FAST, 0.8f, 102, 6, 'v'));
        add(troop(52, "Miner", 3.0f, Archetype::MeleeSquad, 1210, SPEED_FAST, 1.2f, 194, 13, '0')
            .withDeployAnywhere() /* audit 0003: wiki Miner, level 11 */);
        add(troop(53, "Fisherman", 3.0f, Archetype::MeleeSquad, 870, SPEED_MEDIUM, 1.2f, 194, 13, '1')
            .withHook(6.5f).withSightRange(7.5f) /* audit 0003: wiki Fisherman, level 11 */);
        // Parry every 3.5 s. The real parry reflects 200% damage and only
        // against ground melee; neither is modelled (takeDamage carries no
        // attacker, and there is no melee/ranged distinction).
        add(troop(54, "Ronin", 5.0f, Archetype::MeleeSquad, 1779, SPEED_FAST, 1.2f, 371, 13, '2')
            .withParry(35) /* audit 0003: wiki Ronin, level 11 */);
        add(troop(55, "Goblin Machine", 5.0f, Archetype::MeleeSquad, 2265, SPEED_MEDIUM, 1.2f, 232, 12, '3')
            .withSecondaryUnit(goblinMachineTurretStats()) /* audit 0003: wiki Goblin Machine, level 11 */); // independently targeting rocket turret

        // Inferno Dragon and Electro Dragon: instant zaps, so MeleeSquad as
        // with Electro Wizard. Inferno Dragon ramps 35 -> 120 -> 422 every 1.5
        // s on one target; `damage` is the ramped max.
        add(troop(56, "Inferno Dragon", 4.0f, Archetype::MeleeSquad, 1295, SPEED_MEDIUM, 3.5f, 422, 4, '4')
            .withFlying().withTargetsAir()
            .withDamageRamp(15, 30, 0.083f, 0.284f) /* audit 0003: wiki Inferno Dragon, level 11 */);
        // A true chain, not splash: up to 3 distinct targets (hops up to 4
        // tiles), each taking the full 192.
        add(troop(57, "Electro Dragon", 5.0f, Archetype::MeleeSquad, 1049, SPEED_MEDIUM, 3.5f, 192, 21, '5')
            .withFlying().withTargetsAir()
            .withSplitTargets(3)
            .withSplitTargetsFullDamage()
            .withOnHit(std::make_shared<FreezeOnHit>(5, 0.0f)) /* audit 0003: wiki Electro Dragon, level 11 */);

        // Night Witch: releases 3 Bats on death and spawns Bats periodically.
        add(troop(58, "Night Witch", 4.0f, Archetype::MeleeSquad, 906, SPEED_MEDIUM, 1.6f, 314, 13, '6')
            .withDeathEffect(std::make_shared<SpawnOnDeath>(nightWitchBatStats()))
            .withPeriodicEffect(50, std::make_shared<PeriodicSpawnEffect>(nightWitchPeriodicBatStats())).withPeriodicFirst(10) /* audit 0003: wiki Night Witch, level 11 */);
        // Phoenix: one-time revive (phoenixReviveStats).
        add(troop(59, "Phoenix", 4.0f, Archetype::MeleeSquad, 1052, SPEED_MEDIUM, 1.6f, 217, 10, '7')
            .withFlying().withTargetsAir()
            .withDeathEffect(std::make_shared<SpawnOnDeath>(phoenixReviveStats())) /* audit 0003: wiki Phoenix, level 11 */);

        // === Ranged troops (expansion) ===
        add(troop(60, "Sparky", 6.0f, Archetype::RangedSquad, 1451, SPEED_SLOW, 5.0f, 1331, 40, '8')
            .withSplash(1.8f)
            .withStunResetsCooldown() // a stun restarts her charge
            .withSightRange(5.0f) /* audit 0003: wiki Sparky, level 11 */);
        add(troop(61, "Princess", 3.0f, Archetype::RangedSquad, 261, SPEED_MEDIUM, 9.0f, 168, 30, '9')
            .withTargetsAir()
            .withSplash(2.0f).withSightRange(9.5f).withDeployTime(12) /* audit 0003: wiki Princess, level 11 */);
        // Hunter: ten pellets of 84 in a fan (published multiple_projectiles
        // 10; the fan angle is not published, see CombatEntity::pelletsOnBody).
        // Until 2026-11-23 this was ONE pellet with an invented falloff: 84 at
        // contact where the real volley takes about 800.
        add(troop(62, "Hunter", 4.0f, Archetype::RangedSquad, 885, SPEED_MEDIUM, 4.0f, 84, 22, '!')
            .withTargetsAir()
            .withSplash(1.5f)
            .withPellets(10, HUNTER_FAN_DEGREES));
        // A piercing line: 11.0 long, half-width 0.25.
        add(troop(63, "Magic Archer", 4.0f, Archetype::RangedSquad, 529, SPEED_MEDIUM, 7.0f, 135, 11, '#')
            .withTargetsAir()
            .withSplash(0.25f).withLineSplash(11.0f).withSightRange(7.5f));
        add(troop(64, "Firecracker", 3.0f, Archetype::RangedSquad, 304, SPEED_FAST, 6.0f, 64, 30, '$')
            .withTargetsAir()
            .withSplash(1.5f)
            .withRecoil(1.0f).withSightRange(8.0f)); // kicks back 1 tile after every attack
        add(troop(65, "Skeleton Dragons", 4.0f, Archetype::RangedSquad, 560, SPEED_FAST, 3.5f, 151, 20, '%')
            .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} }).withFlying().withTargetsAir()
            .withSplash(1.5f));
        // At <= 50% hp it kills itself and the kamikaze form spawns in its
        // place (goblinDemolisherKamikazeStats).
        add(troop(66, "Goblin Demolisher", 4.0f, Archetype::RangedSquad, 1300, SPEED_MEDIUM, 5.0f, 186, 11, '&')
            .withSplash(1.5f)
            .withHpTransformIntoDeath(0.5f, std::make_shared<SpawnOnDeath>(goblinDemolisherKamikazeStats())) /* audit 0003: wiki Goblin Demolisher, level 11 */);
        add(troop(67, "Flying Machine", 4.0f, Archetype::RangedSquad, 614, SPEED_FAST, 6.0f, 179, 11, '+')
            .withFlying().withTargetsAir().withSightRange(6.0f));
        // The curse spawns a Cursed Hog for Mother Witch (CursedHogOnHit).
        add(troop(68, "Mother Witch", 4.0f, Archetype::RangedSquad, 529, SPEED_MEDIUM, 5.5f, 133, 10, ',')
            .withTargetsAir()
            .withOnHit(std::make_shared<CursedHogOnHit>(1.3f, 60, cursedHogStats())));
        // Cannon Cart: a single 1809 hp pool; at 50% it grounds itself for 15
        // s, then self-destructs, keeping its damage, range and hit speed
        // (CombatEntity::transformBecomesStationary).
        add(troop(69, "Cannon Cart", 5.0f, Archetype::RangedSquad, 1809, SPEED_MEDIUM, 5.5f, 202, 9, '?')
            .withHpTransform(0.5f, 150, true)
            // The sourced sight is 6.0 mobile and 5.5 once grounded; one entity
            // models both, and the mobile value is what matters for chasing.
            .withSightRange(6.0f));
        // Furnace: a walking troop since the August 2025 rework, Medium since
        // 2025-10-06, one Fire Spirit every 7 s.
        add(troop(70, "Furnace", 4.0f, Archetype::RangedSquad, 727, SPEED_MEDIUM, 5.5f, 179, 17, '/').withSightRange(6.0f)
            .withTargetsAir()
            .withPeriodicEffect(70, std::make_shared<PeriodicSpawnEffect>(furnaceFireSpiritStats())));
        add(troop(71, "Witch", 5.0f, Archetype::RangedSquad, 839, SPEED_MEDIUM, 5.5f, 135, 11, ':')
            .withTargetsAir()
            .withPeriodicEffect(70, std::make_shared<PeriodicSpawnEffect>(witchSkeletonStats())).withPeriodicFirst(10).withSplash(1.5f) /* audit 0003: wiki Witch, level 11 */);

        // "Spirit" troops detonate on their first hit and vanish
        // (CombatEntity::dieAfterFirstHit).
        //
        // Ice Spirit stuns (0.0f), not slows: a stun is FreezeOnHit(ticks,
        // 0.0f) (Electro Spirit, Zappies, Freeze), and 0.5-0.7 is the slow band
        // (Ice Wizard, Ice Golem's explosion). Pinned in
        // tests/core/test_default_deck_qa.cpp.
        //
        // Every Spirit is 215 hp since the official 4 Aug 2026 notes (230 ->
        // 215); Fire Spirit hits for 215 since 16 Sep 2026 (207 -> 215), in a
        // 2.3-tile area (UPSTREAM_REQUESTS.md item 32b).
        add(troop(72, "Ice Spirit", 1.0f, Archetype::RangedSquad, 215, SPEED_VERY_FAST, 2.5f, 110, 10, ';')
            .withTargetsAir()
            // Card-stats audit (patch 0003), wiki Ice Spirit, level 11: splash
            // 1.5 and a 1.1 s freeze (8/7/2025) on everything the splash hits.
            // 215 hp is the table value after the 4/8/2026 -6% (which is why a
            // lone Ice Spirit no longer reaches the Princess Tower).
            .withSplash(1.5f).withSplashOnHit()
            .withOnHit(std::make_shared<FreezeOnHit>(11, 0.0f))
            .withDieAfterFirstHit());
        add(troop(73, "Fire Spirit", 1.0f, Archetype::RangedSquad, 215, SPEED_VERY_FAST, 2.5f, 215, 10, '<')
            .withTargetsAir()
            .withSplash(2.3f)
            .withDieAfterFirstHit() /* audit 0003: wiki Fire Spirit, level 11 */);
        // The real heal is 4 pulses of 100.25 (401), applied here as one heal
        // on its single hit.
        add(troop(74, "Heal Spirit", 1.0f, Archetype::RangedSquad, 215, SPEED_VERY_FAST, 2.5f, 110, 10, '=')
            .withTargetsAir()
            .withHealAura(2.5f, 401)
            .withDieAfterFirstHit().withSplash(1.5f) /* audit 0003: wiki Heal Spirit, level 11 */);
        add(troop(75, "Electro Spirit", 1.0f, Archetype::RangedSquad, 215, SPEED_VERY_FAST, 2.5f, 99, 10, '>')
            .withTargetsAir()
            .withSplitTargets(2)
            .withOnHit(std::make_shared<FreezeOnHit>(5, 0.0f)) /* published: ZapFreeze 500 ms (was 8 ticks) */
            .withDieAfterFirstHit());

        // === Swarms (expansion) ===
        // Guards and Royal Recruits shields: 256 and 240.
        add(troop(76, "Guards", 3.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 1.6f, 117, 10, '?')
            .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f} })
            .withShield(256) /* audit 0003: wiki Guards, level 11 */);
        add(troop(77, "Royal Recruits", 7.0f, Archetype::MeleeSquad, 547, SPEED_MEDIUM, 1.6f, 133, 13, '@')
            .withOffsets({ {-2.5f, 0.0f}, {-1.5f, 0.0f}, {-0.5f, 0.0f}, {0.5f, 0.0f}, {1.5f, 0.0f}, {2.5f, 0.0f} })
            .withShield(240) /* audit 0003: wiki Royal Recruits, level 11 */);
        add(troop(78, "Bats", 2.0f, Archetype::MeleeSquad, 81, SPEED_VERY_FAST, 1.2f, 81, 12, 't')
            .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f}, {0.3f, 0.5f}, {-0.3f, 0.5f} })
            .withFlying().withTargetsAir() /* audit 0003: wiki Bats, level 11 */);

        add(troop(79, "Zappies", 4.0f, Archetype::RangedSquad, 529, SPEED_MEDIUM, 4.5f, 117, 23, '[')
            .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f} })
            .withTargetsAir()
            .withOnHit(std::make_shared<FreezeOnHit>(5, 0.0f) /* published: ZapFreeze 500 ms (was 3 ticks) */).withSightRange(5.0f) /* audit 0003: wiki Zappies, level 11 */);
        // withSightRange(6.0f), like the single Musketeer (id 6): three of her,
        // with attackRange 6.0.
        add(troop(80, "Three Musketeers", 9.0f, Archetype::RangedSquad, 906, SPEED_MEDIUM, 6.0f, 204, 13, ']')
            .withOffsets({ {-2.0f, 0.0f}, {0.0f, 0.0f}, {2.0f, 0.0f} })
            .withTargetsAir().withSightRange(6.0f) /* audit 0003: wiki Three Musketeers, level 11 */);

        // === Building targeters (expansion) ===
        // Battle Ram: breaks on its first hit on a building and releases its
        // 2 Barbarians, as the real card does (withDieAfterFirstHit; the hit
        // is doubled if it charged). It used to keep swinging until killed.
        // UPSTREAM_REQUESTS.md item 34. Level 11: 967 hp, 286 damage (572 on
        // a charge; the game's is 573 since a March 2025 rounding change),
        // 0.5-tile reach, a 2x-speed charge, 6.5 sight (official September
        // 2026 notes: 5.5 -> 6.5). It had 691 / 192 / 1.0 reach / no charge
        // speed / 5.5 sight. Item 35. The Barbarians keep their 1 s deploy:
        // the game files' death_spawn_deploy_time is 1000 ms.
        add(troop(81, "Battle Ram", 4.0f, Archetype::MeleeBuildingTargeter, 967, SPEED_MEDIUM, 0.5f, 286, 14, '^')
            .withDeathEffect(std::make_shared<SpawnOnDeath>(battleRamBarbarianStats()))
            .withCharge(3.0f, 2.0f).withChargeSpeed(2.0f).withDieAfterFirstHit().withSightRange(6.5f));
        // Royal Hogs jump the river.
        add(troop(82, "Royal Hogs", 5.0f, Archetype::MeleeBuildingTargeter, 837, SPEED_VERY_FAST, 0.75f, 74, 12, '_')
            .withOffsets({ {-1.0f, -0.3f}, {-0.3f, 0.3f}, {0.3f, -0.3f}, {1.0f, 0.3f} })
            .withCharge(3.0f, 2.0f).withSightRange(9.5f)
            .withIgnoresRiver() /* audit 0003: wiki Royal Hogs, level 11 */);
        add(troop(83, "Wall Breakers", 2.0f, Archetype::MeleeBuildingTargeter, 330, SPEED_VERY_FAST, 0.5f, 302, 12, '{')
            .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} })
            .withSplash(1.5f)
            .withDieAfterFirstHit().withSightRange(7.0f) /* audit 0003: wiki Wall Breakers, level 11 */);
        // Damage 184: the official 26 Aug 2026 notes (163 -> 184); the wiki
        // still lists 163.
        add(electroGiantShock(troop(84, "Electro Giant", 7.0f, Archetype::MeleeBuildingTargeter, 3952, SPEED_SLOW, 1.2f, 184, 18, '|')
            .withSightRange(7.5f)   /* published ElectroGiant SightRange 7500 (patch 0045) */
            .withSplash(1.5f)) /* audit 0003: wiki Electro Giant, level 11; patch 0092 egreflect */);
        // Patch 0091 bushpop: Range 1600 (royalesim); it never hits (CombatEntity).
        add(troop(85, "Suspicious Bush", 2.0f, Archetype::MeleeBuildingTargeter, 81, SPEED_MEDIUM,
                  P0088::bushPop() ? P0088::BUSH_RANGE : 0.5f, 256, 14, '}')
            .withSightRange(7.5f)   /* published SuspiciousBush SightRange 7500 (patch 0045) */
            // Visible from its first hit for as long as it keeps hitting (one
            // hit interval, patch 0040): the Bush is revealed once it reaches
            // a building, so the tower it attacks can shoot it.
            .withInvisibility(14)
            .withDeathEffect(std::make_shared<SpawnOnDeath>(suspiciousBushGoblinStats())) /* audit 0003: wiki Suspicious Bush, level 11 */);
        add(troop(86, "Rune Giant", 4.0f, Archetype::MeleeBuildingTargeter, 2816, SPEED_MEDIUM, 1.2f, 153, 15, '~').withSightRange(7.5f)
            .withAllyBuffAura(3.0f, 3, 1.5f, 50, 2) /* audit 0003: wiki Rune Giant, level 11 */);
        // Ram Rider jumps the river.
        add(troop(87, "Ram Rider", 5.0f, Archetype::MeleeBuildingTargeter, 1766, SPEED_MEDIUM, 0.8f, 271, 17, '"')
            .withCharge(3.0f, 2.0f).withChargeSpeed(2.0f) // the ram charges at 2x (item 35)
            .withAttachedSecondaryUnit(ramRiderCrossbowStats(), false) // the rider: carried, dies with the ram (patch 0046; default 5.5 sight)
            .withSightRange(7.5f) // the ram itself
            .withIgnoresRiver() /* audit 0003: wiki Ram Rider, level 11 */);
        add(troop(88, "Goblin Giant", 6.0f, Archetype::MeleeBuildingTargeter, 3110, SPEED_MEDIUM, 1.2f, 176, 15, '`')
            .withAttachedSecondaryUnit(goblinGiantSpearGoblinsStats(), true).withSightRange(7.5f)); // carried Spear Goblins, independently targeting
        // Skeleton Barrel releases 2 Skeletons on death.
        add(skeletonBarrelDeath(troop(89, "Skeleton Barrel", 3.0f, Archetype::MeleeBuildingTargeter, 532, SPEED_FAST, 0.35f, 81, 10, ',')
            .withFlying(),
            std::make_shared<SpawnOnDeath>(skeletonBarrelSkeletonStats()), P0088::SKB_DEATH_DAMAGE, false)
            .withSightRange(7.7f) /* audit 0003: wiki Skeleton Barrel, level 11; patch 0092 skbarrel */);
        // The split chain: Golem -> 2 Golemites (each -> 2 Blobs), with elixir
        // to the opponent at each tier (see elixirGolemiteStats,
        // elixirBlobStats).
        add(troop(90, "Elixir Golem", 3.0f, Archetype::MeleeBuildingTargeter, 1569, SPEED_SLOW, 0.8f, 253, 11, '(')
            .withDeathEffect(std::make_shared<CompositeDeathEffect>(
                std::vector<std::shared_ptr<IDeathEffect>>{
                    std::make_shared<SpawnOnDeath>(
                        elixirGolemiteStats().withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} })),
                    std::make_shared<EnemyElixirGrantOnDeath>(1.0f)
                }))
            .withSightRange(7.5f) /* audit 0003: wiki Elixir Golem, level 11 */);

        // === Ranged building targeter (expansion) ===
        // Lava Hound releases 6 Lava Pups; their spread is an engine choice.
        add(troop(91, "Lava Hound", 7.0f, Archetype::RangedBuildingTargeter, 3581, SPEED_SLOW, 3.5f, 71, 15, ')')
            .withFlying()
            .withDeathEffect(std::make_shared<SpawnOnDeath>(lavaHoundPupStats())));

        // === Defensive structures (expansion) ===
        // X-Bow: the default 30 s building lifetime matches the real card;
        // withDeployDelay adds the ~3.5 s lock-on.
        add(building(92, "X-Bow", 6.0f, 1600, 'P', 11.5f, 61, 4)
            .withDeployTime(35).withSightRange(11.5f).withLoadTicks(4) /* audit 0003: wiki X-Bow, level 11: 61 dmg, 0.4 s hit, 3.5 s deploy (replaces the 3.5 s lock-on delay); patch 0048: no published load time, so the first bolt takes a full hit speed */);
        add(building(93, "Mortar", 4.0f, 1369, 'R', 11.5f, 266, 47 /* audit 0003: wiki Mortar History, 4.7 s since 4/8/2026 */)
            .withMinRange(3.5f).withSightRange(11.5f).withDeployTime(35).withSplash(2.0f) /* audit 0003: wiki Mortar, level 11 */); // blind spot

        // Spawner buildings do not attack in the real game: 0-damage structures
        // spawning via PeriodicSpawnEffect. Barbarian Hut: 3 every 15 s, plus
        // one Barbarian on its death.
        add(building(94, "Barbarian Hut", 6.0f, 1164, '2', 0.0f, 0, 100)
            .withPeriodicEffect(150, std::make_shared<PeriodicSpawnEffect>(barbarianHutBarbarianStats()))
            .withDeathEffect(std::make_shared<SpawnOnDeath>(barbarianHutDeathBarbarianStats())));
        // Goblin Hut spawns only while an enemy is within 6 tiles, every 2.2 s
        // (ProximityGatedPeriodicSpawnEffect), and releases one Spear Goblin on
        // death.
        // 1180 hp since the 2025-10-06 -4% (was 1228).
        add(building(95, "Goblin Hut", 4.0f, 1180, '3', 0.0f, 0, 100)
            .withPeriodicEffect(22, std::make_shared<ProximityGatedPeriodicSpawnEffect>(goblinHutSpearGoblinStats(), 6.0f))
            .withDeathEffect(std::make_shared<SpawnOnDeath>(goblinHutSpearGoblinStats())));
        // Tombstone: 2 Skeletons per pulse, 4 on its death.
        add(building(96, "Tombstone", 3.0f, 529, '5', 0.0f, 0, 100)
            .withPeriodicEffect(35, std::make_shared<PeriodicSpawnEffect>(skeletonBarrelSkeletonStats()))
            .withDeathEffect(std::make_shared<SpawnOnDeath>(witchSkeletonStats())));
        // Goblin Cage: its whole function is releasing a Goblin Brawler on
        // death.
        add(building(97, "Goblin Cage", 4.0f, 780, '6', 0.0f, 0, 100)
            .withDeathEffect(std::make_shared<SpawnOnDeath>(goblinCageBrawlerStats())).withLifetime(200) /* audit 0003: wiki Goblin Cage, level 11 */);
        // Goblin Drill: a one-time 360-degree emergence burst (the spawn
        // effect; knockback not modelled), periodic Goblins, and 2 Goblins on
        // death.
        add(building(98, "Goblin Drill", 4.0f, 1313, '7', 0.0f, 0, 100)
            .withPeriodicEffect(30, std::make_shared<PeriodicSpawnEffect>(goblinDrillGoblinStats())).withPeriodicFirst(0)
            .withDeployAnywhere()
            .withSpawnEffect(2.0f, 84)
            .withDeathEffect(std::make_shared<SpawnOnDeath>(goblinDrillDeathGoblinStats())).withLifetime(100) /* audit 0003: wiki Goblin Drill, level 11 */);
        // Elixir Collector: no attack; periodically credits elixir
        // (ElixirGrantEffect): 1 elixir every 15 s over a 110 s lifetime
        // (official 6 Oct 2026 notes: lifetime 93 -> 110 s, production 13 ->
        // 15 s) and the published ManaOnDeath 1 when it goes, however it goes
        // (OwnElixirGrantOnDeath): 7 + 1 for 6. Patch 0048.
        add(building(99, "Elixir Collector", 6.0f, 1070, '9', 0.0f, 0, 100)
            .withPeriodicEffect(150, std::make_shared<ElixirGrantEffect>(1.0f)).withLifetime(1100)
            .withDeathEffect(std::make_shared<OwnElixirGrantOnDeath>(1.0f)) /* audit 0003: wiki Elixir Collector, level 11 */);

        // === Spells (expansion) ===
        add(spell(100, "Giant Snowball", 2.0f, 2.5f, 179, 8, '!')
            .withSpellOnHit(std::make_shared<FreezeOnHit>(30, 0.65f) /* published: IceWizardSlowDown 3000 ms, the Ice Wizard's own slow (was 15 ticks at 0.5) */)
            .withKnockback(1.8f) /* published SnowballSpell Pushback 1800 (was 1.0) */ /* audit 0003: wiki Giant Snowball, level 11; Crown Tower damage: CrownTowerDamage.h */
            .withThrownFromKingTower(800));
        // Barbarian Barrel: rolls 4.5 tiles at width 2.6 (published), and its
        // Barbarian spawns where the barrel stops. No knockback: the real
        // barrel does not throw what it rolls over. Cast on its own side only,
        // unlike The Log's river allowance (UPSTREAM_REQUESTS.md item 32n).
        add(spell(101, "Barbarian Barrel", 2.0f, 2.5f, 215, 8, '#')
            .withGroundOnly()
            .withOwnSideOnly()
            .withRollingSweep(4.5f, 2.6f, 0.5f, 0.0f)
            .withRollBodyDepth(1.2f) // published projectile_radius_y 600, as The Log
            .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(barbarianBarrelBarbarianStats())) /* audit 0003: wiki Barbarian Barrel, level 11 */);
        // Goblin Curse: only the damage over time is modelled, not the
        // damage-taken amplification or the Goblin on cursed death.
        add(spell(102, "Goblin Curse", 2.0f, 3.0f, 35, 8, '$').withRepeats(6, 10).withCrownTowerDamage(10) /* audit 0003: wiki Goblin Curse, level 11 */);
        // Earthquake: ground-only damage over time with the 50% movement slow.
        // The real 3.5x damage against buildings is not modelled.
        add(spell(103, "Earthquake", 3.0f, 3.5f, 84, 8, '%').withRepeats(3, 10).withGroundOnly()
            .withSpellOnHit(std::make_shared<FreezeOnHit>(30, 0.5f)).withCrownTowerDamage(53)
            .withSpellBuildingDamage(P0088::eqBuilding() ? P0088::EQ_BUILDING_DAMAGE : -1) /* audit 0003: wiki Earthquake, level 11; patch 0092 eqbuilding (-1 = the old rule) */);
        // Void: three damage tiers, once per wave. Official balance notes,
        // 4 Aug 2026 rework: 5 elixir, 696 per hit on 1 target, 294 on 2-4,
        // 153 on 5+; Crown Tower 97 / 51 / 35 (one value here: the 1-target
        // 97, the usual case of a Void on a tower); 26 Aug: one hit per 1 s;
        // 19 Oct: 2-4 targets 294 -> 307.
        add(spell(104, "Void", 5.0f, 2.5f, 0, 8, '&').withRepeats(3, 10)
            .withSpellTieredDamage(696, 307, 153).withCrownTowerDamage(97));
        // Vines: only the 3 highest-HP enemies in radius. Pulling flyers to the
        // ground is not modelled.
        add(spell(105, "Vines", 3.0f, 2.5f, 153, 8, '+').withRepeats(2, 10) /* audit 0003: wiki Vines, level 11: 153 x2 over 2 s */
            .withSpellTopHpTargets(3).withCrownTowerDamage(39) /* audit 0003: wiki Vines, level 11 */);
        add(spell(106, "Tornado", 3.0f, 5.5f, 84, P0088::tornadoNow() ? P0088::TORNADO_DELAY_TICKS_0093 : 8 /* patch 0093 tornadonow */, '_')
            .withKnockback(-1.5f).withCrownTowerDamage(29) /* audit 0003: wiki Tornado, level 11 */); // negative: pulls toward the centre
        // Freeze: the source's damage field is treated as vestigial; the card
        // is a 4 s full stun and no damage.
        add(spell(107, "Freeze", 4.0f, 3.0f, 0, 8, '~')
            .withSpellOnHit(std::make_shared<FreezeOnHit>(35, 0.0f)));
        // Rage: buffs allied damage in radius. Duration and multiplier are not
        // sourced.
        add(spell(108, "Rage", 2.0f, 3.0f, 0, 8, '(')
            .withSpellBuff(1.35f, 45));
        // Goblin Barrel: drops 3 Goblins; the barrel itself deals no damage.
        // Thrown from the King Tower at published speed 400: 2.8 s onto an
        // enemy Princess Tower (measured 2.76 s over 8 flights), where it used
        // to land 0.8 s after the cast from anywhere.
        add(spell(109, "Goblin Barrel", 3.0f, 0.5f, 0, 8, '[')
            .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(goblinBarrelGoblinStats()))
            .withThrownFromKingTower(400));
        // Graveyard: 12 Skeletons (official June 2026), the first 2.2 s after
        // the cast (delay 21: an AreaSpell applies on the update after its
        // delay reaches 0), then one every 0.5 s, cycling seven fixed points --
        // the cast point and six on a 3.3-tile ring (AreaSpell::
        // spawnRingRadius) -- rather than all rising on the cast point, where
        // one small splash caught them all. Arrivals outrun a Princess
        // Tower's 0.8 s fire rate 1.6:1. How many connect now depends on the
        // placement, as in the real game: 81 to 810 tower damage over 15 s
        // against a defended Princess Tower, most on its outer side.
        // UPSTREAM_REQUESTS.md items 32i and 32j.
        add(spell(110, "Graveyard", 5.0f, 4.0f, 0, 21, ']')
            .withRepeats(12, 5)
            .withSpellSpawnRing(3.3f)
            .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(graveyardSkeletonStats())));
        // Royal Delivery: a shielded Royal Recruit plus its own landing damage.
        add(spell(111, "Royal Delivery", 3.0f, 3.0f, 384, 8, '^')
            .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(royalDeliveryRecruitStats())) /* audit 0003: wiki Royal Delivery, level 11 */);

        // === Compound troops ===
        // Goblin Gang and Rascals: both halves spawn via the primary unit plus
        // secondaryUnit.
        add(troop(112, "Goblin Gang", 3.0f, Archetype::MeleeSquad, 202, SPEED_VERY_FAST, 0.5f, 125, 11, 'g')
            .withOffsets({ {-0.5f, -0.5f}, {0.5f, -0.5f}, {0.0f, 0.5f} })
            .withSecondaryUnit(
                troop(-27, "Spear Goblins", 0.0f, Archetype::RangedSquad, 133, SPEED_VERY_FAST, 5.0f, 81, 16, 'S')
                    .withOffsets({ {-0.5f, 0.5f}, {0.5f, 0.5f}, {0.0f, -0.5f} })
                    .withTargetsAir(P0088::gangAir())));   // patch 0091 gangair (P0088.h); off = ground only
        // Rascals: the Boy, and two Girls with the published RascalGirl row of
        // release 15.535.13 (hp 261, damage 125, hit speed 1.0 s, load 0.5 s,
        // Medium speed, range 5.0); they used to reuse Spear Goblins. Patch 0048.
        add(troop(113, "Rascals", 5.0f, Archetype::MeleeSquad, 1832, SPEED_MEDIUM, 0.8f, 217, 15, 'X')
            .withSecondaryUnit(
                troop(-28, "Rascals", 0.0f, Archetype::RangedSquad, 261, SPEED_MEDIUM, 5.0f, 125, 10, 'r').withLoadTicks(5)
                    .withOffsets({ {-0.5f, 0.0f}, {0.5f, 0.0f} })) /* audit 0003: wiki Rascals, level 11 */);

        // Clone: duplicates every allied troop in radius; each clone has a
        // fresh id and 1 hp.
        add(spell(114, "Clone", 3.0f, 3.0f, 0, 8, ')')
            .withSpellClone());

        // === Champions ===
        // ONE CHARGE PER DEPLOYMENT (patch 0080). The published ability records
        // of release 15.535.13 give every Champion `MaxCharges: 1` and no
        // cooldown (only Boss Bandit has one: 2 charges, 3000 ms), exactly as
        // they do for the Heroes; and in 60,000 recorded sides no Champion is
        // pressed twice on one deployment (Golden Knight 0 of 7,247 chances,
        // Mighty Miner 0 of 3,778, ...) while Boss Bandit is, 599 times. The
        // 12-30 s cooldowns with unlimited uses that stood here were the game
        // of 2025. A redeployed Champion has a fresh charge.
        // Mighty Miner: MeleeSquad like the Miner, but not deploy-anywhere.
        // Damage ramps 40 -> 204 -> 409 on one target, 2 s per stage
        // (Liquipedia, 2025-01-08 patch), so mid 20 and full 40 ticks; `damage`
        // is the max. "Explosive Escape" (1 elixir, one charge per deployment): a lane
        // swap leaving a bomb that detonates after ~1 s for 332 with 1.8-tile
        // knockback. The bomb radius (2.5) is not sourced. See
        // MightyMinerEscapeEffect.
        add(troop(115, "Mighty Miner", 4.0f, Archetype::MeleeSquad, 2250, SPEED_MEDIUM, 1.6f, 409, 4, '\'')
            .withDamageRamp(20, 40, 40.0f / 409.0f, 204.0f / 409.0f)
            .withChampionAbility(1.0f, 0, std::make_shared<MightyMinerEscapeEffect>(2.5f, 332, 10, 1.8f), 1));

        // Golden Knight's "Dashing Dash": up to 10 dashes to the nearest enemy
        // within 5.5 tiles, stopping at a Crown Tower (GoldenKnightDashEffect).
        add(troop(116, "Golden Knight", 4.0f, Archetype::MeleeSquad, 1799, SPEED_MEDIUM, 1.2f, 168, 9, 'k')
            .withChampionAbility(1.0f, 0, std::make_shared<GoldenKnightDashEffect>(335, 5.5f, 10), 1));

        // Skeleton King: collects up to 10 souls from any death within
        // soulCollectionRadius (not sourced); "Soul Summoning" spawns 6 + 1 per
        // soul, consuming them.
        add(troop(117, "Skeleton King", 4.0f, Archetype::MeleeSquad, 2298, SPEED_MEDIUM, 1.2f, 204, 16, 'K')
            .withSplash(1.3f)
            .withSoulCollection(5.0f, 10)
            .withChampionAbility(2.0f, 0,
                std::make_shared<SkeletonKingSoulSummonEffect>(skeletonKingSummonedSkeletonStats(), 6, 3.5f), 1) /* audit 0003: wiki Skeleton King, level 11 */);

        // Archer Queen's "Cloaking Cape": untargetable and ~2.8x attack speed
        // for 3.5 s.
        add(troop(118, "Archer Queen", 5.0f, Archetype::RangedSquad, 1000, SPEED_MEDIUM, 5.0f, 232, 12, 'Q')
            .withTargetsAir()
            .withChampionAbility(1.0f, 0, std::make_shared<ArcherQueenCloakEffect>(35, 1.0f / 2.8f), 1));

        // Monk: his 3-hit combo is flat damage here. "Pensive Protection" (65%
        // damage reduction for 4 s): see MonkDeflectEffect.
        add(troop(119, "Monk", 5.0f, Archetype::MeleeSquad, 2214, SPEED_MEDIUM, 1.2f, 140, 8, 'M')
            .withChampionAbility(1.0f, 0, std::make_shared<MonkDeflectEffect>(0.35f, 40), 1) /* audit 0003: wiki Monk, level 11 */);

        // Little Prince: hit speed ramps 1.2 s -> 0.8 s -> 0.4 s on one target
        // (3 attacks per stage, as tick thresholds). "Royal Rescue" summons the
        // Guardienne.
        add(troop(120, "Little Prince", 3.0f, Archetype::RangedSquad, 698, SPEED_MEDIUM, 5.5f, 104, 12, 'p')
            .withTargetsAir()
            .withHitSpeedRamp(36, 60, 8.0f / 12.0f, 4.0f / 12.0f)
            .withChampionAbility(3.0f, 0, std::make_shared<SpawnOnAbility>(guardienneStats()), 1) /* audit 0003: wiki Little Prince, level 11 */);

        // Goblinstein: the Monster (front, building-only tank, carries the
        // ability) plus the Doctor (secondary, 3 tiles behind at a fixed
        // offset, a brief stun on hit). Behind is -y in the owner's frame
        // (patch 0037; it was +3, which put team 0's Doctor in front). "Lightning Link": see
        // GoblinsteinLightningLinkEffect.
        add(troop(121, "Goblinstein", 5.0f, Archetype::MeleeBuildingTargeter, 2240, SPEED_MEDIUM, 1.2f, 128, 15, 'G').withSightRange(7.5f)
            .withChampionAbility(2.0f, 0, std::make_shared<GoblinsteinLightningLinkEffect>(2.0f, 107, 5, 40), 1)
            .withSecondaryUnit(
                troop(-40, "Goblinstein", 0.0f, Archetype::RangedSquad, 721, SPEED_MEDIUM, 5.5f, 135, 18, 'D').withLoadTicks(5)
                    .withOffsets({ {0.0f, -3.0f} })
                    .withTargetsAir()
                    .withOnHit(std::make_shared<FreezeOnHit>(5, 0.0f))));

        // Boss Bandit: the Bandit's charge; dash invulnerability is inferred
        // from the Bandit, not sourced for this card. Always ignores the river,
        // as the Bandit does. "Getaway Grenade": brief invisibility and a
        // 6-tile teleport back toward her own side, limited to 2 uses per
        // deploy.
        add(troop(122, "Boss Bandit", 6.0f, Archetype::MeleeSquad, 2624, SPEED_FAST, 0.8f, 245, 11, 'x').withSightRange(6.0f)
            .withCharge(3.0f, 2.0f)
            .withChargeInvulnerability()
            .withIgnoresRiver()
            .withChampionAbility(1.0f, 30, std::make_shared<BossBanditGetawayGrenadeEffect>(10, 6.0f), 2) /* audit 0003: wiki Boss Bandit, level 11 */);

        // === Evolutions ===
        // A deck holds the Evolution's id instead of the base card's. Unless
        // noted, each unlocks after 2 cycles and then evolves one play in
        // three, repeating (addEvolution).
        //
        // Wall Breakers ("Powder Barrels"): a defeated Wall Breaker's barrel
        // explodes in a 1.5-tile radius (the reduced Crown Tower damage is not
        // modelled), then a Runner rolls on to the nearest building
        // (runnerStats). One Runner per Wall Breaker. Sources disagree on a
        // walking-damage buff, so the stats stay unchanged.
        addEvolution(123,
            troop(83, "Wall Breakers", 2.0f, Archetype::MeleeBuildingTargeter, 330, SPEED_VERY_FAST, 0.5f, 302, 12, '{')
                .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} })
                .withSplash(1.5f)
                .withDieAfterFirstHit().withSightRange(7.0f) /* audit 0003: wiki Wall Breakers, level 11 */,
            troop(83, "Wall Breakers", 2.0f, Archetype::MeleeBuildingTargeter, 330, SPEED_VERY_FAST, 0.5f, 302, 12, '{')
                .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} })
                .withSplash(1.5f)
                .withDieAfterFirstHit().withSightRange(7.0f)
                .withDeathEffect(std::make_shared<CompositeDeathEffect>(
                    std::vector<std::shared_ptr<IDeathEffect>>{
                        std::make_shared<AreaDamageOnDeath>(1.5f, 150),
                        std::make_shared<SpawnOnDeath>(runnerStats())
                    })) /* audit 0003: wiki Wall Breakers, level 11 */,
            2, 1);

        // Zap ("Triple Shock"): three zaps instead of one. The growing radius
        // between zaps is not modelled; the 3-tick gap is not sourced.
        addEvolution(124,
            spell(29, "Zap", 2.0f, 2.5f, 192, 3, 'Z')
                .withSpellOnHit(std::make_shared<FreezeOnHit>(5, 0.0f)) /* published: ZapFreeze 500 ms */
                /* audit 0003: wiki Zap, level 11; Crown Tower damage: CrownTowerDamage.h */,
            spell(29, "Zap", 2.0f, 2.5f, 192, 3, 'Z').withRepeats(3, 3)
                .withSpellOnHit(std::make_shared<FreezeOnHit>(5, 0.0f)) /* published: ZapFreeze 500 ms */
                /* audit 0003: wiki Zap/Evolution, level 11; Crown Tower damage: CrownTowerDamage.h */,
            2, 1);

        // Skeletons ("Never-ending Horde"): see evolvedSkeletonChildStats.
        addEvolution(125,
            troop(24, "Skeletons", 1.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k')
                .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f} }),
            troop(24, "Skeletons", 1.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 'k')
                .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f} })
                // Card-stats audit (patch 0003), wiki Skeletons/Evolution, level
                // 11: every Evolved Skeleton, spawned ones included, multiplies
                // after attacking, up to 8 alive; 2 cycles.
                .withOnHitSpawn(std::make_shared<CappedSpawnOnHitEffect>(evolvedSkeletonChildStats(), 8, true)),
            2, 1);

        // Bats: 122 hp (+50%); every attack heals two pulses of 38, 0.5 s
        // apart, overhealing up to 244 (wiki, level 11; UPSTREAM_REQUESTS.md
        // item 32g).
        addEvolution(126,
            troop(78, "Bats", 2.0f, Archetype::MeleeSquad, 81, SPEED_VERY_FAST, 1.2f, 81, 12, 't')
                .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f}, {0.3f, 0.5f}, {-0.3f, 0.5f} })
                .withFlying().withTargetsAir() /* audit 0003: wiki Bats, level 11 */,
            troop(78, "Bats", 2.0f, Archetype::MeleeSquad, 122, SPEED_VERY_FAST, 1.2f, 81, 12, 't')
                .withOffsets({ {0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f}, {0.3f, 0.5f}, {-0.3f, 0.5f} })
                .withFlying().withTargetsAir()
                .withHealOnHit(38, 244, 5) /* audit 0003: wiki Bats, level 11 */,
            2, 1);

        // Bomber: +25% hp (380). "Bouncy Bomb" bounces twice at full damage,
        // approximated as a 3-target full-damage split.
        addEvolution(127,
            troop(9, "Bomber", 2.0f, Archetype::RangedSquad, 304, SPEED_MEDIUM, 4.5f, 212, 18, 'b').withSplash(1.5f) /* audit 0003: wiki Bomber, level 11 */,
            troop(9, "Bomber", 2.0f, Archetype::RangedSquad, 304, SPEED_MEDIUM, 4.5f, 212, 18, 'b')
                .withSplitTargets(3).withSplitTargetsFullDamage().withSplash(1.5f) /* audit 0003: wiki Bomber, level 11 */,
            2, 1);

        // Archers: +1 tile range (6.0). "Power Shot": +50% damage at 4-6 tiles.
        addEvolution(128,
            troop(1, "Archers", 3.0f, Archetype::RangedSquad, 304, SPEED_MEDIUM, 5.0f, 112, 9, 'A')
                .withOffsets({ {0.0f, 0.0f}, {1.0f, 0.0f} }).withTargetsAir(),
            troop(1, "Archers", 3.0f, Archetype::RangedSquad, 304, SPEED_MEDIUM, 6.0f, 112, 9, 'A')
                .withOffsets({ {0.0f, 0.0f}, {1.0f, 0.0f} }).withTargetsAir()
                .withRangeBandBonus(4.0f, 6.0f, 1.5f),
            2, 1);

        // Cannon ("Deploy Barrage"): a one-time burst on deploy (2.5 radius).
        // Its damage is not sourced (the Cannon's hit reused) and its knockback
        // is not modelled.
        addEvolution(129,
            building(25, "Cannon", 3.0f, 824, 'C', 5.5f, 202, 10),
            // Card-stats audit (patch 0003), wiki Cannon/Evolution, level 11:
            // barrage of 9 impacts, 304 damage, 89 Crown Tower damage, radius
            // 2 (since 5/5/2025), with knockback. The wiki gives no layout
            // ("barrages both sides of the Arena"): two rows across the full
            // width in front of the Cannon (5 + 4) and a 1.0 knockback are
            // assumptions. Patch 0048: 261 since the official 6 Oct 2026 notes
            // ("Barrage damage 281 -> 261"; the wiki's 304 was two changes
            // old). The notes give no Crown Tower figure: 76 keeps the wiki
            // row's share (level-1 119 -> 35, i.e. 30% floored; 102 -> 30).
            building(25, "Cannon", 3.0f, 824, 'C', 5.5f, 202, 10)
                .withSpawnEffect(2.0f, 261)
                .withSpawnBarrage({ {-7.0f, 3.0f}, {-3.5f, 3.0f}, {0.0f, 3.0f}, {3.5f, 3.0f}, {7.0f, 3.0f},
                                    {-5.25f, 6.0f}, {-1.75f, 6.0f}, {1.75f, 6.0f}, {5.25f, 6.0f} },
                                  1.0f, P0088::evoCannon() ? 53 : 76 /* patch 0088: external candidate, unverified */),
            2, 1);

        // Firecracker: the real center and shrapnel sparks (low damage every
        // 0.25 s for 3 s) and the 15% slow are approximated as a
        // damage-over-time mark on whatever the shot hits. The per-tick damage
        // is not sourced; 3 ticks approximates 0.25 s.
        addEvolution(130,
            troop(64, "Firecracker", 3.0f, Archetype::RangedSquad, 304, SPEED_FAST, 6.0f, 64, 30, '$')
                .withTargetsAir().withSplash(1.5f).withRecoil(1.0f).withSightRange(8.0f),
            troop(64, "Firecracker", 3.0f, Archetype::RangedSquad, 304, SPEED_FAST, 6.0f, 64, 30, '$')
                .withTargetsAir().withSplash(1.5f).withRecoil(1.0f).withSightRange(8.0f)
                .withOnHit(std::make_shared<PoisonOnHit>(16, 30, 3)),
            2, 1);

        // Dart Goblin: the real escalating poison (51 / 115 / 307 per
        // consecutive dart, 1.25 s delay) is a flat 51 per second for 4 s. The
        // mark lives on the victim, so it outlasts the Goblin as in the real
        // card. withTargetsAir on both stat blocks: addEvolution inherits
        // nothing from the base registration.
        addEvolution(131,
            troop(20, "Dart Goblin", 3.0f, Archetype::RangedSquad, 261, SPEED_VERY_FAST, 6.5f, 143, 8, 'd')
                .withTargetsAir().withSightRange(7.0f),
            troop(20, "Dart Goblin", 3.0f, Archetype::RangedSquad, 261, SPEED_VERY_FAST, 6.5f, 143, 8, 'd')
                .withTargetsAir()
                .withOnHit(std::make_shared<PoisonOnHit>(51, 40, 10)).withSightRange(7.0f),
            2, 1);

        // Goblin Barrel: the real second barrel on the mirrored lane is
        // approximated as 6 Goblins at one landing point.
        // Patch 0091 evogb: the plain barrel plus a decoy barrel at the
        // mirrored point with 3 GoblinDummy at the mirrored members (x offsets
        // negated). See P0088.h.
        addEvolution(132,
            spell(109, "Goblin Barrel", 3.0f, 0.5f, 0, 8, '[')
                .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(goblinBarrelGoblinStats()))
                .withThrownFromKingTower(400),
            P0088::evoGb()
            ? spell(109, "Goblin Barrel", 3.0f, 0.5f, 0, 8, '[')
                .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(goblinBarrelGoblinStats()))
                .withThrownFromKingTower(400)
                .withMirrorDecoy(spell(109, "Goblin Barrel", 3.0f, 0.5f, 0, 8, '[')
                    .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(goblinDummyStats()))
                    .withThrownFromKingTower(400))
            : spell(109, "Goblin Barrel", 3.0f, 0.5f, 0, 8, '[')
                .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(goblinBarrelGoblinStats()
                    .withOffsets({ {-0.4f,0.0f},{0.4f,0.0f},{0.0f,0.4f},{-0.4f,0.4f},{0.4f,0.4f},{0.0f,-0.4f} })))
                .withThrownFromKingTower(400),
            2, 1);

        // Skeleton Army: 16 skeletons (skeletonArmyEvolvedOffsets) and shadows
        // on death. The General's own shield is not modelled (a squad shares
        // one CardStats).
        addEvolution(133,
            troop(12, "Skeleton Army", 3.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 's')
                .withOffsets(skeletonArmyOffsets()),
            troop(12, "Skeleton Army", 3.0f, Archetype::MeleeSquad, 81, SPEED_FAST, 0.5f, 81, 11, 's')
                .withOffsets(skeletonArmyEvolvedOffsets())
                .withDeathEffect(std::make_shared<SpawnOnDeath>(skeletonArmyShadowStats())),
            2, 1);

        // Skeleton Barrel: +25% hp (665). The real card drops 7 skeletons at
        // 75% hp and again on death; only the death drop is modelled, with 7.
        addEvolution(134,
            skeletonBarrelDeath(troop(89, "Skeleton Barrel", 3.0f, Archetype::MeleeBuildingTargeter, 532, SPEED_FAST, 0.35f, 81, 10, ',')
                .withFlying(),
                std::make_shared<SpawnOnDeath>(skeletonBarrelSkeletonStats()), P0088::SKB_DEATH_DAMAGE, false)
                .withSightRange(7.7f) /* audit 0003: wiki Skeleton Barrel, level 11; patch 0092 skbarrel */,
            skeletonBarrelDeath(troop(89, "Skeleton Barrel", 3.0f, Archetype::MeleeBuildingTargeter, 665, SPEED_FAST, 0.35f, 81, 10, ',')
                .withFlying(),
                std::make_shared<SpawnOnDeath>(skeletonBarrelSkeletonStats().withOffsets({
                    {-0.6f,0.0f},{0.6f,0.0f},{-0.3f,0.3f},{0.3f,0.3f},{-0.3f,-0.3f},{0.3f,-0.3f},{0.0f,0.0f}
                })), P0088::SKB_EVO_DEATH_DAMAGE, true)
                .withSightRange(7.7f) /* audit 0003: wiki Skeleton Barrel, level 11; patch 0092 skbarrel */,
            2, 1);

        // Knight: the real shield (60% less damage while approaching) is a flat
        // permanent 35% reduction (withPassiveDamageReduction).
        addEvolution(135,
            troop(0, "Knight", 3.0f, Archetype::MeleeSquad, 1766, SPEED_MEDIUM, 1.2f, 202, 12, 'K'),
            troop(0, "Knight", 3.0f, Archetype::MeleeSquad, 1766, SPEED_MEDIUM, 1.2f, 202, 12, 'K')
                .withPassiveDamageReduction(0.65f),
            2, 1);

        // Royal Ghost: every landed hit spawns 2 Souldiers. The real "only
        // while invisible" condition is not checked. Both forms re-cloak 1.8 s
        // after the last attack (patch 0040).
        addEvolution(136,
            troop(47, "Royal Ghost", 3.0f, Archetype::MeleeSquad, 1152, SPEED_FAST, 1.2f, 263, 18, 'Q')
                .withInvisibility(P0088::ghostRevealTicks()).withSplash(P0088::ghostSplashRadius())
                .withIgnoresRiver(),
            troop(47, "Royal Ghost", 3.0f, Archetype::MeleeSquad, 1152, SPEED_FAST, 1.2f, 263, 18, 'Q')
                .withInvisibility(P0088::ghostRevealTicks()).withSplash(P0088::ghostSplashRadius())
                .withOnHitSpawn(std::make_shared<PeriodicSpawnEffect>(royalGhostSouldierStats()
                    .withOffsets({ {-0.4f, 0.0f}, {0.4f, 0.0f} })))
                .withIgnoresRiver(),
            2, 1);

        // Baby Dragon: the real aura (30% enemy slow, 30% ally speed-up) is
        // approximated as an ally damage buff per landed hit; there is no
        // movement-speed buff here.
        addEvolution(137,
            troop(44, "Baby Dragon", 4.0f, Archetype::RangedSquad, 1152, SPEED_FAST, 3.5f, 168, 15, 'y')
                .withFlying().withTargetsAir().withSplash(1.5f) /* audit 0003: wiki Baby Dragon/Evolution, level 11 */,
            troop(44, "Baby Dragon", 4.0f, Archetype::RangedSquad, 1152, SPEED_FAST, 3.5f, 168, 15, 'y')
                .withFlying().withTargetsAir().withSplash(1.5f) /* audit 0003: wiki Baby Dragon/Evolution, level 11 */
                .withAllyBuffAura(4.0f, 1, 1.3f, 20, 1000000),
            2, 1);

        // Furnace ("Hot Spawning"): while attacking, Fire Spirits every 2.4 s
        // instead of 7, spawned to the side, left then right; otherwise the
        // base card. No damage change is sourced. The 1-tile side offset is not
        // sourced. UPSTREAM_REQUESTS.md item 32f.
        addEvolution(138,
            troop(70, "Furnace", 4.0f, Archetype::RangedSquad, 727, SPEED_MEDIUM, 5.5f, 179, 17, '/').withSightRange(6.0f)
                .withTargetsAir()
                .withPeriodicEffect(70, std::make_shared<PeriodicSpawnEffect>(furnaceFireSpiritStats())),
            troop(70, "Furnace", 4.0f, Archetype::RangedSquad, 727, SPEED_MEDIUM, 5.5f, 179, 17, '/').withSightRange(6.0f)
                .withTargetsAir()
                .withPeriodicEffect(70, std::make_shared<PeriodicSpawnEffect>(furnaceFireSpiritStats()))
                .withHotPeriodicInterval(24)
                .withAlternatingSpawnSide(1.0f),
            2, 1);

        // Goblin Cage: the real pull-and-hold is a hook plus a damage-over-time
        // mark; there is no hold mechanism.
        addEvolution(139,
            building(97, "Goblin Cage", 4.0f, 780, '6', 0.0f, 0, 100)
                .withDeathEffect(std::make_shared<SpawnOnDeath>(goblinCageBrawlerStats())).withLifetime(200) /* audit 0003: wiki Goblin Cage, level 11 */,
            building(97, "Goblin Cage", 4.0f, 780, '6', 3.0f, 40, 20)
                .withHook(3.0f)
                .withOnHit(std::make_shared<PoisonOnHit>(30, 40, 10))
                .withDeathEffect(std::make_shared<SpawnOnDeath>(goblinCageBrawlerStats())).withLifetime(200) /* audit 0003: wiki Goblin Cage, level 11 */,
            2, 1);

        // Musketeer ("Sniper Shot"): +80% damage on empowered shots, via
        // burst-every-3rd, which repeats rather than stopping after three. The
        // special range shape is not modelled.
        addEvolution(140,
            troop(6, "Musketeer", 4.0f, Archetype::RangedSquad, 721, SPEED_MEDIUM, 6.0f, 217, 10, 'U')
                .withTargetsAir().withSightRange(6.0f),
            troop(6, "Musketeer", 4.0f, Archetype::RangedSquad, 721, SPEED_MEDIUM, 6.0f, 217, 10, 'U')
                .withTargetsAir().withBurstAttack(3, 1.8f).withSightRange(6.0f),
            2, 1);

        // Wizard ("Fire Shield"): a shield of 25% of his hp (189). The
        // shield-break explosion is not modelled.
        addEvolution(141,
            troop(11, "Wizard", 5.0f, Archetype::RangedSquad, 755, SPEED_MEDIUM, 5.5f, 304, 14, 'W')
                .withTargetsAir().withSplash(1.5f) /* audit 0003: wiki Wizard, level 11 */,
            troop(11, "Wizard", 5.0f, Archetype::RangedSquad, 755, SPEED_MEDIUM, 5.5f, 304, 14, 'W')
                .withTargetsAir().withSplash(1.5f).withShield(176 /* 8 Sep 2026 notes: 192 -> 176; audit 0003: wiki Wizard/Evolution, level 11 */) /* audit 0003: wiki Wizard, level 11 */,
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Witch: the real heal when a spawned Skeleton dies is approximated as
        // healing on her own hits, capped at 124% hp (1040).
        addEvolution(142,
            troop(71, "Witch", 5.0f, Archetype::RangedSquad, 839, SPEED_MEDIUM, 5.5f, 135, 11, ':')
                .withTargetsAir()
                .withPeriodicEffect(70, std::make_shared<PeriodicSpawnEffect>(witchSkeletonStats())).withPeriodicFirst(10).withSplash(1.5f) /* audit 0003: wiki Witch, level 11 */,
            troop(71, "Witch", 5.0f, Archetype::RangedSquad, 839, SPEED_MEDIUM, 5.5f, 135, 11, ':')
                .withTargetsAir()
                .withPeriodicEffect(70, std::make_shared<PeriodicSpawnEffect>(witchSkeletonStats())).withPeriodicFirst(10)
                .withHealOnHit(20, 1040).withSplash(1.5f) /* audit 0003: wiki Witch, level 11 */,
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Royal Giant: every attack also splashes 2.5 tiles. The knockback is
        // not modelled.
        addEvolution(143,
            troop(18, "Royal Giant", 6.0f, Archetype::RangedBuildingTargeter, 3164, SPEED_SLOW, 5.0f, 307, 18, 'Y')
                .withSightRange(7.5f),
            troop(18, "Royal Giant", 6.0f, Archetype::RangedBuildingTargeter, 3164, SPEED_SLOW, 5.0f, 307, 18, 'Y')
                .withSplash(2.5f).withSightRange(7.5f),
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Ice Spirit: +0.5 splash radius, applied as an absolute 1.7 on the
        // evolved form (the base card has no splash here). Both forms carry the
        // base 10-tick stun; the real delayed second pulse is not modelled.
        addEvolution(144,
            troop(72, "Ice Spirit", 1.0f, Archetype::RangedSquad, 215, SPEED_VERY_FAST, 2.5f, 110, 10, ';')
                .withTargetsAir()
                .withSplash(1.5f).withSplashOnHit() // audit 0003: wiki Ice Spirit, level 11
                .withOnHit(std::make_shared<FreezeOnHit>(11, 0.0f))
                .withDieAfterFirstHit(),
            // Card-stats audit (patch 0003), wiki Ice Spirit/Evolution, level 11:
            // splash 2, 1.1 s freeze on every splash victim.
            troop(72, "Ice Spirit", 1.0f, Archetype::RangedSquad, 215, SPEED_VERY_FAST, 2.5f, 110, 10, ';')
                .withTargetsAir()
                .withSplash(2.0f).withSplashOnHit()
                .withOnHit(std::make_shared<FreezeOnHit>(11, 0.0f))
                .withDieAfterFirstHit(),
            2, 1);

        // Princess: every hit slows (the real card slows every third shot); the
        // lingering slow zone on death is not modelled.
        addEvolution(145,
            troop(61, "Princess", 3.0f, Archetype::RangedSquad, 261, SPEED_MEDIUM, 9.0f, 168, 30, '9')
                .withTargetsAir().withSplash(2.0f).withSightRange(9.5f).withDeployTime(12) /* audit 0003: wiki Princess, level 11 */,
            troop(61, "Princess", 3.0f, Archetype::RangedSquad, 261, SPEED_MEDIUM, 9.0f, 168, 30, '9')
                .withTargetsAir().withSplash(2.0f).withSightRange(9.5f)
                .withOnHit(std::make_shared<FreezeOnHit>(70, 0.7f)).withDeployTime(12) /* audit 0003: wiki Princess, level 11 */,
            2, 1);

        // Hunter ("Netting Trap"): nets the nearest enemy for 3 s every 8 s (3
        // s net + 5 s recharge), via PeriodicFreezeNearestEffect.
        addEvolution(146,
            troop(62, "Hunter", 4.0f, Archetype::RangedSquad, 885, SPEED_MEDIUM, 4.0f, 84, 22, '!')
                .withTargetsAir().withSplash(1.5f).withPellets(10, HUNTER_FAN_DEGREES),
            troop(62, "Hunter", 4.0f, Archetype::RangedSquad, 885, SPEED_MEDIUM, 4.0f, 84, 22, '!')
                .withTargetsAir().withSplash(1.5f).withPellets(10, HUNTER_FAN_DEGREES)
                .withPeriodicEffect(80, std::make_shared<PeriodicFreezeNearestEffect>(4.0f, 30)),
            2, 1);

        // Valkyrie ("Whirlwind Axe"): identical stats; every landed hit pulls
        // enemy troops within 5.5 tiles toward her, plus low damage to everyone
        // in that radius, Crown Towers included. Pull distance and damage are
        // not sourced; the lingering zone is not modelled.
        addEvolution(147,
            troop(10, "Valkyrie", 4.0f, Archetype::MeleeSquad, 1907, SPEED_MEDIUM, 1.2f, 266, 15, 'V')
                .withSplash(2.0f) /* audit 0003: wiki Valkyrie, level 11 */,
            troop(10, "Valkyrie", 4.0f, Archetype::MeleeSquad, 1907, SPEED_MEDIUM, 1.2f, 266, 15, 'V')
                .withSplash(2.0f)
                .withOnHitPull(5.5f, 2.0f, 50) /* audit 0003: wiki Valkyrie, level 11 */,
            2, 1);

        // P.E.K.K.A. ("Butter-Heal"): the real heal on each kill, up to +66% hp
        // (6242), is a smaller heal on every hit; there is no on-kill hook.
        addEvolution(148,
            troop(13, "P.E.K.K.A.", 7.0f, Archetype::MeleeSquad, 3760, SPEED_SLOW, 1.2f, 842, 18, 'E')
                .withSightRange(5.0f),
            troop(13, "P.E.K.K.A.", 7.0f, Archetype::MeleeSquad, 3760, SPEED_SLOW, 1.2f, 842, 18, 'E')
                .withHealOnHit(40, 6242).withSightRange(5.0f),
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Minion Horde ("Dark Guard"): a member hit by a troop or spell turns
        // invisible for 3 s (DarkGuardOnDamageEffect). The real card triggers
        // on the first hit only; this refreshes on every hit.
        addEvolution(149,
            troop(42, "Minion Horde", 5.0f, Archetype::MeleeSquad, 230, SPEED_FAST, 2.5f, 107, 12, 'h')
                .withOffsets({ {-0.6f, -0.3f}, {0.0f, -0.3f}, {0.6f, -0.3f},
                               {-0.6f, 0.3f}, {0.0f, 0.3f}, {0.6f, 0.3f} })
                .withFlying().withTargetsAir() /* audit 0003: wiki Minion Horde, level 11 */,
            troop(42, "Minion Horde", 5.0f, Archetype::MeleeSquad, 230, SPEED_FAST, 2.5f, 107, 12, 'h')
                .withOffsets({ {-0.6f, -0.3f}, {0.0f, -0.3f}, {0.6f, -0.3f},
                               {-0.6f, 0.3f}, {0.0f, 0.3f}, {0.6f, 0.3f} })
                .withFlying().withTargetsAir()
                .withOnDamageTaken(std::make_shared<DarkGuardOnDamageEffect>(30)) /* audit 0003: wiki Minion Horde, level 11 */,
            2, 1);

        // Royal Recruits: the real charge after the shield breaks (2.5 tiles
        // for 2x) is unconditional here.
        addEvolution(150,
            troop(77, "Royal Recruits", 7.0f, Archetype::MeleeSquad, 547, SPEED_MEDIUM, 1.6f, 133, 13, '@')
                .withOffsets({ {-2.5f, 0.0f}, {-1.5f, 0.0f}, {-0.5f, 0.0f}, {0.5f, 0.0f}, {1.5f, 0.0f}, {2.5f, 0.0f} })
                .withShield(240) /* audit 0003: wiki Royal Recruits, level 11 */,
            troop(77, "Royal Recruits", 7.0f, Archetype::MeleeSquad, 547, SPEED_MEDIUM, 1.6f, 133, 13, '@')
                .withOffsets({ {-2.5f, 0.0f}, {-1.5f, 0.0f}, {-0.5f, 0.0f}, {0.5f, 0.0f}, {1.5f, 0.0f}, {2.5f, 0.0f} })
                .withShield(240)
                .withCharge(2.5f, 2.0f) /* audit 0003: wiki Royal Recruits, level 11 */,
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Electro Dragon ("Infinite Bolts"): the real unbounded chain with
        // degrading effect is a fixed 6 full-damage targets.
        addEvolution(151,
            troop(57, "Electro Dragon", 5.0f, Archetype::MeleeSquad, 1049, SPEED_MEDIUM, 3.5f, 192, 21, '5')
                .withFlying().withTargetsAir()
                .withSplitTargets(3).withSplitTargetsFullDamage()
                .withOnHit(std::make_shared<FreezeOnHit>(5, 0.0f)) /* audit 0003: wiki Electro Dragon, level 11 */,
            troop(57, "Electro Dragon", 5.0f, Archetype::MeleeSquad, 1049, SPEED_MEDIUM, 3.5f, 192, 21, '5')
                .withFlying().withTargetsAir()
                .withSplitTargets(6).withSplitTargetsFullDamage()
                .withOnHit(std::make_shared<FreezeOnHit>(5, 0.0f)) /* audit 0003: wiki Electro Dragon, level 11 */,
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Mortar: attack period 5 s -> 4 s. "Green Siege": a Goblin spawns with
        // every landed shot (onHitSpawnEffect).
        addEvolution(152,
            building(93, "Mortar", 4.0f, 1369, 'R', 11.5f, 266, 47 /* audit 0003: wiki Mortar History, 4.7 s since 4/8/2026 */)
                .withMinRange(3.5f).withSightRange(11.5f).withDeployTime(35).withSplash(2.0f) /* audit 0003: wiki Mortar, level 11 */,
            building(93, "Mortar", 4.0f, 1369, 'R', 11.5f, 266, 47)
                .withMinRange(3.5f).withSightRange(11.5f)
                .withOnHitSpawn(std::make_shared<PeriodicSpawnEffect>(goblinDrillGoblinStats())).withDeployTime(35).withSplash(2.0f) /* audit 0003: wiki Mortar, level 11 */,
            2, 1);

        // Goblin Drill: the real resurfacing at 66% / 33% hp (leaving a Goblin
        // each time) is approximated as more Goblins on death.
        addEvolution(153,
            building(98, "Goblin Drill", 4.0f, 1313, '7', 0.0f, 0, 100)
                .withPeriodicEffect(30, std::make_shared<PeriodicSpawnEffect>(goblinDrillGoblinStats())).withPeriodicFirst(0)
                .withDeployAnywhere()
                .withSpawnEffect(2.0f, 84)
                .withDeathEffect(std::make_shared<SpawnOnDeath>(goblinDrillDeathGoblinStats())).withLifetime(100) /* audit 0003: wiki Goblin Drill, level 11 */,
            building(98, "Goblin Drill", 4.0f, 1313, '7', 0.0f, 0, 100)
                .withPeriodicEffect(30, std::make_shared<PeriodicSpawnEffect>(goblinDrillGoblinStats())).withPeriodicFirst(0)
                .withDeployAnywhere()
                .withSpawnEffect(2.0f, 84)
                .withDeathEffect(std::make_shared<SpawnOnDeath>(goblinDrillDeathGoblinStats()
                    .withOffsets({ {-0.4f,0.0f},{0.4f,0.0f},{0.0f,0.4f},{0.0f,-0.4f} }))).withLifetime(100) /* audit 0003: wiki Goblin Drill, level 11 */,
            2, 1);

        // Tesla ("Electro Pulse"): 6-tile radius, low damage and a 0.5 s stun.
        // There is no hiding to emerge from here, so it fires once on deploy.
        addEvolution(154,
            building(26, "Tesla", 4.0f, 1182, 'T', 5.5f, 220, 11).withTargetsAir().withLifetime(250).withHidesWhenIdle(8) /* audit 0003: wiki Tesla, level 11 */,
            building(26, "Tesla", 4.0f, 1182, 'T', 5.5f, 220, 11).withTargetsAir().withHidesWhenIdle(8)
                .withSpawnEffect(6.0f, 100, std::make_shared<FreezeOnHit>(5, 0.0f)).withLifetime(250) /* audit 0003: wiki Tesla, level 11 */,
            2, 1);

        // Barbarians: the base 716 hp, the Evolution's hp bonus cut to 0% by
        // the official 4 Aug 2026 notes (was +10%, 760). "Blade Rage": +35%
        // attack speed for 5 s (the same notes: 3 s -> 5 s), refreshed on each
        // attack (0.74 ~= 1/1.35). The movement-speed boost is not modelled.
        addEvolution(155,
            troop(8, "Barbarians", 5.0f, Archetype::MeleeSquad, 716, SPEED_MEDIUM, 0.7f, 192, 14, 'B')
                .withOffsets({ {0.0f, 0.0f}, {-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f} }),
            troop(8, "Barbarians", 5.0f, Archetype::MeleeSquad, 716, SPEED_MEDIUM, 0.7f, 192, 14, 'B')
                .withOffsets({ {0.0f, 0.0f}, {-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f} })
                .withSelfHasteOnHit(50, 0.74f),
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Lumberjack: the ghost (lumberjackGhostStats) composed with the Rage
        // drop.
        addEvolution(156,
            troop(21, "Lumberjack", 4.0f, Archetype::MeleeSquad, 1282, SPEED_VERY_FAST, 0.7f, 256, 8, 'l')
                .withDeathEffect(std::make_shared<AreaBuffOnDeath>(2.5f, 1.75f, 55)),
            troop(21, "Lumberjack", 4.0f, Archetype::MeleeSquad, 1282, SPEED_VERY_FAST, 0.7f, 256, 8, 'l')
                .withDeathEffect(std::make_shared<CompositeDeathEffect>(
                    std::vector<std::shared_ptr<IDeathEffect>>{
                        std::make_shared<AreaBuffOnDeath>(2.5f, 1.75f, 55),
                        std::make_shared<SpawnOnDeath>(lumberjackGhostStats())
                    })),
            2, 1);

        // Executioner ("Axe Smash"): unlocks after 1 cycle. +75% damage within
        // 3.5 tiles (the range-band bonus). The 1.5-tile knockback on the
        // outgoing hit is not modelled.
        addEvolution(157,
            troop(36, "Executioner", 5.0f, Archetype::RangedSquad, 1280, SPEED_MEDIUM, 4.5f, 179, 24, 'x')
                .withTargetsAir().withBoomerang(15),
            troop(36, "Executioner", 5.0f, Archetype::RangedSquad, 1280, SPEED_MEDIUM, 4.5f, 179, 24, 'x')
                .withTargetsAir().withBoomerang(15)
                .withRangeBandBonus(0.0f, 3.5f, 1.75f),
            1, 1);

        // Giant Snowball ("Snow Roll"): trades the base push for a 4.5-tile
        // pull, gathering enemies in its path. "Untargetable while trapped" is
        // not modelled.
        addEvolution(158,
            spell(100, "Giant Snowball", 2.0f, 2.5f, 179, 8, '!')
                .withSpellOnHit(std::make_shared<FreezeOnHit>(30, 0.65f) /* published: IceWizardSlowDown 3000 ms, the Ice Wizard's own slow (was 15 ticks at 0.5) */)
                .withKnockback(1.8f) /* published SnowballSpell Pushback 1800 (was 1.0) */ /* audit 0003: wiki Giant Snowball, level 11; Crown Tower damage: CrownTowerDamage.h */
                .withThrownFromKingTower(800),
            spell(100, "Giant Snowball", 2.0f, 2.5f, 179, 8, '!')
                .withSpellOnHit(std::make_shared<FreezeOnHit>(40, 0.7f))
                .withKnockback(-4.5f) /* audit 0003: wiki Giant Snowball/Evolution, level 11; Crown Tower damage: CrownTowerDamage.h */
                .withThrownFromKingTower(800),
            2, 1);

        // Goblin Giant ("Sack-trick"): the real knife Goblins every 2.2 s below
        // 50% hp are an unconditional periodic spawn from deploy; a periodic
        // effect cannot be gated on hp.
        addEvolution(159,
            troop(88, "Goblin Giant", 6.0f, Archetype::MeleeBuildingTargeter, 3110, SPEED_MEDIUM, 1.2f, 176, 15, '`')
                .withAttachedSecondaryUnit(goblinGiantSpearGoblinsStats(), true).withSightRange(7.5f),
            troop(88, "Goblin Giant", 6.0f, Archetype::MeleeBuildingTargeter, 3110, SPEED_MEDIUM, 1.2f, 176, 15, '`')
                .withAttachedSecondaryUnit(goblinGiantSpearGoblinsStats(), true).withSightRange(7.5f)
                .withPeriodicEffect(22, std::make_shared<PeriodicSpawnEffect>(goblinDrillGoblinStats())),
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Mega Knight: identical stats. "Mega Uppercut" (hit targets launched 4
        // tiles toward the enemy Crown Tower) is not modelled: there is no
        // "knock the target toward a point" primitive.
        addEvolution(160,
            troop(48, "Mega Knight", 7.0f, Archetype::MeleeSquad, 3993, SPEED_MEDIUM, 1.2f, 268, 17, 'X')
                .withSplash(1.3f).withSpawnEffect(2.2f, 430).withJump(3.5f, 5.0f, 2.0f, 2.2f).withIgnoresRiver(),
            troop(48, "Mega Knight", 7.0f, Archetype::MeleeSquad, 3993, SPEED_MEDIUM, 1.2f, 268, 17, 'X')
                .withSplash(1.3f).withSpawnEffect(2.2f, 430).withJump(3.5f, 5.0f, 2.0f, 2.2f).withIgnoresRiver(),
            1 /* audit 0003: wiki Evolution, level 11: 1 cycle */, 1);

        // Battle Ram: the real card's death-spawned Barbarians are themselves
        // evolved; here they get a flat stat buff (the Evolution machinery is
        // keyed to deck cycling). "Head-First Ram": once the charge connects,
        // every later hit keeps double damage (withStickyCharge). The contact
        // damage and knockback to troops along the way are not modelled.
        // Until it evolves it is the ordinary Battle Ram and breaks on its
        // first hit like card 81; the evolved Ram does NOT break, it keeps
        // swinging until destroyed (UPSTREAM_REQUESTS.md item 34).
        // Both forms carry the base card's stats (item 35).
        addEvolution(161,
            troop(81, "Battle Ram", 4.0f, Archetype::MeleeBuildingTargeter, 967, SPEED_MEDIUM, 0.5f, 286, 14, '^')
                .withDeathEffect(std::make_shared<SpawnOnDeath>(battleRamBarbarianStats()))
                .withCharge(3.0f, 2.0f).withChargeSpeed(2.0f).withDieAfterFirstHit().withSightRange(6.5f),
            troop(81, "Battle Ram", 4.0f, Archetype::MeleeBuildingTargeter, 967, SPEED_MEDIUM, 0.5f, 286, 14, '^')
                .withDeathEffect(std::make_shared<SpawnOnDeath>(battleRamEvolvedBarbarianStats()))
                .withCharge(3.0f, 2.0f).withChargeSpeed(2.0f).withStickyCharge().withSightRange(6.5f),
            2, 1);

        // Royal Hogs: identical stats. "Hog Flight" (spawn flying, then fall
        // for 155% damage on the first attack) is not modelled, and how it
        // would stack with the charge bonus is unsourced.
        addEvolution(162,
            troop(82, "Royal Hogs", 5.0f, Archetype::MeleeBuildingTargeter, 837, SPEED_VERY_FAST, 0.75f, 74, 12, '_')
                .withOffsets({ {-1.0f, -0.3f}, {-0.3f, 0.3f}, {0.3f, -0.3f}, {1.0f, 0.3f} })
                .withCharge(3.0f, 2.0f).withSightRange(9.5f).withIgnoresRiver() /* audit 0003: wiki Royal Hogs, level 11 */,
            troop(82, "Royal Hogs", 5.0f, Archetype::MeleeBuildingTargeter, 837, SPEED_VERY_FAST, 0.75f, 74, 12, '_')
                .withOffsets({ {-1.0f, -0.3f}, {-0.3f, 0.3f}, {0.3f, -0.3f}, {1.0f, 0.3f} })
                .withCharge(3.0f, 2.0f).withSightRange(9.5f).withIgnoresRiver() /* audit 0003: wiki Royal Hogs, level 11 */,
            2, 1);

        // Inferno Dragon ("Damage Charge-up"): identical stats to id 56. Losing
        // or having no target holds the ramp stage for a 9 s grace period, so a
        // new target inherits it (a stun still resets at once); and a fourth
        // stage after 20 s of continuous attacking deals double the max. The
        // sources disagree (49 ticks vs 20 s); the seconds figure is used.
        addEvolution(163,
            troop(56, "Inferno Dragon", 4.0f, Archetype::MeleeSquad, 1295, SPEED_MEDIUM, 3.5f, 422, 4, '4')
                .withFlying().withTargetsAir()
                .withDamageRamp(15, 30, 0.083f, 0.284f) /* audit 0003: wiki Inferno Dragon, level 11 */,
            troop(56, "Inferno Dragon", 4.0f, Archetype::MeleeSquad, 1295, SPEED_MEDIUM, 3.5f, 422, 4, '4')
                .withFlying().withTargetsAir()
                .withDamageRamp(15, 30, 0.083f, 0.284f)
                .withRampStage4(200, 2.0f)
                .withRampGracePeriod(90) /* audit 0003: wiki Inferno Dragon, level 11 */,
            2, 1);

        // --- Evolutions added in patch 0015 (ids 177-179) ---
        // Base stats are the base card's registration verbatim; the ability
        // runs on the self-periodic hook (EvolutionSelfEffects.h).

        // Giant ("Rage Trail", released 2 Nov 2026; wiki Giant/Evolution): 1
        // cycle. At 50% health he starts leaving rage every 1.433 s (14 ticks)
        // lasting 1.5 s, radius 2 tiles growing 0.5 per attack to 3.5. Rage
        // multiplier 1.35, as the Rage spell (id 108).
        addEvolution(177,
            troop(2, "Giant", 5.0f, Archetype::MeleeBuildingTargeter, 3968, SPEED_SLOW, 1.2f, 253, 15, 'G').withSightRange(7.5f),
            troop(2, "Giant", 5.0f, Archetype::MeleeBuildingTargeter, 3968, SPEED_SLOW, 1.2f, 253, 15, 'G').withSightRange(7.5f)
                .withSelfPeriodicEffect(1, 14, std::make_shared<EvoGiantRageTrailEffect>(0.5f, 2.0f, 0.5f, 3.5f, 1.35f, 15)),
            1, 1);

        // Elite Barbarians ("Rage Spear"; wiki Elite Barbarians/Evolution, the
        // official 26 Aug 2026 notes): each barbarian throws a spear at the
        // nearest enemy ground troop 3-4.5 tiles away, 220 damage (284 -> 220
        // on 26 Aug), recharging every 5 s, and enrages himself and allies
        // within 1.5 tiles (assumed; the path toward the target is not
        // modelled) for 2 s (3.5 -> 2.5 s on 26 Aug, 2.5 -> 2 s on 8 Sep 2026,
        // the note that also set the 3-4.5 band; patch 0055). 1 cycle (guides;
        // the wiki gives none). The 6 Oct sight change (4.5 -> 6) is not separate
        // here: he walks to his targets and throws once one is in the band.
        addEvolution(178,
            troop(17, "Elite Barbarians", 6.0f, Archetype::MeleeSquad, 1341, SPEED_FAST, 1.2f, 384, 14, 'e')
            .withSightRange(6.0f)   /* published AngryBarbarian SightRange 6000 (patch 0045) */
                .withOffsets({ {-0.5f, 0.0f}, {0.5f, 0.0f} }),
            troop(17, "Elite Barbarians", 6.0f, Archetype::MeleeSquad, 1341, SPEED_FAST, 1.2f, 384, 14, 'e')
            .withSightRange(6.0f)   /* published AngryBarbarian SightRange 6000 (patch 0045) */
                .withOffsets({ {-0.5f, 0.0f}, {0.5f, 0.0f} })
                .withSelfPeriodicEffect(1, 50, std::make_shared<EvoEliteBarbarianSpearEffect>(3.0f, 4.5f, 220, 1.35f, 20, 1.5f)),
            1, 1);

        // Electro Giant ("Level Damper", released 5 Oct 2026; wiki Electro
        // Giant/Evolution, RoyaleAPI): 1 cycle. Keeps the base shock; every
        // 6 s (first 2.5 s after the deploy) each enemy troop and building
        // within 6 tiles loses one level, permanently and cumulatively, down
        // to level 1. Crown Towers are exempt; no damage.
        addEvolution(179,
            electroGiantShock(troop(84, "Electro Giant", 7.0f, Archetype::MeleeBuildingTargeter, 3952, SPEED_SLOW, 1.2f, 184, 18, '|')
            .withSightRange(7.5f)   /* published ElectroGiant SightRange 7500 (patch 0045) */
                .withSplash(1.5f)),
            electroGiantShock(troop(84, "Electro Giant", 7.0f, Archetype::MeleeBuildingTargeter, 3952, SPEED_SLOW, 1.2f, 184, 18, '|')
            .withSightRange(7.5f)   /* published ElectroGiant SightRange 7500 (patch 0045) */
                .withSplash(1.5f))
                .withSelfPeriodicEffect(25, 60, std::make_shared<LevelDamperEffect>(6.0f)),
            1, 1);

        // === Mirror ===
        // Registered so it can occupy a deck slot. GameManager::playCard
        // substitutes the last card played (cost + 1), so this entry's own
        // cost, flags and footprint are never read at play time.
        add(spell(164, "Mirror", 3.0f, 0.0f, 0, 0, '='));
        // Evolved Mirror (released 9 Nov 2026; wiki Mirror/Evolution): 2
        // cycles. Its evolved play copies the last card as that card's
        // Evolution (base form if it has none), still one level up and at
        // +1 elixir; GameManager::playCard does all of it.
        addEvolution(180, spell(164, "Mirror", 3.0f, 0.0f, 0, 0, '='),
            spell(164, "Mirror", 3.0f, 0.0f, 0, 0, '='), 2, 1);

        // === Spirit Empress ===
        // Registered at the ground form's cost (3.0) for the hand display and
        // placement; playCard always spawns from SpiritEmpressForms.h instead.
        // Not a Champion: it has no activated ability.
        add(troop(165, "Spirit Empress", 3.0f, Archetype::MeleeSquad, 926, 0.85f, 1.2f, 249, 12, '<'));

        // === Heroes ===
        // A Hero gives an existing troop a second, ability-carrying form, using
        // the Champion machinery via isHero. Base stats are copied verbatim
        // from the engine's own base-card registration; only the ability is
        // added.

        // Hero Mini P.E.K.K.A. (base: id 5). "Breakfast Boost": a flat one-time
        // hp and damage boost (HeroMiniPekkaBoostEffect).
        add(troop(170, "Hero Mini P.E.K.K.A.", 4.0f, Archetype::MeleeSquad, 1390, SPEED_FAST, 0.8f, 755, 16, 'M')
            .withHeroAbility(1.0f, 0, std::make_shared<HeroMiniPekkaBoostEffect>(210, 1.15f), 1));

        // Hero Musketeer (base: id 6). "Trusty Turret": a short-range turret
        // with a 10 s lifetime (heroMusketeerTurretStats).
        add(troop(168, "Hero Musketeer", 4.0f, Archetype::RangedSquad, 721, SPEED_MEDIUM, 6.0f, 217, 10, 'U')
            .withTargetsAir().withSightRange(6.0f)
            // Card-stats audit (patch 0003), wiki Musketeer/Hero, level 11: 3
            // elixir, single use per deployment (History 4/8/2026; was a 22 s
            // cooldown), turret placed 3 tiles forward after a 1 s delay with
            // 204 landing damage. The landing radius is not on the wiki (2.0
            // assumed); she does not pause during the delay here.
            .withHeroAbility(3.0f, 0, std::make_shared<SpawnOnAbility>(heroMusketeerTurretStats(),
                3.0f, P0088::turretThrow() ? P0088::TURRET_THROW_TICKS_0093 : 10 /* patch 0093 turretthrow */, 204, 2.0f), 1));

        // Hero Goblins (base: id 4). "Banner Brigade" (1 elixir, one use,
        // within 7 s of the last goblin dying): a fresh squad at the death
        // position. withPostDeathAbility, since there is no alive-path ability.
        // The new squad uses plain Goblins stats, so it cannot chain.
        add(troop(172, "Hero Goblins", 2.0f, Archetype::MeleeSquad, 202, SPEED_VERY_FAST, 0.5f, 125, 11, 'g')
            .withOffsets({ {-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f} })
            .withPostDeathAbility(1.0f, 70, std::make_shared<PeriodicSpawnEffect>(
                troop(-48, "Goblins", 0.0f, Archetype::MeleeSquad, 202, SPEED_VERY_FAST, 0.5f, 125, 11, 'g')
                    .withOffsets({ {-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f} }))));

        // Hero Knight (base: id 0). "Triumphant Taunt" (2 elixir, single use
        // since the 4 Aug 2026 notes; was a 25 s cooldown): a 512 hp shield,
        // and enemies within 7.5 tiles must attack him for 5 s
        // (HeroKnightTauntEffect; wiki Knight/Hero, Triumphant Taunt table).
        // Patch 0018: was an unsourced 880 shield and 6.5 tiles.
        add(troop(166, "Hero Knight", 3.0f, Archetype::MeleeSquad, 1766, SPEED_MEDIUM, 1.2f, 202, 12, 'K')
            .withHeroAbility(2.0f, 0, std::make_shared<HeroKnightTauntEffect>(512, 50, 7.5f), 1));

        // Hero Wizard (base: id 11). "Fiery Flight" (1 elixir, single use
        // since the 4 Aug 2026 notes; was a 20 s cooldown):
        // flies for 5 s, each landed attack pulsing a damaging, pulling tornado
        // on the target (HeroWizardFieryFlightEffect). The 0.5-tile pull
        // approximates the sourced "~50% pull strength".
        add(troop(167, "Hero Wizard", 5.0f, Archetype::RangedSquad, 755, SPEED_MEDIUM, 5.5f, 304, 14, 'W')
            .withTargetsAir().withSplash(1.5f)
            .withHeroAbility(1.0f, 0, std::make_shared<HeroWizardFieryFlightEffect>(50, 4.0f, 20, 0.5f), 1) /* audit 0003: wiki Wizard/Hero, level 11 */);

        // Hero Giant (base: id 2). "Heroic Hurl" (2 elixir, single use since
        // the 4 Aug 2026 notes; was a 14 s cooldown):
        // throws the highest-HP enemy troop within 3.0 tiles (not sourced) to
        // the other lane and stuns it 2 s (HeroGiantHurlEffect).
        add(troop(169, "Hero Giant", 5.0f, Archetype::MeleeBuildingTargeter, 3968, SPEED_SLOW, 1.2f, 253, 15, 'G')
            .withSightRange(7.5f)
            .withHeroAbility(2.0f, 0, std::make_shared<HeroGiantHurlEffect>(3.0f, 20), 1));

        // Hero Mega Minion (base: id 43). "Wounding Warp" (2 elixir, one use,
        // locked for the first 1.5 s): teleports to the lowest-HP enemy
        // anywhere and deals bonus damage (HeroMegaMinionWarpEffect). The bonus
        // damage is not sourced.
        add(troop(173, "Hero Mega Minion", 3.0f, Archetype::MeleeSquad, 837, SPEED_MEDIUM, 1.6f, 312, 15, 'F')
            .withFlying().withTargetsAir()
            .withHeroAbility(2.0f, 0, std::make_shared<HeroMegaMinionWarpEffect>(300), 1)
            .withInitialAbilityCooldown(15));

        // Hero Magic Archer (base: id 63). "Triple Threat" (2 elixir, single
        // use since the 4 Aug 2026 notes; was a 25 s cooldown): dashes back 5 tiles, leaves a decoy, and gains a 7 s
        // multi-shot window (HeroMagicArcherTripleThreatEffect).
        add(troop(171, "Hero Magic Archer", 4.0f, Archetype::RangedSquad, 529, SPEED_MEDIUM, 7.0f, 135, 11, '#')
            .withTargetsAir()
            .withSplash(0.25f).withLineSplash(11.0f).withSightRange(7.5f)
            .withHeroAbility(2.0f, 0, std::make_shared<HeroMagicArcherTripleThreatEffect>(
                5.0f, heroMagicArcherDecoyStats(), 70), 1) /* audit 0003: wiki Magic Archer/Hero, level 11 */);

        // Hero Ice Golem (base: id 40, including the slow on its death
        // explosion). "Snowstorm" (2 elixir, 17 s cooldown): three staggered
        // blasts in a 4-tile radius, the third a 1.5 s freeze, with reduced
        // Crown Tower damage (HeroIceGolemSnowstormEffect). Per-blast damage,
        // knockback and slow are not sourced.
        // Card-stats audit (patch 0003), wiki Ice Golem/Hero, level 11: range
        // Melee: Medium (1.2), 84 damage / death damage, death slow 30% 2.5 s.
        // Snowstorm: 2 elixir, 4-tile radius, 3 blasts of 69, each a 30% slow
        // for 2 s, no pushback (7/4/2026), all three slow and single use
        // (4/8/2026; was a 17 s cooldown), after a 1 s delay.
        add(troop(175, "Hero Ice Golem", 2.0f, Archetype::MeleeBuildingTargeter, 1228, SPEED_SLOW, 0.75f, 84, 25, 'c')
            .withDeathEffect(std::make_shared<AreaDamageOnDeath>(
                2.0f, 84, std::make_shared<FreezeOnHit>(25, 0.70f))).withSightRange(7.0f)
            .withHeroAbility(2.0f, 0, std::make_shared<HeroIceGolemSnowstormEffect>(4.0f, 69, 0.0f, 20, 0.70f, 0,
                true, 10), 1));

        // Hero Barbarian Barrel (base: id 101). The ability lives on the
        // spawned Barbarian (heroBarbarianBarrelBarbarianStats), since the
        // rolling spell never has a turn on which activating anything would
        // mean something. isHero is set directly so validateDeckSlots and
        // seedSlotState treat id 174 as Hero-eligible; it has no runtime effect
        // on the spell. "Rowdy Reroll" (1 elixir, one use): see
        // HeroBarbarianBarrelRerollEffect.
        {
            CardStats heroBarbarianBarrelSpellStats = spell(174, "Hero Barbarian Barrel", 2.0f, 2.5f, 215, 8, '#')
                .withGroundOnly()
                .withOwnSideOnly()
                .withRollingSweep(4.5f, 2.6f, 0.5f, 0.0f)
                .withRollBodyDepth(1.2f) // published projectile_radius_y 600, as The Log
                .withSpellSpawn(std::make_shared<PeriodicSpawnEffect>(heroBarbarianBarrelBarbarianStats())).withCrownTowerDamage(108) /* wiki Barbarian Barrel/Hero gives 232 / CT 116, before the 6 Oct 2026 nerf to 215; CT kept at half (patch 0014) */;
            heroBarbarianBarrelSpellStats.isHero = true;
            add(heroBarbarianBarrelSpellStats);
        }

        // --- Heroes added in patch 0017 (ids 181-188) ---
        // Base stats are the base card's registration verbatim; the ability
        // is single use (HeroAbilityEffects.h). Refunds the game gives when a
        // Hero dies before its ability lands (Ice Wizard, Berserker) are not
        // modelled.

        // Hero Balloon (base: id 45). "Coffin Cadets" (2 elixir; wiki
        // Balloon/Hero): a Skeletrooper drops on the nearest enemy ground unit
        // within 6.5 tiles (else under the Balloon), 263 landing damage (27 to
        // Crown Towers), then fights (heroBalloonSkeletrooperStats). Landing
        // radius 1.5 and a 0.5 s fall are assumed.
        add(troop(181, "Hero Balloon", 5.0f, Archetype::MeleeBuildingTargeter, 1676, SPEED_MEDIUM, 0.1f, 640, 20, 'a')
            .withFlying()
            // Patch 0093 (CR_P0088=balloonfuse): the bomb lands 3.0 s after the death (E24, E25).
            .withDeathEffect(P0088::balloonFuse()
                ? std::shared_ptr<IDeathEffect>(std::make_shared<DelayedAreaDamageOnDeath>(1.5f, 240, P0088::BALLOON_FUSE_TICKS, 0.0f, 181, "Balloon Bomb"))
                : std::shared_ptr<IDeathEffect>(std::make_shared<AreaDamageOnDeath>(1.5f, 240))).withSightRange(7.7f)
            .withHeroAbility(2.0f, 0, std::make_shared<HeroBalloonCadetEffect>(heroBalloonSkeletrooperStats(),
                6.5f, 1.5f, 263, 27.0f / 263.0f, 5), 1));

        // Hero Valkyrie (base: id 10). "Whirlwind" (3 elixir; wiki
        // Valkyrie/Hero): for 3.5 s she spins instead of swinging, 97 damage
        // in 2.5 tiles every 0.25 s (-50% to Crown Towers), takes 15% less
        // damage, and dashes 5.5 tiles (x5.5/3.5 her speed).
        add(troop(182, "Hero Valkyrie", 4.0f, Archetype::MeleeSquad, 1907, SPEED_MEDIUM, 1.2f, 266, 15, 'V')
            .withSplash(2.0f)
            .withHeroAbility(3.0f, 0, std::make_shared<HeroWindowAbilityEffect>(
                HeroAbilityWindow{ 35, false, true, 0.85f, 1.0f, 5.5f / 3.5f, 1.0f, 0 },
                std::make_shared<ValkyrieWhirlwindPulse>(2.5f, 97, 0.5f), 1, 1, -1), 1));

        // Hero Ice Wizard (base: id 34). "Frosty Fella" (2 elixir; guides,
        // released 7 Sep 2026): a Snowman at the nearest enemy troop within
        // his 5.5 range; enemy troops within 2.5 tiles take 46 (6 Oct notes:
        // 89 -> 46) and freeze for 5 s (16 Sep: 7 -> 5 s). The freeze does not
        // end early when the Snowman dies.
        add(troop(183, "Hero Ice Wizard", 3.0f, Archetype::RangedSquad, 689, SPEED_MEDIUM, 5.5f, 90, 17, 'i')
            .withTargetsAir()
            .withOnHit(std::make_shared<FreezeOnHit>(25, 0.65f) /* published: IceWizardSlowDown 2500 ms (was 30 ticks) */)
            .withSplash(1.5f)
            .withHeroAbility(2.0f, 0, std::make_shared<HeroIceWizardSnowmanEffect>(heroIceWizardSnowmanStats(),
                5.5f, 2.5f, 46, 50), 1));

        // Hero Dark Prince (base: id 46). "Destructive Dismount" (3 elixir;
        // wiki Dark Prince/Hero): the Rhino lands under him after 1 s with 307
        // spawn damage (none to Crown Towers; radius 2 assumed) and charges
        // buildings (heroDarkPrinceRhinoStats); he loses his charge.
        add(troop(184, "Hero Dark Prince", 4.0f, Archetype::MeleeSquad, 1200, SPEED_MEDIUM, 1.2f, 266, 14, 'N')
            .withShield(240)
            .withCharge(3.0f, 2.0f)
            .withChargeSpeed(2.0f)
            .withIgnoresRiver().withSplash(1.1f)
            .withHeroAbility(3.0f, 0, std::make_shared<HeroDarkPrinceDismountEffect>(heroDarkPrinceRhinoStats(),
                10, 307, 2.0f), 1));

        // Hero Bowler (base: id 22). "Stone Swish" (2 elixir; wiki
        // Bowler/Hero): rooted for 7.3 s, no normal attack; after a 2.5 s cast
        // three lobs every 1.9 s at the nearest ground enemy within 11.5
        // tiles, 508 damage (254 to Crown Towers). Lob radius 1.8 (his own
        // splash) assumed; the flight time is not modelled.
        add(troop(185, "Hero Bowler", 5.0f, Archetype::RangedSquad, 2081, SPEED_SLOW, 4.0f, 289, 25, 'w')
            .withSplash(1.8f).withLineSplash(11.0f)
            .withHeroAbility(2.0f, 0, std::make_shared<HeroWindowAbilityEffect>(
                HeroAbilityWindow{ 73, true, true, 1.0f, 1.0f, 1.0f, 1.0f, 0 },
                std::make_shared<BowlerLobShot>(11.5f, 1.8f, 508, 0.5f), 25, 19, 3), 1));

        // Hero Electro Wizard (base: id 35). "Surging Strikes" (2 elixir;
        // guides, released 5 Oct 2026): the 2 nearest enemies within his 5
        // range are hit and stunned. Neither the damage nor the stun length is
        // published: his own 115 and 3 s (one guide) assumed. No attack delay
        // after it (19 Oct notes).
        add(troop(186, "Hero Electro Wizard", 4.0f, Archetype::MeleeSquad, 714, SPEED_FAST, 5.0f, 117, 18, 'z')
            .withTargetsAir()
            .withSplitTargets(2)
            .withOnHit(std::make_shared<FreezeOnHit>(5, 0.0f))
            .withSpawnEffect(3.0f, 118, std::make_shared<FreezeOnHit>(5, 0.0f))
            .withHeroAbility(2.0f, 0, std::make_shared<HeroElectroWizardStrikesEffect>(5.0f, 2, 115, 30), 1));

        // Hero Berserker (base: id 51). "Savage Survival" (3 elixir; wiki
        // Berserker/Hero; 26 Aug notes: 4 -> 3.5 s): for 3.5 s, 0.2 s hit
        // speed, Ultra Fast (135/90 = x1.5), cannot drop below 1 hp, -75% to
        // Crown Towers. The wiki's "Bear Damage" (167) is not modelled.
        add(troop(187, "Hero Berserker", 2.0f, Archetype::MeleeSquad, 896, SPEED_FAST, 0.8f, 102, 6, 'v')
            .withHeroAbility(3.0f, 0, std::make_shared<HeroWindowAbilityEffect>(
                HeroAbilityWindow{ 35, false, false, 1.0f, 0.2f / 0.6f, 1.5f, 0.25f, 1 }), 1));

        // Hero Tombstone (base: id 96). The Tomb Queen (5 elixir; wiki
        // Tombstone/Hero, 6 Jul and 4 Aug 2026 notes) rises at the Tombstone
        // (heroTombstoneQueenStats); usable while it stands or within 7 s of
        // its death (assumed, as Hero Goblins), once per deploy either way.
        add(building(188, "Hero Tombstone", 3.0f, 529, '5', 0.0f, 0, 100)
            .withPeriodicEffect(35, std::make_shared<PeriodicSpawnEffect>(skeletonBarrelSkeletonStats()))
            .withDeathEffect(std::make_shared<SpawnOnDeath>(witchSkeletonStats()))
            .withHeroAbility(5.0f, 0, std::make_shared<SpawnOnAbility>(heroTombstoneQueenStats()), 1)
            .withPostDeathAbility(5.0f, 70, std::make_shared<PeriodicSpawnEffect>(heroTombstoneQueenStats())));

    }

public:
    static CardRegistry& getInstance() {
        static CardRegistry instance;
        return instance;
    }

    const CardDefinition* getCard(int id) const {
        auto it = cards.find(id);
        if (it != cards.end()) {
            return &(it->second);
        }
        return nullptr;
    }

    const std::unordered_map<int, CardDefinition>& getAllCards() const {
        return cards;
    }
};

// How many Champions a deck holds. The real game allows at most one; nothing
// here enforces that. For callers that want to check a deck; unused by the
// engine.
inline int countChampions(const std::vector<int>& deck) {
    int count = 0;
    for (int cardId : deck) {
        const CardDefinition* def = CardRegistry::getInstance().getCard(cardId);
        if (def && def->isChampion) count++;
    }
    return count;
}

// As countChampions, for Heroes.
inline int countHeroes(const std::vector<int>& deck) {
    int count = 0;
    for (int cardId : deck) {
        const CardDefinition* def = CardRegistry::getInstance().getCard(cardId);
        if (def && def->isHero) count++;
    }
    return count;
}

// Deck slot legality: slot 0 (Evolution) takes an Evolution or a plain card;
// slot 1 (Heroic) a Champion, a Hero or a plain card; slot 2 (Wild Card) any of
// these; slots 3-7 plain only. Champions and Heroes share slots 1 and 2, as in
// the real game. A real gate: GameManager::reset and setOpponentDeck throw on a
// non-empty result. Returns "" for a legal deck, else the reason.
inline std::string validateDeckSlots(const std::vector<int>& deck) {
    if (deck.size() != 8) {
        return "deck must have exactly 8 cards (got " + std::to_string(deck.size()) + ")";
    }
    for (int i = 0; i < 8; ++i) {
        const CardDefinition* def = CardRegistry::getInstance().getCard(deck[i]);
        if (!def) {
            return "slot " + std::to_string(i) + ": card id " + std::to_string(deck[i]) + " is not a registered card";
        }
        bool specialUnitAllowed = (i == 1 || i == 2); // Heroic / Wild Card: Champion or Hero
        bool evolutionAllowed = (i == 0 || i == 2);   // Evolution slot / Wild Card
        if ((def->isChampion || def->isHero) && !specialUnitAllowed) {
            return "slot " + std::to_string(i) + ": " + def->name +
                " is a Champion/Hero, only allowed in slot 1 (Heroic) or slot 2 (Wild Card)";
        }
        if (def->isEvolution && !evolutionAllowed) {
            return "slot " + std::to_string(i) + ": " + def->name +
                " is an Evolution, only allowed in slot 0 or slot 2 (Wild Card)";
        }
    }
    return "";
}

// The card the screen shows for a play (patch 0014). An Evolution shares its
// base card's name and a Hero is named "Hero <base>"; both fold to the base
// card, since the live client sees only the base card's art. Anything else,
// and a form whose base is not registered, is itself. Training and live both
// record this id in the opponent cycle block.
inline int faceCardIdOf(int cardId) {
    static const std::vector<int> table = [] {
        auto norm = [](const std::string& n) {
            std::string out;
            for (char c : n) {
                if (c == '.' || c == ' ' || c == '-' || c == '\'') continue;
                out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return out;
        };
        const auto& all = CardRegistry::getInstance().getAllCards();
        std::unordered_map<std::string, int> baseByName;
        for (const auto& [id, def] : all) {
            if (!def.isEvolution && !def.isHero) baseByName[norm(def.name)] = id;
        }
        std::vector<int> t(CARD_ID_COUNT);
        for (int i = 0; i < CARD_ID_COUNT; ++i) t[i] = i;
        for (const auto& [id, def] : all) {
            if (id < 0 || id >= CARD_ID_COUNT) continue;
            std::string key = norm(def.name);
            if (def.isHero && key.rfind("hero", 0) == 0) key = key.substr(4);
            else if (!def.isEvolution) continue;
            auto it = baseByName.find(key);
            if (it != baseByName.end()) t[id] = it->second;
        }
        return t;
    }();
    return (cardId >= 0 && cardId < CARD_ID_COUNT) ? table[cardId] : cardId;
}

// The Evolution id of `cardId`'s card (patch 0016, Evolved Mirror): itself
// for an Evolution, the Evolution registered against a base card, else -1
// (Heroes, Champions, cards with no Evolution).
inline int evolutionIdOf(int cardId) {
    static const std::vector<int> table = [] {
        std::vector<int> t(CARD_ID_COUNT, -1);
        for (const auto& [id, def] : CardRegistry::getInstance().getAllCards()) {
            if (id < 0 || id >= CARD_ID_COUNT || !def.isEvolution) continue;
            t[id] = id;
            const int base = faceCardIdOf(id);
            if (base != id) t[base] = id;
        }
        return t;
    }();
    return (cardId >= 0 && cardId < CARD_ID_COUNT) ? table[cardId] : -1;
}
