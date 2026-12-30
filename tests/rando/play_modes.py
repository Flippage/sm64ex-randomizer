"""Checks shuffled entrances, exits, star doors, nonstop and the green demon in the real game.

Usage: python tests/rando/play_modes.py <folder for pictures and saves>
"""
import os, sys, time
import drive, play_basics as P
from play_run import folder

P.OUT = OUT = os.path.abspath(sys.argv[1])
CASTLE, HMC, SSL, BOB, JRB, GROUNDS, WF, COURTYARD = 6, 7, 8, 9, 12, 16, 24, 26
SEED = 217
IDLE, BASEMENT = 0x0C400201, 3
THI, BITDW = 13, 17
# Leaving as if dead, and lying on the floor after it
DYING = {0x00001928, 0x00001929, 0x0000192A, 0x0000192C, 0x00020460, 0x00020467}
DOOR_WF, DOOR_BITDW = 0, 4  # places in gRequiredStars


def code(warps=1, exits=0, nonstop=0, demon=0, doors=1):
    return f'SMR2-{SEED:05}-{warps << 16 | exits << 14 | nonstop << 11 | 1 << 9 | doors << 6 | 7 << 1 | demon}-3'


def new_game(name, n, **settings):
    g = drive.Game(folder(name), size=(960, 540), args=['--slot', '1', '--new', code(**settings)],
                   pos=(20 + 240 * n, 20 + 100 * n))
    try: g.start_slot()
    except Exception: g.close(); raise
    return g


def nodes(g):
    """The area's warps: {id: (level, area, node, object)}, and the levels its paintings lead to."""
    area = g.r('gCurrentArea', 'Q')
    at, warps = g.r(area, 'Q', g.i['Area.warpNodes']), {}
    while at:
        id_, *to, obj, at = g.r(at, 'BBBBxxxxQQ')
        warps[id_] = (*to, obj)
    paint = g.r(area, 'Q', g.i['Area.paintingWarpNodes'])
    return warps, [g.r(paint, 'BBBB', 4 * i)[1] for i in range(45)] if paint else []


def dest(g, level): return g.r('gWarpDestinations', 'B', level)


def jump_in_bob_painting(g):
    P.enter_castle(g)
    g.place(-5290, 420, -460, -0x4000)
    P.press_until(g, lambda: g.level() != CASTLE, 15, 'the painting to take Mario in')
    P.press_until(g, lambda: any(g.objects('bhvMario')) and g.mario('action', 'I') != 0, 15, 'the level to start')
    time.sleep(2)
    P.read_messages(g)


def expect_arrival(g, area, node, what):
    P.press_until(g, lambda: g.level() == CASTLE and any(g.objects('bhvMario')), 30, 'the castle')
    time.sleep(0.5)
    P.pic(g, 'arrived')
    here = g.r(g.r('gCurrentArea', 'Q'), 'b')
    P.expect(here == area, f'{what}: area {here}, not {area}')
    spot = g.obj(nodes(g)[0][node][3], 'oPosX', '3f')
    m = g.mario('pos', '3f')
    P.expect(abs(m[0] - spot[0]) + abs(m[2] - spot[2]) < 1500, f'{what}: at {m}, not near {spot}')


def die(g):
    g.set_mario('health', 'h', 0xFF)


def every_entrance():
    g = new_game('every entrance', 0)
    try:
        want = list(g.raw('gWarpDestinations', 37))
        P.expect(want[BOB] == SSL, f'this seed puts level {want[BOB]} behind the first painting')
        paintings, doors = set(), set()
        for level, area in ((CASTLE, 1), (CASTLE, 2), (CASTLE, 3), (GROUNDS, 1), (COURTYARD, 1)):
            g.warp(level, area, 0 if level == CASTLE else 1)
            g.wait(lambda: g.level() == level and any(g.objects('bhvMario'))
                   and g.r(g.r('gCurrentArea', 'Q'), 'b') == area, 10, f'level {level} area {area}')
            time.sleep(0.5)
            warps, p = nodes(g)
            paintings |= set(p)
            doors |= {to[0] for to in warps.values()}
            if (level, area) == (CASTLE, 1):
                P.expect(p[:9] == [want[BOB]] * 3 + [want[5]] * 3 + [want[WF]] * 3, f'first floor paintings: {p[:9]}')
        P.enter_act(g, HMC, 6, 1)
        doors |= {to[0] for to in nodes(g)[0].values()}
        missing = {w for w in want if w} - paintings - doors
        P.expect(not missing, f'levels no entrance leads to: {missing}')
    finally: g.close()
    return "each painting and hole leads where the seed says, and every level can be reached"


def exits_adjusted():
    g = new_game('exits on', 1, exits=1)
    try:
        jump_in_bob_painting(g)
        P.expect(g.level() == SSL, f'the first painting led to level {g.level()}')
        die(g)
        expect_arrival(g, 1, 0x64, 'after dying with adjusted exits')
    finally: g.close()
    return 'Mario leaves through the painting he jumped into'


