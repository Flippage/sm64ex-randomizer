"""Plays the basics in the real game: a star and its door, a cap switch, Bowser 1 and his key, the last Bowser, and saving.

Usage: python tests/rando/play_basics.py <folder for pictures and saves> [parts]
Mario is moved straight to things, but the game's own code does the collecting, opening and saving.
"""
import traceback, concurrent.futures as F, os, shutil, sys, time
import drive

OUT = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else '.'
CASTLE, BOB, GROUNDS, WF, TOTWC, BOWSER_1, BOWSER_3 = 6, 9, 16, 24, 29, 30, 34
KEY_1, WING_CAP, BASEMENT_OPEN = 1 << 4, 1 << 1, 1 << 6
DIALOG_BUTTON = 'a'
CALM = 'SMR2-1-131598-3'  # nothing shuffled: usual doors, keys and entrances


def pic(g, name): g.shot(os.path.join(g.save, name + '.png'))


def press_until(g, cond, timeout, what, button=DIALOG_BUTTON):
    end = time.time() + timeout
    while time.time() < end:
        if cond(): return
        g.press(button, after=0.5)
    pic(g, 'stuck')
    raise RuntimeError(f'timed out waiting for {what} (level {g.level()}, action {g.mario("action", "I"):#x})')


def read_messages(g, quiet=2.0):
    """Presses A through any message until none has shown for a while."""
    last, end = time.time(), time.time() + 40
    while time.time() - last < quiet:
        if time.time() > end: raise RuntimeError('a message never closed')
        if g.r('gDialogID', 'h') != -1:
            g.press(DIALOG_BUTTON, after=0.3)
            last = time.time()
        time.sleep(0.05)


def expect(ok, what):
    if not ok: raise RuntimeError('wrong: ' + what)


def open_game(name, n, fresh=True):
    save = os.path.join(OUT, name)
    if fresh: shutil.rmtree(save, ignore_errors=True)
    args = ['--slot', '1', '--new', CALM] if fresh else ['--slot', '1', '--continue']
    g = drive.Game(save, size=(960, 540), args=args, pos=(20 + 300 * n, 20 + 150 * n))
    try: g.start_slot()
    except Exception: g.close(); raise
    return g


def enter(g, level):
    g.warp(level)
    g.wait(lambda: g.level() == level, 10, f'level {level}')
    time.sleep(1.5)


def enter_act(g, level, course, act):
    """Goes into a course through its star screen, choosing an act even when the save hasn't reached it."""
    slot = g.r('gCurrSaveFileNum', 'h') - 1
    at = slot * 2 * g.i['SaveFile.size'] + g.i['SaveFile.courseStars'] + course - 1
    real = g.r('gSaveBuffer', 'B', at)
    g.w('gSaveBuffer', 'B', real | 0x3F, off=at)
    enter(g, level)
    g.w('gSaveBuffer', 'B', real, off=at)  # the star screen has read it, and the level must see the real stars
    g.w('sSelectableStarIndex', 'b', act - 1)
    time.sleep(0.2)
    g.w('sSelectedActIndex', 'b', act - 1)
    press_until(g, lambda: any(g.objects('bhvMario')), 15, 'the course to start')
    expect(g.r('gCurrActNum', 'h') == act, f"act {g.r('gCurrActNum', 'h')} started instead of {act}")


