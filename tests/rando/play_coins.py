"""Plays with loose coins: each one is told apart, stays until it's taken, and counts when it's lost to lava or a fall.

Usage: python tests/rando/play_coins.py <folder for pictures and saves> [test names]
"""
import collections, sys, time
import play_basics as P, play_keep as K

WF, LLL, WDW, RR = (24, 2), (22, 7), (11, 11), (15, 15)
STOP_RIDING = 1 << 22
LAVA_DEATH = 100


def begin(name, n, level):
    g = K.start(name, n)
    K.go(g, 1, *level)
    return g


def loose(g, source, bhv='bhvYellowCoin'):
    return [c for c in K.coins(g, bhv).values() if c.source == source]


def five_from_chuckya(g):
    """Drops Chuckya as if thrown. Returns the coins' source."""
    enemy = next(g.objects('bhvChuckya'))
    x, y, z = g.obj(enemy, 'oPosX', '3f')
    g.place(x, y + 100, z + 500); time.sleep(0.2)  # enemies far from Mario stand still
    source = g.obj(enemy, 'coinSource', 'Q')
    g.set_obj(enemy, 'oPosX', '3f', x, y + 300, z)
    g.set_obj(enemy, 'oAction', 'i', 2)
    g.wait(lambda: len(loose(g, source)) == 5, 8, "Chuckya's five coins")
    g.place(x, y + 100, z + 1500)  # not in their way
    return source


def lay_out(g, coins, seconds):
    """Puts the coins in a row, since they roll anywhere, and keeps Mario above them so he takes none."""
    for i, c in enumerate(coins):
        g.set_obj(c.at, 'oForwardVel', 'f', 0.0)
        g.set_obj(c.at, 'oPosX', '3f', -1800 + 500 * i, 100, 3500)
    end = time.time() + seconds
    while time.time() < end:
        K.settle(g); g.place(-1154, 1500, 4558); time.sleep(0.05)


def kinds(coins): return dict(collections.Counter('grey' if c.spent else 'gold' for c in coins))


def saved_from(g, source): return sum(r[3] for r in K.read_progress(g.save) if r[0] == source)


def saved_in_all(g):
    """Everything taken so far. Mario may start on top of coins."""
    return sum(r[3] for r in K.read_progress(g.save))


def two_grey_three_gold():
    g = begin('five', 0, WDW)
    try:
        source = five_from_chuckya(g)
        P.expect(kinds(loose(g, source)) == {'gold': 5}, f'the first time: {kinds(loose(g, source))}')
        lay_out(g, loose(g, source), 17)  # they used to vanish after 15 seconds
        coins = loose(g, source)
        P.expect(len(coins) == 5, f'{len(coins)} of 5 coins left after 17 seconds, {saved_from(g, source)} saved, Mario at {g.mario("pos", "3f")}, coins {[g.obj(c.at, "oPosX", "3f") for c in coins]}')
        # Take exactly two, and none of the others.
        for c in coins[2:]: g.set_obj(c.at, 'oIntangibleTimer', 'i', -1)
        for c in coins[:2]: K.grab(g, c.at, untouchable=[o.at for o in coins[2:]])
        P.expect(saved_from(g, source) == 2, f'{saved_from(g, source)} taken instead of 2')
        K.die(g)
        K.go(g, 1, *WDW)
        source2 = five_from_chuckya(g)
        coins = loose(g, source2)
        P.expect(source2 == source and kinds(coins) == {'grey': 2, 'gold': 3}, f'the second time: {kinds(coins)}')
        lay_out(g, coins, 4)  # they bounce at first
        x, y, z = g.obj(coins[0].at, 'oPosX', '3f')
        g.place(x, y, z + 700, -0x8000); time.sleep(0.5); P.pic(g, '2_grey_3_gold')
        for c in sorted(coins, key=lambda c: not c.spent):  # the grey ones first
            for other in loose(g, source): g.set_obj(other.at, 'oIntangibleTimer', 'i', 0 if other.at == c.at else -1)
            K.grab(g, c.at, counts=not c.spent, untouchable=[o.at for o in loose(g, source) if o.at != c.at])
        P.expect(saved_from(g, source) == 5 and K.count(g) == saved_in_all(g), f'{K.count(g)} coins from an enemy with five')
    finally: g.close()
    return 'two taken, three left: the enemy then drops 2 grey and 3 gold, five in all'