def exits_usual():
    g = new_game('exits off', 2)
    try:
        jump_in_bob_painting(g)
        P.expect(g.level() == SSL, f'the first painting led to level {g.level()}')
        die(g)
        expect_arrival(g, 3, 0x65, 'after dying with usual exits')
    finally: g.close()
    return "Mario leaves by the level's own painting"


def give_stars(g, n):
    flags = g.r('gSaveBuffer', 'I', g.i['SaveFile.flags'])
    g.w('gSaveBuffer', 'I', flags | 1, off=g.i['SaveFile.flags'])
    for c in range(15):
        g.w('gSaveBuffer', 'B', (1 << max(0, min(7, n - 7 * c))) - 1, off=g.i['SaveFile.courseStars'] + c)
    g.set_mario('numStars', 'h', n)


def free(g):
    """Waits until Mario stands still, so a door he is going through doesn't carry him on."""
    g.wait(lambda: g.mario('action', 'I') == IDLE, 10, 'Mario to stand still')


def star_doors():
    g = new_game('doors', 3)
    try:
        P.enter_castle(g)
        for what, req, at, yaw, through in (
                ('door', DOOR_WF, (256, 0, -900), -0x8000, lambda m: m[2] < -1100),
                ('star door', DOOR_BITDW, (-2510, 512, -1320), -0x6000, lambda m: m[0] + m[2] < -4250)):
            stars = g.r('gRequiredStars', 'B', req)
            P.expect(stars > 1, f'the {what} needs {stars}: pick another seed')
            give_stars(g, stars - 1)
            free(g)
            g.place(*at, yaw)
            time.sleep(1)
            g.walk(yaw, lambda: g.r('gDialogID', 'h') != -1, 10)
            time.sleep(1.5)
            said = g.r('gDialogID', 'h'), g.r('gDialogVariable', 'i')
            P.pic(g, what + ' closed')
            P.expect(said == (24, 1), f'{what} one star short: message {said}, Mario at {g.mario("pos", "3f")}, action {g.mario("action", "I"):#x}')
            P.read_messages(g)
            give_stars(g, stars)
            free(g)
            g.place(*at, yaw)
            time.sleep(1)
            g.walk(yaw, lambda: through(g.mario('pos', '3f')), 12)
            P.pic(g, what + ' open')
            P.expect(through(g.mario('pos', '3f')), f'{what} stayed shut with {stars} stars')
        # Without the castle's structure kept, Bowser's key isn't needed.
        free(g)
        g.place(-1023, -1074, 780, 0)
        time.sleep(1)
        in_basement = lambda: g.r(g.r('gCurrentArea', 'Q'), 'b') == BASEMENT
        g.walk(0, in_basement, 20)
        time.sleep(1); P.pic(g, 'basement')
        P.expect(in_basement(), "the basement door didn't open")
    finally: g.close()
    return 'doors stay shut one star short, saying so, and open with enough; no key is needed'


def take_star(g):
    star = g.wait(lambda: next(g.objects('bhvStar'), None), 10, 'a star')
    P.read_messages(g)
    g.w('gSaveBuffer', '15B', *[0] * 15, off=g.i['SaveFile.courseStars'])  # enter_act marks stars to open the acts
    x, y, z = g.obj(star, 'oPosX', '3f')
    g.place(x, y - 60, z)
    g.wait(lambda: sum(g.saved()[1][:15]) != 0, 8, 'the star to count')


def pause_and_choose(g, down):
    # The menu only offers to leave while Mario stands still (ACT_FLAG_PAUSE_EXIT).
    g.wait(lambda: g.mario('action', 'I') & 0x08000000, 20, 'Mario to stand still')
    g.press('start', after=1)
    for _ in range(down): g.press('down', after=0.3)
    P.pic(g, f'pause {down}')
    g.press('a', after=0.5)


def nonstop_stays():
    g = new_game('nonstop 1', 4, nonstop=1, exits=1)
    try:
        P.enter_act(g, BOB, 1, 1)
        take_star(g)
        P.press_until(g, lambda: g.mario('action', 'I') == IDLE, 20, 'Mario to stop dancing')
        P.expect(g.level() == BOB, f'Mario left for level {g.level()}')
        entrance = list(g.raw('gWarpDestinations', 37)).index(BOB)
        want = nodes(g)[0][0xF1][:3]
        pause_and_choose(g, 2)  # exit course, the third choice
        g.wait(lambda: g.level() == want[0], 15, 'the castle')
        g.wait(lambda: any(g.objects('bhvMario')), 10, 'Mario')
        P.pic(g, 'left')
        P.expect(g.r(g.r('gCurrentArea', 'Q'), 'b') == want[1], f'not in area {want[1]}, by entrance {entrance}')
    finally: g.close()
    return 'a star keeps Mario in the level, and Exit course takes him to its entrance'