def star_and_door():
    g = open_game('star', 0)
    try:
        enter(g, BOB)
        press_until(g, lambda: any(g.objects('bhvStar')), 15, 'Bob-omb Battlefield to start')
        read_messages(g)
        star = next(g.objects('bhvStar'))
        pos = g.obj(star, 'oPosX', '3f')
        g.place(pos[0], pos[1] - 60, pos[2])
        g.wait(lambda: g.saved()[1][0] != 0, 8, 'the star to count')
        time.sleep(1); pic(g, '1_star')
        press_until(g, lambda: g.level() == CASTLE, 25, 'the castle after the star')
        time.sleep(3)
        press_until(g, lambda: g.mario('numStars', 'h') == 1 and g.mario('action', 'I') == 0x0C400201, 15, 'saving')
        # The door to Whomp's Fortress needs one star. Walk through it with the stick.
        g.place(256, 0, -900, -0x8000)
        time.sleep(1)
        g.walk(-0x8000, lambda: g.r('gDialogID', 'h') != -1, 20)
        time.sleep(1); pic(g, '2a_door_message')
        read_messages(g, quiet=4)
        time.sleep(1.5); pic(g, '2_door')
        expect(g.mario('pos', '3f')[2] < -1100, "the one-star door didn't open")
    finally: g.close()
    g = open_game('star', 0, fresh=False)
    try:
        expect(g.saved()[1][0] == 1 << 5 and g.mario('numStars', 'h') == 1, f'star after reload {g.saved()}')
        pic(g, '3_reloaded')
    finally: g.close()
    return "star collected, Whomp's Fortress door opened, star still there after a restart"


def cap_switch():
    g = open_game('cap', 1)
    try:
        enter(g, TOTWC)
        switch = g.wait(lambda: next(g.objects('bhvCapSwitch'), None), 10, 'the cap switch')
        read_messages(g)
        x, y, z = g.obj(switch, 'oPosX', '3f')
        g.set_mario('action', 'I', 0x0100088C)  # falling, not flying
        g.set_mario('forwardVel', 'f', 0)
        g.place(x, y + 150, z)
        g.wait(lambda: g.saved()[0] & WING_CAP, 10, 'the switch to press')
        g.set_mario('forwardVel', 'f', 0); g.place(x, g.mario('pos', '3f')[1], z)  # it can be on a slope, and he slides off
        time.sleep(2); pic(g, '1_switch')
        press_until(g, lambda: g.obj(switch, 'oAction', 'i') == 3, 15, 'the switch dialog')
        g.set_mario('action', 'I', 0x0100088C)
        g.place(3000, -4000, 3000)  # leave through the bottom
        press_until(g, lambda: g.level() != TOTWC, 25, 'leaving the switch level')
        time.sleep(5); pic(g, '2_left')
    finally: g.close()
    g = open_game('cap', 1, fresh=False)
    try: expect(g.saved()[0] & WING_CAP, f'wing cap after reload {g.saved()[0]:#x}')
    finally: g.close()
    return 'red switch pressed and still pressed after a restart'


def bowser_key():
    g = open_game('key', 2)
    try:
        enter(g, BOWSER_1)
        bowser = g.wait(lambda: next(g.objects('bhvBowser'), None), 10, 'Bowser')
        press_until(g, lambda: g.obj(bowser, 'oAction', 'i') not in (5, 6), 25, 'the Bowser fight to start')
        time.sleep(2); pic(g, '1_bowser')
        g.set_obj(bowser, 'oHealth', 'i', 0)
        g.set_obj(bowser, 'oAction', 'i', 4)  # beaten, as after the last throw
        g.set_obj(bowser, 'oSubAction', 'i', 0)
        end = time.time() + 30
        while not any(g.objects('bhvBowserKey')) and time.time() < end:
            if g.obj(bowser, 'oSubAction', 'i') >= 2:
                x, y, z = g.obj(bowser, 'oPosX', '3f')
                m = g.mario('pos', '3f')
                if abs(m[0] - x) + abs(m[2] - z) > 700:
                    # Stand between Bowser and the middle of the arena, facing him.
                    g.place(x * 0.8, y + 20, z * 0.8, 0 if z > 0 else -0x8000)
                g.press('a', after=0.4)
            time.sleep(0.1)
        expect(any(g.objects('bhvBowserKey')), "Bowser didn't leave a key")
        time.sleep(3)
        key = next(g.objects('bhvBowserKey'))
        g.place(*g.obj(key, 'oPosX', '3f'))
        g.wait(lambda: g.saved()[0] & KEY_1, 10, 'the key to count')
        time.sleep(1); pic(g, '2_key')
        press_until(g, lambda: g.level() == CASTLE, 30, 'the castle after Bowser')
        time.sleep(3)
        press_until(g, lambda: g.mario('action', 'I') == 0x0C400201, 25, 'saving')
    finally: g.close()
    g = open_game('key', 2, fresh=False)
    try:
        expect(g.saved()[0] & KEY_1, f'key after reload {g.saved()[0]:#x}')
        enter_castle(g)
        # The basement door, at the bottom of the stairs.
        g.place(-1023, -1074, 780, 0)
        time.sleep(1.5); pic(g, '3_key_door')
        g.walk(0, lambda: g.saved()[0] & BASEMENT_OPEN, 25)
        time.sleep(2); pic(g, '4_unlocked')
        expect(g.saved()[0] & BASEMENT_OPEN, "the key didn't open the basement")
    finally: g.close()
    return 'Bowser beaten, key kept after a restart, basement door unlocked with it'


