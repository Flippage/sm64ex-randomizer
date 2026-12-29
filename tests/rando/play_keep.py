"""Plays with Keep progress: collects things, leaves in every way there is, and checks they stayed collected.

Usage: python tests/rando/play_keep.py <folder for pictures and saves> [test names]
"""
import collections, os, struct, sys, time, zlib
import drive, play_basics as P, play_modes as M, play_run as R

SEED = 12345
# The Default options. Without random starting spots, tests know what's around Mario when he comes in.
RANDOM_STARTS, USUAL_STARTS = 74606, 74574
KEEP, RESET = f'SMR2-{SEED}-{USUAL_STARTS}-2', f'SMR2-{SEED}-{USUAL_STARTS}-0'
BOB, COURSE, GROUNDS = 9, 1, 16
WDW, WDW_COURSE = 11, 11
JRB = 12, 3
WF, WF_COURSE = 24, 2  # Bob-omb Battlefield has no blue coins
IDLE = 0x0C400201
CASTLE = 6
Coin = collections.namedtuple('Coin', 'source pos value spent at slot')


def start(name, n, code=KEEP, slot=1, fresh=True, more=()):
    save = R.folder(name, fresh)
    args = ['--slot', str(slot)] + (['--new', code] if code else ['--continue']) + list(more)
    g = drive.Game(save, size=(960, 540), args=args, pos=(20 + 300 * (n % 3), 20 + 150 * (n % 3)))
    try: g.start_slot()
    except Exception: g.close(); raise
    return g


def write_progress(save, records, seed=SEED, slot=1):
    """records: (source, slot, course, value, flags)"""
    data = b'SMRP' + struct.pack('<3I', 2, seed, len(records)) + b''.join(struct.pack('<Q4B', *r) for r in records)
    with open(os.path.join(save, f'slot{slot}.progress'), 'wb') as f: f.write(data + struct.pack('<I', zlib.crc32(data)))


def read_progress(save, slot=1):
    path = os.path.join(save, f'slot{slot}.progress')
    if not os.path.exists(path): return []
    for _ in range(20):
        try: data = open(path, 'rb').read(); break
        except PermissionError: time.sleep(0.02)  # the game is just replacing it
    else: raise RuntimeError('the progress file stays locked')
    P.expect(zlib.crc32(data[:-4]) == struct.unpack('<I', data[-4:])[0], 'the progress file is damaged')
    return [struct.unpack_from('<Q4B', data, 16 + 12 * i) for i in range(struct.unpack_from('<I', data, 12)[0])]


def coins(g, bhv):
    return {(c.source, c.pos): c for c in (
        Coin(g.obj(o, 'coinSource', 'Q'), tuple(round(v) for v in g.obj(o, 'oPosX', '3f')), g.obj(o, 'coinValue', 'B'),
             g.obj(o, 'coinSpent', 'B'), o, g.obj(o, 'coinSlot', 'B')) for o in g.objects(bhv))}


count = lambda g: g.mario('numCoins', 'h')


def settle(g):
    g.set_mario('health', 'h', 0x880)


def grab(g, at, counts=True, untouchable=()):
    """Puts Mario on a coin and waits until it's gone. He may touch the next one in the row too, unless it's untouchable."""
    source = g.obj(at, 'coinSource', 'Q')
    for _ in range(20):  # he may just be touching another one
        before, saved = count(g), read_progress(g.save)
        time.sleep(0.1)
        if count(g) == before and len(read_progress(g.save)) == len(saved): break
    for _ in range(30):
        if not (g.obj(at, 'activeFlags', 'h') & 1) or g.obj(at, 'coinSource', 'Q') != source: break
        for other in untouchable: g.set_obj(other, 'oIntangibleTimer', 'i', -1)
        settle(g)
        x, y, z = g.obj(at, 'oPosX', '3f')
        g.place(x, y - 20, z)
        time.sleep(0.07)
    else: raise RuntimeError(f"couldn't collect a coin at {(x, y, z)}")
    time.sleep(0.2)
    end = time.time() + 8  # a busy disk takes a moment, and reading the file here can make the game try again a little later
    while True:
        new = [r for r in read_progress(g.save)[len(saved):] if not r[4] & 2]  # not a star secret that lay in the way
        if count(g) == before + sum(r[3] for r in new) or time.time() > end: break
        time.sleep(0.25)
    P.expect(bool(new) == counts and count(g) == before + sum(r[3] for r in new), f'{before} coins became {count(g)}, saving {new}')