def blue_coins_stay():
    g = begin('blue', 1, WF)
    try:
        before = len(K.coins(g, 'bhvHiddenBlueCoin'))
        P.expect(before > 0, 'no blue coins')
        K.press_switch(g)
        time.sleep(12)  # they used to vanish after 8 seconds
        P.expect(len(K.coins(g, 'bhvHiddenBlueCoin')) == before, 'blue coins vanished')
        K.grab(g, next(iter(K.coins(g, 'bhvHiddenBlueCoin').values())).at)
        P.expect(K.count(g) == 5, f'{K.count(g)} coins from a blue one')
    finally: g.close()
    return 'blue coins stay once their switch is pressed'


def drop_at(g, coins, spot):
    for i, c in enumerate(coins):
        g.set_obj(c.at, 'oPosX', '3f', spot[0] + 40 * i, spot[1], spot[2])


def lost_down_a_hole():
    g = begin('fall', 2, RR)
    try:
        g.wait(lambda: any(g.objects('bhvChuckya')), 5, 'Chuckya')
        for visit in range(2):
            source = five_from_chuckya(g)
            K.settle(g)
            drop_at(g, loose(g, source), (4000, 0, 4000))
            g.wait(lambda: not loose(g, source), 10, 'the coins to fall')
            time.sleep(0.3)
            P.expect(K.count(g) == saved_in_all(g) and saved_from(g, source) == 5, f'visit {visit}: {K.count(g)} coins, {saved_from(g, source)} saved')
            if visit == 0: K.die(g); K.go(g, 1, *RR)
    finally: g.close()
    return 'coins that fall out of the level are collected, once'


def lost_in_lava():
    g = begin('lava', 0, LLL)
    try:
        lava = (-7000, 600, -7000)
        box = next(g.objects('bhvJumpingBox'))
        source = g.obj(box, 'coinSource', 'Q')
        g.set_obj(box, 'oInteractStatus', 'I', STOP_RIDING)
        g.wait(lambda: loose(g, source), 5, "the box's coins")
        time.sleep(0.3)
        held = len(loose(g, source))
        drop_at(g, loose(g, source), lava)
        g.wait(lambda: not loose(g, source), 12, 'the coins to land in lava')
        time.sleep(0.3)
        P.expect(saved_from(g, source) == held and K.count(g) == saved_in_all(g), f'{held} coins in lava, {saved_from(g, source)} saved, {K.count(g)} counted')
        # A bully's coin is another kind. The first stays, the second is lost.
        for i, lose in enumerate((False, True)):
            bully = list(g.objects('bhvSmallBully'))[i]
            source = g.obj(bully, 'coinSource', 'Q')
            g.set_obj(bully, 'oAction', 'i', LAVA_DEATH)
            coin = g.wait(lambda: loose(g, source, 'bhvMovingYellowCoin'), 8, "the bully's coin")[0]
            if lose: drop_at(g, [coin], lava)
            else:
                g.place(516, 307, 3381)  # a wide, flat place away from the lava
                g.set_obj(coin.at, 'oForwardVel', 'f', 0)
                g.set_obj(coin.at, 'oPosX', '3f', 516, 407, 3681)
                end = time.time() + 13  # it used to vanish after 11 seconds
                while time.time() < end:  # an enemy near there could push him away or kill him
                    K.settle(g); g.place(516, 307, 3381); time.sleep(0.05)
                P.expect(g.level() == LLL[0], 'Mario left the level')
                P.expect(loose(g, source, 'bhvMovingYellowCoin'), f"the bully's coin vanished, {saved_from(g, source)} saved")
                continue
            g.wait(lambda: not loose(g, source, 'bhvMovingYellowCoin'), 12, 'the coin to land in lava')
            time.sleep(0.3)
            P.expect(saved_from(g, source) == 1, "the bully's coin was lost")
    finally: g.close()
    return 'coins that land in lava are collected'


def fall(g, bhv, spot):
    """Moves an enemy out over the hole and waits until it's gone. Returns its coins' source."""
    enemy = next(g.objects(bhv))
    source, alive = g.obj(enemy, 'coinSource', 'Q'), lambda: enemy in list(g.objects(bhv)) and g.obj(enemy, 'coinSource', 'Q') == source
    home = g.mario('pos', '3f')
    x, y, z = g.obj(enemy, 'oPosX', '3f')
    g.place(x, y + 150, z + 600); time.sleep(0.3)
    g.set_obj(enemy, 'oPosX', '3f', *spot)
    for _ in range(100):  # stay close, as enemies far from Mario stand still
        if not alive(): break
        settle_near(g, enemy)
        time.sleep(0.05)
    else: raise RuntimeError(f"{bhv} never fell: {g.obj(enemy, 'oPosX', '3f')}")
    g.place(*home)
    return source


