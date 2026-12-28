"""A model loaded for the whole game must have its own number.

If a level loads another model under the same number, the first one is gone, and once
that level is left the number points at freed memory: the game draws garbage or crashes.
"""
import glob, os, re, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
read = lambda *p: open(os.path.join(ROOT, *p), encoding='utf-8', errors='replace').read()


def clashes():
    ids = dict(re.findall(r'^#define\s+(MODEL_\w+)\s+(\w+)', read('include', 'model_ids.h'), re.M))
    load = re.compile(r'^\s*LOAD_MODEL_FROM_(?:GEO|DL)\(\s*(\w+)\s*,\s*(?:/\*.*?\*/\s*)?(\w+)', re.M)
    number = lambda name: number(ids[name]) if name in ids else int(name, 0)
    everywhere, levels = {}, []
    scripts = read('levels', 'scripts.c')
    start = scripts.index('level_main_scripts_entry[]')
    end = scripts.index('FREE_LEVEL_POOL', start)
    for name, model in load.findall(scripts[start:end]): everywhere.setdefault(number(name), set()).add((name, model))
    for text, where in [(scripts[:start] + scripts[end:], 'levels/scripts.c')] + [
            (open(f, encoding='utf-8', errors='replace').read(), os.path.relpath(f, ROOT).replace('\\', '/'))
            for f in sorted(glob.glob(os.path.join(ROOT, 'levels', '*', 'script.c')))]:
        levels += [(number(name), name, model, where) for name, model in load.findall(text)]
    if len(everywhere) < 40 or len(levels) < 100: raise AssertionError(f'read only {len(everywhere)} shared and {len(levels)} level models')
    out = [f'{n:#x}: {sorted(m)} share a number' for n, m in everywhere.items() if len({x[1] for x in m}) > 1]
    out += [f'{n:#x}: {sorted(everywhere[n])[0][0]} is replaced by {name} ({model}) in {where}'
            for n, name, model, where in levels if n in everywhere and model not in {x[1] for x in everywhere[n]}]
    return out


if __name__ == '__main__':
    bad = clashes()
    for b in bad: print('  ' + b)
    print('FAIL models that share a number' if bad else 'PASS every shared model has its own number')
    sys.exit(bool(bad))
