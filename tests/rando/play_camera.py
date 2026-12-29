"""Plays with the free camera, which the launcher turns on for any run.

Usage: python tests/rando/play_camera.py <folder for pictures and saves> [test names]
"""
import os, sys, time
import play_basics as P, play_keep as K, play_run as R

BOB, BITDW = (9, 1), (17, 0)
FREE, ORIGINAL = ['--free-camera'], ['--original-camera']


def turn(a, b): return (b - a + 0x8000) % 0x10000 - 0x8000
def look(g): return g.r('newcam_yaw', 'h'), g.r('newcam_tilt', 'h')
def is_free(g): return g.r('newcam_active', 'B')


def after(g, key, hold=0.4):
    """How far the camera turns and tilts while a key is held."""
    time.sleep(0.8); yaw, tilt = look(g)
    g.press(key, hold=hold, after=0.5)
    now = look(g)
    return turn(yaw, now[0]), now[1] - tilt


def speeds(g, x, y=0):
    """Degrees a second it turns and tilts with the right stick held somewhere, from -128 to 127 as controllers give it."""
    pad = g._addr('gControllerPads', 3 * g.i['OSContPad.size'])  # nobody has a fourth controller
    g.w('gControllers', 'Q', pad, off=g.i['Controller.controllerData'])
    time.sleep(0.6); g.w(pad, '2b', x, y, off=g.i['OSContPad.ext_stick_x'])
    time.sleep(0.6); start, (yaw, tilt) = g.r('gGlobalTimer', 'I'), look(g)
    turned = tilted = 0
    while g.r('gGlobalTimer', 'I') < start + 12:
        now = look(g); turned += turn(yaw, now[0]); tilted += now[1] - tilt; yaw, tilt = now; time.sleep(0.01)
    frames = g.r('gGlobalTimer', 'I') - start
    g.w(pad, '2b', 0, 0, off=g.i['OSContPad.ext_stick_x']); time.sleep(1.2)
    return round(abs(turned) * 30 / frames * 360 / 0x10000), round(abs(tilted) * 30 / frames * 360 / 0x10000)


def stick_speed():
    g = K.start('stick', 1, more=FREE)
    try:
        K.go(g, 1, *BOB); K.settle(g)
        light, half, full = (speeds(g, x)[0] for x in (36, 64, 127))
        P.expect(90 <= full <= 150 and 0.4 * full <= half <= 0.6 * full and 0 < light <= 45, f'degrees a second for a light push, half and all the way: {light}, {half}, {full}')
    finally: g.close()
    return f'the stick turns it {light} degrees a second with a light push, {half} halfway and {full} all the way'


def turned_on_and_off():
    seen = []
    for args in (FREE, ORIGINAL, []):
        g = K.start('switch', 0, more=args)
        try: seen.append(is_free(g))
        finally: g.close()
        with open(os.path.join(g.save, 'sm64config.txt')) as f: seen.append('bettercam_enable true\n' in f)
    P.expect(seen == [1, True, 0, False, 0, False], f'on, saved, off, saved, not asked for, saved: {seen}')
    return 'the launcher turns it on and off, and the game remembers it'


def keys_turn_it():
    g = K.start('keys', 1, more=FREE)
    try:
        K.go(g, 1, *BOB); K.settle(g)
        P.pic(g, 'before')
        moved = {k: after(g, k) for k in ('c_left', 'c_right', 'c_up', 'c_down')}
        P.pic(g, 'after')
        P.expect(moved['c_left'][0] * moved['c_right'][0] < 0 and min(abs(moved[k][0]) for k in ('c_left', 'c_right')) > 0x400, f'turning: {moved}')
        P.expect(moved['c_up'][1] * moved['c_down'][1] < 0 and min(abs(moved[k][1]) for k in ('c_up', 'c_down')) > 0x200, f'tilting: {moved}')
        far = g.r('newcam_distance_target', 'H'); g.press('r')
        P.expect(g.r('newcam_distance_target', 'H') != far, 'R does not change the distance')
    finally: g.close()
    return 'the camera keys turn and tilt it, and R zooms'


def mario_fades():
    """Low down the camera ends up beside him, where you'd see the inside of his model."""
    def solid():
        state = g.r('gBodyStates', 'h', g.i['MarioBodyState.modelState'])
        return state & 0xFF if state & 0x100 else 255
    g = K.start('fades', 0, more=FREE)
    try:
        K.go(g, 1, *BOB); K.settle(g); normal = solid()
        g.key('c_down', True); time.sleep(1.5); g.key('c_down', False); time.sleep(0.3)
        close, dist = solid(), g.r('newcam_coldist', 'h'); P.pic(g, 'close')
        g.key('c_up', True); time.sleep(1.5); g.key('c_up', False); time.sleep(0.3)
        P.expect(normal == 255 and close < 100 and solid() == 255, f'solid {normal}, {close} at {dist}, then {solid()}')
    finally: g.close()
    return 'Mario fades while the camera is right beside him'


def same_way_everywhere():
    """The Bowser levels turn it an eighth at a time."""
    g = K.start('same_way', 2, more=FREE)
    try:
        ways = []
        for course, level in ((1, BOB), (None, BITDW)):
            if course: K.go(g, course, *level)
            else:
                g.warp(level[0]); g.wait(lambda: g.level() == level[0], 10, 'the Bowser level'); time.sleep(2)
            K.settle(g); ways.append(after(g, 'c_right', 0.2)[0])
    finally: g.close()
    P.expect(ways[0] * ways[1] > 0 and abs(abs(ways[1]) - 0x2000) < 0x100, f'right turns it {ways}')
    return 'right turns it the same way in a Bowser level'


TESTS = [turned_on_and_off, stick_speed, keys_turn_it, mario_fades, same_way_everywhere]
if __name__ == '__main__':
    os.makedirs(R.OUT, exist_ok=True)
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
