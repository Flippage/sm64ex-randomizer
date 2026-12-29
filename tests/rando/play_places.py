"""Checks that the real game puts things exactly where --dump-layout says, whatever Mario did before.

Usage: python tests/rando/play_places.py <folder for pictures and saves>
"""
import os, subprocess, sys
import drive, play_basics as P
from play_run import folder

P.OUT = OUT = os.path.abspath(sys.argv[1])
SEED, SETTINGS = 12345, 74606
ACT = 1 + SEED % 6  # the act the dump uses
# level: course
GROUPS = ({9: 1, 24: 2, 12: 3, 5: 4}, {4: 5, 7: 6, 22: 7, 8: 8}, {11: 11, 36: 12, 14: 14, 15: 15})
STILL = ('bhvYellowCoin', 'bhvRedCoin', 'bhvStar', 'bhvExclamationBox', 'bhvMessagePanel', 'bhvBlueCoinSwitch')


def dumped():
    save = folder('dump')
    out = os.path.join(save, 'layout.txt')
    levels = ','.join(str(l) for g in GROUPS for l in g)
    subprocess.run([drive.EXE, '--savepath', save, '--new', f'SMR2-0-{SETTINGS}-0', '--dump-layout', out,
                    '--seed-range', f'{SEED}-{SEED}', '--levels', levels], timeout=30, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    lines = [l.split() for l in open(out) if l != 'end\n']
    return {(int(f[1]), int(f[4])): tuple(map(int, f[5:8])) for f in lines if f[2] == '1'}


def visit(n):
    g = drive.Game(folder(f'group{n}'), size=(640, 360), args=['--slot', '1', '--new', f'SMR2-{SEED}-{SETTINGS}-3'],
                   pos=(20 + 660 * n, 60))
    try:
        g.start_slot()
        found = {}
        for level, course in GROUPS[n].items():
            P.enter_act(g, level, course, ACT)
            # Mario's start isn't seeded. When it's deep in Hazy Maze Cave an elevator waits at the bottom, which frees another spot for one coin.
            while any(g.obj(a, 'oPosX', '3f')[1] < -2000 for a in g.objects('bhvHmcElevatorPlatform')):
                P.enter_act(g, 4, 5, ACT); P.enter_act(g, level, course, ACT)
            for b in STILL:
                for a in g.objects(b):
                    if g.obj(a, 'randoId', 'I'):
                        found[level, g.obj(a, 'randoId', 'I')] = tuple(int(v) for v in g.obj(a, 'oPosX', '3f'))
        return found
    finally: g.close()


if __name__ == '__main__':
    import concurrent.futures as F
    want, bad = dumped(), 0
    with F.ThreadPoolExecutor(3) as ex:
        for n, found in enumerate(ex.map(visit, range(3))):
            for level in GROUPS[n]:
                here = {k: v for k, v in found.items() if k[0] == level and k in want}
                # Height is left out: some of these settle on the ground.
                off = {k: (v, want[k]) for k, v in here.items() if abs(v[0] - want[k][0]) > 1 or abs(v[2] - want[k][2]) > 1}
                ok = len(here) >= 10 and not off
                bad += not ok
                print('PASS' if ok else 'FAIL', f'level {level}: {len(here)} things compared', f'{len(off)} elsewhere, such as {list(off.items())[:2]}' if off else '')
    sys.exit(bad > 0)
