"""Collects real stars and checks the counter, the star screen and the save, also when the game ends without warning.

Usage: python tests/rando/play_stars.py <folder for pictures and saves> [test names]
"""
import sys, time
import play_basics as P, play_keep as K, play_modes as M, play_run as R

# Levels with a star standing in the first act.
COURSES = [(9, 1), (24, 2), (5, 4), (22, 7), (36, 12), (14, 14), (15, 15)]


def stars(g):
    """The number of stars on screen, which must match the save in memory."""
    flags, courses = g.saved()
    held = sum(bin(c & 0x7F).count('1') for c in courses) + bin(flags >> 24 & 0x7F).count('1')
    shown = g.r('gHudDisplay', 'h', 4)
    P.expect(shown == held, f'{shown} stars on screen, {held} collected')
    return shown


def take(g, level, course):
    """Goes into the first act without any help and takes a star there."""
    before = stars(g)
    P.enter(g, level)
    P.press_until(g, lambda: any(g.objects('bhvMario')), 15, 'the course to start')
    P.read_messages(g, quiet=1)
    P.expect(stars(g) == before, f'{stars(g)} stars on entering, not {before}')
    star = next(g.objects('bhvStar'))
    for _ in range(60):
        if g.saved()[1][course - 1] & 0x7F: break
        x, y, z = g.obj(star, 'oPosX', '3f')
        K.settle(g); g.place(x, y - 60, z); time.sleep(0.05)
    else: raise RuntimeError(f'no star taken in level {level}')


def relaunched(g, name, n, want):
    g = K.start(name, n, None, fresh=False)
    time.sleep(0.5)
    P.pic(g, f'{want}_after_restart')
    held = stars(g)
    if held != want: g.close(); raise RuntimeError(f'{held} stars after a restart, not {want}')
    return g


def end_now(g):
    g.p.kill(); g.p.wait(5); g.out.close()  # as from Task Manager


def run_of(name, n, code, courses):
    """Takes a star in each course. The game is ended as the last one is touched, before any menu."""
    g = K.start(name, n, code)
    try:
        for i, (level, course) in enumerate(courses):
            take(g, level, course)
            time.sleep(0.1)
            P.expect(stars(g) == i + 1, f'{stars(g)} stars after taking {i + 1}')
            if i == len(courses) - 1: break
            if 'nonstop' not in name:
                P.press_until(g, lambda: g.level() != level, 25, 'leaving with the star')
                time.sleep(2)
                P.press_until(g, lambda: g.mario('action', 'I') == K.IDLE, 25, 'the save question')
        P.pic(g, f'{len(courses)}_before')
        end_now(g)
        g = relaunched(g, name, n, len(courses))
        # The star screen shows the one star taken there.
        level, course = courses[0]
        P.enter(g, level); time.sleep(1); P.pic(g, 'star_screen')
        P.press_until(g, lambda: any(g.objects('bhvMario')), 15, 'the course to start')
        time.sleep(1); P.pic(g, 'in_level')
        P.expect(stars(g) == len(courses), 'stars were lost on entering a level')
    finally: g.close()
    return f'{len(courses)} stars counted one by one, and still there after the game was ended'


def leaving_each_time(): return run_of('leaving', 0, K.KEEP, COURSES[:3])
def seven_nonstop(): return run_of('nonstop seven', 1, M.code(nonstop=2), COURSES)


TESTS = [leaving_each_time, seven_nonstop]
if __name__ == '__main__':
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