def go(g, act=1, level=BOB, course=COURSE):
    P.enter_act(g, level, course, act)
    P.read_messages(g)
    settle(g)


def gone(g):
    here = g.level()
    P.press_until(g, lambda: g.level() != here, 30, 'leaving the level')
    time.sleep(3)
    P.press_until(g, lambda: g.mario('action', 'I') == IDLE, 25, 'Mario standing in the castle')


def die(g):
    g.set_mario('health', 'h', 0)
    gone(g)


def press_switch(g):
    """Starts the blue coins, as pounding their switch does."""
    switch = next(g.objects('bhvBlueCoinSwitch'))
    g.set_obj(switch, 'oAction', 'i', 2)
    g.set_obj(switch, 'oTimer', 'i', 0)
    time.sleep(0.15)


def collect_some(g):
    """At least 10 yellow, 1 blue and 2 red."""
    seen = {}
    def look(bhv):
        found = coins(g, bhv)
        seen.update({(c.source, c.slot): c for c in found.values()})
        return found
    for c in list(look('bhvRedCoin').values())[:2]: grab(g, c.at)
    while len(read_progress(g.save)) < 12:
        near = [c for c in look('bhvYellowCoin').values() if not c.spent]
        if not near:  # rows of coins only appear near Mario
            row = next(o for o in g.objects('bhvCoinFormation') if g.obj(o, 'oAction', 'i') == 0)
            g.place(*g.obj(row, 'oPosX', '3f')); time.sleep(0.3)
            continue
        grab(g, near[0].at)
    press_switch(g)
    grab(g, next(iter(look('bhvHiddenBlueCoin').values())).at)
    saved = read_progress(g.save)
    P.expect(count(g) == sum(r[3] for r in saved) >= 10 + 5 + 4, f'{count(g)} coins')
    return [seen[r[:2]] for r in saved if r[:2] in seen]  # not one that Mario started on


def saved_coins(g, value=None):
    """What everything taken in this level so far is worth, or how many of one value. Mario may start on top of a coin."""
    here = g.r('gCurrCourseNum', 'h')
    got = [r[3] for r in read_progress(g.save) if r[2] == here and not r[4] & 2]
    return sum(got) if value is None else got.count(value)


def check_kept(g, taken):
    total, m = saved_coins(g), g.mario('pos', '3f')
    P.expect({(c.source, c.slot) for c in taken} <= {r[:2] for r in read_progress(g.save)}, 'a coin is missing from the file')
    P.expect(count(g) == total and g.r('gHudDisplay', 'h', 2) == total, f"{count(g)} coins, {g.r('gHudDisplay', 'h', 2)} on screen, not {total}")
    P.expect(g.r('gRedCoinsCollected', 'b') == saved_coins(g, 2) >= 2, f"{g.r('gRedCoinsCollected', 'b')} red coins")
    # He may start on a grey one, which then vanishes until the next visit.
    taken = [c for c in taken if max(abs(p - q) for p, q in zip(c.pos, m)) > 200]
    P.expect(len(taken) >= 8, f'Mario started on too many coins, at {m}')
    seen = {}
    for c in taken:
        start = time.time()
        while (c.source, c.slot) not in seen and time.time() < start + 8:
            if g.r('gDialogID', 'h') != -1: P.read_messages(g)
            # Rows of coins only appear near Mario. He stays high above, as a grey coin vanishes when he touches it.
            # One isn't there if a platform was just passing over its place, so now and then he goes away and comes back.
            away = 4000 if (time.time() - start) % 0.7 > 0.5 else 0
            if c.value == 1: settle(g); g.place(c.pos[0] - away, c.pos[1] + 700, c.pos[2])
            time.sleep(0.05)
            for bhv in ('bhvYellowCoin', 'bhvRedCoin', 'bhvHiddenBlueCoin'): seen.update({(o.source, o.slot): o for o in coins(g, bhv).values()})
    for c in taken:
        now = seen.get((c.source, c.slot))
        # Not its height, as a platform may be passing under it
        P.expect(now is not None and now.pos[::2] == c.pos[::2], f'{c} is not where it was, but {now}, and Mario started at {m}')
        P.expect(now.spent, f'{c} came back')
    settle(g)