def last_bowser():
    """The star he leaves marks the run as beaten at once, before the ending has played."""
    run = lambda g: open(next(os.path.join(g.save, f) for f in os.listdir(g.save) if f.endswith('.run'))).read()
    g = open_game('last', 0)
    try:
        enter(g, BOWSER_3)
        bowser = g.wait(lambda: next(g.objects('bhvBowser'), None), 10, 'Bowser')
        press_until(g, lambda: g.obj(bowser, 'oAction', 'i') not in (5, 6), 25, 'the Bowser fight to start')
        time.sleep(2)
        expect('beaten' not in run(g), 'beaten before the fight')
        g.set_obj(bowser, 'oHealth', 'i', 0)
        g.set_obj(bowser, 'oAction', 'i', 4)  # beaten, as after the last throw
        g.set_obj(bowser, 'oSubAction', 'i', 0)
        end = time.time() + 40
        while not any(g.objects('bhvGrandStar')) and time.time() < end:
            if g.obj(bowser, 'oSubAction', 'i') >= 2:
                x, y, z = g.obj(bowser, 'oPosX', '3f')
                m = g.mario('pos', '3f')
                if abs(m[0] - x) + abs(m[2] - z) > 700: g.place(x * 0.8, y + 20, z * 0.8, 0 if z > 0 else -0x8000)
                g.press('a', after=0.4)
            time.sleep(0.1)
        star = next(g.objects('bhvGrandStar'))
        g.wait(lambda: g.obj(star, 'oAction', 'i') == 2, 20, 'the star to land')
        expect('beaten' not in run(g), 'beaten before the star')
        g.place(*g.obj(star, 'oPosX', '3f'))
        g.wait(lambda: run(g).endswith('beaten=1\n'), 5, 'the run to be marked as beaten')
        pic(g, 'star')
        g.p.kill()  # as when the PC stops
    finally: g.close()
    g = open_game('last', 0, fresh=False)
    try: expect(run(g).count('beaten=1') == 1, f'after going on with it: {run(g)}')
    finally: g.close()
    return 'the run is marked as beaten, and can be played on'


def enter_castle(g):
    g.warp(CASTLE, 1, 0)
    g.wait(lambda: g.level() == CASTLE, 10, 'the castle')
    time.sleep(4)
    press_until(g, lambda: g.mario('action', 'I') == 0x0C400201, 25, 'the castle welcome')


def run_parts(parts):
    """Runs the parts at the same time and prints a line for each. True if any failed."""
    failed = 0
    with F.ThreadPoolExecutor(len(parts)) as ex:
        for f, job in [(f, ex.submit(f)) for f in parts]:
            try: print(f'PASS: {f.__name__}: {job.result()}')
            except Exception as e: failed += 1; print(f'FAIL: {f.__name__}: {e!r} at line {[t.lineno for t in traceback.extract_tb(e.__traceback__)][1:]}')
    return failed > 0


if __name__ == '__main__':
    only = sys.argv[2:]
    sys.exit(run_parts([p for p in (star_and_door, cap_switch, bowser_key, last_bowser) if not only or p.__name__ in only]))
