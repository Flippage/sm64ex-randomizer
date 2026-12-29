"""Checks where the randomizer puts objects, for many seeds, without opening the game's window.

Usage: python tests/rando/check_layouts.py [--seeds 20] [--first 0] [--settings Default,Extreme] [--levels 9,24]
                                           [--processes N] [--out FOLDER]

Every seed is worked out twice, by separate launches that visit the levels in opposite orders. In the second one
everything has been collected before, and starting spots and released stars differ, as they do for every player.
Neither may move anything that follows the seed.
"""
import argparse, collections, concurrent.futures as F, os, re, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
EXE = os.environ.get('RANDO_EXE') or os.path.join(ROOT, 'build', 'us_pc', 'sm64.us.f3dex2e.exe')
SETTINGS = {'Default': 74606, 'Extreme': 222580, 'Easy': 75914, 'Calm': 131598}
# Every level that has places for objects, by level number, with the names used in rando_data.h.
LEVELS = {4: 'bbh', 5: 'ccm', 6: 'ic', 7: 'hmc', 8: 'ssl', 9: 'bob', 10: 'sl', 11: 'wdw', 12: 'jrb', 13: 'thi',
          14: 'ttc', 15: 'rr', 16: 'cg', 17: 'bitdw', 18: 'vcutm', 19: 'bitfs', 20: 'sa', 21: 'bits', 22: 'lll',
          23: 'ddd', 24: 'wf', 26: 'cc', 27: 'pss', 28: 'cotmc', 29: 'totwc', 31: 'wmotr', 36: 'ttm'}
# How many objects a seed places in all these levels. Changes only when an object is added or loses its rule.
PLACED = {'Default': 1521, 'Extreme': 1521, 'Easy': 1272, 'Calm': 316}
MAX_TRIES = 10000
# Pushed out of a wall or, on Extreme, off a ledge, an object can end up a little past its level's edge.
SLACK = 500
# The ground may be 800 below the height the search picked, and Mario starts up to 900 above the ground.
SLACK_Y = 900
TIMEOUT = 300

Line = collections.namedtuple('Line', 'seed level area act id x y z yaw tries floor behavior source kind')


SKY = {29: (-2000, 2000, -1800, 1000, -2000, 2000), 31: (-4000, 4000, -2000, 4000, -4000, 4000)}


def limits():
    with open(os.path.join(ROOT, 'src', 'rando', 'rando_data.h'), encoding='utf-8') as f:
        text = re.sub(r'//.*', '', f.read())
    found = {}
    for name, body in re.findall(r'AreaParams (\w+?)Params\[\] = \{(.*?)\n\};', text, re.S):
        found[name] = [tuple(map(int, m)) for m in re.findall(r'\{' + r'\s*(-?\d+),' * 6, body)]
    return found


def dump(folder, name, code, first, last, levels, *more):
    save = os.path.join(folder, name)
    os.makedirs(save, exist_ok=True)
    out = os.path.join(save, 'layout.txt')
    run = subprocess.run([EXE, '--savepath', save, '--new', f'SMR2-0-{code}-2', '--dump-layout', out,
                          '--seed-range', f'{first}-{last}', '--levels', ','.join(map(str, levels)), *more],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=TIMEOUT, cwd=os.path.dirname(EXE))
    with open(out, encoding='ascii') as f:
        lines = f.read().split('\n')
    if run.returncode or lines[-2:] != ['end', '']:
        raise AssertionError(f'{name}: the game stopped early (exit {run.returncode}): {run.stdout[-400:]!r}')
    if b'without a number' in run.stdout:
        raise AssertionError(f'{name}: {run.stdout[-400:]!r}')
    return lines[:-2]


