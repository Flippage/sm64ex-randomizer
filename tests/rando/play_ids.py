"""Checks that objects keep their numbers between launches and between acts.

Usage: python tests/rando/play_ids.py <folder for pictures and saves>
"""
import collections, os, shutil, struct, sys
import drive, play_basics as P

OUT = os.path.abspath(sys.argv[1])


def numbers(name, n, act, level, course):
    save = os.path.join(OUT, name)
    shutil.rmtree(save, ignore_errors=True)
    g = drive.Game(save, size=(640, 360), args=['--new', 'SMR2-12345-74606-3'], pos=(20 + 200 * n, 20 + 100 * n))
    try:
        g.start_slot()
        P.enter_act(g, level, course, act)
        found, size = {}, g.i['Object.size']
        pool = g.raw('gObjectPool', size * g.i['pool'])
        for k in range(g.i['pool']):
            o = pool[k * size:(k + 1) * size]
            at = lambda field, fmt: struct.unpack_from('<' + fmt, o, g.i['Object.' + field])[0]
            if at('activeFlags', 'h') & 1 and 0 < at('randoId', 'I') < 1 << 31:
                P.expect(at('randoId', 'I') not in found, 'two objects share a number')
                found[at('randoId', 'I')] = at('behavior', 'Q')
        return found
    finally: g.close()


def check(level, course, name, least):
    def part():
        import concurrent.futures as F
        with F.ThreadPoolExecutor(3) as ex:
            one, again, late = ex.map(lambda a: numbers(f'{name}_{a[0]}', a[0], a[1], level, course), ((0, 1), (1, 1), (2, 5)))
        P.expect(len(one) >= least, f'only {len(one)} objects have numbers')
        # An enemy may already be gone in one of them, but nobody's number may mean something else.
        same = one.keys() & again.keys()
        P.expect(len(same) >= least and all(one[k] == again[k] for k in same), 'two launches differ')
        both = one.keys() & late.keys()
        P.expect(len(both) > least / 2 and all(one[k] == late[k] for k in both), 'acts 1 and 5 number objects differently')
        return f'{name}: {len(one)} numbered objects, same in every launch, {len(both)} also in act 5'
    part.__name__ = name
    return part


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    sys.exit(P.run_parts((check(P.BOB, 1, 'bob', 60),)))
