"""Plays with the Extended Moveset: every new move works with it on, and with it off Mario moves exactly as he
did before the moveset was added.

The second needs a game built before that, with its drive.txt beside it:
Usage: python tests/rando/play_moves.py <folder for pictures and saves> [test names] [--before <old game.exe>]
"""
import math, os, random, struct, sys, time
import drive, play_basics as P, play_keep as K, play_run as R

OFF, ON = f'SMR2-{K.SEED}-{K.USUAL_STARTS}-2', f'SMR2-{K.SEED}-{K.USUAL_STARTS}-3'
A, B, Z, START, RT = 0x8000, 0x4000, 0x2000, 0x1000, 0x0010
BEFORE = None


def script(seed):
    """Two minutes of buttons at random, after pressing Start on the title screen."""
    rng, frames = random.Random(seed), [(0, 0, 0)] * 330 + [(START, 0, 0)] * 3 + [(0, 0, 0)] * 100
    x = y = 0
    while len(frames) < 3000:
        kind = rng.random()
        if kind < 0.75:
            angle, size = rng.uniform(0, 2 * math.pi), rng.choice((40, 80, 80, 80))
            x, y = round(size * math.cos(angle)), round(size * math.sin(angle))
        elif kind < 0.85: x = y = 0
        for _ in range(rng.randint(1, 4)):
            held = rng.choice((0, A, A, A, B, B, Z, Z, Z | A, Z | B, A | B, RT))
            frames += [(held, x, y)] * rng.randint(2, 12) + [(held & Z if rng.random() < 0.5 else 0, x, y)] * rng.randint(1, 10)
    return b'M64\x1a'.ljust(0x400, b'\0') + b''.join(struct.pack('>Hbb', *f) for f in frames)


def trace(name, n, exe, info, moves, code, seconds):
    """Plays a script. Returns what Mario did in each frame that could be read.
    Without a code it goes on with a run from before layouts matched 1.1.2, which the old game can read too."""
    save = R.folder(name)
    os.makedirs(save, exist_ok=True)
    with open(os.path.join(save, 'cont.m64'), 'wb') as f: f.write(moves)
    with open(os.path.join(save, 'slot1.run'), 'w', newline='') as f:
        f.write(f'layout=1\nseed={K.SEED}\nsettings={K.USUAL_STARTS}\nextras=2\nlooks=0,0,0,0,0\nvisits=\n')
    here = os.getcwd()
    os.chdir(save)  # where the game looks for the script
    try: g = drive.Game(save, size=(640, 360), exe=exe, args=['--slot', '1'] + (['--new', code] if code else ['--continue']), pos=(20 + 300 * n, 20), info=info)
    finally: os.chdir(here)
    seen, size = {}, g.i['MarioState.forwardVel'] + 4
    try:
        end = time.time() + seconds
        while time.time() < end:
            at = g.r('gGlobalTimer', 'I')
            m = g.raw('gMarioStates', size)
            if g.r('gGlobalTimer', 'I') == at:
                v = lambda field, fmt: struct.unpack_from('<' + fmt, m, g.i['MarioState.' + field])
                seen.setdefault(at, set()).add(v('action', 'I') + v('pos', '3f') + v('vel', '3f') + v('forwardVel', 'f') + v('faceAngle', '3h'))
            time.sleep(0.004)
        P.expect(g.level() != 1, 'the script never left the title screen')
        g.shot(os.path.join(save, 'end.png'))
    finally: g.close()
    return seen


def off_is_as_before():
    from concurrent.futures import ThreadPoolExecutor
    if BEFORE is None: return 'SKIPPED: needs --before'
    info = os.path.splitext(BEFORE)[0] + '.txt'
    frames, actions = 0, set()
    for seed in (1, 2):
        moves = script(seed)
        with ThreadPoolExecutor(2) as pool:
            old = pool.submit(trace, f'before{seed}', 0, BEFORE, info, moves, None, 50)
            new = pool.submit(trace, f'now{seed}', 1, None, None, moves, None, 50)
            old, new = old.result(), new.result()
        both = sorted(set(old) & set(new))
        for at in both:
            P.expect(old[at] & new[at], f'script {seed}, frame {at}: {old[at]} before, {new[at]} now')
        frames += len(both)
        actions |= {s[0] for at in both for s in old[at]}
    P.expect(frames > 1500 and len(actions) > 25, f'only {frames} frames and {len(actions)} kinds of move compared')
    return f'{frames} frames with {len(actions)} kinds of move are the same as before'


NEW = {0x00800237: 'spin pound landing', 0x0004045B: 'roll', 0x01000884: 'ground pound jump', 0x0100088B: 'spin jump',
       0x0080088F: 'spin pound', 0x010008BA: 'roll in the air', 0x01000CBF: 'wall slide', 0x0000089D: 'ledge parkour',
       0x308024C9: 'underwater ground pound', 0x300024CA: 'underwater ground pound landing',
       0x300024CB: 'underwater ground pound stroke', 0x300024CC: 'underwater ground pound jump'}


