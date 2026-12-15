#pragma once
#include "CardEntity.h"
#include "CardLevels.h"
#include "Board.h"
#include "LanePath.h"
#include "OnHitEffect.h"
#include "OnDamageTakenEffect.h"
#include "DeathEffect.h"
#include "PeriodicEffect.h"
#include "AbilityEffect.h"
#include "SelfPeriodicEffect.h"
#include <memory>
#include <limits>
#include <vector>
#include <algorithm>
#include <cmath>

class CombatEntity;

// Declared here, defined after the class, because update() calls them from
// inside the class body. applyAreaBuff returns the entities it buffed.
inline std::vector<std::shared_ptr<CombatEntity>> applyAreaBuff(Board& board, const Vector2D& origin, float radius, int excludeId,
    int team, float multiplier, int durationTicks, int maxTargets);
inline void applyAreaHeal(Board& board, const Vector2D& origin, float radius, int excludeId,
    int team, int amount);
// Declared early for the same reason (Mega Knight's jump in update()).
// hitsAir false: a ground-only attacker's splash skips flying units (the Bomb
// Tower's bombs; Building::performAttack passes its own targetsAir).
inline void applySplashDamage(Board& board, const Vector2D& origin, float radius, int excludeId,
    int attackerId, int attackerTeam, int attackerCardId, int dealt, bool hitsAir = true,
    const std::vector<std::shared_ptr<IOnHitEffect>>* splashOnHit = nullptr);
// Declared early for Evolved Valkyrie's on-hit pull in update().
inline void applyPullNearby(Board& board, const Vector2D& origin, float radius, float distance,
    int excludeId, int attackerTeam);
// Declared early for Hero Knight's taunt (HeroKnightTauntEffect).
inline void applyTauntNearby(Board& board, const Vector2D& origin, float radius, int ticks,
    int taunterId, int taunterTeam);

class CombatEntity : public CardEntity {
protected:
    float attackRange;
    int damage;
    int attackCooldown;
    float currentCooldown;
    std::vector<std::shared_ptr<IOnHitEffect>> onHitEffects;

    // Ramp bookkeeping: the locked target and how many consecutive ticks on it.
    // Tracked for every entity so the logic lives in one place.
    int currentTargetId = -1;
    int ticksOnTarget = 0;
    // Ticks since the last landed hit. Consulted only with rampGracePeriodTicks
    // > 0 (Inferno Dragon Evolution): a lost or switched target then keeps its
    // ramp stage for up to the grace period instead of resetting at once. A
    // stun still resets immediately.
    int ticksSinceLastHit = 0;

    // How many targets this attack landed on, set just before performAttack()
    // so getCurrentDamage() can divide by it.
    int currentHitCount = 1;

    // Ticks since this unit last started an attack; "never" at spawn. Read by
    // the hot periodic interval (Evolved Furnace spawns faster only while
    // attacking). Not ticksSinceLastHit, which also resets on losing a target.
    static constexpr int TICKS_SINCE_ATTACK_NEVER = 1 << 20;
    int ticksSinceAttack = TICKS_SINCE_ATTACK_NEVER;


    // The freezes in force, each running its own duration (see applyFreeze).
    struct FreezeSlot { int ticks = 0; float factor = 1.0f; };
    static constexpr int FREEZE_SLOT_COUNT = 3;
    FreezeSlot freezeSlots[FREEZE_SLOT_COUNT];

public:
    // Freeze lives here, not on Entity: only things that attack or move can be
    // frozen. A stun is factor 0; a slow is 0 < factor < 1 and scales both
    // movement and the attack cooldown.
    //
    // Concurrent freezes are held separately (freezeSlots) and each expires on
    // its own clock; the strongest active one applies. So a slow that lands
    // after an earlier stun has ended is a slow, and a 0.5 s stun during a 3 s
    // slow is 0.5 s of stun and then the rest of the slow (UPSTREAM_REQUESTS.md
    // item 32m: the old single slot kept the strongest factor for the longest
    // duration, and never reset it). freezeTicks and freezeSlow are the view:
    // the longest remaining freeze and the factor in force, recomputed by
    // applyFreeze() and update(). Read them; write through applyFreeze.
    int freezeTicks = 0;
    float freezeSlow = 1.0f;

    // Whether this unit was frozen when the tick began, and at what factor: set
    // at the top of update(), before the freezes tick down, and read by
    // Troop::moveTowards later in the same call, so attacks and movement see
    // the same freeze. Recomputed every update().
    bool frozenThisTick = false;
    float freezeSlowThisTick = 1.0f;

    // Movement-only slow (Poison: enemy troops 15% slower inside it, attack
    // speed untouched). Separate from the freezes, which also slow attacks;
    // Troop::moveTowards applies the stronger of the two.
    int moveSlowTicks = 0;
    float moveSlowFactor = 1.0f;
    float moveSlowThisTick = 1.0f;

    // Ticks left of deploy time (CardStats.h, DEPLOY_TIME_TICKS): on the board,
    // targetable and damageable, but not moving, targeting or attacking.
    //
    // Not freezeTicks: a freeze means "stunned" and resets the ramp and charge,
    // and a new unit has not been stunned. The implicit copy carries it, so
    // snapshots keep the exact remaining deploy time.
    int deployTicksRemaining = 0;
    // Published LoadFirstHit: the unit comes out of its deploy time with a
    // whole hit speed to wait, where every other unit comes out loaded
    // (LoadTimes.h; set by CardFactories).
    bool landsUnloaded = false;
    // First-hit wind-up (LoadTimes.h: hit speed minus the published load
    // time): after a target comes into range, wind up this many ticks before
    // the first hit. 0 = hit at once.
    int loadTicks = 0;
    // The target of the current engagement, -1 for none. An engagement starts
    // when a target comes into range of a unit that had none in range, and
    // only then does the wind-up start. A stun, leaving range or having no
    // target ends it, so the next one winds up again. Going straight from one
    // target in range to another (the first died, or something came closer)
    // does NOT: the unit keeps its hit-speed rhythm, as a Princess Tower keeps
    // shooting every 0.8 s through a Goblin Barrel's three Goblins (live
    // recording runs/live/20261120-185026, patch 0034).
    int windupTargetId = -1;
    float windupRemaining = 0.0f;

    // Damage-over-time mark (Dart Goblin / Firecracker Evolutions; see
    // applyDot, PoisonOnHit). Ticks down independently of freeze and curse.
    int dotDamagePerTick = 0;
    int dotTicksRemaining = 0;
    int dotTickInterval = 0;
    int dotTicksUntilNextDamage = 0;

    // Whether findTarget() may pick a flyer. Only read on `this`, unlike
    // isFlying.
    bool targetsAir = false;
    // The published `TargetOnlyTroops` (patch 0046): see isValidTarget().
    bool targetsTroopsOnly = false;

    // An attached rider (patch 0046, CardStats::secondaryAttached): the id of
    // the unit that carries it, or -1. An id, not a pointer, so a board
    // snapshot needs no remapping (ids survive Board::snapshot). While it
    // rides, update() pins it to the carrier at ridingOffset, it never moves
    // on its own, and nothing can target or damage it.
    int carrierEntityId = -1;
    Vector2D ridingOffset{ 0.0f, 0.0f };
    bool dropsWhenCarrierDies = false;
    bool isRiding() const { return carrierEntityId >= 0; }
    void rideOn(const Entity& carrier, bool dropsOff) {
        carrierEntityId = carrier.id;
        ridingOffset = Vector2D{ position.x - carrier.position.x, position.y - carrier.position.y };
        dropsWhenCarrierDies = dropsOff;
    }

    // Fired once by onDeath() (e.g. Golem spawning Golemites).
    std::shared_ptr<IDeathEffect> deathEffect;

    // Ramping damage (Inferno Tower): the longer the lock on the same target,
    // the more damage: rampStartFraction until rampMidTick, rampMidFraction
    // until rampFullTick, then full. Reset by a target switch, losing the
    // target, or a stun. rampFullTick == 0 disables it.
    int rampMidTick = 0;
    int rampFullTick = 0;
    float rampStartFraction = 1.0f;
    float rampMidFraction = 1.0f;

    // Fourth ramp stage beyond rampFullTick (Inferno Dragon Evolution only). 0
    // disables it.
    int rampStage4Tick = 0;
    float rampStage4Fraction = 1.0f;

    // Grace period before a lost or switched target resets the ramp (see
    // ticksSinceLastHit). 0 resets at once.
    int rampGracePeriodTicks = 0;

    // Split-target attacks (Electro Wizard): hits up to this many of the
    // closest enemies, each for damage / (targets actually hit).
    int maxSplitTargets = 1;
    // Temporary split-target window (Hero Magic Archer's Triple Threat), an
    // approximation of extra arrows via the split machinery.
    // baseMaxSplitTargets is restored when the window closes.
    int temporarySplitTargetsTicksRemaining = 0;
    int baseMaxSplitTargets = 1;

    // Electro Dragon's chain: every chained target takes full damage rather
    // than a share.
    bool splitTargetsFullDamage = false;

    // Splash (Wizard, Bowler, Valkyrie...): every regular attack also hits
    // every other enemy within this radius of the primary target, ground and
    // air alike, regardless of targetsAir. A free function (applySplashDamage)
    // because Projectile needs it too.
    float splashRadius = 0.0f;
    // Card-stats audit (patch 0003): on-hit effects also land on splash
    // victims (Ice Spirit). CardStats::splashAppliesOnHit.
    bool splashAppliesOnHit = false;

    // Shield (Guards, Royal Recruits, Dark Prince, Cannon Cart): a second hp
    // pool that absorbs damage from any source first. Does not regenerate.
    int shieldHp = 0;
    // Timed shield expiry (Hero Knight's taunt: the shield lasts 5 s even if
    // not depleted). 0 leaves shieldHp permanent.
    int shieldExpiresTicksRemaining = 0;

    // Forced retarget (Hero Knight's taunt): while > 0, update() attacks
    // forcedTargetEntityId instead of its normal target (see applyTauntNearby).
    int forcedTargetEntityId = -1;
    int forcedTargetTicksRemaining = 0;