def nonstop_no_dance():
    g = new_game('nonstop 2', 5, nonstop=2)
    try:
        P.enter_act(g, BOB, 1, 1)
        take_star(g)
        acts = {g.mario('action', 'I') for _ in range(40) if not time.sleep(0.05)}
        P.pic(g, 'star')
        P.expect(not acts & {0x00001302, 0x00001303, 0x00001307, 0x00001904}, f'Mario danced: {acts}')
        P.expect(g.level() == BOB, f'Mario left for level {g.level()}')
        file = open(os.path.join(g.save, 'sm64_save_file.bin'), 'rb').read()
        P.expect(sum(file[12:27]) != 0, "the star wasn't saved")
        pause_and_choose(g, 1)  # exit to lobby
        g.wait(lambda: g.level() == CASTLE, 15, 'the lobby')
        g.wait(lambda: any(g.objects('bhvMario')), 10, 'Mario')
        P.expect(g.r(g.r('gCurrentArea', 'Q'), 'b') == 1, 'not in the lobby')
    finally: g.close()
    return 'a star is saved without stopping Mario, and Exit to lobby works'


def green_demon():
    g = new_game('demon', 6, demon=1)
    try:
        P.enter_act(g, WF, 2, 1)
        P.read_messages(g)
        time.sleep(4)
        P.expect(not any(g.objects('bhvGreenDemon')), 'the demon came before Mario moved')
        g.press('a')
        g.wait(lambda: any(g.objects('bhvGreenDemon')), 8, 'the green demon')
        lives = g.mario('numLives', 'b')
        P.pic(g, 'demon')
        g.wait(lambda: g.mario('health', 'h') <= 0xFF, 40, 'the demon to catch Mario')
        P.expect(g.mario('numLives', 'b') <= lives, 'the demon gave a life')
        P.press_until(g, lambda: g.level() != WF, 20, 'Mario to leave the level')
    finally: g.close()
    return 'it appears once Mario moves, chases him and kills him'


def leaves_standing(name, n, level, course):
    """Exit course puts Mario back at the entrance on his feet, unhurt, and he can walk at once."""
    g = new_game(name, n, nonstop=1)
    try:
        if course: P.enter_act(g, level, course, 1)
        else: P.enter(g, level)
        P.read_messages(g)
        want = nodes(g)[0][0xF1][:3]
        g.wait(lambda: g.mario('action', 'I') & 0x08000000, 20, 'Mario to stand still')
        g.set_mario('health', 'h', 0x280)
        pause_and_choose(g, 2)
        g.wait(lambda: g.level() == want[0] and any(g.objects('bhvMario')), 15, 'the castle')
        begun, seen, health = time.time(), [], []
        while time.time() < begun + 8:
            action = g.mario('action', 'I')
            if action not in seen: seen.append(action)
            health.append(g.mario('health', 'h'))
            if action == IDLE: break
            time.sleep(0.02)
        took = time.time() - begun
        P.pic(g, 'standing')
        saw = f"{took:.1f} s, by {[f'{a:#x}' for a in seen]}, health {min(health):#x}"
        P.expect(g.r(g.r('gCurrentArea', 'Q'), 'b') == want[1], f'not in area {want[1]}')
        P.expect(g.mario('action', 'I') == IDLE and took < 2.5 and not DYING & set(seen), f'not on his feet: {saw}')
        P.expect(min(health[2:] or health) == 0x880, f'not in full health: {saw}')
        time.sleep(0.1)
        cutscene = g.r(g.r(g.r('gCurrentArea', 'Q'), 'Q', g.i['Area.camera']), 'B', g.i['Camera.cutscene'])
        P.expect(cutscene == 0, f'the camera is still busy with scene {cutscene}')
        x, _, z = g.mario('pos', '3f')
        g.key('up', True); time.sleep(0.6); g.key('up', False)
        x2, _, z2 = g.mario('pos', '3f')
        P.expect(abs(x2 - x) + abs(z2 - z) > 60, f'he could not walk: {(x, z)} to {(x2, z2)}')
        time.sleep(1)
        P.pic(g, 'walked')
    finally: g.close()
    return f'he stands {took:.1f} s after arriving'


def death_still_hurts():
    """Only leaving by the menu is gentle: after dying Mario still falls out of the painting."""
    g = new_game('death', 11, nonstop=1)
    try:
        P.enter_act(g, BOB, 1, 1)
        P.read_messages(g)
        die(g)
        seen = set()
        def arrived():
            seen.add(g.mario('action', 'I'))
            return g.level() == CASTLE and g.mario('action', 'I') == IDLE
        g.wait(arrived, 30, 'Mario standing in the castle')
        P.expect(DYING & seen, f'he came out as {[hex(a) for a in seen]}')
    finally: g.close()
    return 'he lands on his back, as before'


def exit_painting(): return leaves_standing('exit painting', 7, BOB, 1)


def exit_opening(): return leaves_standing('exit opening', 8, HMC, 6)


def exit_drop(): return leaves_standing('exit drop', 9, THI, 13)


def exit_pipe(): return leaves_standing('exit pipe', 10, BITDW, None)


if __name__ == '__main__':
    parts = (every_entrance, exits_adjusted, exits_usual, star_doors, nonstop_stays, nonstop_no_dance, green_demon,
             exit_painting, exit_opening, exit_drop, exit_pipe, death_still_hurts)
    only = sys.argv[2:]
    sys.exit(P.run_parts([p for p in parts if not only or p.__name__ in only]))
