"""Patch 0093 switches (default off, exact names; "all" does not enable them).
Evidence: runs/sim_0093/REPORT.md of the outer repository (46 live windows replayed exactly,
runs/exact_1128). Probed here on single injected units: logreal, towerreach, areasize,
balloonfuse. jumpbridge and evobarrage are judged on the replayed windows (E14; E03, E44)
only: an injected Hog on the deck takes the Log either way, and inject does not fire the
evolved Cannon's deploy barrage.

Each case runs in its own subprocess (CR_P0088 is read once per process). Run:

    cd build/gen2_n/engine && nice -n 10 ../../../.venv/bin/python -m pytest \
        python_ai/tests/test_sim_real_0093.py -q
"""
import json
import os
import subprocess
import sys

ENGINE = os.environ.get("CR_ENGINE_UNDER_TEST") or \
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BASE = ("tornado,jump,log,turret,king,speed,bankrows,stomp,jumpcol,pocketcells,kingpath,"
        "jumpedge,walklegs,hogspeed,cloakboard,bushboard,bushpop,evogb,ghostsplash,ghostcloak,"
        "egreflect,eqbuilding,skbarrel,kingback")
DECK0 = [15, 6, 25, 7, 33, 72, 40, 24]
DECK1 = [45, 14, 106, 60, 61, 93, 24, 4]


def _env(E):
    env = E.ClashRoyaleEnv(list(DECK0), list(DECK1), 3600)
    env.seed(1)
    for _ in range(3):
        env.step_self_play(4, 0, 0, 4, 0, 0, 10)
    return env


def _run(env, n):
    for _ in range(n):
        env.step_self_play(4, 0, 0, 4, 0, 0, 1)


def _towers(env):
    return {f"{u['team']},{round(u['x'])},{round(u['y'])}": u["hp"] for u in env.get_units() if u["tower"]}


def log_chip(E):
    """our Log cast at the left bridge mouth (3, 15): damage on the enemy left Princess (3, 27)"""
    env = _env(E); a = _towers(env); env.inject(33, 3.0, 15.0, 0); _run(env, 60)
    return a["1,3,27"] - _towers(env)["1,3,27"]


def first_arrow(E):
    """enemy Hog injected at (3, 20): ticks until our left Princess first hits it"""
    env = _env(E); env.inject(15, 3.0, 20.0, 1, -1.0, 0); hp0 = None
    for k in range(60):
        _run(env, 1)
        hs = [u["hp"] for u in env.get_units() if u["card_id"] == 15 and u["team"] == 1]
        if hp0 is None:
            hp0 = hs[0]
        if hs and hs[0] < hp0:
            return k
    return -1


def golem_blast(E):
    """an enemy Ice Golem with 50 hp at (3, 10) walks into our left Princess and dies there"""
    env = _env(E); a = _towers(env); env.inject(40, 3.0, 10.0, 1, 50.0, 0); _run(env, 80)
    return a["0,3,6"] - _towers(env)["0,3,6"]


def balloon_bomb(E):
    """an enemy Balloon with 30 hp beside our left Princess: (tick, amount) of its tower hits"""
    env = _env(E); env.set_tower_hit_log(True); env.inject(45, 3.0, 8.6, 1, 30.0, 0); _run(env, 80)
    return [[h[0], h[6]] for h in env.get_tower_hits() if h[1] == 1]


def _probe(name, extra):
    env = dict(os.environ, CR_P0088=BASE + extra, PYTHONDONTWRITEBYTECODE="1")
    r = subprocess.run([sys.executable, os.path.abspath(__file__), name], env=env,
                       capture_output=True, text=True, cwd=ENGINE)
    assert r.returncode == 0, r.stderr[-2000:]
    return json.loads(r.stdout.strip().splitlines()[-1])


def test_new_switches_are_exact_names_and_off_with_all():
    p = os.path.join(ENGINE, "include", "core", "P0088.h")
    src = open(p).read()
    for s in ("logreal", "towerreach", "areasize", "balloonfuse", "jumpbridge", "evobarrage"):
        assert f'onExact("{s}")' in src
    assert _probe("log_chip", ",all") == _probe("log_chip", "")


def test_logreal_log_from_the_bridge_chips_the_princess_for_35():
    assert _probe("log_chip", "") == 0
    assert _probe("log_chip", ",logreal") == 35


def test_towerreach_first_arrow_comes_sooner_across_the_river():
    off, on = _probe("first_arrow", ""), _probe("first_arrow", ",towerreach")
    assert off == 28 and 0 < on < off


def test_areasize_ice_golem_death_blast_reaches_the_tower():
    assert _probe("golem_blast", "") == 0
    assert _probe("golem_blast", ",areasize") == 84


def test_balloonfuse_bomb_lands_3_s_later_for_240():
    off = _probe("balloon_bomb", "")
    on = _probe("balloon_bomb", ",balloonfuse")
    assert [h for h in off if h[1] == 240] == []
    late = [h for h in on if h[1] == 240]
    assert len(late) == 1 and late[0][0] > on[0][0]
    assert on[0] == off[0]


if __name__ == "__main__":
    sys.path.insert(0, os.path.join(ENGINE, "python_ai"))
    import clash_royale_env as E
    print(json.dumps(globals()[sys.argv[1]](E)))