    // Charge (Prince, Battle Ram, Ram Rider, Royal Hogs, Bandit): after moving
    // chargeThreshold tiles without landing a hit, the next attack deals
    // chargeMultiplier x damage, and progress resets either way. 0 disables it.
    float chargeThreshold = 0.0f;
    float chargeMultiplier = 1.0f;
    float chargeProgress = 0.0f;
    // While charging (chargeProgress has reached chargeThreshold), a troop
    // moves at chargeSpeedMultiplier x its speed (Troop::moveTowards).
    float chargeSpeedMultiplier = 1.0f;

    bool isCharging() const { return chargeThreshold > 0.0f && chargeProgress >= chargeThreshold; }

    // A knockback (The Log, Fireball, Giant Snowball, Rocket) stops a charge:
    // the distance run so far is lost and the troop must run chargeThreshold
    // tiles again before its next hit is a charged one. Published for The Log
    // against Prince and Dark Prince; the same rule is applied to every
    // knockback and every charging card. Two exceptions already in the
    // engine are kept: a charge that has stuck (Evolved Battle Ram) stays,
    // and a dash that is past the point of immunity (Bandit) is not stopped
    // by a spell that could not hurt it.
    //
    // A knockback also removes the unit's load (patch 0054): its next hit is a
    // whole hit speed away, as after a hit. RoyaleAPI, "The Secret Stats"
    // (2020), on a Balloon about to drop its first bomb: a Fireball that
    // displaces it removes the load, which restarts the countdown to the full
    // hit time. Applied to every unit an ordinary knockback can move. A unit
    // published with IgnorePushback keeps its load even when a PushbackAll
    // (The Log) moves it: the description covers no such case, and The Log is
    // not known to reset Sparky.
    void onKnockedBack() override {
        if (!pushbackImmune && attackCooldown > 0) currentCooldown = static_cast<float>(attackCooldown);
        if (chargeThreshold <= 0.0f || chargeHasStuck) return;
        if (chargeGrantsInvulnerability && chargeProgress >= chargeThreshold * 0.5f) return;
        chargeProgress = 0.0f;
    }

    // Sticky charge (Evolved Battle Ram): once reached, the charge bonus
    // applies to every hit for the rest of its life. chargeHasStuck is
    // internal.
    bool chargeIsSticky = false;
    bool chargeHasStuck = false;

    // Parry (Ronin): every parryIntervalTicks, the next incoming hit is
    // negated. The real card also reflects damage and parries only ground
    // melee; neither is modelled (takeDamage has no attacker, and there is no
    // melee/ranged distinction). Ready at spawn.
    int parryIntervalTicks = 0;
    int parryTicksUntilReady = 0;

    // Hook (Fisherman): a target beyond attackRange but within hookRange is
    // pulled to just inside melee range. Consumes the cooldown; the damage
    // lands on a later hit.
    float hookRange = 0.0f;

    // Invisibility (Royal Ghost, Suspicious Bush): untargetable except briefly
    // after landing a hit.
    bool startsInvisible = false;
    int revealTicksAfterAttack = 0;
    int visibleTicksRemaining = 0;

    // Published hides_when_not_attacking (Tesla): underground, and not a
    // target, unless it is deploying or has an enemy in sight; it goes back
    // down hideAfterIdleTicks after the last one left. Uses the invisibility
    // state above (CardStats::withHidesWhenIdle sets both).
    bool hidesWhenIdle = false;
    // Patch 0093 (CR_P0088=towerreach): this unit (a Crown Tower) measures
    // acquisition, range and sight in real rows (ArenaLayout::realRow).
    bool realReach = false;
    float ruleDist(const Vector2D& p) const {
        if (realReach) {
            const float dx = p.x - position.x;
            const float dy = ArenaLayout::realRow(p.y) - ArenaLayout::realRow(position.y);
            return std::sqrt(dx * dx + dy * dy);
        }
        return position.distanceTo(p);
    }
    int hideAfterIdleTicks = 0;

    // Periodic effects while alive (Witch, Night Witch, Furnace, huts,
    // Tombstone, Goblin Drill): fires periodicEffect every
    // periodicIntervalTicks. 0 disables it.
    std::shared_ptr<IPeriodicEffect> periodicEffect;
    int periodicIntervalTicks = 0;
    int periodicTicksUntilNext = 0;
    // The self-periodic hook (SelfPeriodicEffect.h, patch 0015): runs after
    // the deploy, first after selfPeriodicTicksUntilNext, then every
    // selfPeriodicIntervalTicks once it fires. selfPeriodicState is the
    // effect's per-body memory (-1 = unset).
    std::shared_ptr<ISelfPeriodicEffect> selfPeriodicEffect;
    int selfPeriodicIntervalTicks = 0;
    int selfPeriodicTicksUntilNext = 0;
    int selfPeriodicState = -1;
    // Fires left before the hook clears itself (-1 = unlimited): a Hero
    // ability that runs a fixed number of pulses or shots (patch 0017).
    int selfPeriodicFiresLeft = -1;
    // The hook belongs to an ability window and ends with it.
    bool selfPeriodicEndsWithWindow = false;
    // A Hero ability's timed window (patch 0017, HeroAbilityEffects.h): while
    // abilityWindowTicksRemaining > 0 the unit may be rooted, hold its normal
    // attack, take less damage, attack and move faster, not drop below
    // windowMinHp, and deal less to Crown Towers. All reset when it ends.
    int abilityWindowTicksRemaining = 0;
    bool windowRooted = false;
    bool windowSuppressAttack = false;
    float windowDamageTakenMultiplier = 1.0f;
    float windowCooldownMultiplier = 1.0f;
    float windowMoveMultiplier = 1.0f;
    float windowCrownTowerMultiplier = 1.0f;
    int windowMinHp = 0;
    // A permanent Crown Tower damage cut on this unit's own hits (Hero
    // Balloon's Skeletrooper: -90%). MeleeTroop::performAttack applies it.
    float crownTowerHitMultiplier = 1.0f;
    // Attacks started, for effects that grow with them (Evolved Giant's rage
    // radius).
    int attacksStarted = 0;
    // hp when it first acted, after level scaling: the ceiling for "at 50%
    // health" checks. 0 until the first update.
    int fullHp = 0;
    // The level this body is at (CardLevels.h). scaleToLevel sets it;
    // loseLevel (Evolved Electro Giant's Level Damper) steps it down.
    int currentLevel = CardLevels::TOURNAMENT_LEVEL;
    // Evolved Furnace: the faster interval used only while attacking (0 = none),
    // and the alternating sideways spawn offset (0 = on the entity).
    int periodicHotIntervalTicks = 0;
    float periodicSideOffset = 0.0f;
    int periodicSpawnCount = 0;

    // Temporary damage buff (Rage, Rune Giant's enchant). Real Rage also speeds
    // movement and attacks; only damage is modelled, since speed lives on
    // Troop.
    float buffDamageMultiplier = 1.0f;
    int buffTicksRemaining = 0;

    // Damage-taken debuff (Mother Witch's curse), applied in takeDamage()
    // before shield and parry.
    float curseDamageTakenMultiplier = 1.0f;
    int curseTicksRemaining = 0;
    // Latch: Mother Witch's hog spawn is armed once (see CursedHogOnHit); the
    // curse's duration still refreshes.
    bool curseDeathSpawnAttached = false;
    // Pancakes this body has eaten (Royal Chef, RoyalChefBuffEffect.h): the
    // Chef prefers troops that have none.
    int royalChefServings = 0;

    // A magazine of shots (Dagger Duchess, patch 0019): magazineSize > 0 holds
    // that many, each attack spends one, and none left means no attack. One
    // comes back every magazineReloadTicks, counted only while the attack
    // cooldown is at 0, so an empty magazine fires every cooldown + reload.
    int magazineSize = 0;
    int magazineReloadTicks = 0;
    int magazineRounds = -1;           // -1: fill to magazineSize on the first update
    int magazineReloadProgress = 0;

    // Ally auras on landed attacks: Rune Giant's every-Nth buff, Battle
    // Healer's heal. Independent opt-ins.
    float auraRadius = 0.0f;
    int auraMaxTargets = 1000000; // everyone in radius unless capped
    int auraEveryNAttacks = 0;
    int attacksSinceAura = 0;
    float auraBuffMultiplier = 1.0f;
    int auraBuffDurationTicks = 0;
    int healAllyAmount = 0;

    // Every Nth landed hit deals burstDamageMultiplier x damage (Dagger
    // Duchess, some Evolutions). currentHitIsBurst is set just before
    // performAttack and read by getCurrentDamage().
    int burstEveryNAttacks = 0;
    float burstDamageMultiplier = 1.0f;
    int attacksSinceBurst = 0;
    bool currentHitIsBurst = false;

    // Fired when this entity actually takes damage; the receiving-end
    // counterpart of onHitEffects.
    std::shared_ptr<IOnDamageTakenEffect> onDamageTakenEffect;

    // Self-heal on landing a hit (Evolved Bats); healOnHitMaxHp is an absolute
    // cap. With a second-pulse delay, the same amount heals again that many
    // ticks later (pendingHealPulseTicks counts it down).
    int healOnHitAmount = 0;
    int healOnHitMaxHp = 0;
    int healOnHitSecondPulseDelayTicks = 0;
    int pendingHealPulseTicks = 0;

    // Self-spawn on landing a hit (Evolved Skeletons); the cap lives in
    // CappedSpawnOnHitEffect.
    std::shared_ptr<IPeriodicEffect> onHitSpawnEffect;

    // Pull nearby enemies on landing a hit (Evolved Valkyrie). Buildings are
    // never moved (pullToward), but onHitPullDamage reaches them, towers
    // included, as sourced.
    float onHitPullRadius = 0.0f;
    float onHitPullDistance = 0.0f;
    int onHitPullDamage = 0;

    // Kamikaze (Wall Breakers, the Spirits): dies after its one hit. A ranged
    // unit dies when the shot is launched, slightly before the real on-arrival
    // timing.
    bool dieAfterFirstHit = false;

