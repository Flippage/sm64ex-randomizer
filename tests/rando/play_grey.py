"""Plays with things that have nothing left to give: they're grey, and everything else keeps its colors.

Usage: python tests/rando/play_grey.py <folder for pictures and saves> [test names]
"""
import sys, time
import play_basics as P, play_keep as K, play_run as R

WF, WDW, BOWSER_1 = (24, 2), (11, 11), 30
CANNON_OPEN, KEY_1 = 0x80, 1 << 4


def spent(g, at): return g.obj(at, 'spent', 'B')


def look(g, at, back=600, up=100):
    """Stands before an object, so it's drawn. On another side if the level ends there."""
    for dx, dz, yaw in ((0, back, -0x8000), (0, -back, 0), (back, 0, -0x4000), (-back, 0, 0x4000)):
        K.settle(g)
        x, y, z = g.obj(at, 'oPosX', '3f')
        g.place(x + dx, y + up, z + dz, yaw); time.sleep(0.4)
        now = g.mario('pos', '3f')
        if max(abs(now[0] - x), abs(now[2] - z)) < back + 200: return


def give_stars(g, course, bits):
    """course counts from 1. The cannon's bit is kept with the course before."""
    at = g.i['SaveFile.courseStars'] + course - 1
    g.w('gSaveBuffer', 'B', g.r('gSaveBuffer', 'B', at) | bits, off=at)


def params(g, at): return g.obj(at, 'oBehParams', 'I')
def second(g, at): return params(g, at) >> 16 & 0xFF


def in_battlefield(g):
    """Name, object, how many coins it has."""
    first = lambda bhv, ok=lambda o: True: next(o for o in g.objects(bhv) if ok(o))
    return [('goomba', first('bhvGoomba'), 1), ('bobomb', first('bhvBobomb'), 1),
            ('post', first('bhvWoodenPost', lambda o: not params(g, o) & 1), 5),
            ('small box', first('bhvBreakableBoxSmall'), 3),
            ('box', first('bhvBreakableBox', lambda o: second(g, o) == 1), 3),
            ('koopa', first('bhvKoopa', lambda o: second(g, o) == 1), 1)]


def boxes(g):
    """The blocks with 3 and 10 coins."""
    return [(f'{n} coins', next(o for o in g.objects('bhvExclamationBox') if second(g, o) == kind), n) for kind, n in ((5, 3), (6, 10))]


def all_or_one_short(name, n, level, find):
    """Each thing is colorful at first and with one coin left, and grey with none left."""
    save = R.folder(name)
    g = K.start(name, n)
    try:
        K.go(g, 1, *level)
        sources = {}
        for what, at, slots in find(g):
            look(g, at)
            P.expect(spent(g, at) == 0, f'{what} is grey from the start')
            P.pic(g, f'{what}_1_new')
            sources[what] = (g.obj(at, 'coinSource', 'Q'), slots)
    finally: g.close()
    for left in (1, 0):
        K.write_progress(save, [(source, slot, level[1], 1, 0) for source, slots in sources.values() for slot in range(slots - left)])
        g = K.start(name, n, code=None, fresh=False)
        try:
            K.go(g, 1, *level)
            for what, at, slots in find(g):
                P.expect(g.obj(at, 'coinSource', 'Q') == sources[what][0], f'another {what} came first')
                look(g, at)
                P.expect(spent(g, at) == (left == 0), f'{what} with {left} left: {spent(g, at)}')
                if left == 0: P.pic(g, f'{what}_2_spent')
        finally: g.close()
    return f"{', '.join(sources)}: grey once every coin is taken, not before"


def enemies_and_posts(): return all_or_one_short('grey_bob', 0, (9, 1), in_battlefield)
def coin_blocks(): return all_or_one_short('grey_wdw', 1, WDW, boxes)


def island_plants():
    """They have two coins each, and a star together."""
    save = R.folder('grey_thi')
    first = lambda g: next(g.objects('bhvFirePiranhaPlantStar'))
    g = K.start('grey_thi', 1)
    try:
        K.go(g, 1, 13, 13)
        source = g.obj(first(g), 'coinSource', 'Q')
    finally: g.close()
    K.write_progress(save, [(source, slot, 13, 1, 0) for slot in range(2)])
    g = K.start('grey_thi', 1, code=None, fresh=False)
    try:
        K.go(g, 1, 13, 13)
        plant = first(g)
        look(g, plant)
        P.expect(g.obj(plant, 'coinSource', 'Q') == source, 'another plant came first')
        P.expect(spent(g, plant) == 0, 'grey though its star is left')
        give_stars(g, 13, 1 << (params(g, plant) >> 24))
        look(g, plant); g.wait(lambda: spent(g, plant), 3, 'the plant to turn grey')
    finally: g.close()
    return "Tiny-Huge Island's fire plants turn grey when their coins and star are taken"


