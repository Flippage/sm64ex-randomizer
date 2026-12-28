"""Plays with the unlimited draw distance and the texture fixes, which the launcher turns on for any run.

Usage: python tests/rando/play_far.py <folder for pictures and saves> [test names]
"""
import concurrent.futures as F
import os, sys, time
import drive, play_basics as P, play_keep as K, play_run as R

BOB, LLL, SSL, SL, TTM, THI, WDW, JRB, CCM, WF, HMC = (9, 1), (22, 7), (8, 8), (10, 10), (36, 12), (13, 13), (11, 11), (12, 3), (5, 4), (24, 2), (7, 6)
FAR = ['--draw-far']
SHOWN = 1  # GRAPH_RENDER_ACTIVE


def with_and_without(play, name, more):
    with F.ThreadPoolExecutor(2) as ex:
        def one(on):
            g = K.start(f'{name}_{on}', on, more=more if on else ())
            try: return play(g)
            finally: g.close()
        return tuple(ex.map(one, (1, 0)))


def far_away(g):
    """How many things farther away than they are usually drawn are shown."""
    size, shown, at0 = g.i['Object.size'], 0, g._addr('gObjectPool')
    for n in range(g.i['pool']):
        at = at0 + n * size
        if g.obj(at, 'activeFlags', 'h') & 1 and g.obj(at, 'oDistanceToMario', 'f') > g.obj(at, 'oDrawingDistance', 'f') > 0:
            shown += g.obj(at, 'header.gfx.node.flags', 'h') & SHOWN
    return shown


def seen_from_afar():
    def play(g):
        K.go(g, 1, *BOB); time.sleep(1); K.settle(g)
        name = 'far' if '--draw-far' in g.p.args else 'near'
        P.pic(g, name)
        rows, waiting = list(g.objects('bhvCoinFormation')), 0
        for o in rows: waiting += g.obj(o, 'oAction', 'i') == 0
        return far_away(g), waiting, len(rows), len(list(g.objects('bhvYellowCoin'))), len(list(g.objects('bhvGoomba')))
    far, near = with_and_without(play, 'afar', FAR)
    P.expect(near[1] > 0, f'without it: {near}')
    P.expect(far[0] > near[0] + 10 and far[1] == 0 and far[2] == near[2] and far[3] > near[3] and far[4] >= near[4], f'{far}, without it {near}')
    return f'from the start of Bob-omb Battlefield, {far[0]} far things and {far[3]} coins are shown, not {near[0]} and {near[3]}'


def same_run():
    """Turned on in the middle of a run: the coins are the same ones, in the same places, and collected ones stay so."""
    def rows(g):
        found = {}
        for o in list(g.objects('bhvCoinFormation')):
            K.settle(g); x, y, z = g.obj(o, 'oPosX', '3f'); g.place(x, y + 900, z); time.sleep(0.25)
            found.update({(c.source, c.slot): (c.pos[0], c.pos[2], c.spent) for c in K.coins(g, 'bhvYellowCoin').values() if c.source})
        return found
    g = K.start('same_run', 2)
    try:
        K.go(g, 1, *BOB)
        coin = min((c for c in K.coins(g, 'bhvYellowCoin').values() if c.source and not c.spent), key=lambda c: c.pos)
        K.grab(g, coin.at); total = K.count(g)
        before = rows(g); total = K.count(g)
        g.wait(lambda: sum(r[3] for r in K.read_progress(g.save)) == total, 8, 'the coins to be saved')
    finally: g.close()
    g = K.start('same_run', 2, code=None, fresh=False, more=FAR)
    try:
        K.go(g, 1, *BOB); time.sleep(0.5)
        now = {(c.source, c.slot): (c.pos[0], c.pos[2], c.spent) for c in K.coins(g, 'bhvYellowCoin').values()}
        P.expect(K.count(g) == total, f'{K.count(g)} coins, not {total}')
        P.expect(now.get((coin.source, coin.slot), (0, 0, 1))[2], 'the collected coin came back')
        # Mario may have started on one, and enemies' coins only exist once they are beaten.
        wrong = {k: (v, now.get(k)) for k, v in before.items() if now.get(k, (0, 0))[:2] != v[:2]}
        P.expect(len(before) >= 20 and len(wrong) <= 1, f'{len(before)} coins, different: {wrong}')
    finally: g.close()
    return f'turned on later, a run has the same {len(before)} coins in the same places, and collected ones stay collected'


def textures():
    parts = {'koopa_shorts_dl': 8, 'burn_smoke_texture_dl': 8, 'gd_red_sparkle_dl_array': 88, 'gd_silver_sparkle_dl_array': 88}
    def play(g): return [g.r(at, 'Q', off) for at, off in parts.items()], [g._addr(n) for n in (
        'koopa_no_shorts_dl', 'burn_smoke_smooth_dl', 'gd_dl_red_sparkle_5', 'gd_dl_silver_sparkle_5')]
    (on, fixed), (off, _) = with_and_without(play, 'textures', ['--texture-fix'])
    P.expect(on == fixed and not set(off) & set(fixed), f'{on}, without it {off}, fixed {fixed}')
    return 'the fixed textures are used only when asked for'


TESTS = [seen_from_afar, same_run, textures]
if __name__ == '__main__':
    os.makedirs(R.OUT, exist_ok=True)
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