    // Dash invulnerability (Bandit). With no separate dash state, immune once
    // past half the charge distance: a longer window than the real ~0.8 s.
    bool chargeGrantsInvulnerability = false;

    // A stun resets, not just slows, the attack cooldown (Sparky restarts her
    // wind-up after a Zap).
    bool resetCooldownOnFreeze = false;

    // Recoil after attacking (Firecracker); see pushAway.
    float recoilDistance = 0.0f;

    // Minimum range / blind spot (Mortar). The real attacker idles against a
    // target inside it; here such a target is simply not valid, so the attacker
    // picks the next legal one.
    float minAttackRange = 0.0f;

    // Sight / aggro range (distinct from attackRange; see findTarget()): how
    // far this unit can detect an enemy to go fight instead of heading for a
    // tower. Sourced per card; 5.5 is the source's standard for cards without
    // their own value. Set per card for buildings too, not derived from
    // attackRange.
    float sightRange = 5.5f;

    // Published sight clip (SightClips.h): the sight disc cut to a box, no
    // further than sightRange - sightClipSide across the arena and sightRange -
    // sightClip along it. 0 = not clipped. Only the building-targeting troops
    // publish one.
    float sightClip = 0.0f;
    float sightClipSide = 0.0f;
    // Tiles a tick of this unit's shot, where it fires one (RangedTroop,
    // RangedBuildingTargeter). From the published speed in ProjectileSpeeds.h;
    // 1.5 is the engine's old constant, kept by units without a row.
    float shotTilesPerTick = 1.5f;
    // Published IgnorePushback (Pushback.h; set by CardFactories).
    bool pushbackImmune = false;
    bool ignoresPushback() const override { return pushbackImmune; }

    // HP-threshold transform (Cannon Cart: at <= 50% hp it grounds itself and
    // self-destructs after a fixed lifespan). The fraction is of
    // transformCheckMaxHp, the spawn hp. Grounding reuses applyFreeze(ticks,
    // 0).
    float transformAtHpFraction = 0.0f;
    int transformCheckMaxHp = 0;
    int transformLifetimeTicks = 0;
    bool transformBecomesStationary = false;
    bool hasTransformed = false;
    int transformTicksRemaining = 0;

    // Transform into a different unit (Goblin Demolisher): an entity's C++ type
    // cannot change in place, so it dies at the threshold and
    // transformDeathEffect spawns the new form.
    bool transformKillsSelf = false;
    // A separate slot from `deathEffect`: a hit that kills outright, skipping
    // the threshold, must not spawn the transformed form.
    std::shared_ptr<IDeathEffect> transformDeathEffect;
    // Patch 0092 (skbarrel / egreflect, default off): pop on reach; Electro Giant reflect.
    bool popsOnReach = false; float reflectRadius = 0.0f; int reflectDamage = 0, reflectTowerDamage = 0, reflectStunTicks = 0;

    // Periodic jump (Mega Knight): a ground target between jumpMinRange and
    // jumpMaxRange is closed on instantly with a boosted, splashing hit.
    float jumpMinRange = 0.0f;
    float jumpMaxRange = 0.0f;
    float jumpDamageMultiplier = 1.0f;
    float jumpSplashRadius = 0.0f;

    // Piercing line (Bowler, Magic Archer): hits everyone within splashRadius
    // (reused as the half-width) of the line from this attacker toward the
    // target, out to lineSplashRange.
    bool lineSplash = false;
    float lineSplashRange = 0.0f;

    // Range falloff (Hunter). Not a sourced mechanic: the real card fires 10
    // randomly spread pellets and no curve is published. A deterministic linear
    // scale approximates "weaker at range", keeping combat reproducible.
    bool rangeFalloff = false;
    float rangeFalloffMinFraction = 1.0f; // damage fraction at max range

    // Bonus damage within a distance band (Archers' Power Shot: +50% at 4-6
    // tiles; Executioner's Axe Smash: +75% at <= 3.5), from lastAttackDistance.
    // rangeBandMaxDist == 0 disables it.
    float rangeBandMinDist = 0.0f;
    float rangeBandMaxDist = 0.0f;
    float rangeBandDamageMultiplier = 1.0f;

    // Distance to the target at the last attack, for getCurrentDamage(), which
    // has no target of its own.
    float lastAttackDistance = 0.0f;

    // A fan of pellets (Hunter). `damage` is one pellet; the shot deals one
    // pellet times the number its target's body intercepts (pelletsOnBody).
    // pelletCount 0 = an ordinary shot.
    int pelletCount = 0;
    float pelletFanDegrees = 0.0f;
    // The target's body at the last attack, as the fan sees it.
    float lastAttackTargetRadius = 0.0f;
    static constexpr float PELLET_RADIUS = 0.07f; // published area_damage_radius 70

    // How many pellets of an evenly spread fan a body intercepts: the angle
    // the body (plus a pellet's own radius) subtends from the shooter, over
    // the angle between two pellets. Continuous and deterministic (the real
    // fan is random); never less than one, never more than the fan holds.
    //
    // PUBLISHED: 10 pellets, each the card's damage. NOT PUBLISHED: the fan
    // angle. MEASURED (live recordings 2026-11-23, matches 4 and 6): one
    // volley at contact takes 45-50 % of a level-11 Hog Rider (1697 hp), nine
    // to ten pellets, which a fan of up to about 55 degrees gives. The share
    // at range is NOT measured.
    static float pelletsOnBody(int count, float fanDegrees, float dist, float bodyRadius) {
        if (count <= 1 || fanDegrees <= 0.0f) return static_cast<float>(std::max(count, 1));
        const float reach = bodyRadius + PELLET_RADIUS;
        if (dist <= reach) return static_cast<float>(count);
        const float spacing = fanDegrees / static_cast<float>(count - 1) * 3.14159265f / 180.0f;
        const float width = 2.0f * std::atan2(reach, dist);
        return std::clamp(width / spacing, 1.0f, static_cast<float>(count));
    }

    // A Crown Tower's body here is 1.5 / 2.0 where the published one is
    // 1.0 / 1.4 (patch 0043), and a shooter stops that much further out; the
    // fan is given the published geometry so that a tower does not catch
    // pellets for being drawn too large.
    static void pelletGeometry(const Entity& target, float centreDist, float& dist, float& radius) {
        radius = effectiveRadiusOf(target);
        dist = centreDist;
        if (target.isTower()) {
            const float published = radius * (2.0f / 3.0f);
            dist = centreDist - (radius - published);
            radius = published;
        }
    }

    // Champion marker. Gates no combat behaviour; lets GameManager find the
    // deployed Champion.
    bool isChampion = false;
    // Hero marker; Champion-slot code checks `isChampion || isHero`, so Heroes
    // share the Champion path.
    bool isHero = false;
    // Elixir charged on each activation, on top of the card's deploy cost. 0
    // with a null abilityEffect means no ability.
    float abilityElixirCost = 0.0f;
    // Cooldown between activations. Starts at 0 (ready once deployed) and
    // resets to abilityCooldownTicks on each activation. Since patch 0080 only
    // Boss Bandit has one (two charges, 3 s apart); every other Champion and
    // Hero has one charge per deployment and no cooldown.
    int abilityCooldownTicks = 0;
    int abilityCooldownRemaining = 0;
    // What the ability does (e.g. MightyMinerEscapeEffect in core/). nullptr
    // makes activateAbility() a no-op.
    std::shared_ptr<IAbilityEffect> abilityEffect;
    // -1 is unlimited; otherwise a hard cap on activations (Boss Bandit: 2).
    int abilityUsesRemaining = -1;
    // The deck card whose slot owns this ability when it is not cardId (Hero
    // Barbarian Barrel's Barbarian: 174). 0 = cardId. See
    // CardStats::abilitySlotCardId and GameManager::trackSlotEntities.
    int abilitySlotCardId = 0;

    // Soul collection (Skeleton King): counts deaths within radius, ally or
    // enemy, via onNearbyDeath, up to maxSouls.
    float soulCollectionRadius = 0.0f;
    int soulCount = 0;
    int maxSouls = 0;

    // Timed invisibility plus attack-speed buff (Archer Queen's Cloaking Cape,
    // Boss Bandit's Getaway Grenade). Their movement-speed change is not
    // modelled.
    int temporaryInvisibilityTicksRemaining = 0;
    float temporaryHitSpeedMultiplier = 1.0f;

    // Self-haste on each landed hit, refreshed while attacking (Evolved
    // Barbarians' Blade Rage: +35% attack speed for 3 s). Separate from the
    // ability haste above, which carries invisibility. Movement speed not
    // modelled.
    int selfHasteDurationTicks = 0;
    float selfHasteCooldownMultiplier = 1.0f;
    int selfHasteTicksRemaining = 0;

    // Temporary flight (Hero Wizard's Fiery Flight): isFlying is read live
    // everywhere, so this timer only reverts it. ignoresRiver is fixed at spawn
    // and not toggled.
    int temporaryFlightTicksRemaining = 0;
    // On-hit tornado pulse during the flight window, centred on the TARGET
    // (unlike Evolved Valkyrie's pull, centred on self).
    int flightPulseTicksRemaining = 0;
    float flightPulseRadius = 0.0f;
    int flightPulseDamage = 0;
    float flightPulsePullDistance = 0.0f;

    // Hit-speed ramp while locked on the same target (Little Prince): the
    // cooldown shrinks, rather than the damage growing. 0 disables it.
    int hitSpeedRampMidTick = 0;
    int hitSpeedRampFullTick = 0;
    float hitSpeedRampMidFraction = 1.0f;
    float hitSpeedRampFullFraction = 1.0f;

    CombatEntity(int id, float x, float y, int hp, int team, char symbol,
        float attackRange, int damage, int attackCooldown)
        : CardEntity(id, x, y, hp, team, symbol),
        attackRange(attackRange), damage(damage),
        attackCooldown(attackCooldown), currentCooldown(0.0f) {}

