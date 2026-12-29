"""Checks starting, continuing and refusing runs from launch arguments.

Usage: python tests/rando/play_run.py <folder for pictures and saves>
"""
import ctypes as C, os, shutil, struct, sys
import drive, play_basics as P

OUT = os.path.abspath(sys.argv[1])
CODE = 'SMR2-12345-74606-3'


def folder(name, fresh=True):
    save = os.path.join(OUT, name)
    if fresh: shutil.rmtree(save, ignore_errors=True)
    os.makedirs(save, exist_ok=True)
    return save


def play(save, args, n=0, then=lambda g: None):
    g = drive.Game(save, size=(960, 540), args=args, pos=(20 + 300 * n, 20 + 150 * n))
    try:
        g.start_slot()
        then(g)
    finally: g.close()
    return run(save, g_slot(args))


g_slot = lambda args: int(args[args.index('--slot') + 1]) if '--slot' in args else 1


def run(save, slot):
    with open(os.path.join(save, f'slot{slot}.run')) as f: return dict(l.rstrip('\n').split('=', 1) for l in f)


def add_star(save, slot):
    """Writes one star into a slot of the save file, with the checksum the game expects."""
    path = os.path.join(save, 'sm64_save_file.bin')
    data = bytearray(open(path, 'rb').read())
    for copy in (0, 1):
        at = (slot - 1) * 112 + copy * 56
        data[at + 8:at + 12] = struct.pack('>I', 1)
        data[at + 12] = 1
        data[at + 54:at + 56] = struct.pack('>H', sum(data[at:at + 54]) & 0xFFFF)
    open(path, 'wb').write(data)


def new_and_continue():
    save = folder('\u00dcn\u00ef test')
    r = play(save, ['--slot', '1', '--new', CODE, '--looks', '1,1,0,1,3'])
    P.expect((r['seed'], r['settings'], r['extras'], r['looks']) == ('12345', '74606', '3', '1,1,0,1,3'), r)
    P.expect(os.path.exists(os.path.join(save, 'sm64_save_file.bin')), 'the stars were saved somewhere else')
    seen = []
    again = play(save, ['--slot', '1', '--continue'], then=lambda g: seen.append(g.r('gRandoRun', 'BBxxI')))
    P.expect(seen == [(2, 1, 12345)] and again['seed'] == '12345', seen)
    return 'a shared code starts a run, and Continue brings it back, in a folder with accents'


def window_title():
    title = C.create_unicode_buffer(100)
    play(folder('title'), ['--slot', '1', '--new', CODE], then=lambda g: drive.u32.GetWindowTextW(C.c_void_p(g.wnd), title, 100))
    P.expect(title.value == 'Super Mario 64 Randomizer', title.value)
    return 'the window has the right title'


def no_arguments():
    save = folder('no arguments')
    first = play(save, [], 1)
    P.expect(first['settings'] == '74606' and first['extras'] == '127', first)
    second = play(save, [], 1)
    P.expect(first['seed'] == second['seed'], 'the second start used another seed')
    return f'double-clicking starts a Default run (seed {first["seed"]}) and later continues it'


def new_wipes_one():
    save = folder('wipe')
    for slot in '12': play(save, ['--slot', slot, '--new', CODE], 2)
    add_star(save, 1)
    add_star(save, 2)
    stars = []
    count = lambda g: stars.append(g.mario('numStars', 'h'))
    play(save, ['--slot', '1', '--continue'], 2, count)
    play(save, ['--slot', '1', '--new', 'SMR2-00007-74606-3'], 2, count)
    play(save, ['--slot', '2', '--continue'], 2, count)
    P.expect(stars == [1, 0, 1], f'stars in slot 1, slot 1 after a new run, slot 2: {stars}')
    return 'a new run clears its own slot only'


def refusals():
    save = folder('refused')
    for args, word in ((['--slot', '5'], 'slot'), (['--slot', '1x'], 'slot'), (['--slot'], 'slot'),
                       (['--slot', '3', '--continue'], 'no run'),
                       (['--new', 'SMR3-1-74606-3'], 'version'), (['--new', 'SMR1-1-74606-3'], 'version'), (['--new', 'hello'], 'code'),
                       (['--new', 'SMR2-1-262143-3'], 'code'), (['--new'], 'code'),
                       (['--new', CODE, '--continue'], 'both'), (['--new', CODE, '--looks', '9'], 'looks')):
        said, code = drive.refused(save, args)
        P.expect(code == 2 and word in said.lower(), f'{args}: exit {code}, said {said!r}')
    P.expect(not [f for f in os.listdir(save) if f.endswith('.run')], 'a refused start wrote a run')
    with open(os.path.join(save, 'slot1.run'), 'w', newline='') as f: f.write('layout=2\nseed=1\n')
    for args in ([], ['--continue']):
        said, code = drive.refused(save, args)
        P.expect(code == 2 and 'newer' in said, f'{args}: exit {code}, said {said!r}')
    P.expect(open(os.path.join(save, 'slot1.run')).read() == 'layout=2\nseed=1\n', 'the newer file was changed')
    return 'bad choices show what is wrong and exit with code 2'


def old_save():
    save = folder('old save')
    play(save, ['--new', CODE], 3)
    add_star(save, 1)
    os.remove(os.path.join(save, 'slot1.run'))
    before = open(os.path.join(save, 'sm64_save_file.bin'), 'rb').read()
    said, code = drive.refused(save, [])
    P.expect(code == 2 and 'stars' in said, f'exit {code}, said {said!r}')
    P.expect(open(os.path.join(save, 'sm64_save_file.bin'), 'rb').read() == before, 'the old save was changed')
    return "a save without a run isn't erased by double-clicking"


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    sys.exit(P.run_parts((new_and_continue, window_title, no_arguments, new_wipes_one, refusals, old_save)))
