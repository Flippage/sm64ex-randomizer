"""Plays with the launcher's smaller extras: each does its job when it's on, and nothing when it's off.

Usage: python tests/rando/play_extras.py <folder for pictures and saves> [test names]
"""
import sys, time
import play_basics as P, play_keep as K

AIRBORNE_COINS, SKIP_STAR_SPAWN, SKIP_CANNON, SKIP_POPUPS, SHELL_BLOCKS = 4, 8, 16, 32, 64
BOB, WF, CCM, BBH, SSL, SL, THI = (9, 1), (24, 2), (5, 4), (4, 5), (8, 8), (10, 10), (13, 13)
TOTWC, BOWSER_1, WING_CAP, BOSS_MUSIC = 29, 30, 1 << 1, 0x16
FALLING, FLYING, JUMPING = 0x0100088C, 0x10880899, 0x03000880
PREPARE_CANNON, STAR_CUTSCENES, TIME_STOP = 150, (173, 176), 2


def game(name, n, extras, settings=K.USUAL_STARTS): return K.start(name, n, code=f'SMR1-{K.SEED}-{settings}-{2 | extras}')
def camera_scene(g): return g.r(g.r('gCamera', 'Q'), 'B', g.i['Camera.cutscene'])
def first(g, bhv, ok=lambda o: True): return next((o for o in g.objects(bhv) if ok(o)), None)
def kind(g, at): return g.obj(at, 'oBehParams', 'I') >> 16 & 0xFF


def on_and_off(name, n, extra, play):
    """Plays the same thing with the extra on and off. play returns what happened."""
    out = []
    for on in (True, False):
        g = game(f'{name}_{"on" if on else "off"}', n, extra if on else 0)
        try: out.append(play(g))
        except Exception: P.pic(g, 'failed'); raise
        finally: g.close()
    return out


def airborne_coins():
    def play(g):
        K.go(g, 1, *BOB)
        def reached(action, away):
            coin = next(c for c in K.coins(g, 'bhvRedCoin').values() if not c.spent)
            x, y, z = g.obj(coin.at, 'oPosX', '3f')
            taken = lambda: not g.obj(coin.at, 'activeFlags', 'h') & 1  # this one: others may be near too
            g.place(x + 2000, y + 300, z); time.sleep(0.1)  # so the last try's place can't count
            end = time.time() + 0.6
            while time.time() < end and not taken():
                K.settle(g); g.place(x + away, y, z); g.set_mario('forwardVel', 'f', 0.0); g.set_mario('action', 'I', action); time.sleep(0.01)
            got = taken()
            g.set_mario('action', 'I', FALLING)
            return got
        return reached(JUMPING, 220), reached(FLYING, 450), reached(FLYING, 220)
    on, off = on_and_off('airborne', 0, AIRBORNE_COINS, play)
    P.expect(on == (False, False, True), f'on: jumping near, flying far, flying near reached {on}')
    P.expect(off == (False, False, False), f'off: {off}')
    return 'a coin 220 away is collected while flying, not while jumping, and never with it off'


def star_spawns():
    def play(g):
        K.go(g, 1, *WF)
        def watch(start):
            """What showed while the star appeared, and how long until Mario could take it."""
            start(); began, scenes, stopped = time.time(), set(), False
            while time.time() < began + 12:
                scenes.add(camera_scene(g)); stopped |= bool(g.r('gTimeStopState', 'I') & TIME_STOP)
                star = first(g, 'bhvStarSpawnCoordinates') or first(g, 'bhvSpawnedStar') or first(g, 'bhvSpawnedStarNoLevelExit')
                if star and g.obj(star, 'oAction', 'i') == 3 and not g.r('gTimeStopState', 'I') & TIME_STOP: break
                time.sleep(0.01)
            else: raise RuntimeError('no star appeared')
            took = time.time() - began
            x, y, z = g.obj(star, 'oPosX', '3f')
            before = g.saved()[1]
            for _ in range(60):
                if g.saved()[1] != before: break
                K.settle(g); g.place(x, y - 60, z); time.sleep(0.05)
            P.expect(g.saved()[1] != before, "the star that appeared couldn't be taken")
            return bool(scenes & set(STAR_CUTSCENES)), stopped, took
        return watch(lambda: g.set_obj(first(g, 'bhvHiddenRedCoinStar'), 'oHiddenStarTriggerCounter', 'i', 8))
    def hundred(g):
        K.go(g, 1, *WF)
        g.set_mario('numCoins', 'h', 99)
        g.set_mario('numCoins', 'h', 99)
        coin = next(c for c in K.coins(g, 'bhvRedCoin').values() if not c.spent)
        end, seen, stopped = time.time() + 8, False, False
        while time.time() < end:
            star = first(g, 'bhvSpawnedStar') or first(g, 'bhvSpawnedStarNoLevelExit')
            if not star and K.count(g) < 100:
                K.settle(g); x, y, z = coin.pos; g.place(x, y - 20, z)
            seen |= camera_scene(g) in STAR_CUTSCENES; stopped |= bool(g.r('gTimeStopState', 'I') & TIME_STOP)
            if star and g.obj(star, 'oAction', 'i') == 3: return seen, stopped
            time.sleep(0.01)
        raise RuntimeError(f'no star for 100 coins, {K.count(g)} coins')
    on, off = on_and_off('star_spawn', 1, SKIP_STAR_SPAWN, play)
    P.expect(on[:2] == (False, False) and on[2] < 1, f'on: camera cut, time stopped, seconds {on}')
    P.expect(off[:2] == (True, True), f'off: {off}')
    on100, off100 = on_and_off('star_hundred', 1, SKIP_STAR_SPAWN, hundred)
    P.expect(on100 == (False, False) and off100 == (True, True), f'100 coins: {on100} on, {off100} off')
    return f'red coin and 100 coin stars appear at once ({on[2]:.1f} s instead of {off[2]:.1f}) and can be taken'