def settle_near(g, enemy):
    x, y, z = g.obj(enemy, 'oPosX', '3f')
    K.settle(g)
    g.set_mario('pos', '3f', x + 700, max(y, -3000) + 700, z)
    g.set_mario('vel', '3f', 0, 0, 0)


def enemies_that_fall():
    g = begin('enemies_fall', 0, RR)
    try:
        for visit in range(2):
            for bhv, value in (('bhvGoomba', 1), ('bhvBobomb', 1), ('bhvChuckya', 5)):
                source = fall(g, bhv, (4000, 0, 4000))
                g.wait(lambda: saved_from(g, source) == value, 5, f'the coins of {bhv}, {saved_from(g, source)} saved')
                time.sleep(0.5)
                P.expect(K.count(g) == saved_in_all(g), f'visit {visit}, {bhv}: {K.count(g)} coins')
            if visit == 0: K.die(g); K.go(g, 1, *RR)
    finally: g.close()
    g = begin('box_falls', 0, WF)
    try:
        source = fall(g, 'bhvBreakableBoxSmall', (7000, 0, 7000))
        g.wait(lambda: saved_from(g, source) == 3 and K.count(g) == saved_in_all(g), 5, "the box's coins")
    finally: g.close()
    return 'enemies and boxes that fall out of the level give their coins, once'


def moneybag_that_falls():
    g = begin('moneybag_falls', 1, RR)
    try:
        hidden = next(g.objects('bhvRedCoin'))  # a coin turns into a moneybag by getting its behavior
        g.set_obj(hidden, 'coinValue', 'B', 0)
        g.set_obj(hidden, 'curBhvCommand', 'Q', g._addr('bhvMoneybagHidden')); g.set_obj(hidden, 'behavior', 'Q', g._addr('bhvMoneybagHidden'))
        time.sleep(0.2)
        source = g.obj(hidden, 'coinSource', 'Q')
        x, y, z = g.obj(hidden, 'oPosX', '3f')
        g.wait(lambda: (K.settle(g), g.place(x + 200, y + 60, z), any(g.objects('bhvMoneybag')))[2], 8, 'the moneybag')
        bag = next(g.objects('bhvMoneybag'))
        g.wait(lambda: (K.settle(g), g.place(x + 700, y + 300, z), g.obj(bag, 'oAction', 'i') != 0)[2], 5, 'the moneybag to move')
        g.set_obj(bag, 'oPosX', '3f', 4000, 0, 4000)
        g.wait(lambda: (K.settle(g), g.place(x + 700, y + 300, z), saved_from(g, source) == 5 and K.count(g) == saved_in_all(g))[2], 12, "the moneybag's coins")
    finally: g.close()
    return 'a moneybag that falls out of the level gives its coins'


def a_ledge_is_not_a_hole():
    """An enemy that lands lower in the level stays there with its coins."""
    g = begin('ledge', 1, (9, 1))
    try:
        for bhv in ('bhvGoomba', 'bhvBobomb'):
            enemy = next(g.objects(bhv))
            source = g.obj(enemy, 'coinSource', 'Q')
            home = g.obj(enemy, 'oPosX', '3f')
            x, y, z = -2713, 152, 5778  # a meadow with nothing above it, wherever the seed put the enemy
            g.place(x, y + 100, z + 1500); time.sleep(0.3)
            g.set_obj(enemy, 'oPosX', '3f', x, y + 1800, z)
            g.wait(lambda: g.obj(enemy, 'oPosX', '3f')[1] < y + 300, 8, f'{bhv} to land')
            time.sleep(1.5)
            P.expect(enemy in list(g.objects(bhv)) and g.obj(enemy, 'coinSource', 'Q') == source, f'{bhv} is gone')
            P.expect(saved_from(g, source) == 0 == K.count(g), f'{bhv} gave its coins')
            g.set_obj(enemy, 'oPosX', '3f', *home)  # out of the next one's way
    finally: g.close()
    return 'enemies that land lower in the level stay, with their coins'


TESTS = [two_grey_three_gold, blue_coins_stay, lost_down_a_hole, lost_in_lava, enemies_that_fall, moneybag_that_falls, a_ledge_is_not_a_hole]
if __name__ == '__main__':
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
