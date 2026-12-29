"""Goes through every level and checks that everything there is drawn with a real model.

A model number that points at freed memory shows as garbage, or freezes and crashes the game.
Usage: python tests/rando/play_models.py <folder for pictures and saves> [test names]
"""
import sys, time
import play_basics as P, play_keep as K, check_models

SHADOW, SL, SL_COURSE = 0x28, 10, 10
# level: course, or None for a level without a star screen
TOURS = ({9: 1, 24: 2, 12: 3, 5: 4, 6: None, 17: None, 30: None, 27: None},
         {4: 5, 7: 6, 22: 7, 8: 8, 16: None, 19: None, 33: None, 28: None, 29: None},
         {23: 9, 10: 10, 11: 11, 36: 12, 13: 13, 14: 14, 15: 15, 21: None, 34: None, 18: None, 20: None, 31: None})
NAMES = ('bhvMoneybagHidden', 'bhvMoneybagHiddenRando')


def broken(g):
    """The objects whose model isn't a whole one: its first node must be its own only sibling."""
    pool, size, bad, seen = g._addr('gObjectPool'), g.i['Object.size'], {}, 0
    for i in range(g.i['pool']):
        o = pool + i * size
        if not g.obj(o, 'activeFlags', 'h') & 1: continue
        model = g.r(o + 40, 'Q')  # GraphNodeObject.sharedChild
        if not model: continue
        seen += 1
        before, after = g.r(model + 8, '2Q')
        if (before != model or after != model) and g.r(o + 40, 'Q') == model: bad[i] = (hex(model), hex(before), hex(after))
    P.expect(seen > 0, 'nothing is drawn here')
    return bad


def moneybag():
    """The crash of 28 December: a moneybag, after other levels had used and freed its model number."""
    g = K.start('models_bag', 0, code='SMR2-26052-95086-119')
    try:
        K.go(g, 1, SL, SL_COURSE)
        coin = next(o for n in NAMES for o in g.objects(n))
        x, y, z = g.obj(coin, 'oPosX', '3f')
        g.place(x + 200, y + 100, z)
        g.wait(lambda: any(g.objects('bhvMoneybag')), 5, 'the moneybag to come out')
        time.sleep(0.5)
        bag = next(g.objects('bhvMoneybag'))
        model = g.r(bag + 40, 'Q')
        kind, _, before, after = g.r(model, 'hhxxxx2Q')
        P.pic(g, 'moneybag')
        P.expect((kind, before, after) == (SHADOW, model, model), f'the moneybag has a damaged model: {kind:#x} {before:#x} {after:#x} at {model:#x}')
        P.expect(not broken(g), f'damaged models: {broken(g)}')
    finally: g.close()
    return "a moneybag in Snowman's Land has its own model"


def tour(n):
    g = K.start(f'models_{n}', n, code='SMR2-26052-95086-119')
    try:
        for level, course in TOURS[n].items():
            if course: P.enter_act(g, level, course, 1)
            else: P.enter(g, level)
            for _ in range(4):
                K.settle(g)
                bad = broken(g)
                P.expect(not bad, f'level {level} has damaged models: {bad}')
                time.sleep(0.25)
    finally: g.close()
    return f'{len(TOURS[n])} levels, every model whole'


def tour_1(): return tour(0)
def tour_2(): return tour(1)
def tour_3(): return tour(2)


def numbers():
    bad = check_models.clashes()
    P.expect(not bad, '; '.join(bad))
    return 'every shared model has its own number'


TESTS = [numbers, moneybag, tour_1, tour_2, tour_3]
if __name__ == '__main__':
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
