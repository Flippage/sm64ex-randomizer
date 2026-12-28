"""Plays with levels: starting spots that change, room for big levels, and small repairs in some of them.

Usage: python tests/rando/play_levels.py <folder for pictures and saves> [test names]
"""
import os, sys, time
import play_basics as P, play_extras as X, play_keep as K, play_run as R

WF, HMC, BBH, THI, TTC, RR, COTMC = (24, 2), (7, 6), (4, 5), (13, 13), (14, 14), (15, 15), 28
PLACED = ('bhvYellowCoin', 'bhvRedCoin', 'bhvStar', 'bhvExclamationBox', 'bhvMessagePanel', 'bhvBlueCoinSwitch')


def landing(g):
    return tuple(round(v) for v in g.mario('pos', '3f'))[::2]


def visits(g): return R.run(g.save, 1)['visits']


def starts_change():
    def spots(n):
        g = K.start(f'starts{n}', n)
        try:
            P.expect(visits(g) == '', f'the castle counts as {visits(g)}')
            found = []
            for _ in range(3):
                P.enter_act(g, *WF, 1); found.append(landing(g)); K.die(g)
            P.expect(visits(g) == '24:3', f'visits: {visits(g)}')
            if n == 0:
                P.enter_act(g, *THI, 1); time.sleep(1); g.change_area(2)
                P.expect(visits(g) == '13:1,24:3', f'going to another part of the level: {visits(g)}')
            return found
        finally: g.close()
    mine, friend = spots(0), spots(1)
    apart = lambda a, b: abs(a[0] - b[0]) + abs(a[1] - b[1])
    P.expect(all(apart(a, b) > 100 for a, b in zip(mine, mine[1:])), f'the same spot again: {mine}')
    P.expect(all(apart(a, b) < 60 for a, b in zip(mine, friend)), f'a friend starts elsewhere: {mine}, {friend}')
    return f'each visit starts somewhere else, the same for a friend: {mine}'


def room_for_levels():
    g = X.game('room', 2, 0)
    try:
        used = {}
        for level in (HMC, BBH, TTC, RR):
            P.enter_act(g, *level, 1); time.sleep(1)
            for _ in range(20):
                now = g.r('gSurfacesAllocated', 'i'), g.r('gSurfaceNodesAllocated', 'i')
                used[level[0]] = tuple(map(max, now, used.get(level[0], (0, 0)))); time.sleep(0.05)
        room = g.r('gSurfacePoolSize', 'i'), g.r('gSurfaceNodePoolSize', 'i')
        P.expect(all(s < room[0] * 0.8 and n < room[1] * 0.8 for s, n in used.values()), f'room for {room}, used {used}')
        # And when it does run out, the game goes on without the rest.
        g.w('gSurfacePoolSize', 'i', used[24][0] if 24 in used else 1500); g.w('gSurfaceNodePoolSize', 'i', 3000)
        for level in (HMC, TTC):
            P.enter_act(g, *level, 1); time.sleep(3)
            P.expect(g.r('gSurfacesAllocated', 'i') <= 1500 and g.r('gSurfaceNodesAllocated', 'i') <= 3000, 'went past the end')
    finally: g.close()
    return f'surfaces and nodes used: {used} of {room}'


def clock_speeds():
    g = K.start('clock', 0)
    try:
        found = []
        for speed in range(4):
            P.enter_act(g, *WF, 1)
            g.w('gTTCSpeedSetting', 'h', speed)
            P.enter_act(g, *TTC, 1)
            P.expect(g.r('gTTCSpeedSetting', 'h') == speed, 'the clock was changed')
            found.append({(b, g.obj(o, 'randoId', 'I')): tuple(round(v) for v in g.obj(o, 'oPosX', '3f'))[::2]
                          for b in PLACED for o in g.objects(b) if g.obj(o, 'randoId', 'I')})
        for speed in range(1, 4):
            off = {k: (v, found[speed][k]) for k, v in found[0].items() if k in found[speed] and found[speed][k] != v}
            P.expect(len(found[0]) > 10 and not off, f'speed {speed}: {len(off)} of {len(found[0])} elsewhere, such as {list(off.items())[:2]}')
    finally: g.close()
    return f'{len(found[0])} things are in the same place at every clock speed'


def cap_cave_start():
    g = K.start('cave', 1)
    try:
        found = []
        for _ in range(3):
            g.warp(COTMC); g.wait(lambda: g.level() == COTMC and any(g.objects('bhvMario')), 15, 'the Metal Cap cave')
            time.sleep(1); found.append(landing(g)); K.die(g)
        P.expect(len(set(found)) == 3, f'the same spot again: {found}')
    finally: g.close()
    return f'the Metal Cap cave starts at {found}'


def one_staircase():
    g = X.game('stairs', 2, X.SKIP_STAR_SPAWN)
    try:
        K.go(g, 1, *BBH)
        P.expect(len(list(g.objects('bhvHiddenStaircaseStep'))) == 3, 'the stairs are missing')
        boo = X.first(g, 'bhvGhostHuntBigBoo') or X.first(g, 'bhvMerryGoRoundBigBoo') or X.first(g, 'bhvBalconyBigBoo')
        P.expect(boo, 'no big boo')
        g.set_obj(boo, 'oBehParams2ndByte', 'i', 0)
        g.set_obj(boo, 'oAction', 'i', 4)
        end = time.time() + 6
        while time.time() < end and boo in list(g.objects('bhvGhostHuntBigBoo')):
            K.settle(g); x, y, z = g.obj(boo, 'oPosX', '3f'); g.place(x + 200, y + 100, z + 200); time.sleep(0.05)
        P.expect(boo not in list(g.objects('bhvGhostHuntBigBoo')), 'the boo is still there')
        P.expect(not list(g.objects('bhvBooBossSpawnedBridge')), 'a second staircase rose')
    finally: g.close()
    return "beating the boss doesn't bring a second staircase"


def no_coins_over_pits():
    g = X.game('pits', 0, 0)
    try:
        K.go(g, 1, *RR)
        time.sleep(0.5)
        row = X.first(g, 'bhvCoinFormation', lambda o: g.obj(o, 'oAction', 'i') == 0)
        def around(x, z): return [o for o in g.objects('bhvYellowCoin') if abs(g.obj(o, 'oPosX', '3f')[0] - x) < 900 and abs(g.obj(o, 'oPosX', '3f')[2] - z) < 900]
        P.expect(not around(4000, 4000), 'coins there before')
        g.set_obj(row, 'oBehParams2ndByte', 'i', 0)
        g.set_obj(row, 'oPosX', '3f', 4000, 0, 4000)
        end = time.time() + 4
        while time.time() < end and g.obj(row, 'oAction', 'i') == 0:
            K.settle(g); g.place(4000, 1500, 3000); time.sleep(0.02)
        P.expect(g.obj(row, 'oAction', 'i') == 1, 'the row never appeared')
        time.sleep(0.15)
        P.expect(not around(4000, 4000), f'{len(around(4000, 4000))} coins over the pit')
    finally: g.close()
    return 'rows of coins leave out the ones over a deadly drop'


TESTS = [starts_change, room_for_levels, clock_speeds, cap_cave_start, one_staircase, no_coins_over_pits]
if __name__ == '__main__':
    os.makedirs(R.OUT, exist_ok=True)
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