def box_star():
    def play(g):
        K.go(g, 1, *BOB)
        box = first(g, 'bhvExclamationBox')
        y = g.obj(box, 'oPosX', '3f')[1]
        g.set_obj(box, 'oBehParams', 'I', 0x00080000); g.set_obj(box, 'oBehParams2ndByte', 'i', 8); g.set_obj(box, 'oAction', 'i', 4)
        star = g.wait(lambda: first(g, 'bhvSpawnedStar'), 5, 'the star')
        time.sleep(6); K.settle(g)
        off = g.obj(star, 'oPosX', '3f')[1] - y
        P.expect(abs(off) < 600, f'the star is {off:.0f} above its box')
        x, y, z = g.obj(star, 'oPosX', '3f')
        for _ in range(40):
            if g.saved()[1][0]: return True
            K.settle(g); g.place(x, y - 60, z); time.sleep(0.05)
        return False
    P.expect(on_and_off('box_star', 1, SKIP_STAR_SPAWN, play) == [True, True], "the star couldn't be taken")
    return 'a star from a box stays there until it is taken'


def cannon():
    def play(g):
        K.go(g, 1, *WF)
        buddy = first(g, 'bhvBobombBuddyOpensCannon')
        x, y, z = g.obj(buddy, 'oPosX', '3f')
        g.place(x, y, z + 130, -0x8000); time.sleep(0.6)
        scenes, end = set(), time.time() + 45
        g.press('b')
        while time.time() < end:
            scenes.add(camera_scene(g))
            if g.r('gDialogID', 'h') != -1: g.press('a', after=0.15)
            if first(g, 'bhvCannon') and g.mario('action', 'I') == K.IDLE: return PREPARE_CANNON in scenes
            time.sleep(0.02)
        raise RuntimeError('the cannon never opened')
    on, off = on_and_off('cannon', 2, SKIP_CANNON, play)
    P.expect(not on, 'the camera still went to the cannon'); P.expect(off, 'the camera skipped the cannon with it off')
    return 'the cannon opens without the camera leaving Mario'


def shell_blocks():
    def play(g):
        K.go(g, 1, *SSL)
        box = first(g, 'bhvExclamationBox')
        g.set_obj(box, 'oBehParams', 'I', 0x00030000); g.set_obj(box, 'oBehParams2ndByte', 'i', 3); g.set_obj(box, 'oAction', 'i', 4)
        g.wait(lambda: first(g, 'bhvKoopaShell'), 3, 'the shell')
        time.sleep(11)  # longer than cap boxes take to come back
        early = first(g, 'bhvExclamationBox', lambda o: o == box) and g.obj(box, 'oAction', 'i') == 2
        for shell in list(g.objects('bhvKoopaShell')): g.set_obj(shell, 'activeFlags', 'h', 0)
        time.sleep(1)
        back = bool(first(g, 'bhvExclamationBox', lambda o: o == box)) and g.obj(box, 'oAction', 'i') == 2
        return bool(early), back
    on, off = on_and_off('shell', 0, SHELL_BLOCKS, play)
    P.expect(on == (False, True), f'on: back while the shell was there, back after: {on}')
    P.expect(off == (False, False), f'off: {off}')
    return 'the shell block comes back once its shell is gone, not before, and not with it off'