def survives():
    g = start('survives', 0)
    try:
        go(g, 1, WF, WF_COURSE)
        taken = collect_some(g)
        die(g)
        go(g, 1, WF, WF_COURSE)
        check_kept(g, taken)
        red = next(c for c in coins(g, 'bhvRedCoin').values() if c.spent)
        x, y, z = red.pos
        g.place(x, y - 20, z + 300, -0x8000)
        time.sleep(0.4); P.pic(g, '1_grey')
        # A grey coin heals but isn't counted.
        g.set_mario('health', 'h', 0x280)
        at = red.at
        for _ in range(30):
            if g.mario('health', 'h') > 0x300: break
            g.place(x, y - 20, z); time.sleep(0.07)
        P.expect(g.mario('health', 'h') > 0x300 and count(g) == saved_coins(g), f"health {g.mario('health', 'h'):#x}, {count(g)} coins")
        settle(g)
        fresh = [c for c in coins(g, 'bhvRedCoin').values() if not c.spent][0]
        reds = g.r('gRedCoinsCollected', 'b')
        grab(g, fresh.at)
        P.expect(g.r('gRedCoinsCollected', 'b') == reds + 1 == saved_coins(g, 2), 'the red coin was not counted')
        taken.append(fresh)
        g.p.kill()  # as from Task Manager
        g.p.wait(5)
        g.out.close()
        g = start('survives', 0, None, fresh=False)
        go(g, 2, WF, WF_COURSE)
        P.expect(count(g) == saved_coins(g) and g.r('gRedCoinsCollected', 'b') == saved_coins(g, 2) >= 3, f'{count(g)} coins after the game was ended')
        g.place(x, y - 20, z + 300, -0x8000); time.sleep(0.4); P.pic(g, '2_after_kill')
        P.expect(any(c.source == fresh.source and c.spent for c in coins(g, 'bhvRedCoin').values()), 'the last coin before the end came back')
    finally: g.close()
    return 'coins stay collected and grey through dying, another act and ending the game'


def leaving():
    g = start('leaving', 1)
    try:
        go(g, 1, WF, WF_COURSE)
        taken = collect_some(g)
        M.pause_and_choose(g, 1)
        gone(g)
        go(g, 1, WF, WF_COURSE)
        check_kept(g, taken)
        # Dying costs no life, and there is no game over, as in Spicy Mycena 64.
        g.set_mario('numLives', 'b', 0)
        die(g)
        P.press_until(g, lambda: g.mario('action', 'I') == IDLE, 20, 'Mario to land in the castle')
        P.expect(g.level() == CASTLE and g.mario('numLives', 'b') == 0, f"level {g.level()}, {g.mario('numLives', 'b')} lives")
        go(g, 1, WF, WF_COURSE)
        check_kept(g, taken)
        g.set_mario('pos', '3f', 7000, -2000, 7000)  # out of the level
        gone(g)
        P.press_until(g, lambda: g.mario('action', 'I') == IDLE, 20, 'Mario to land outside')
        P.expect(g.level() == CASTLE and g.mario('numLives', 'b') == 0, f"after a fall: level {g.level()}, {g.mario('numLives', 'b')} lives")
        go(g, 1, WF, WF_COURSE)
        check_kept(g, taken)
    finally: g.close()
    return 'coins stay collected after Exit course, dying with no lives left and falling out'


