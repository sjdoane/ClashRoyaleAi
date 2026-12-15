"""Defensive mistakes the live game punishes and the simulator did not: patch 0092
(switches `egreflect`, `eqbuilding`, `skbarrel`, `kingback`; all default off, exact names).

Sources (cited in runs/sim_0092/REPORT.md of the outer repository):

* egreflect: royalesim / published ElectroGiant `reflect_damage` 192 (Crown Tower 97,
  -50 %), `reflect_radius` 2000, ZapFreeze 500 ms on each attacker that hits him within
  that radius. The engine had a periodic 2.5-tile area stun every 5 s instead (patch
  0048 "NOT modelled"). Live: runs/live/20261127-115232 match 14, own left Princess
  Tower lost 2,875 in 8 s to an Electro Giant + Sparky push; the replay lost 159.
* eqbuilding: Earthquake building damage 287 a wave at level 11 (published
  `buildingDamagePercent`; troops 84). The engine dealt 84 to everything.
* skbarrel: published SkeletonBarrel: `kamikaze` on reaching its target, a container
  (`DeathSpawnProjectile`) that falls for 0.6 s and deals 163 in 2.0 tiles with
  knockback, then 7 Skeletons in a ring; the Evolution drops its container once at
  75 % HP as well (192). The engine flew at the tower until shot down and left 2
  Skeletons. Live match 16 (22-27 s): real 1,541, replay 162; with the switch 1,378.
* kingback: a ground unit walking out from behind its own King Tower (the one obstacle
  with the board edge behind it) slid along the 2.0 body in the wrong direction and
  stood still for the rest of the match (x 7.506, y 33.0). With the switch the slide
  follows the unit's heading, against the King Tower only.

The switches are read once per process from CR_P0088, so every case runs in its own
subprocess.  Run from the build folder:

    cd build/gen2_m/engine && nice -n 10 ../../../.venv/bin/python -m pytest \
        python_ai/tests/test_sim_real_0092.py -q
"""
import json
import os
import subprocess
import sys

ENGINE = os.environ.get("CR_ENGINE_UNDER_TEST") or \
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BASE = ("tornado,jump,log,turret,king,speed,bankrows,stomp,jumpcol,pocketcells,kingpath,"
        "jumpedge,walklegs,hogspeed,cloakboard,bushboard,bushpop,evogb,ghostsplash,ghostcloak")
NEW = ("egreflect", "eqbuilding", "skbarrel", "kingback")
DECK0 = [15, 6, 25, 7, 33, 72, 40, 24]          # Hog 2.6
EG, SKB, EQ, CANNON, SKEL = 84, 89, 103, 25, -11


def _env(E, deck1):
    env = E.ClashRoyaleEnv(list(DECK0), list(deck1), 3600)
    env.seed(1)
    for _ in range(3):
        env.step_self_play(4, 0, 0, 4, 0, 0, 10)
    return env


def _is_left_princess0(u):
    return u["tower"] and u["team"] == 0 and abs(u["x"] - 3.0) < 0.1 and abs(u["y"] - 6.0) < 0.1


def _eg(E):
    """a team-1 Electro Giant walks at our left Princess Tower (3, 6); 200 ticks of
    tower hits by team 1 and the ticks the tower is stunned."""
    env = _env(E, [EG, 0, 1, 10, 3, 29, 2, 24])
    env.set_tower_hit_log(True)
    t0 = env.get_current_tick()
    env.inject(EG, 3.0, 12.0, 1)
    frozen = []
    for k in range(200):
        env.step_self_play(4, 0, 0, 4, 0, 0, 1)
        tw = [u for u in env.get_units() if _is_left_princess0(u)]
        if tw and tw[0]["freeze_ticks"] > 0:
            frozen.append(k)
    hits = [[h[0] - t0, h[2], h[6]] for h in env.get_tower_hits() if h[1] == 1]
    return {"hits": hits, "frozen": frozen}


def _eq(E):
    """an Earthquake by team 1 on a settled team-0 Cannon at (9, 10); its HP per tick."""
    env = _env(E, [EQ, 0, 1, 10, 3, 29, 2, 24])
    before = {u["id"] for u in env.get_units()}
    env.inject(CANNON, 9.0, 10.0, 0, -1.0, 0)
    for _ in range(12):
        env.step_self_play(4, 0, 0, 4, 0, 0, 1)
    cid = next(u["id"] for u in env.get_units() if u["id"] not in before)
    env.inject(EQ, 9.0, 10.0, 1)
    hp = []
    for _ in range(50):
        env.step_self_play(4, 0, 0, 4, 0, 0, 1)
        u = [u for u in env.get_units() if u["id"] == cid]
        hp.append(u[0]["hp"] if u else None)
    return {"hp": hp}


def _skb(E):
    """a team-1 Skeleton Barrel flies at our left Princess Tower; per tick the team-1
    bodies, and every team-1 hit on a tower."""
    env = _env(E, [SKB, 0, 1, 10, 3, 29, 2, 24])
    env.set_tower_hit_log(True)
    t0 = env.get_current_tick()
    before = {u["id"] for u in env.get_units()}
    env.inject(SKB, 3.0, 14.0, 1)
    rows = []
    for _ in range(120):
        env.step_self_play(4, 0, 0, 4, 0, 0, 1)
        rows.append([u["card_id"] for u in env.get_units() if u["id"] not in before and u["team"] == 1])
    hits = [[h[0] - t0, h[2], h[6]] for h in env.get_tower_hits() if h[1] == 1]
    return {"rows": rows, "hits": hits}


