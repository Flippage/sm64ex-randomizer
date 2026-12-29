"""Checks that the randomizer puts things where SM64 Randomizer 1.1.2 does, without opening the game's window.

Usage: python tests/rando/check_original.py

original/places.txt has places read from the running ROM, for a seed on each of four presets.
"""
import os, sys, tempfile

import check_layouts as C

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    runs, now = {}, None
    with open(os.path.join(HERE, 'original', 'places.txt'), encoding='ascii') as f:
        for line in f:
            p = line.split()
            if p[0] == 'run':
                now = runs[int(p[1]), int(p[2])] = {}
            elif p[0] != '#':
                now[int(p[0]), int(p[1]), int(p[2], 16)] = tuple(map(int, p[3:]))
    bad = False
    with tempfile.TemporaryDirectory() as folder:
        for (seed, settings), places in runs.items():
            lines = C.dump(folder, str(seed), settings, seed, seed, sorted({level for level, _, _ in places}))
            ours = {}
            for line in lines:
                o = line.split()
                if o[-1] == 'seeded':
                    ours[int(o[1]), int(o[2]), int(o[4])] = tuple(map(int, o[5:8]))
            differ = [(k, p, ours.get(k)) for k, p in places.items()
                      if k not in ours or any(abs(a - b) > 1 for a, b in zip(p, ours[k]))]
            bad |= bool(differ) or not places
            print(f'{"FAIL" if differ else "PASS"} seed {seed} settings {settings}: '
                  f'{len(places) - len(differ)} of {len(places)} places as in 1.1.2')
            for (level, area, number), theirs, mine in differ[:5]:
                print(f'  level {level} area {area} object {number:#x}: {theirs} there, {mine} here')
    return bad


if __name__ == '__main__':
    sys.exit(main())