def star_of(g, bhv, number):
    return next((o for o in g.objects(bhv) if g.obj(o, 'oBehParams', 'I') >> 24 & 0xFF == number), None)


def hundred():
    # 99 coins from places that don't exist, so one real coin makes it 100.
    save = R.folder('hundred')
    g = start('hundred', 2); g.close()
    write_progress(save, [(1000 + i, 0, COURSE, 1, 0) for i in range(99)])
    g = start('hundred', 2, None, fresh=False)
    try:
        go(g)
        P.expect(count(g) == 99, f'{count(g)} coins')
        red = next(iter(coins(g, 'bhvYellowCoin').values()))
        time.sleep(1)
        P.expect(star_of(g, 'bhvSpawnedStarNoLevelExit', 6) is None, 'the star came with 99 coins')
        grab(g, red.at)
        g.wait(lambda: star_of(g, 'bhvSpawnedStarNoLevelExit', 6), 5, 'the 100-coin star')
        time.sleep(4)
        die(g)
        go(g)
        star = g.wait(lambda: star_of(g, 'bhvSpawnedStarNoLevelExit', 6), 8, 'the missed star to come back')
        time.sleep(4); P.pic(g, '1_star_again')
        P.expect(sum(1 for _ in g.objects('bhvSpawnedStarNoLevelExit')) == 1, 'more than one star')
        for _ in range(60):
            if g.saved()[1][0] & 0x40: break
            settle(g)
            g.place(*g.obj(star, 'oPosX', '3f')); time.sleep(0.1)
        slot = g.saved()[1][0]
        P.expect(slot & 0x40, 'the star was not saved')
        P.press_until(g, lambda: g.mario('action', 'I') == IDLE, 20, 'the star dance to end')
        die(g)
        go(g)
        time.sleep(4)
        P.expect(star_of(g, 'bhvSpawnedStarNoLevelExit', 6) is None and count(g) == 100, 'the star came back after it was taken')
    finally: g.close()
    return 'the 100-coin star comes back until it is taken, then stays away'


def red_star():
    g = start('red star', 0)
    try:
        go(g)
        for i in range(8):
            c = next(c for c in coins(g, 'bhvRedCoin').values() if not c.spent)
            grab(g, c.at)
        g.wait(lambda: any(g.objects('bhvStarSpawnCoordinates')), 6, 'the red coin star')
        time.sleep(6)
        spot = tuple(round(v) for v in g.obj(next(g.objects('bhvStarSpawnCoordinates')), 'oPosX', '3f'))
        die(g)
        go(g)
        P.expect(g.r('gRedCoinsCollected', 'b') == 8, 'the red coins were forgotten')
        waiting = [o for o in g.objects('bhvStarNoRandom')]
        P.expect(len(waiting) == 1, f'{len(waiting)} stars waiting')
        now = tuple(round(v) for v in g.obj(waiting[0], 'oPosX', '3f'))
        P.expect(max(abs(a - b) for a, b in zip(spot, now)) <= 5, f'the star was at {spot} and waits at {now}')
        g.place(now[0], now[1] - 60, now[2] + 400, -0x8000); time.sleep(0.4); P.pic(g, '1_waiting')
        g.w('gSaveBuffer', 'B', 0, off=g.i['SaveFile.courseStars'])  # go() marks stars to open the acts
        for _ in range(40):
            if g.saved()[1][0]: break
            g.place(now[0], now[1] - 60, now[2]); time.sleep(0.1)
        P.expect(g.saved()[1][0], 'the star was not saved')
        P.press_until(g, lambda: g.level() != BOB, 25, 'the star to end the level')
    finally: g.close()
    return 'with all 8 red coins, their star waits where it appeared and can be taken'