    bool isTargetable() const override {
        if (isRiding()) return false;
        return (!startsInvisible || visibleTicksRemaining > 0) && temporaryInvisibilityTicksRemaining <= 0;
    }
    // An invisible unit cannot be picked as a target but is still hit by
    // whatever lands on its tile (Entity::takesAreaDamage). A rider is not: it
    // has no body of its own while it is carried.
    bool takesAreaDamage() const override { return !isRiding(); }
    // An underground Tesla is drawn for both players (patch 0086).
    bool isSeenOnBoard() const override {
        if (isTargetable() || (hidesWhenIdle && !isRiding())) return true;
        // Patch 0091 cloakboard / bushboard (P0088.h): the screen shows a
        // cloaked Royal Ghost and the walking Suspicious Bush, so the board
        // planes do too. Only what is drawn changes, not who may target it.
        if (isRiding()) return false;
        if (P0088::cloakBoard() && cardId == P0088::ROYAL_GHOST_CARD_ID) return true;
        if (P0088::bushBoard() && cardId == P0088::SUSPICIOUS_BUSH_CARD_ID) return true;
        return false;
    }

    // Soul collection: any death within radius, ally or enemy.
    void onNearbyDeath(Board&, const Vector2D& deathPosition, int) override {
        if (soulCollectionRadius <= 0.0f || soulCount >= maxSouls) return;
        if (position.distanceTo(deathPosition) <= soulCollectionRadius) {
            soulCount++;
        }
    }

    void endAbilityWindow() {
        abilityWindowTicksRemaining = 0;
        windowRooted = windowSuppressAttack = false;
        windowDamageTakenMultiplier = windowCooldownMultiplier = windowMoveMultiplier = 1.0f;
        windowCrownTowerMultiplier = 1.0f;
        windowMinHp = 0;
        if (selfPeriodicEndsWithWindow) {
            selfPeriodicEffect = nullptr;
            selfPeriodicIntervalTicks = 0;
            selfPeriodicEndsWithWindow = false;
        }
    }
    bool inAbilityWindow() const { return abilityWindowTicksRemaining > 0; }
    // An attack started within the last attack interval (GameManager::cookRoyalChef).
    bool isAttacking() const { return ticksSinceAttack <= attackCooldown; }
    // The multiplier on this unit's hit against `target` for Crown Towers.
    float crownTowerHitFactor(const Entity& target) const {
        if (!target.isTower()) return 1.0f;
        return crownTowerHitMultiplier * (inAbilityWindow() ? windowCrownTowerMultiplier : 1.0f);
    }

    void applyBuff(float multiplier, int ticks) {
        buffDamageMultiplier = multiplier;
        buffTicksRemaining = ticks;
    }

    void applyCurse(float damageTakenMultiplier, int ticks) {
        curseDamageTakenMultiplier = damageTakenMultiplier;
        curseTicksRemaining = ticks;
    }

    // Fires abilityEffect and restarts the cooldown if configured, off cooldown
    // and not exhausted. Elixir is GameManager's concern and must be checked
    // and deducted before calling. Returns whether it fired.
    bool activateAbility(Board& board) {
        if (!abilityEffect || abilityCooldownRemaining > 0) return false;
        if (abilityUsesRemaining == 0) return false; // exhausted
        abilityEffect->apply(board, *this);
        abilityCooldownRemaining = abilityCooldownTicks;
        if (abilityUsesRemaining > 0) abilityUsesRemaining--;
        return true;
    }

    // What every Clone copy shares (the leaf classes' clone()): a fresh id, 1
    // hp, and no claim on a Champion/Hero slot, so a cloned Champion or Hero
    // never gets its ability (GameManager::trackSlotEntities).
    void becomeCloneCopy(int newId) {
        id = newId;
        hp = 1;
        abilitySlotCardId = 0;
    }

    // Deploy delay before the first shot (X-Bow's slow lock-on). Called once
    // after spawn by CardFactories; the one seam onto the protected cooldown.
    void seedCooldown(int ticks) {
        currentCooldown = static_cast<float>(ticks);
    }

    // Parry is checked before shield, so a parried hit costs no shield. The
    // shield absorbs first and only the excess reaches hp.
    void takeDamage(int amount) override {
        if (isRiding()) return; // carried: the carrier's hit points are the card's
        if (chargeGrantsInvulnerability && chargeThreshold > 0.0f
            && chargeProgress >= chargeThreshold * 0.5f) {
            return; // mid-dash: immune
        }
        if (curseTicksRemaining > 0) {
            amount = static_cast<int>(amount * curseDamageTakenMultiplier);
        }
        if (inAbilityWindow() && windowDamageTakenMultiplier != 1.0f) {
            amount = static_cast<int>(amount * windowDamageTakenMultiplier);
        }
        if (parryIntervalTicks > 0 && parryTicksUntilReady <= 0) {
            parryTicksUntilReady = parryIntervalTicks;
            return; // negated
        }
        if (shieldHp > 0) {
            int absorbed = (shieldHp < amount) ? shieldHp : amount;
            shieldHp -= absorbed;
            amount -= absorbed;
        }
        if (amount > 0) {
            Entity::takeDamage(amount);
            if (inAbilityWindow() && windowMinHp > 0 && hp < windowMinHp) hp = windowMinHp;
            if (onDamageTakenEffect) onDamageTakenEffect->apply(*this);
        }
    }

    // The latest application replaces the mark, like applyBuff / applyCurse.
    void applyDot(int damagePerTick, int totalTicks, int tickInterval) {
        dotDamagePerTick = damagePerTick;
        dotTicksRemaining = totalTicks;
        dotTickInterval = tickInterval;
        dotTicksUntilNextDamage = tickInterval;
    }

    // A new freeze never leaves the target better off, and never outlives
    // itself. One of the same strength extends that slot; a different strength
    // takes a slot of its own and runs its own duration. With every slot taken,
    // it displaces the weakest held freeze if it is stronger, else it is
    // dropped (three concurrent strengths are enough for every card).
    void applyFreeze(int ticks, float slowFactor) {
        if (ticks <= 0) return;
        FreezeSlot* slot = nullptr;
        for (auto& s : freezeSlots) {
            if (s.ticks > 0 && s.factor == slowFactor) { slot = &s; break; }
        }
        if (!slot) {
            for (auto& s : freezeSlots) {
                if (s.ticks <= 0) { slot = &s; break; }
            }
        }
        if (!slot) {
            FreezeSlot* weakest = &freezeSlots[0];
            for (auto& s : freezeSlots) {
                if (s.factor > weakest->factor || (s.factor == weakest->factor && s.ticks < weakest->ticks)) weakest = &s;
            }
            if (slowFactor < weakest->factor) {
                slot = weakest;
                slot->ticks = 0;
            }
        }
        if (slot) {
            if (slot->ticks > 0) {
                slot->ticks = std::max(slot->ticks, ticks);
            } else {
                slot->ticks = ticks;
                slot->factor = slowFactor;
            }
            refreshFreezeView();
        }
        // Only a stun or a freeze resets (Sparky); a slow does not.
        if (resetCooldownOnFreeze && slowFactor <= 0.0f) {
            currentCooldown = static_cast<float>(attackCooldown);
        }
    }

    // Movement only; the stronger of two overlapping move-slows applies, and it
    // ends with its own duration.
    void applyMoveSlow(int ticks, float factor) {
        if (ticks <= 0) return;
        if (moveSlowTicks <= 0 || factor < moveSlowFactor) {
            moveSlowFactor = factor;
            moveSlowTicks = ticks;
        } else if (factor == moveSlowFactor) {
            moveSlowTicks = std::max(moveSlowTicks, ticks);
        }
    }

    // freezeTicks / freezeSlow from the slots: the longest remaining freeze and
    // the strongest factor in force (1.0 when nothing is).
    void refreshFreezeView() {
        freezeTicks = 0;
        freezeSlow = 1.0f;
        for (const auto& s : freezeSlots) {
            if (s.ticks <= 0) continue;
            freezeTicks = std::max(freezeTicks, s.ticks);
            freezeSlow = std::min(freezeSlow, s.factor);
        }
    }

    // Composes extra behaviour onto every successful attack.
    void addOnHitEffect(std::shared_ptr<IOnHitEffect> effect) {
        onHitEffects.push_back(std::move(effect));
    }

