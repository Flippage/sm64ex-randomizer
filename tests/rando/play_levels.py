"""Plays with levels: spots that differ for everyone, room for big levels, and small repairs in some of them.

Usage: python tests/rando/play_levels.py <folder for pictures and saves> [test names]
"""
import concurrent.futures as F, os, sys, time
import play_basics as P, play_extras as X, play_keep as K

WF, HMC, BBH, THI, TTC, RR, COTMC = (24, 2), (7, 6), (4, 5), (13, 13), (14, 14), (15, 15), 28
PLACED = ('bhvYellowCoin', 'bhvRedCoin', 'bhvStar', 'bhvExclamationBox', 'bhvMessagePanel', 'bhvBlueCoinSwitch')


def landing(g):
    return tuple(round(v) for v in g.mario('pos', '3f'))[::2]


def things(g):
    """Where the seed put things."""
    return {(b, g.obj(o, 'randoId', 'I')): tuple(round(v) for v in g.obj(o, 'oPosX', '3f'))[::2]
            for b in PLACED for o in g.objects(b) if g.obj(o, 'randoId', 'I')}


def apart(a, b): return max(abs(p - q) for p, q in zip(a, b)) > 100


def two_players(play):
    """Two games with the same code, at the same time."""
    def one(n):
        g = X.game(f'{play.__name__}{n}', n, X.SKIP_POPUPS, K.RANDOM_STARTS)
        try: return play(g)
        finally: g.close()
    with F.ThreadPoolExecutor(2) as ex: return list(ex.map(one, (0, 1)))


def all_differ(what, mine, friend):
    """As in 1.1.2: the seed doesn't decide these, so nobody gets the same ones."""
    spots = mine + friend
    same = [(a, b) for i, a in enumerate(spots) for b in spots[i + 1:] if not apart(a, b)]
    P.expect(len(same) < 2, f'the same {what} more than once: {mine}, {friend}')  # two can be close by chance


def starts_and_stars():
    def spots(g):
        starts, stars, placed = [], [], []
        for _ in range(3):
            P.enter_act(g, *WF, 1); starts.append(landing(g))
            P.read_messages(g)
            placed.append(things(g))
            king = X.first(g, 'bhvWhompKingBoss')
            close = X.near(g, king)
            g.wait(lambda: (close(), g.obj(king, 'oAction', 'i') == 2)[1], 15, 'the king to fight')
            X.act(g, king, 8)
            star = g.wait(lambda: X.first(g, 'bhvStarSpawnCoordinates'), 10, "the king's star")
            g.wait(lambda: (K.settle(g), g.obj(star, 'oAction', 'i') == 3)[1], 15, 'the star to stop')
            stars.append(tuple(round(v) for v in g.obj(star, 'oPosX', '3f')))
            K.die(g)
        return starts, stars, placed
    (my_starts, my_stars, mine), (their_starts, their_stars, theirs) = two_players(spots)
    for other in mine + theirs:
        moved = [k for k in mine[0].keys() & other.keys() if mine[0][k] != other[k]]
        P.expect(len(mine[0].keys() & other.keys()) > 10 and not moved, f'{len(moved)} things moved with the start: {moved[:3]}')
    all_differ('start', my_starts, their_starts)
    all_differ('star spot', my_stars, their_stars)
    return f"with one seed, {len(mine[0])} things are the same for both, but each player starts at {my_starts} or {their_starts}, and the king's star goes to {my_stars} or {their_stars}"


def island_size():
    def sizes(g):
        found = []
        for _ in range(6):
            g.warp(16, 1, 1); g.wait(lambda: g.level() == 16 and any(g.objects('bhvMario')), 10, 'the castle grounds')
            g.warp(6, 1, 0); g.wait(lambda: g.level() == 6 and any(g.objects('bhvMario')), 10, 'the castle')
            time.sleep(0.3)
            areas, here = g._addr('gAreaData'), g.r('gCurrentArea', 'Q')
            size = (here - areas) // g.r(here, 'b')
            to = []
            for area in (areas + size * i for i in (1, 2, 3)):
                paint = g.r(area, 'Q', g.i['Area.paintingWarpNodes'])
                parts = [g.r(paint, 'BBBB', 4 * i) for i in range(45)] if paint else []
                to += [where for used, level, where, _ in parts if used == 1 and level == THI[0]]
            P.expect(to, 'no painting of Tiny-Huge Island in the castle')
            found.append(to)
        return found
    mine, friend = two_players(sizes)
    P.expect({n for to in mine + friend for n in to} == {1, 2} and mine != friend, f'always the same size: {mine}, {friend}')
    return f'Tiny-Huge Island is entered at either size, whatever the seed: {mine}, {friend}'