class Quiet:
    """Notices any text box until the end of a step."""
    def __init__(self, g): self.g = g

    def until(self, what, cond, timeout=10, keep=lambda: None):
        end = time.time() + timeout
        while time.time() < end:
            box = self.g.r('gDialogID', 'h')
            if box != -1: raise RuntimeError(f'text box {box} showed: {what}')
            if cond(): return
            K.settle(self.g); keep(); time.sleep(0.02)
        raise RuntimeError(f'never happened: {what}')

    def still(self, what, seconds=2.5, keep=lambda: None):
        end = time.time() + seconds
        self.until(what, lambda: time.time() > end, seconds + 1, keep)

    def free(self, what):
        self.until(what + ', and Mario can move', lambda: not self.g.r('gTimeStopState', 'I') & TIME_STOP
                   and camera_scene(self.g) == 0 and self.g.mario('action', 'I') not in (0x20001305, 0x20001306))


def near(g, at, away=300, up=0):
    """Mario stands beside something. Returns what keeps him there."""
    def stay():
        x, y, z = g.obj(at, 'oPosX', '3f'); g.set_mario('action', 'I', K.IDLE); g.place(x, y + up, z + away, -0x8000)
    return stay


def act(g, at, n, sub=0, timer=0):
    g.set_obj(at, 'oSubAction', 'i', sub); g.set_obj(at, 'oAction', 'i', n)


def star_appears(g): return first(g, 'bhvStarSpawnCoordinates') is not None


def popup_levels():
    g = game('popup_levels', 0, SKIP_POPUPS)
    try:
        q, state = Quiet(g), lambda o, f='oAction': g.obj(o, f, 'i')
        P.enter_act(g, *WF, 1); q.still("Whomp's Fortress")
        king = first(g, 'bhvWhompKingBoss')
        q.until('the Whomp King starts to fight', lambda: state(king) == 2, keep=near(g, king)); q.free('the Whomp King')
        P.expect(BOSS_MUSIC == g.r('sBackgroundMusicQueue', 'B'), 'no boss music')
        act(g, king, 8); q.until("the Whomp King's star", lambda: star_appears(g))
        P.enter_act(g, *BOB, 2); q.still('Bob-omb Battlefield')
        king = first(g, 'bhvKingBobomb')
        q.until('King Bob-omb starts to fight', lambda: state(king) == 2, keep=near(g, king)); q.free('King Bob-omb')
        act(g, king, 5, 4); q.until('King Bob-omb after a throw off the hill', lambda: state(king) == 2, keep=near(g, king))
        act(g, king, 7); q.until("King Bob-omb's star", lambda: star_appears(g))
        P.enter_act(g, *BOB, 2)
        koopa = first(g, 'bhvKoopaTheQuick')
        q.until('Koopa the Quick starts to race', lambda: state(koopa) == 3, keep=near(g, koopa, 200)); time.sleep(1)
        q.until('the race goes on', lambda: g.obj(koopa, 'oForwardVel', 'f') > 5, 15); q.free('the race')
        g.set_obj(g.obj(koopa, 'parentObj', 'Q'), 'oKoopaRaceEndpointRaceStatus', 'i', 1); act(g, koopa, 6)
        q.until("Koopa the Quick's star", lambda: star_appears(g))
    finally: P.pic(g, 'end'); g.close()
    return 'the Whomp King, King Bob-omb and Koopa the Quick say nothing'


def popup_snow():
    g = game('popup_snow', 1, SKIP_POPUPS)
    try:
        q, state = Quiet(g), lambda o, f='oAction': g.obj(o, f, 'i')
        P.enter_act(g, *CCM, 2); q.still('Cool, Cool Mountain')
        body, head, mother = first(g, 'bhvSnowmansBottom'), first(g, 'bhvSnowmansHead'), first(g, 'bhvTuxiesMother')
        P.expect(state(head) == 1, 'the head waits for a talk')
        q.until('the snowman starts to roll', lambda: state(body) == 1, keep=near(g, body)); q.free('the snowman')
        act(g, head, 4); q.until("the snowman's star", lambda: star_appears(g))
        q.until('the penguin mother asked', lambda: state(mother, 'oSubAction') == 2, keep=near(g, mother, 250)); q.free('the mother')
        g.change_area(2)
        racer = first(g, 'bhvRacingPenguin')
        q.until('the penguin starts to race', lambda: state(racer) in (2, 3), keep=near(g, racer, 250)); q.free('the penguin')
        for star in list(g.objects('bhvStarSpawnCoordinates')): g.set_obj(star, 'activeFlags', 'h', 0)
        g.set_obj(racer, 'oRacingPenguinMarioWon', 'i', 1); act(g, racer, 5)
        q.until("the penguin's star", lambda: star_appears(g), 20)
        P.enter_act(g, *SL, 1)
        wind = first(g, 'bhvSLSnowmanWind')
        def bridge(): g.set_mario('action', 'I', K.IDLE); g.place(1100, 3330, 1164)
        q.still("the snowman's wind", 3, bridge)
        P.expect(first(g, 'bhvSLSnowmanWind') == wind, 'the wind is gone')
    finally: P.pic(g, 'end'); g.close()
    return 'the snowmen, the penguin mother and the racing penguin say nothing'