    void update(Board& board) override {
        // Deploy time: only the decrement happens here. The bail-out is below
        // the status timers, because a deploying unit is inert, not
        // time-stopped: poison, cooldowns and buffs keep ticking.
        const bool deploying = deployTicksRemaining > 0;
        if (deploying) deployTicksRemaining--;

        // An attached rider goes where its carrier goes (patch 0046). When the
        // carrier is gone the rider dies with it, or drops off and carries on
        // as an ordinary unit from where it stood.
        if (isRiding()) {
            const Entity* carrier = nullptr;
            for (const auto& e : board.getEntities()) {
                if (e->id == carrierEntityId) { if (e->isAlive()) carrier = e.get(); break; }
            }
            if (carrier) {
                position = Vector2D{ carrier->position.x + ridingOffset.x, carrier->position.y + ridingOffset.y };
            } else {
                carrierEntityId = -1;
                if (!dropsWhenCarrierDies) { hp = 0; return; }
            }
        }

        // Captured before the decrement, so the last tick of a freeze still
        // counts as frozen, at its own strength, for the ramp reset, the
        // cooldown and movement alike.
        bool wasFrozen = freezeTicks > 0;
        const float slowThisTick = freezeSlow;
        // A true stun (factor 0) acts on nothing this tick: no attack, jump or
        // hook, even with the cooldown already at 0. A slow is also "frozen"
        // here and keeps attacking, only slower.
        const bool stunned = wasFrozen && slowThisTick <= 0.0f;
        // Patch 0088 (CR_P0088=jump): a river jumper that was in the air last
        // tick keeps its target, does not attack and goes on moving; Troop::
        // moveTowards sets the flag again if it is still over the water after
        // this tick's move (crforge: no target selection, no attack while
        // JUMPING). Never set with the switch off.
        const bool jumpLock = jumpingNow && !stunned;
        jumpingNow = false;
        // Published for Troop::moveTowards, which runs after the decrement.
        frozenThisTick = wasFrozen;
        freezeSlowThisTick = slowThisTick;
        moveSlowThisTick = (moveSlowTicks > 0) ? moveSlowFactor : 1.0f;
        if (moveSlowTicks > 0 && --moveSlowTicks == 0) moveSlowFactor = 1.0f;
        ticksSinceLastHit++; // zeroed below when a hit lands
        if (ticksSinceAttack < TICKS_SINCE_ATTACK_NEVER) ticksSinceAttack++; // zeroed when an attack starts

        if (transformAtHpFraction > 0.0f && !hasTransformed && transformCheckMaxHp > 0
            && static_cast<float>(hp) / static_cast<float>(transformCheckMaxHp) <= transformAtHpFraction) {
            hasTransformed = true;
            if (transformKillsSelf) {
                hp = 0;
                if (transformDeathEffect) transformDeathEffect->apply(board, position, team);
                // Dead this tick: skip targeting, movement and attack.
                // cleanDeadEntities fires nothing more, since deathEffect is
                // unset on this card.
                return;
            }
            transformTicksRemaining = transformLifetimeTicks;
            if (transformBecomesStationary) applyFreeze(transformLifetimeTicks, 0.0f);
            if (transformDeathEffect) transformDeathEffect->apply(board, position, team);
        }
        if (hasTransformed && transformLifetimeTicks > 0) {
            transformTicksRemaining--;
            if (transformTicksRemaining <= 0) hp = 0;
        }

        // Magazine reload: counted on ticks the cooldown was already at 0, so
        // it never runs during the attack interval.
        if (magazineSize > 0) {
            if (magazineRounds < 0) magazineRounds = magazineSize;
            if (magazineRounds < magazineSize && currentCooldown <= 0.0f
                && ++magazineReloadProgress >= magazineReloadTicks) {
                magazineRounds++;
                magazineReloadProgress = 0;
            }
        }
        if (wasFrozen) {
            for (auto& s : freezeSlots) {
                if (s.ticks > 0) s.ticks--;
            }
            refreshFreezeView();
            if (currentCooldown > 0.0f) {
                currentCooldown -= slowThisTick;
            }
        } else {
            if (currentCooldown > 0.0f) {
                currentCooldown -= 1.0f;
            }
        }

        // Evolved Bats' second heal pulse, half a second after the hit.
        if (pendingHealPulseTicks > 0 && --pendingHealPulseTicks == 0 && hp > 0 && hp < healOnHitMaxHp) {
            hp = std::min(hp + healOnHitAmount, healOnHitMaxHp);
        }

        if (currentCooldown < 0.0f) currentCooldown = 0.0f;

        if (parryIntervalTicks > 0 && parryTicksUntilReady > 0) parryTicksUntilReady--;
        if (startsInvisible && visibleTicksRemaining > 0) visibleTicksRemaining--;
        // A hiding building is above ground for the whole of its deploy.
        if (hidesWhenIdle && deploying) visibleTicksRemaining = hideAfterIdleTicks;
        if (buffTicksRemaining > 0) buffTicksRemaining--;
        if (curseTicksRemaining > 0) curseTicksRemaining--;
        // The ability's own timer starts when the body has landed (patch
        // 0080): Hero Mega Minion's lockout is counted from there, and no
        // ability can be used during the deploy anyway.
        if (abilityCooldownRemaining > 0 && !deploying) abilityCooldownRemaining--;
        if (temporaryInvisibilityTicksRemaining > 0) temporaryInvisibilityTicksRemaining--;
        if (selfHasteTicksRemaining > 0) selfHasteTicksRemaining--;
        if (temporaryFlightTicksRemaining > 0) {
            temporaryFlightTicksRemaining--;
            if (temporaryFlightTicksRemaining == 0) isFlying = false;
        }
        if (flightPulseTicksRemaining > 0) flightPulseTicksRemaining--;
        if (temporarySplitTargetsTicksRemaining > 0) {
            temporarySplitTargetsTicksRemaining--;
            if (temporarySplitTargetsTicksRemaining == 0) maxSplitTargets = baseMaxSplitTargets;
        }
        if (forcedTargetTicksRemaining > 0) forcedTargetTicksRemaining--;
        if (shieldExpiresTicksRemaining > 0) {
            shieldExpiresTicksRemaining--;
            if (shieldExpiresTicksRemaining == 0) shieldHp = 0;
        }

        // The damage-over-time mark, through takeDamage so shield, parry and
        // curse apply.
        if (dotTicksRemaining > 0) {
            dotTicksRemaining--;
            dotTicksUntilNextDamage--;
            if (dotTicksUntilNextDamage <= 0 && dotDamagePerTick > 0) {
                takeDamage(dotDamagePerTick);
                dotTicksUntilNextDamage = dotTickInterval;
            }
        }

        // Above: bookkeeping that runs while deploying. Below: action, which a
        // deploying unit takes none of.
        if (deploying) {
            // Published LoadFirstHit: the hit speed starts when the deploy
            // time ends (set here, below this tick's cooldown decrement).
            if (deployTicksRemaining == 0 && landsUnloaded) currentCooldown = static_cast<float>(attackCooldown);
            return;
        }

        if (fullHp <= 0) fullHp = hp;
        if (selfPeriodicEffect && selfPeriodicIntervalTicks > 0) {
            if (selfPeriodicTicksUntilNext > 0) selfPeriodicTicksUntilNext--;
            if (selfPeriodicTicksUntilNext <= 0) {
                const bool fired = selfPeriodicEffect->apply(board, *this);
                selfPeriodicTicksUntilNext = fired ? selfPeriodicIntervalTicks : 1;
                if (fired && selfPeriodicFiresLeft > 0 && --selfPeriodicFiresLeft == 0) {
                    selfPeriodicEffect = nullptr;
                    selfPeriodicIntervalTicks = 0;
                }
                if (hp <= 0) return;
            }
        }

        if (periodicIntervalTicks > 0) {
            // Evolved Furnace's Hot Spawning: the fast interval runs only while
            // attacking (an attack started within one attack cycle), and going
            // into combat pulls a long pending timer in to it.
            const bool hot = periodicHotIntervalTicks > 0 && ticksSinceAttack <= attackCooldown;
            if (hot && periodicTicksUntilNext > periodicHotIntervalTicks) {
                periodicTicksUntilNext = periodicHotIntervalTicks;
            }
            periodicTicksUntilNext--;
            if (periodicTicksUntilNext <= 0) {
                if (periodicEffect) periodicEffect->apply(board, periodicSpawnPoint(board), team);
                periodicSpawnCount++;
                periodicTicksUntilNext = hot ? periodicHotIntervalTicks : periodicIntervalTicks;
            }
        }

        // Targeting. A taunt overrides everything. Otherwise the lock is
        // trusted only while the locked target is within attack range; out of
        // range (still approaching, knocked back, pulled away) there is no
        // lock, and findTarget() re-scans every tick for whatever is closest in
        // sight. A stun or a freeze breaks the lock outright; a slow does not
        // (patch 0050).
        std::shared_ptr<Entity> target;
        if (forcedTargetTicksRemaining > 0) {
            for (const auto& e : board.getEntities()) {
                if (e->id == forcedTargetEntityId && e->isAlive() && e->isTargetable()) { target = e; break; }
            }
        }
        if (!target && jumpLock) target = resolveCurrentTarget(board);
        if (!target) {
            target = stunned ? nullptr : resolveCurrentTarget(board);
            if (target && ruleDist(target->position) > effectiveRangeTo(target)) {
                target = nullptr;
            }
            if (!target) {
                target = findTarget(board);
            }
        }

        // A hiding building (Tesla) is up while an enemy it can shoot is in
        // its sight, stunned or not. findTarget also returns the lane
        // objective when nothing is in sight, hence the distance test.
        if (hidesWhenIdle && target
            && ruleDist(target->position) <= effectiveSightTo(target)) {
            visibleTicksRemaining = hideAfterIdleTicks;
        }

        // No target at all cancels a wind-up. A stun does not: it PAUSES the
        // attack (the wind-up is held below, like the cooldown) and the unit
        // carries on where it stopped, on whatever it targets when it resumes.
        // Official, 13 March 2017: "All stun/freeze effects will now pause the
        // target's attack, causing them to retarget when they resume.
        // Exceptions are Sparky, Inferno Tower and Inferno Dragon, which will
        // still be reset by stun/freeze effects." (patch 0050)
        if (!target) windupTargetId = -1;

        if (target) {
            if (stunned) {
                // A stun resets the ramp unconditionally, grace period or
                // not. A slow is not a stun and resets nothing.
                currentTargetId = target->id;
                ticksOnTarget = 0;
                ticksSinceLastHit = 0;
            } else if (target->id != currentTargetId) {
                bool withinGrace = rampGracePeriodTicks > 0 && ticksSinceLastHit < rampGracePeriodTicks;
                currentTargetId = target->id;
                if (!withinGrace) ticksOnTarget = 0;
                // else keep the ramp stage across the switch; this tick neither
                // resets nor increments it.
            } else {
                ticksOnTarget++;
            }

            float dist = ruleDist(target->position);
            float effectiveAttackRange = effectiveRangeTo(target);

            // Patch 0091 bushpop (P0088.h): the Suspicious Bush deals no damage;
            // it dies on the tick it comes into reach (Kamikaze, no wind-up),
            // and its death effect lets the Bush Goblins out.
            if (((P0088::bushPop() && cardId == P0088::SUSPICIOUS_BUSH_CARD_ID)
                 || (popsOnReach && P0088::skBarrel()))
                && dist <= effectiveAttackRange && !jumpLock && !stunned) {
                hp = 0;
                clampPosition(board);
                return;
            }

            if (dist <= effectiveAttackRange && !jumpLock) {
                // First hit: a new engagement winds up for loadTicks first,
                // so the first hit lands loadTicks after coming into range
                // and later hits follow every attackCooldown. A slow slows
                // the wind-up as it slows the cooldown. Only a NEW engagement
                // winds up; a switch between targets in range keeps the rhythm
                // (windupTargetId above).
                bool loading = false;
                if (!stunned && loadTicks > 0) {
                    if (windupTargetId == -1) {
                        windupRemaining = static_cast<float>(loadTicks);
                    }
                    windupTargetId = target->id;
                    if (windupRemaining > 0.0f) {
                        windupRemaining -= wasFrozen ? slowThisTick : 1.0f;
                        if (windupRemaining < 0.0f) windupRemaining = 0.0f;
                        loading = true;
                        // A damage ramp (Inferno) starts at the first hit.
                        ticksOnTarget = 0;
                    }
                }
                // Not while stunned: a stun holds the cooldown still, and a
                // unit that was already ready must not swing through it.
                if (!stunned && !loading && currentCooldown == 0.0f && !windowSuppressAttack
                    && (magazineSize <= 0 || magazineRounds != 0)) {
                    // Effects are applied by performAttack, since when they
                    // fire depends on when the damage lands (at once for a
                    // direct hit, on arrival for a projectile).
                    lastAttackDistance = dist;
                    if (pelletCount > 0) {
                        pelletGeometry(*target, dist, lastAttackDistance, lastAttackTargetRadius);
                    }
                    ticksSinceAttack = 0;
                    attacksStarted++;
                    if (magazineSize > 0 && magazineRounds > 0) magazineRounds--;
                    // Reset here, not on projectile arrival: the only
                    // grace-period card (Inferno Dragon Evolution) attacks
                    // instantly.
                    ticksSinceLastHit = 0;
                    if (burstEveryNAttacks > 0) {
                        attacksSinceBurst++;
                        currentHitIsBurst = (attacksSinceBurst >= burstEveryNAttacks);
                        if (currentHitIsBurst) attacksSinceBurst = 0;
                    } else {
                        currentHitIsBurst = false;
                    }
                    if (maxSplitTargets <= 1) {
                        currentHitCount = 1;
                        performAttack(board, target);
                    } else {
                        auto targets = findSplitTargets(board, maxSplitTargets);
                        currentHitCount = static_cast<int>(targets.size());
                        for (const auto& t : targets) {
                            performAttack(board, t);
                        }
                    }
                    currentCooldown = static_cast<float>(attackCooldown);
                    if (chargeThreshold > 0.0f) {
                        if (chargeIsSticky && chargeProgress >= chargeThreshold) chargeHasStuck = true;
                        if (!chargeHasStuck) chargeProgress = 0.0f;
                    }
                    if (startsInvisible) {
                        visibleTicksRemaining = std::max(visibleTicksRemaining, revealTicksAfterAttack);
                    }
                    // Little Prince's hit-speed ramp; ticksOnTarget already
                    // includes this hit.
                    if (hitSpeedRampFullTick > 0) {
                        float cooldownFraction = (ticksOnTarget >= hitSpeedRampFullTick) ? hitSpeedRampFullFraction
                            : (ticksOnTarget >= hitSpeedRampMidTick) ? hitSpeedRampMidFraction
                            : 1.0f;
                        currentCooldown *= cooldownFraction;
                    }
                    // Temporary ability haste (Cloaking Cape, Getaway Grenade).
                    if (temporaryInvisibilityTicksRemaining > 0) currentCooldown *= temporaryHitSpeedMultiplier;
                    if (inAbilityWindow()) currentCooldown *= windowCooldownMultiplier;
                    // Blade Rage: refresh the window, then haste the cooldown
                    // just set, so continued hits keep the haste alive.
                    if (selfHasteDurationTicks > 0) {
                        selfHasteTicksRemaining = selfHasteDurationTicks;
                        currentCooldown *= selfHasteCooldownMultiplier;
                    }
                    // Ally auras (Rune Giant's buff, Battle Healer's heal).
                    if (healAllyAmount > 0) {
                        applyAreaHeal(board, position, auraRadius, id, team, healAllyAmount);
                    }
                    if (auraEveryNAttacks > 0) {
                        attacksSinceAura++;
                        if (attacksSinceAura >= auraEveryNAttacks) {
                            attacksSinceAura = 0;
                            applyAreaBuff(board, position, auraRadius, id, team,
                                auraBuffMultiplier, auraBuffDurationTicks, auraMaxTargets);
                        }
                    }
                    if (recoilDistance > 0.0f) pushAway(*this, target->position, recoilDistance);
                    // Evolved Bats: heals past starting hp, up to the absolute
                    // healOnHitMaxHp; the second pulse follows in update().
                    if (healOnHitAmount > 0 && hp < healOnHitMaxHp) {
                        hp = std::min(hp + healOnHitAmount, healOnHitMaxHp);
                    }
                    if (healOnHitAmount > 0 && healOnHitSecondPulseDelayTicks > 0) {
                        pendingHealPulseTicks = healOnHitSecondPulseDelayTicks;
                    }
                    // Evolved Skeletons: spawn on hit; the cap is inside
                    // CappedSpawnOnHitEffect.
                    if (onHitSpawnEffect) onHitSpawnEffect->apply(board, position, team);
                    // Whirlwind pull (Evolved Valkyrie): the pull damage
                    // reaches everyone in radius, including this attack's
                    // target and buildings; only the physical pull exempts
                    // buildings.
                    if (onHitPullRadius > 0.0f) {
                        if (onHitPullDamage > 0) {
                            applySplashDamage(board, position, onHitPullRadius, -1, id, team, cardId, onHitPullDamage);
                        }
                        applyPullNearby(board, position, onHitPullRadius, onHitPullDistance, id, team);
                    }
                    // Fiery Flight's tornado, centred on the target and
                    // additive: the primary target is not exempt.
                    if (flightPulseTicksRemaining > 0 && flightPulseRadius > 0.0f) {
                        applySplashDamage(board, target->position, flightPulseRadius, -1, id, team, cardId, flightPulseDamage);
                        applyPullNearby(board, target->position, flightPulseRadius, flightPulsePullDistance, -1, team);
                    }
                    if (dieAfterFirstHit) hp = 0;
                }
            } else if (!stunned && !jumpLock && jumpMaxRange > 0.0f && dist >= jumpMinRange && dist <= jumpMaxRange && currentCooldown == 0.0f) {
                // Jump (Mega Knight): close to just inside attack range and
                // land a boosted, splashing hit at once.
                ticksSinceAttack = 0;
                pullToward(*this, target->position, dist - effectiveAttackRange + 0.1f);
                int jumpDamage = static_cast<int>(getCurrentDamage() * jumpDamageMultiplier);
                target->takeDamage(jumpDamage);
                board.statsEvents.notifyDamageDealt(
                    { id, team, cardId, target->id, target->cardId, target->team, jumpDamage, board.currentTick, target->isTower() });
                applySplashDamage(board, target->position, jumpSplashRadius, target->id, id, team, cardId, jumpDamage);
                currentCooldown = static_cast<float>(attackCooldown);
            } else if (!stunned && !jumpLock && hookRange > 0.0f && dist <= hookRange && currentCooldown == 0.0f) {
                // Hook: pull the target to just inside melee range; the damage
                // lands on a later hit. A no-op on a building.
                pullToward(*target, position, dist - effectiveAttackRange + 0.1f);
                currentCooldown = static_cast<float>(attackCooldown);
            } else {
                windupTargetId = -1; // out of range: the next engagement winds up again
                Vector2D beforeMove = position;
                // Lane-aware approach: a King objective is walked to up this
                // unit's own lane; any other target is its own position
                // (LanePath::approachPoint).
                // Patch 0089 kingpath: a King IN SIGHT from past the river, with
                // no standing tower on the line, is walked to straight
                // (royalesim: the blind walk keeps the lane, a seen King is
                // walked at).
                if (!windowRooted) {
                    const bool straight = P0088::kingPath() && target->isTower() && target->symbol == 'R'
                        && dist <= effectiveSightTo(target)
                        && LanePath::straightToKing(board, team, position, target);
                    moveTowards(board, straight ? target->position : LanePath::approachPoint(board, team, position, target));
                }
                if (chargeThreshold > 0.0f) chargeProgress += beforeMove.distanceTo(position);
            }
        } else if (stunned || rampGracePeriodTicks <= 0 || ticksSinceLastHit >= rampGracePeriodTicks) {
            // No target: reset fully if stunned this tick, with no grace period
            // configured, or once it has run out.
            currentTargetId = -1;
            ticksOnTarget = 0;
            ticksSinceLastHit = 0;
        }
        // else: within the grace period with no target, hold the ramp stage for
        // a new target.

        // Counted down after this update's attack and movement, so a window
        // opened between steps covers exactly its `ticks` updates.
        if (abilityWindowTicksRemaining > 0 && --abilityWindowTicksRemaining == 0) endAbilityWindow();

        clampPosition(board);
    }