def secrets():
    g = start('secrets', 2)
    try:
        go(g, 1, WDW, WDW_COURSE)
        for i in range(5):
            if i == 3:
                P.expect(star_of_secrets(g) == 3, f'{star_of_secrets(g)} secrets after 3')
                die(g)
                go(g, 1, WDW, WDW_COURSE)
                P.expect(star_of_secrets(g) == 3, f'{star_of_secrets(g)} secrets after dying')
                P.expect(len(list(g.objects('bhvHiddenStarTrigger'))) == 5, 'a collected secret is missing, so others may move')
                g.place(*done[0]); time.sleep(0.5)
                P.expect(star_of_secrets(g) == 3 and len(read_progress(g.save)) == 3, 'a secret counted twice')
            if i == 0: done, spots = [], [g.obj(o, 'oPosX', '3f') for o in g.objects('bhvHiddenStarTrigger')]
            for _ in range(30):
                if len([r for r in read_progress(g.save) if r[4] == 2]) > i: break
                settle(g); g.place(*spots[i]); time.sleep(0.07)
            else: raise RuntimeError(f'secret {i + 1} could not be collected')
            done.append(spots[i])
        g.wait(lambda: any(g.objects('bhvStarSpawnCoordinates')), 6, 'the star')
        time.sleep(6)
        die(g)
        go(g, 1, WDW, WDW_COURSE)
        P.expect(len(list(g.objects('bhvStarNoRandom'))) == 1, 'the star is not waiting')
        x, y, z = g.obj(next(g.objects('bhvStarNoRandom')), 'oPosX', '3f')
        g.place(x, y - 60, z + 400, -0x8000); time.sleep(0.4); P.pic(g, '1_waiting')
    finally: g.close()
    return 'star secrets stay collected, count on after dying, and their star waits'


def star_of_secrets(g):
    return g.obj(next(g.objects('bhvHiddenStar')), 'oHiddenStarTriggerCounter', 'i')


def enemies():
    g = start('enemies', 1)
    try:
        go(g)
        kill = lambda o: g.set_obj(o, 'oInteractStatus', 'I', 1 << 15 | 1 << 14 | 3)
        found = lambda: [o for o in g.objects('bhvSingleCoinGetsSpawned')] + [
            o for o in g.objects('bhvYellowCoin') if g.obj(o, 'oIntangibleTimer', 'i') != 0 or g.obj(o, 'coinSource', 'Q') in sources]
        sources = set()
        for visit in range(2):
            goomba = next(o for o in g.objects('bhvGoomba') if g.obj(o, 'oBehParams', 'I') >> 16 & 3 == 0)
            x, y, z = g.obj(goomba, 'oPosX', '3f')
            sources.add(g.obj(goomba, 'coinSource', 'Q'))
            P.expect(len(sources) == 1, 'another goomba came first')
            g.place(x, y + 100, z + 500); time.sleep(0.3)
            kill(goomba)
            coin = g.wait(lambda: next((o for o in g.objects('bhvYellowCoin') if g.obj(o, 'coinSource', 'Q') in sources), None), 5, 'its coin')
            P.expect(g.obj(coin, 'coinSpent', 'B') == visit, f"visit {visit}: spent {g.obj(coin, 'coinSpent', 'B')}")
            time.sleep(0.6); P.pic(g, f'{visit + 1}_coin')
            grab(g, coin, counts=visit == 0)
            if visit == 0: die(g); go(g)
        P.expect(count(g) == 1, f'{count(g)} coins from one goomba')
    finally: g.close()
    return "an enemy comes back, but its coin is grey the second time"