def check_chunk(job):
    """Returns (counts, problems) for one group of seeds."""
    folder, name, code, first, last, levels, areas = job
    lines = dump(folder, name + '_a', code, first, last, levels)
    again = dump(folder, name + '_b', code, first, last, levels[::-1], '--all-collected')
    problems, count = [], collections.Counter()
    mine, theirs = ({l for l in ls if l.endswith(' seeded')} for ls in (lines, again))
    if len(lines) != len(again) or not mine or mine != theirs:
        differ = sorted(mine ^ theirs)
        problems.append(f'{name}: two launches differ on {len(differ)} lines, such as {differ[:4]}')
    seen, sources, placed = set(), {}, collections.Counter()
    for text in lines:
        f = text.split()
        o = Line(*map(int, f[:10]), *f[10:])
        count['objects'] += 1
        placed[o.seed, o.level] += 1
        where = f'seed {o.seed} level {o.level} area {o.area} act {o.act} object {o.id} ({o.x}, {o.y}, {o.z}) {o.behavior}'
        if o.id == 0:
            problems.append('no number: ' + where)
        elif (o.seed, o.level, o.id) in seen:
            problems.append('number used twice: ' + where)
        seen.add((o.seed, o.level, o.id))
        # Two coins that count as the same one could never both be collected.
        if o.source != '0' and sources.setdefault((o.seed, o.level, o.source), o.id) != o.id:
            problems.append(f'same coin as object {sources[o.seed, o.level, o.source]}: ' + where)
        count['most tries'] = max(count['most tries'], o.tries)
        if o.tries > MAX_TRIES:
            count['given up'] += 1
            count[f'given up in level {o.level} area {o.area}'] += 1
            continue
        x0, x1, y0, y1, z0, z1 = areas[LEVELS[o.level]][o.area - 1]
        if o.level in SKY:  # coins here can be anywhere in the air
            x0, x1, y0, y1, z0, z1 = (f(a, b) for f, a, b in zip((min, max) * 3, (x0, x1, y0, y1, z0, z1), SKY[o.level]))
        if not (x0 - SLACK <= o.x <= x1 + SLACK and y0 - SLACK_Y <= o.y <= y1 + SLACK_Y and z0 - SLACK <= o.z <= z1 + SLACK):
            problems.append('outside the level: ' + where)
        if o.floor == 'none':
            problems.append('nothing below: ' + where)
    for seed in range(first, last + 1):
        for level in levels:
            # Calm only moves what matters for stars, and the castle grounds have nothing like that.
            if not placed[seed, level] and not (code == SETTINGS['Calm'] and level == 16):
                problems.append(f'nothing placed: seed {seed} level {level}')
    return count, problems


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--seeds', type=int, default=20)
    p.add_argument('--first', type=int, default=0)
    p.add_argument('--settings', default='Default')
    p.add_argument('--levels', default=','.join(map(str, LEVELS)))
    p.add_argument('--processes', type=int, default=max(1, (os.cpu_count() or 2) - 2))
    p.add_argument('--out')
    a = p.parse_args()
    levels = list(map(int, a.levels.split(',')))
    # An older game doesn't know the option and would open a window for every process.
    with open(EXE, 'rb') as f:
        if b'--dump-layout' not in f.read():
            print('FAIL this build of the game has no --dump-layout. Build it again.')
            return True
    try:
        areas = limits()
    except FileNotFoundError:
        areas = {}
    failed = False
    with tempfile.TemporaryDirectory(dir=a.out) as folder, F.ThreadPoolExecutor(a.processes) as ex:
        for name in a.settings.split(','):
            size = max(1, min(10, a.seeds // a.processes))
            jobs = [(folder, f'{name}_{s}', SETTINGS.get(name, name), s, min(s + size, a.first + a.seeds) - 1, levels, areas)
                    for s in range(a.first, a.first + a.seeds, size)]
            total, problems = collections.Counter(), []
            for count, found in ex.map(check_chunk, jobs):
                most = max(total['most tries'], count['most tries'])
                total.update(count)
                total['most tries'] = most
                problems += found
            if set(levels) == set(LEVELS) and name in PLACED and total['objects'] != PLACED[name] * a.seeds:
                problems.insert(0, f"{total['objects'] / a.seeds:g} objects per seed, not {PLACED[name]}")
            share = total['given up'] / max(1, total['objects'])
            if share >= 0.001:
                problems.insert(0, f"{total['given up']} searches gave up, 0.1% or more")
            failed |= bool(problems)
            print(f"{'FAIL' if problems else 'PASS'} {name}: {a.seeds} seeds, {total['objects']} objects, "
                  f"{total['given up']} left in place after {MAX_TRIES} tries ({share:.3%}), most tries {total['most tries']}")
            for k, v in sorted(total.items()):
                if k.startswith('given up in'): print('   ', k, v)
            for text in problems[:25]: print('   ', text)
            if len(problems) > 25: print(f'    and {len(problems) - 25} more')
    return failed


if __name__ == '__main__':
    sys.exit(main())