def random_moves():
    """Enemies and effects start from different random numbers in each game. The castle's flags show the first ones."""
    def flags(g):
        at = g.i['Object.header.gfx.unk38.animFrame']
        frames = [g.r(o, 'h', at) for o in g.objects('bhvCastleFlagWaving')]
        P.expect(len(frames) == 4, f'{len(frames)} flags')
        return [(f - frames[0]) % 28 for f in frames]
    mine, friend = two_players(flags)
    P.expect(mine != friend, f'the same random moves in both games: {mine}')
    return f'random moves differ from game to game: {mine}, {friend}'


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
            found.append(things(g))
        for speed in range(1, 4):
            off = {k: (v, found[speed][k]) for k, v in found[0].items() if k in found[speed] and found[speed][k] != v}
            P.expect(len(found[0]) > 10 and not off, f'speed {speed}: {len(off)} of {len(found[0])} elsewhere, such as {list(off.items())[:2]}')
    finally: g.close()
    return f'{len(found[0])} things are in the same place at every clock speed'


def cap_cave_start():
    g = X.game('cave', 1, 0, K.RANDOM_STARTS)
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


def row_over_a_pit():
    g = X.game('pits', 0, 0)
    try:
        K.go(g, 1, *RR)
        time.sleep(0.5)
        # With --draw-far every row has its coins already, so a row is moved and told to start again.
        row = X.first(g, 'bhvCoinFormation', lambda o: g.obj(o, 'oAction', 'i') == 0) or X.first(g, 'bhvCoinFormation', lambda o: True)
        home = g.obj(row, 'oPosX', '3f')
        g.set_obj(row, 'oBehParams2ndByte', 'i', 0)

        def new_coins(x, y, z):
            def around(): return {o for o in g.objects('bhvYellowCoin') if g.obj(o, 'parentObj', 'Q') == row}  # other rows can be near
            g.set_obj(row, 'oAction', 'i', 1)
            g.set_obj(row, 'oPosX', '3f', x, y, z)
            # Gone first, as the new ones can get the same places in memory
            for o in around(): g.set_obj(o, 'activeFlags', 'h', 0)
            g.wait(lambda: not around(), 3, 'the old coins to go')
            g.set_obj(row, 'oAction', 'i', 0)
            end = time.time() + 4
            while time.time() < end and g.obj(row, 'oAction', 'i') == 0:
                K.settle(g); g.place(x, y + 1500, z - 1000); time.sleep(0.02)
            P.expect(g.obj(row, 'oAction', 'i') != 0, 'the row never appeared')
            time.sleep(0.15)
            return [round(g.obj(o, 'oPosX', '3f')[1]) for o in around()]

        over_pit = new_coins(4000, 0, 4000)
        P.expect(over_pit == [0] * 5, f'heights of the coins over the pit: {over_pit}')
        P.expect(new_coins(*home), 'no coins over solid ground')
    finally: g.close()
    return 'the coins of a row that are over a deadly drop hang at the height of the row'


def coins_over_a_void():
    """The original removes them. On this seed five are beside the slide of Tall, Tall Mountain."""
    spots = {(-1697, -1424, -3858), (-7576, 1519, 383), (-985, -5051, 1991), (-1150, -3248, -726), (-838, -5514, 4560)}
    def visit(g):
        K.go(g, 1, 36, 12)
        g.change_area(2)
        # The slide's second part has no entrance of its own: Mario slides into it
        g.wait(lambda: (g.place(-3890, -480, -3890), g.r('gCurrAreaIndex', 'h') == 3)[1], 10, 'the rest of the slide'); time.sleep(0.5)
        return {c.pos: c for c in K.coins(g, 'bhvYellowCoin').values() if c.pos in spots}
    g = K.start('void', 1, code='SMR2-18-222580-2')
    try:
        there = visit(g)
        P.expect(there.keys() == spots, f'only {sorted(there)} are there')
        first = there[-1697, -1424, -3858]
        g.place(-1697, -1300, -3858 + 500, -0x8000); time.sleep(0.2); P.pic(g, 'hanging')
        K.grab(g, first.at)
        K.die(g)
        again = visit(g)
        P.expect(again.keys() == spots and [p for p, c in again.items() if c.spent] == [first.pos],
                 f'after dying: {[(p, c.spent) for p, c in again.items()]}')
    finally: g.close()
    return 'coins over a void can be taken, and stay collected after dying there'


TESTS = [starts_and_stars, island_size, random_moves, room_for_levels, clock_speeds, cap_cave_start, one_staircase, row_over_a_pit, coins_over_a_void]
if __name__ == '__main__':
    os.makedirs(P.OUT, exist_ok=True)
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