def those_that_come_back():
    """A bob-omb or small box that comes back is the same thing with another behavior."""
    save, kinds = R.folder('grey_back'), {'bhvBobomb': 1, 'bhvBreakableBoxSmall': 3}
    first = lambda g, bhv: min(g.objects(bhv), key=lambda o: g.obj(o, 'randoId', 'I'))
    g = K.start('grey_back', 2)
    try:
        K.go(g, 1, 9, 1)
        sources = {bhv: g.obj(first(g, bhv), 'coinSource', 'Q') for bhv in kinds}
    finally: g.close()
    K.write_progress(save, [(sources[bhv], slot, 1, 1, 0) for bhv, slots in kinds.items() for slot in range(slots)])
    g = K.start('grey_back', 2, code=None, fresh=False)
    try:
        K.go(g, 1, 9, 1)
        for bhv in kinds:
            thing = first(g, bhv)
            P.expect(g.obj(thing, 'coinSource', 'Q') == sources[bhv], f'another {bhv} came first')
            g.set_obj(thing, 'behavior', 'Q', g._addr(bhv + 'Respawn'))
            look(g, thing); P.expect(spent(g, thing) == 1, f'{bhv}Respawn is not grey')
    finally: g.close()
    return 'bob-ombs and small boxes that come back are grey too'


def switch_cannon_and_king():
    save = R.folder('grey_wf')
    g = K.start('grey_wf', 2)
    try:
        K.go(g, 1, *WF)
        switch, buddy = next(g.objects('bhvBlueCoinSwitch')), next(g.objects('bhvBobombBuddyOpensCannon'))
        king = next(g.objects('bhvWhompKingBoss'))
        blue = [g.obj(o, 'coinSource', 'Q') for o in g.objects('bhvHiddenBlueCoin')]
        for at, *far in ((switch,), (buddy,), (king, 1500, 400)):
            look(g, at, *far); P.expect(spent(g, at) == 0, 'grey from the start')
        give_stars(g, WF[1] + 1, CANNON_OPEN)
        look(g, buddy)
        # The king stands near, and all else stops while he talks
        P.press_until(g, lambda: spent(g, buddy), 8, 'the buddy whose cannon is open to turn grey')
        P.pic(g, 'buddy')
        give_stars(g, WF[1], 1 << (params(g, king) >> 24))
        look(g, king, 1500, 400); g.wait(lambda: spent(g, king), 3, 'the king whose star is taken to turn grey'); P.pic(g, 'king')
        P.expect(spent(g, g.r('gMarioObject', 'Q')) == 0, 'Mario is grey')
    finally: g.close()
    for left in (1, 0):
        K.write_progress(save, [(s, 0, WF[1], 5, 0) for s in blue[left:]])
        g = K.start('grey_wf', 2, code=None, fresh=False)
        try:
            K.go(g, 1, *WF)
            switch = next(g.objects('bhvBlueCoinSwitch'))
            look(g, switch); P.expect(spent(g, switch) == (left == 0), f'blue coin switch with {left} left: {spent(g, switch)}')
            if left == 0: P.pic(g, 'switch')
        finally: g.close()
    return 'the blue coin switch, the cannon buddy and the Whomp King turn grey when they are used up'


def not_with_keep_off():
    g = K.start('grey_off', 0, code=K.RESET)
    try:
        K.go(g, 1, *WF)
        give_stars(g, WF[1] + 1, CANNON_OPEN)
        buddy = next(g.objects('bhvBobombBuddyOpensCannon'))
        look(g, buddy); P.expect(spent(g, buddy) == 0, 'grey with Keep progress off')
    finally: g.close()
    return 'nothing is grey with Keep progress off'


TESTS = [enemies_and_posts, coin_blocks, island_plants, those_that_come_back, switch_cannon_and_king, not_with_keep_off]
if __name__ == '__main__':
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