    void onDeath(Board& board) override {
        if (deathEffect) deathEffect->apply(board, position, team);
    }

    // The radius an entity occupies for range math; a troop uses its
    // published body (Entity::bodyRadius, BodySizes.h). Public and static
    // because AreaSpell's rolling sweep needs it too.
    static float effectiveRadiusOf(const Entity& e) {
        const float r = e.getCollisionRadius();
        return (r > 0.0f) ? r : e.bodyRadius;
    }

    // Patch 0092 egreflect (default off). A full stop is a stun (factor 0).
    bool stunnedNow() const {
        for (const auto& s : freezeSlots) if (s.ticks > 0 && s.factor <= 0.0f) return true;
        return false;
    }
    // The Electro Giant's reflect: an enemy whose direct hit lands on a
    // reflecting unit while it is within reflectRadius of that unit's centre
    // (plus its own body) takes reflectDamage (reflectTowerDamage if it is a
    // Crown Tower) and a full stop of reflectStunTicks. Not while the
    // reflecting unit is stunned or already dead. Called after the hit.
    static void reflectHit(Board& board, const std::shared_ptr<Entity>& victim, Entity& attacker) {
        if (!P0088::egReflect() || !victim) return;
        auto v = std::dynamic_pointer_cast<CombatEntity>(victim);
        if (!v || v->reflectDamage <= 0 || v->hp <= 0 || v->stunnedNow()) return;
        if (!attacker.isAlive() || attacker.team == v->team) return;
        if (v->position.distanceTo(attacker.position) > v->reflectRadius + effectiveRadiusOf(attacker)) return;
        const int dmg = attacker.isTower() ? v->reflectTowerDamage : v->reflectDamage;
        attacker.takeDamage(dmg);
        board.statsEvents.notifyDamageDealt(
            { v->id, v->team, v->cardId, attacker.id, attacker.cardId, attacker.team, dmg, board.currentTick, attacker.isTower() });
        if (auto* ce = dynamic_cast<CombatEntity*>(&attacker)) ce->applyFreeze(v->reflectStunTicks, 0.0f);
    }

protected:
    // Entity-typed: targeting needs no CombatEntity surface; applyOnHitEffects
    // narrows where needed.
    bool isValidTarget(const std::shared_ptr<Entity>& entity) const {
        return entity && entity->team != this->team && entity->isAlive() && entity->isTargetable()
            && entity->id != this->id && (!entity->isFlying || targetsAir)
            && !(targetsTroopsOnly && (entity->isBuilding() || entity->isTower()))
            && (minAttackRange <= 0.0f || position.distanceTo(entity->position) >= minAttackRange);
    }