def slots_and_off():
    save = R.folder('off')
    g = start('off', 2, RESET)
    try:
        go(g)
        red = next(g.objects('bhvRedCoin'))
        P.expect(g.obj(red, 'coinSource', 'Q') == 0, 'coins are tracked with Keep progress off')
        for _ in range(30):
            if count(g) == 2: break
            g.place(*g.obj(red, 'oPosX', '3f')); time.sleep(0.07)
        P.expect(count(g) == 2, f'{count(g)} coins')
        die(g)
        go(g)
        P.expect(count(g) == 0 and len(list(g.objects('bhvRedCoin'))) == 8, 'coins were kept with Keep progress off')
    finally: g.close()
    P.expect(not os.path.exists(os.path.join(save, 'slot1.progress')), 'progress was saved with Keep progress off')
    save = R.folder('slots')
    for slot in (1, 2): start('slots', 2, KEEP, slot, fresh=False).close()
    for slot in (1, 2): write_progress(save, [(5, 0, COURSE, 5, 0)], slot=slot)
    start('slots', 2, KEEP, 1, fresh=False).close()
    P.expect(read_progress(save, 1) == [] and len(read_progress(save, 2)) == 1, 'a new run in slot 1 cleared the wrong things')
    return 'with Keep progress off levels reset, and a new run clears only its own slot'


def twin_rings():
    """Jolly Roger Bay has two rings of coins that the original puts in one spot. Only the seed moves them apart."""
    def rings(g):
        return {g.obj(o, 'randoId', 'I'): o for o in g.objects('bhvCoinFormation')
                if g.obj(o, 'oBehParams2ndByte', 'i') == 0x12 and g.obj(o, 'randoId', 'I') >> 28 == 1}  # from the level's script
    def ring_coins(g, ring):
        g.place(*g.obj(ring, 'oPosX', '3f'))
        source = g.obj(ring, 'coinSource', 'Q')
        def look():
            settle(g)
            return [c for bhv in ('bhvCoinFormationSpawn', 'bhvYellowCoin') for c in coins(g, bhv).values() if c.source == source]
        g.wait(look, 8, "the ring's coins"); time.sleep(0.2)
        return look()
    for turn in (0, 1):  # whichever of them the game makes first
        g = start(f'twins {turn}', turn)
        try:
            go(g, 1, *JRB)
            twins = rings(g)
            P.expect(len(twins) == 2, f'{len(twins)} rings')
            mine, other = sorted(twins, reverse=turn)
            source = g.obj(twins[mine], 'coinSource', 'Q')
            taken = lambda: [r for r in read_progress(g.save) if r[0] == source]
            for _ in range(20):
                if len(taken()) == 8: break
                left = [c for c in ring_coins(g, twins[mine]) if not c.spent]
                if left: grab(g, left[0].at)
            P.expect(len(taken()) == 8, f'only {len(taken())} coins of the first ring were taken')
            g.change_area(2); g.change_area(1)
            ring = rings(g).get(other)
            P.expect(ring, 'the other ring is gone')
            found = ring_coins(g, ring); P.pic(g, f'other ring {turn}')
            P.expect(not all(c.spent for c in found), 'the other ring looks collected')
        finally: g.close()
    return 'after one of the two rings is collected and the bay loads again, the other still has its coins'


def leaving_star_scene():
    g = start('star scene', 2)
    try:
        go(g)
        for _ in range(7): grab(g, next(c for c in coins(g, 'bhvRedCoin').values() if not c.spent).at)
        last = next(c for c in coins(g, 'bhvRedCoin').values() if not c.spent)
        g.place(-2713, 152, 5778)
        g.wait(lambda: g.mario('action', 'I') == IDLE, 15, 'Mario to stand still')
        g.set_obj(last.at, 'oPosX', '3f', *g.mario('pos', '3f'))  # so he needn't move for it
        g.wait(lambda: g.r('gCameraShowsStar', 'B'), 10, 'the camera to show the star')
        M.pause_and_choose(g, 1)
        g.wait(lambda: g.level() == CASTLE, 15, 'the castle')
        time.sleep(1)
        P.expect(not g.r('gCameraShowsStar', 'B'), "the castle's rooms are drawn as if a star was being shown")
    finally: g.close()
    return "leaving while the camera shows a star doesn't upset the next level's rooms"


TESTS = [survives, leaving, hundred, red_star, secrets, enemies, slots_and_off, twin_rings, leaving_star_scene]
if __name__ == '__main__':
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