def popup_bosses():
    g = game('popup_bosses', 2, SKIP_POPUPS)
    try:
        q, state = Quiet(g), lambda o, f='oAction': g.obj(o, f, 'i')
        P.enter_act(g, *BBH, 1)
        boo = first(g, 'bhvGhostHuntBoo')
        act(g, boo, 4); q.until('a ghost is gone', lambda: g.obj(boo, 'activeFlags', 'h') & 1 == 0 or g.obj(boo, 'oAction', 'i') != 4)
        P.enter_act(g, *THI, 1); g.change_area(3)
        wiggler = first(g, 'bhvWigglerHead')
        q.until('Wiggler wakes', lambda: state(wiggler, 'oWigglerTextStatus') == 2, keep=near(g, wiggler, 600, 300)); q.free('Wiggler')
        g.set_obj(wiggler, 'oWigglerSquishSpeed', 'f', 0.4); health = state(wiggler, 'oHealth'); act(g, wiggler, 3)
        q.until('Wiggler is hurt', lambda: state(wiggler, 'oHealth') == health - 1); q.free('Wiggler')
        P.enter_act(g, *SSL, 1); g.change_area(2)
        g.wait(lambda: (g.place(0, 300, -1350), g.r('gCurrAreaIndex', 'h') == 3)[1], 10, "Eyerok's room"); time.sleep(1)
        boss = first(g, 'bhvEyerokBoss')
        act(g, boss, 2); q.until('Eyerok fights', lambda: state(boss) == 3); q.free('Eyerok')
        act(g, boss, 4); q.until("Eyerok's star", lambda: star_appears(g))
        P.enter(g, BOWSER_1)
        bowser = g.wait(lambda: first(g, 'bhvBowser'), 10, 'Bowser')
        q.until('Bowser fights', lambda: state(bowser) not in (5, 6), 25)
        g.set_obj(bowser, 'oHealth', 'i', 0); act(g, bowser, 4)
        g.place(1500, 400, 1500)
        q.until('the key', lambda: first(g, 'bhvBowserKey') is not None, 25)
        P.enter(g, TOTWC)
        switch = g.wait(lambda: first(g, 'bhvCapSwitch'), 10, 'the cap switch')
        q.still('the cap course')
        x, y, z = g.obj(switch, 'oPosX', '3f')
        g.set_mario('action', 'I', FALLING); g.place(x, y + 150, z)
        q.until('the switch is down', lambda: state(switch) == 3); q.free('the switch')
        P.expect(g.saved()[0] & WING_CAP, 'the cap was not kept')
        g.p.kill(); g.p.wait(5)
    finally:
        if g.p.poll() is None: P.pic(g, 'end')
        g.close()
    g = K.start('popup_bosses', 2, code=None, fresh=False)
    try: P.expect(g.saved()[0] & WING_CAP, 'the cap switch was not saved')
    finally: g.close()
    return 'the ghosts, Wiggler, Eyerok, Bowser and the cap switch say nothing, and the switch is saved'


def popups_stay_when_off():
    g = game('popup_off', 0, 0)
    try:
        P.enter_act(g, *WF, 1)
        P.read_messages(g)
        king = first(g, 'bhvWhompKingBoss')
        stay, end = near(g, king), time.time() + 8
        while g.r('gDialogID', 'h') == -1 and time.time() < end:
            if g.obj(king, 'oSubAction', 'i') == 0: stay()
            time.sleep(0.05)
        P.expect(g.r('gDialogID', 'h') == 114, "the Whomp King didn't speak")
    finally: g.close()
    return 'with it off the Whomp King still speaks'


TESTS = [airborne_coins, star_spawns, box_star, cannon, shell_blocks, popup_levels, popup_snow, popup_bosses, popups_stay_when_off]
if __name__ == '__main__':
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