    float ownEffectiveRadius() const { return effectiveRadiusOf(*this); }

    // Where the next periodic spawn lands: on this entity, or periodicSideOffset
    // to one side, alternating left then right (Evolved Furnace). Left is -x for
    // team 0, which faces +y, and +x for team 1. Kept on the board.
    Vector2D periodicSpawnPoint(const Board& board) const {
        if (periodicSideOffset <= 0.0f) return position;
        const float facing = (team == 0) ? 1.0f : -1.0f;
        const float side = (periodicSpawnCount % 2 == 0) ? -1.0f : 1.0f; // left first
        Vector2D p = position;
        p.x += side * facing * periodicSideOffset;
        const float maxX = static_cast<float>(board.getWidth() - 1);
        p.x = std::max(0.0f, std::min(p.x, maxX));
        return p;
    }

    float effectiveRangeTo(const std::shared_ptr<Entity>& target) const {
        return attackRange + ownEffectiveRadius() + effectiveRadiusOf(*target);
    }

    // Sight to `target`; see effectiveSightWith.
    float effectiveSightTo(const std::shared_ptr<Entity>& target) const {
        return effectiveSightWith(ownEffectiveRadius(), *target);
    }

    // Sight is measured the way attack range is (effectiveRangeTo): body to
    // body, so the centre distance a unit sees at is its catalogued sight plus
    // both radii. The published tables only make sense that way: Musketeer
    // 6000 / 6000, Wizard and Cannon 5500 / 5500 give sight equal to range, and
    // a unit can hit exactly what it can see. Measured centre to centre (as
    // here before patch 0044, with a floor at attack reach to stop ranged units
    // idling) a melee troop saw 0.8 tiles less than the game's: an Ice Golem
    // or Knight dropped in the middle, 5.5 tiles to the side and a few ahead,
    // did not pull a lane push the way it does in play.
    //
    // A unit whose raw sight is below its raw range (none in the catalogue;
    // test_combat_entity.cpp builds one) stays blind past its sight.
    //
    // Takes the attacker's radius as a parameter so findTarget computes it
    // once. Compare with the CENTRE distance.
    float effectiveSightWith(float myRadius, const Entity& target) const {
        return sightRange + myRadius + effectiveRadiusOf(target);
    }

    // The published sight clip (SightClips.h), body to body like the sight
    // itself. Only the SIDEWAYS cut is applied. Patch 0042 also cut the sight
    // along the arena at sightRange - sightClip; 84 recorded pulls (patch
    // 0086) do not support that: three Hog Riders leaving the bridge with a
    // centre building 7.9-8.0 tiles away and the tower 7.6 away ran straight
    // on (the along cut hides the tower from them), and an Ice Golem was
    // pulled by a Tesla beyond the cut. What the published SightClip field
    // means is therefore NOT known; `sightClip` is still loaded and reported.
    bool withinSightClip(float myRadius, const Entity& target) const {
        if (sightClipSide <= 0.0f) return true;
        const float r = myRadius + effectiveRadiusOf(target);
        return std::fabs(target.position.x - position.x) - r <= sightRange - sightClipSide;
    }

    // Re-validates the locked target by id rather than re-scanning for the
    // closest. nullptr if there is no lock or the target is no longer legal.
    std::shared_ptr<Entity> resolveCurrentTarget(Board& board) const {
        if (currentTargetId < 0) return nullptr;
        for (const auto& entity : board.getEntities()) {
            if (entity->id == currentTargetId) {
                return isValidTarget(entity) ? entity : nullptr;
            }
        }
        return nullptr;
    }

    // The closest valid enemy in sight, towers competing on equal terms; with
    // nothing in sight, this unit's lane objective. With update()'s "lock only
    // within attack range" rule this is the real game's model: locked on once
    // fighting, re-evaluating while chasing, heading for its lane's tower when
    // blind.
    virtual std::shared_ptr<Entity> findTarget(Board& board) const {
        std::shared_ptr<Entity> closestInSight = nullptr;
        float minSightDistance = std::numeric_limits<float>::max();
        std::shared_ptr<Entity> closestTower = nullptr;
        float minTowerDistance = std::numeric_limits<float>::max();

        const float myRadius = ownEffectiveRadius();   // loop invariant
        for (const auto& entity : board.getEntities()) {
            if (!isValidTarget(entity)) continue;
            float dist = ruleDist(entity->position);
            if (entity->isTower() && dist < minTowerDistance) {
                minTowerDistance = dist;
                closestTower = entity;
            }
            // The tower tracking above serves only the fallback. Ranked by
            // footprint distance (Entity::getTargetingRadius); the sight gate
            // is body to body (effectiveSightWith).
            const float rank = dist - entity->getTargetingRadius();
            if (dist <= effectiveSightWith(myRadius, *entity) && withinSightClip(myRadius, *entity)
                && rank < minSightDistance) {
                minSightDistance = rank;
                closestInSight = entity;
            }
        }
        if (closestInSight) return closestInSight;

        // Blind: walk this unit's own lane objective, not the nearest tower
        // (LanePath.h). Falls back to the nearest tower when the lane objective
        // is not a legal target for this attacker (a Mortar's blind spot,
        // air/ground).
        auto laneTarget = LanePath::laneObjective(board, team, position);
        if (laneTarget && isValidTarget(laneTarget)) return laneTarget;
        return closestTower;
    }

    // For maxSplitTargets > 1 (Electro Wizard): the N closest valid targets.
    std::vector<std::shared_ptr<Entity>> findSplitTargets(Board& board, int maxCount) const {
        std::vector<std::shared_ptr<Entity>> candidates;
        for (const auto& entity : board.getEntities()) {
            if (isValidTarget(entity)) {
                candidates.push_back(entity);
            }
        }
        std::sort(candidates.begin(), candidates.end(),
            [this](const std::shared_ptr<Entity>& a, const std::shared_ptr<Entity>& b) {
                return position.distanceTo(a->position) < position.distanceTo(b->position);
            });
        if (static_cast<int>(candidates.size()) > maxCount) candidates.resize(maxCount);
        return candidates;
    }

// Read-only views of protected combat stats, for the observation encoder's
// attribute channels.
public:
    float getAttackRange() const { return attackRange; }
    int getAttackCooldown() const { return attackCooldown; }

    // Ticks engaged with the current target, for the deepCopy divergence tests
    // (perception/UPSTREAM_REQUESTS.md item 17). Its only other proxy,
    // getDamagePerTick(), collapses it into ramp buckets, so a within-bucket
    // desync would be invisible.
    int getTicksOnTarget() const { return ticksOnTarget; }
    // The locked target's id (-1 for none) and the ticks left before the next
    // attack may start, for ClashEnv::getUnits (read-only forensics).
    int getCurrentTargetId() const { return currentTargetId; }
    float getCurrentCooldown() const { return currentCooldown; }

    // Damage per tick, the comparable quantity, including ramp, charge and buff
    // state.
    float getDamagePerTick() const {
        int cooldown = attackCooldown > 0 ? attackCooldown : 1;
        return static_cast<float>(getCurrentDamage()) / static_cast<float>(cooldown);
    }

    // Card level (CardLevels.h, Board::commitPendingEntities). hp, damage and
    // the flat secondary hits scale; multipliers and timings do not. Effect
    // objects (on-hit, death, ability) keep their level-11 damage.
    void scaleToLevel(int level) override {
        if (CardLevels::isValid(level)) currentLevel = level;
        hp = CardLevels::scale(hp, level);
        damage = CardLevels::scale(damage, level);
        shieldHp = CardLevels::scale(shieldHp, level);
        onHitPullDamage = CardLevels::scale(onHitPullDamage, level);
        flightPulseDamage = CardLevels::scale(flightPulseDamage, level);
        healOnHitMaxHp = CardLevels::scale(healOnHitMaxHp, level);
        transformCheckMaxHp = CardLevels::scale(transformCheckMaxHp, level);
    }

    // One level down (Evolved Electro Giant's Level Damper, patch 0015): hp,
    // damage and shield shrink by one step of CardLevels::MULTIPLIER_PERCENT
    // (about 9%), never below level 1 or 1 hp. Returns false at level 1.
    virtual bool loseLevel() {
        if (currentLevel <= CardLevels::MIN_LEVEL) return false;
        const double f = static_cast<double>(CardLevels::MULTIPLIER_PERCENT[currentLevel - 2])
                       / CardLevels::MULTIPLIER_PERCENT[currentLevel - 1];
        auto down = [f](int v) { return v > 0 ? std::max(1, static_cast<int>(std::lround(v * f))) : v; };
        currentLevel--;
        hp = down(hp);
        fullHp = down(fullHp);
        damage = down(damage);
        shieldHp = shieldHp > 0 ? static_cast<int>(std::lround(shieldHp * f)) : shieldHp;
        return true;
    }