def _kb(E):
    """a team-1 Electro Giant dropped behind its own King Tower (7.5, 33); its position
    every tick for 6 s."""
    env = E.ClashRoyaleEnv(list(DECK0), list(DECK0), 3600)
    env.inject(EG, 7.5, 33.0, 1)
    tr = []
    for _ in range(60):
        env.step_self_play(4, 0, 0, 4, 0, 0, 1)
        u = [u for u in env.get_units() if not u["tower"] and u["team"] == 1][0]
        tr.append([u["x"], u["y"]])
    return {"track": tr}


def _child(name):
    sys.path.insert(0, ENGINE)
    import python_ai  # noqa: F401
    import clash_royale_env as E
    out = {"active": {k: v for k, v in E.p0088_active().items() if k in NEW}}
    out.update({"eg": _eg, "eq": _eq, "skb": _skb, "kb": _kb}.get(name, lambda E: {})(E))
    return out


_CACHE = {}


def run(switches, name):
    key = (switches, name)
    if key not in _CACHE:
        env = dict(os.environ, CR_P0088=switches, CR_POCKET_TABLE="verified", PYTHONDONTWRITEBYTECODE="1")
        r = subprocess.run([sys.executable, os.path.abspath(__file__), name], env=env,
                           capture_output=True, text=True, check=True)
        _CACHE[key] = json.loads(r.stdout.strip().splitlines()[-1])
    return _CACHE[key]


def sw(*extra):
    return ",".join((BASE,) + extra)


# ---------------------------------------------------------------- switches

def test_switches_are_exact_names_and_default_off():
    assert run(sw(), "none")["active"] == {k: False for k in NEW}
    assert run(sw("all"), "none")["active"] == {k: False for k in NEW}
    assert run(sw(*NEW), "none")["active"] == {k: True for k in NEW}


# ---------------------------------------------------------------- egreflect

def test_electro_giant_reflects_97_on_a_tower_and_stuns_it():
    on = run(sw("egreflect"), "eg")
    refl = [h for h in on["hits"] if h[1] == EG and h[2] == 97]
    assert len(refl) >= 8, on["hits"]                   # one per tower arrow that hits him
    assert len(on["frozen"]) >= 20, on["frozen"]        # 0.5 s a reflect
    gaps = sorted({b[0] - a[0] for a, b in zip(refl, refl[1:])})
    assert gaps[0] >= 8, gaps                           # not faster than the tower fires


def test_egreflect_off_keeps_the_gen2_l_electro_giant():
    off = run(sw(), "eg")
    assert not [h for h in off["hits"] if h[2] == 97], off["hits"]
    assert off["frozen"] == [], off["frozen"]
    assert {h[2] for h in off["hits"] if h[1] == EG} == {184}


# ---------------------------------------------------------------- eqbuilding

def _waves(hp):
    seq = [h for h in hp if h is not None]
    return [a - b for a, b in zip(seq, seq[1:]) if a - b > 50]


def test_earthquake_deals_287_a_wave_to_a_building_and_kills_a_cannon():
    on = run(sw("eqbuilding"), "eq")
    assert _waves(on["hp"])[:2] == [287, 287], on["hp"]
    assert None in on["hp"], on["hp"]                   # the Cannon is dead after the third wave


def test_eqbuilding_off_keeps_84_a_wave():
    off = run(sw(), "eq")
    assert _waves(off["hp"])[:3] == [84, 84, 84], off["hp"]
    assert None not in off["hp"], off["hp"]


# ---------------------------------------------------------------- skbarrel

def _first(rows, pred):
    return next((k for k, r in enumerate(rows) if pred(r)), None)


def test_skeleton_barrel_pops_and_drops_163_then_seven_skeletons():
    on = run(sw("skbarrel"), "skb")
    gone = _first(on["rows"], lambda r: SKB not in r)
    box = [h for h in on["hits"] if h[1] == SKB]
    assert box and box[0][2] == 163, on["hits"]
    assert box[0][0] - (gone + 1) == 6, (gone, box)     # the container falls 0.6 s
    skel = _first(on["rows"], lambda r: SKEL in r)
    assert on["rows"][skel].count(SKEL) == 7, on["rows"][skel]


def test_skbarrel_pops_no_later_than_it_was_shot_down():
    on, off = run(sw("skbarrel"), "skb"), run(sw(), "skb")
    assert _first(on["rows"], lambda r: SKB not in r) < _first(off["rows"], lambda r: SKB not in r)


def test_skbarrel_off_keeps_two_skeletons_and_no_container():
    off = run(sw(), "skb")
    skel = _first(off["rows"], lambda r: SKEL in r)
    assert off["rows"][skel].count(SKEL) == 2, off["rows"][skel]
    assert not [h for h in off["hits"] if h[2] == 163], off["hits"]


# ---------------------------------------------------------------- kingback

def test_unit_behind_its_king_tower_walks_round_it():
    on = run(sw("kingback"), "kb")["track"]
    x, y = on[-1]
    assert y < 29.5 and x < 6.5, on[-1]                 # round the King's left side


def test_kingback_off_keeps_the_trap():
    off = run(sw(), "kb")["track"]
    assert all(abs(p[1] - 33.0) < 0.01 for p in off[20:]), off[20:]
    assert abs(off[-1][0] - 7.506) < 0.01, off[-1]


if __name__ == "__main__":
    print(json.dumps(_child(sys.argv[1])))