def routine():
    """Every new move that needs only flat ground, one after another."""
    frames = [(0, 0, 0)] * 330 + [(START, 0, 0)] * 3 + [(0, 0, 0)] * 100
    wait = lambda n=45: frames.extend([(0, 0, 0)] * n)
    spin = [(0, round(80 * math.cos(i * 0.8)), round(80 * math.sin(i * 0.8))) for i in range(12)]
    for _ in range(2):
        frames.extend(spin + [(A, 80, 0)] * 6 + [(0, 0, 0)] * 8 + [(Z, 0, 0)] * 2); wait()   # spin jump, spin pound
        frames.extend([(A, 0, 0)] * 6 + [(Z, 0, 0)] * 2)                                      # ground pound ...
        frames.extend([(0, 0, 0), (A, 0, 0)] * 24); wait(60)                                  # ... jump out of it
        frames.extend([(Z, 0, 0)] * 10 + [(Z | RT, 0, 0)] * 2 + ([(Z, 0, 40)] * 22 + [(Z | RT, 0, 40)] * 2) * 3); wait(60)  # rolls
        frames.extend([(0, 0, 80)] * 40 + [(B, 0, 80)] * 2 + [(Z, 0, 80)] * 40); wait(60)     # dive into a roll
    return b'M64\x1a'.ljust(0x400, b'\0') + b''.join(struct.pack('>Hbb', *f) for f in frames)


def moves_on_land():
    seen = trace('land', 0, None, None, routine(), ON, 48)
    got = {NEW[s[0]] for states in seen.values() for s in states if s[0] in NEW}
    want = {'spin jump', 'spin pound', 'spin pound landing', 'ground pound jump', 'roll', 'roll in the air'}
    P.expect(want <= got, f'missing: {want - got}')
    return ', '.join(sorted(got))


def until(g, name, do, tries=12):
    """Repeats a move until Mario does what it should lead to."""
    code = next(k for k, v in NEW.items() if v == name)
    for _ in range(tries):
        do()
        end = time.time() + 1.2
        while time.time() < end:
            if g.mario('action', 'I') == code: return
            time.sleep(0.005)
    g.shot(os.path.join(g.save, 'stuck.png'))
    raise RuntimeError(f"never saw the {name}, last action {g.mario('action', 'I'):#x}")


def moves_on_walls_and_ledges():
    g = K.start('walls', 1, code=ON)
    try:
        def jump_at_wall():
            g.place(300, 1500, -3550, -0x8000)
            g.set_mario('forwardVel', 'f', 25.0); g.set_mario('vel', '3f', 0, 20, -25); g.set_mario('action', 'I', 0x03000880)
        until(g, 'wall slide', jump_at_wall)
        g.shot(os.path.join(g.save, 'wall_slide.png'))
        time.sleep(2)
        def ledge():
            g.place(-1328, 260, 4664); time.sleep(0.5)
            g.key('b', True)
            g.set_mario('actionTimer', 'H', 0); g.set_mario('forwardVel', 'f', 40.0); g.set_mario('action', 'I', 0x0800034B)
            time.sleep(0.1); g.key('b', False)
        until(g, 'ledge parkour', ledge)
        time.sleep(1)
        camera = lambda: g.r('sSelectionFlags', 'h')
        before = camera(); g.press('r'); P.expect(camera() == before, 'R still turns the camera')
        if '--free-camera' not in os.environ.get('RANDO_ARGS', ''):  # which zooms with it
            g.press('dpad_right'); P.expect(camera() != before, 'the D-pad does not turn the camera')
    finally: g.close()
    return 'wall slide, ledge parkour, and the camera is on the D-pad'


def moves_under_water():
    g = K.start('water', 2, code=ON)
    try:
        K.go(g, 1, 12, 3)
        def sink():
            g.place(-1500, 0, 3000); time.sleep(0.15)  # he may come from land, where there's no water level
            g.set_mario('pos', '3f', -1500, g.mario('waterLevel', 'h') - 600.0, 3000)
            time.sleep(1.2); K.settle(g); g.press('z', after=0)
        until(g, 'underwater ground pound', sink)
        until(g, 'underwater ground pound stroke', lambda: (sink(), time.sleep(0.4), g.press('a', after=0)))
        def onto_floor():
            K.settle(g); g.set_mario('pos', '3f', -1500, g.mario('floorHeight', 'f') + 250.0, 3000); time.sleep(0.3); g.press('z', after=0)
        until(g, 'underwater ground pound landing', onto_floor)
        def leap():
            onto_floor()
            end = time.time() + 2
            while g.mario('action', 'I') != 0x300024CA and time.time() < end: time.sleep(0.005)
            g.press('a', after=0)
        until(g, 'underwater ground pound jump', leap)
    finally: g.close()
    return 'underwater ground pound, landing, stroke and jump'


TESTS = [off_is_as_before, moves_on_land, moves_on_walls_and_ledges, moves_under_water]
if __name__ == '__main__':
    args = sys.argv[2:]
    if '--before' in args:
        i = args.index('--before'); BEFORE = os.path.abspath(args[i + 1]); del args[i:i + 2]
    sys.exit(P.run_parts([t for t in TESTS if not args or t.__name__ in args]))