    // One level up (Royal Chef's pancake, patch 0019): the inverse of
    // loseLevel. The pancake goes past the level cap; beyond MAX_LEVEL each
    // step repeats the table's last ratio (409 / 372, about +10%), an
    // extrapolation since the table stops at 16.
    virtual void gainLevel() {
        const int at = std::max(currentLevel, CardLevels::MIN_LEVEL);
        const int i = std::min(at, CardLevels::MAX_LEVEL - 1);
        const double f = static_cast<double>(CardLevels::MULTIPLIER_PERCENT[i])
                       / CardLevels::MULTIPLIER_PERCENT[i - 1];
        auto up = [f](int v) { return v > 0 ? static_cast<int>(std::lround(v * f)) : v; };
        currentLevel = at + 1;
        hp = up(hp);
        fullHp = up(fullHp);
        damage = up(damage);
        shieldHp = up(shieldHp);
    }

protected:

    int getCurrentDamage() const {
        int base = damage;
        if (rampFullTick > 0) {
            float fraction = (rampStage4Tick > 0 && ticksOnTarget >= rampStage4Tick) ? rampStage4Fraction
                : (ticksOnTarget >= rampFullTick) ? 1.0f
                : (ticksOnTarget >= rampMidTick) ? rampMidFraction
                : rampStartFraction;
            base = static_cast<int>(damage * fraction);
        }
        if (chargeThreshold > 0.0f && (chargeProgress >= chargeThreshold || chargeHasStuck)) {
            base = static_cast<int>(base * chargeMultiplier);
        }
        if (buffTicksRemaining > 0) {
            base = static_cast<int>(base * buffDamageMultiplier);
        }
        if (pelletCount > 0) {
            base = static_cast<int>(std::lround(
                base * pelletsOnBody(pelletCount, pelletFanDegrees, lastAttackDistance, lastAttackTargetRadius)));
        }
        if (rangeFalloff && attackRange > 0.0f) {
            float distFraction = std::min(lastAttackDistance / attackRange, 1.0f);
            float rangeFactor = 1.0f - (1.0f - rangeFalloffMinFraction) * distFraction;
            base = static_cast<int>(base * rangeFactor);
        }
        if (rangeBandMaxDist > 0.0f && lastAttackDistance >= rangeBandMinDist && lastAttackDistance <= rangeBandMaxDist) {
            base = static_cast<int>(base * rangeBandDamageMultiplier);
        }
        if (currentHitIsBurst) {
            base = static_cast<int>(base * burstDamageMultiplier);
        }
        return (currentHitCount > 1 && !splitTargetsFullDamage) ? base / currentHitCount : base;
    }

    virtual void performAttack(Board& board, std::shared_ptr<Entity> target) = 0;

    // Called by direct-damage performAttack overrides as the damage lands;
    // ranged attacks hand onHitEffects to the Projectile instead. On-hit
    // effects apply only to a CombatEntity.
    void applyOnHitEffects(const std::shared_ptr<Entity>& target) const {
        if (onHitEffects.empty()) return;
        auto combatTarget = std::dynamic_pointer_cast<CombatEntity>(target);
        if (!combatTarget) return; // nothing to apply on-hit effects to
        for (const auto& effect : onHitEffects) {
            effect->apply(combatTarget);
        }
    }

    virtual void moveTowards(Board& board, const Vector2D& dest) {
        // Default: stationary.
        (void)board;
        (void)dest;
    }
};

// Splash: `dealt` to every other valid enemy within `radius` of `origin`, each
// with its own DamageDealtEvent. A free function because Projectile, not a
// CombatEntity, needs it too. No-op for radius <= 0.
inline void applySplashDamage(Board& board, const Vector2D& origin, float radius, int excludeId,
        int attackerId, int attackerTeam, int attackerCardId, int dealt, bool hitsAir,
        const std::vector<std::shared_ptr<IOnHitEffect>>* splashOnHit) {
    if (radius <= 0.0f) return;
    for (const auto& entity : board.getEntities()) {
        if (entity->id == excludeId) continue; // already hit as the primary target
        if (entity->team == attackerTeam || !entity->isAlive() || !entity->takesAreaDamage()) continue;
        if (!hitsAir && (entity->isFlying || entity->jumpingNow)) continue; // jumpingNow: patch 0088
        // Patch 0093 (CR_P0088=areasize): to the body's surface (E22: Sparky's
        // 1.8 splash on a King 3.17 away).
        const float reach = radius + (P0088::areaSize() ? CombatEntity::effectiveRadiusOf(*entity) : 0.0f);
        if (origin.distanceTo(entity->position) > reach) continue;
        entity->takeDamage(dealt);
        board.statsEvents.notifyDamageDealt(
            { attackerId, attackerTeam, attackerCardId, entity->id, entity->cardId, entity->team, dealt, board.currentTick, entity->isTower() });
        // Card-stats audit (patch 0003): Ice Spirit's freeze lands on
        // everything its splash hits, not just the primary target.
        if (splashOnHit && !splashOnHit->empty()) {
            if (auto c = std::dynamic_pointer_cast<CombatEntity>(entity)) {
                for (const auto& e : *splashOnHit) e->apply(c);
            }
        }
    }
}

// On-hit area pull (Evolved Valkyrie's Whirlwind Axe) toward `origin`.
// Buildings are never moved (pullToward). No-op for radius or distance <= 0.
inline void applyPullNearby(Board& board, const Vector2D& origin, float radius, float distance,
        int excludeId, int attackerTeam) {
    if (radius <= 0.0f || distance <= 0.0f) return;
    for (const auto& entity : board.getEntities()) {
        if (entity->id == excludeId) continue;
        if (entity->team == attackerTeam || !entity->isAlive() || !entity->takesAreaDamage()) continue;
        if (origin.distanceTo(entity->position) > radius) continue;
        pullToward(*entity, origin, distance);
    }
}

// Taunt (Hero Knight): forces every valid enemy within `radius` onto
// `taunterId` for `ticks`. No-op for radius or ticks <= 0.
inline void applyTauntNearby(Board& board, const Vector2D& origin, float radius, int ticks,
        int taunterId, int taunterTeam) {
    if (radius <= 0.0f || ticks <= 0) return;
    for (const auto& entity : board.getEntities()) {
        if (entity->team == taunterTeam || !entity->isAlive() || !entity->isTargetable()) continue;
        if (origin.distanceTo(entity->position) > radius) continue;
        if (auto ce = std::dynamic_pointer_cast<CombatEntity>(entity)) {
            ce->forcedTargetEntityId = taunterId;
            ce->forcedTargetTicksRemaining = ticks;
        }
    }
}

// Piercing line (Bowler, Magic Archer): `dealt` to every valid enemy within
// `halfWidth` of the segment from `origin` (where the attacker fired) toward
// `aimPoint`, out to `range`. No-op for range or halfWidth <= 0.
inline void applyLineSplashDamage(Board& board, const Vector2D& origin, const Vector2D& aimPoint,
        float range, float halfWidth, int excludeId, int attackerId, int attackerTeam, int attackerCardId, int dealt) {
    if (range <= 0.0f || halfWidth <= 0.0f) return;
    float dx = aimPoint.x - origin.x;
    float dy = aimPoint.y - origin.y;
    float lineLen = std::sqrt(dx * dx + dy * dy);
    if (lineLen <= 0.01f) return; // no direction
    float ux = dx / lineLen, uy = dy / lineLen; // unit direction, origin -> aimPoint

    for (const auto& entity : board.getEntities()) {
        if (entity->id == excludeId) continue; // already hit as the primary target
        if (entity->team == attackerTeam || !entity->isAlive() || !entity->takesAreaDamage()) continue;

        // Project onto the line, clamped to [0, range], then take the
        // perpendicular distance.
        float proj = (entity->position.x - origin.x) * ux + (entity->position.y - origin.y) * uy;
        if (proj < 0.0f) proj = 0.0f;
        if (proj > range) proj = range;
        float closestX = origin.x + ux * proj;
        float closestY = origin.y + uy * proj;
        float ddx = entity->position.x - closestX;
        float ddy = entity->position.y - closestY;
        if (std::sqrt(ddx * ddx + ddy * ddy) > halfWidth) continue;

        entity->takeDamage(dealt);
        board.statsEvents.notifyDamageDealt(
            { attackerId, attackerTeam, attackerCardId, entity->id, entity->cardId, entity->team, dealt, board.currentTick, entity->isTower() });
    }
}

// Damage buff on up to maxTargets of the closest same-team entities within
// radius (Rune Giant's enchant, Lumberjack's potion, Rage), excluding the
// source. No-op for radius or maxTargets <= 0.
inline std::vector<std::shared_ptr<CombatEntity>> applyAreaBuff(Board& board, const Vector2D& origin, float radius, int excludeId,
        int team, float multiplier, int durationTicks, int maxTargets) {
    if (radius <= 0.0f || maxTargets <= 0) return {};
    std::vector<std::shared_ptr<CombatEntity>> candidates;
    for (const auto& entity : board.getEntities()) {
        if (entity->id == excludeId) continue;
        if (entity->team != team || !entity->isAlive()) continue;
        if (origin.distanceTo(entity->position) > radius) continue;
        if (auto combatEntity = std::dynamic_pointer_cast<CombatEntity>(entity)) {
            candidates.push_back(combatEntity);
        }
    }
    std::sort(candidates.begin(), candidates.end(),
        [&origin](const std::shared_ptr<CombatEntity>& a, const std::shared_ptr<CombatEntity>& b) {
            return origin.distanceTo(a->position) < origin.distanceTo(b->position);
        });
    if (static_cast<int>(candidates.size()) > maxTargets) candidates.resize(maxTargets);
    for (const auto& c : candidates) c->applyBuff(multiplier, durationTicks);
    return candidates;
}

// Heal every same-team entity within radius by `amount` (Battle Healer),
// excluding the source. There is no generic max hp to cap against, so it can
// overheal. No-op for radius or amount <= 0.
inline void applyAreaHeal(Board& board, const Vector2D& origin, float radius, int excludeId,
        int team, int amount) {
    if (radius <= 0.0f || amount <= 0) return;
    for (const auto& entity : board.getEntities()) {
        if (entity->id == excludeId) continue;
        if (entity->team != team || !entity->isAlive()) continue;
        if (origin.distanceTo(entity->position) > radius) continue;
        entity->hp += amount;
    }
}
