"""Character files come from strangers: broken ones must be refused with the reason, before anything is erased, and never crash the game.

Usage: python tests/rando/play_characters.py <folder for saves> [character files that must work]
"""
import concurrent.futures as F, os, struct, subprocess, sys, time, zlib

import drive

OUT = sys.argv[1]
LIST, GEO = 4, 5
FUNCTION, POINTER = 0x434E5546, 0x52544E50


def fn(n): return struct.pack('<Ii', FUNCTION, n)
def to(name, part=0): return struct.pack('<IB', POINTER, len(name)) + name.encode() + struct.pack('<I', part)
def word(v): return v if isinstance(v, bytes) else struct.pack('<I', v & 0xFFFFFFFF)
def named(kind, name): return struct.pack('<BB', kind, len(name)) + name.encode()
def geo(*words, name='geo'): return named(GEO, name) + struct.pack('<I', len(words)) + b''.join(map(word, words))
def lst(*pairs, name='dl'): return named(LIST, name) + struct.pack('<I', len(pairs)) + b''.join(word(a) + word(b) for a, b in pairs)
def pack(*items): raw = b''.join(items); return b'DYNOSBIN' + struct.pack('<Q', len(raw)) + zlib.compress(raw)


START, OPEN, CLOSE, END, RETURN = 0x0B, 0x04, 0x05, 0x01, 0x03
STOP = (0xDF000000, 0)
DL = lst(STOP)
def inside(*words): return pack(DL, geo(START, OPEN, *words, CLOSE, END))
def draw(name='dl', layer=1): return 0x15 | layer << 8, to(name)
def call(op, f, param=0): return op | param << 16, f


GOOD = {
    'plain': inside(*draw()),
    'every part': inside(0x16 | 99 << 16, 0xB4 | 100 << 16, 0x1D, 0x4000, *call(0x0E, fn(1)), OPEN, *draw(), *draw(), CLOSE,
                         *call(0x18, fn(3)), 0x12, 0, *call(0x18, fn(6), 1), 0x1D, 0x10000, 0x13 | 1 << 8, 0, to('dl'), 0x1C, 0, fn(10)),
    'in pieces': pack(DL, geo(*draw(), END, name='piece'), geo(START, OPEN, 0x00, to('piece'), CLOSE, END)),
}
BAD = {
    'not a character': b'hello', 'empty': b'', 'cut short': GOOD['plain'][:30],
    'an unknown part': inside(0x30), 'a camera': inside(0x0F, 0, 0, 0, fn(0)), 'a view': inside(0x08, 0, 0),
    'an address as a function': inside(*call(0x0E, 0x12345678)), 'an address as a shape': inside(0x15 | 1 << 8, 0x12345678),
    'an address as a piece': inside(0x00, 0x12345678), 'a function as a shape': inside(0x15 | 1 << 8, fn(1)),
    'a shape as a function': inside(0x0E, to('dl')), 'a function in the wrong place': inside(*call(0x18, fn(1))),
    'a held thing without its function': inside(0x1C, 0, fn(3)),
    'no end': pack(DL, geo(START, OPEN, *draw())), 'an end inside a part': pack(DL, geo(START, OPEN, 0x15 | 1 << 8)),
    'opening nothing': pack(DL, geo(OPEN, *draw(), CLOSE, END)), 'closing too much': pack(DL, geo(START, CLOSE, CLOSE, END)),
    'opening too deep': inside(*[START, OPEN] * 40, *[CLOSE] * 40),
    'a piece in itself': pack(DL, geo(START, OPEN, 0x00, to('geo'), CLOSE, END)),
    'too many parts': pack(DL, geo(*[START] * 64, END, name='a'), geo(*[0x00, to('a')] * 64, END, name='b'), geo(START, OPEN, *[0x00, to('b')] * 64, CLOSE, END)),
    'a layer that is not there': inside(*draw(layer=9)), 'a shadow that is not there': inside(0x16 | 70 << 16, 0),
    'a lean without a turn after it': inside(*call(0x18, fn(3))), 'a lean before the wrong thing': inside(*call(0x18, fn(3)), *draw()),
    'a punch before the wrong thing': inside(*call(0x18, fn(6)), 0x12, 0),
    'a lean with nothing beside it': pack(DL, geo(*call(0x18, fn(3)), 0x12, 0, END)),
    'a piece left open': pack(DL, geo(START, OPEN, START, END, name='a'), geo(START, OPEN, 0x00, to('a'), CLOSE, END)),
    'a player that is not there': inside(*call(0x0E, fn(1), 500)), 'a punch that is not there': inside(*call(0x18, fn(6), 77), 0x1D, 0x10000),
    'a shape in itself': pack(lst((0xDE000000, to('dl')), STOP), geo(START, OPEN, *draw(), CLOSE, END)),
    'shapes in a circle': pack(lst((0xDE000000, to('b')), STOP, name='a'), lst((0xDE000000, to('a')), STOP, name='b'), geo(START, OPEN, *draw('a'), CLOSE, END)),
    'a shape far too big': pack(lst(STOP, name='s0'), *[lst(*[(0xDE000000, to(f's{i}'))] * 8, STOP, name=f's{i + 1}') for i in range(12)], geo(START, OPEN, *draw('s12'), CLOSE, END)),
}
OLD = 'layout=2\nseed=5\nsettings=74606\nextras=3\nlooks=0,0,0,0,0\n'


def made(name, data):
    save = os.path.join(OUT, name.replace(' ', '_') + f'_{time.time_ns()}')
    os.makedirs(save)
    path = os.path.join(save, 'my chäracter_geo.bin')
    with open(path, 'wb') as f: f.write(data)
    return save, path


def refused(item):
    name, data = item
    save, path = made(name, data)
    run = os.path.join(save, 'slot1.run')
    with open(run, 'w', newline='\n') as f: f.write(OLD)
    told = drive.told(save)
    p = subprocess.Popen([drive.EXE, '--savepath', save, '--slot', '1', '--new', 'SMR2-12345-74606-3', '--character', path], stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL, env=dict(os.environ, RANDO_TELL=told))
    try: code = p.wait(8)
    except subprocess.TimeoutExpired: p.kill(); p.wait(); return f'{name}: the game started with it'
    said = open(told, encoding='utf8').read()
    if code != 2 or "This character can't be used." not in said: return f'{name}: ended with {code:#x}, saying <{said[:80]}>'
    if open(run).read() != OLD: return f'{name}: the old run is gone'


def works(item):
    name, data = item
    save, path = made(name, data)
    g = None
    try:
        g = drive.Game(save, size=(640, 360), args=['--slot', '1', '--new', 'SMR2-12345-74606-3', '--character', path, '--play-as', 'Zoë'])
        g.start_slot(); time.sleep(2)
        before = g.r('gGlobalTimer', 'I'); time.sleep(1)
        if g.r('gGlobalTimer', 'I') - before < 20: return f'{name}: the game stopped'
        if 'character=Zoë\n' not in open(os.path.join(save, 'slot1.run'), encoding='utf8').read(): return f'{name}: the run forgot who it is'
    except Exception as e: return f'{name}: {e!r}'[:300]
    finally:
        if g: g.close()


good = {**GOOD, **{os.path.basename(p): open(p, 'rb').read() for p in sys.argv[2:]}}
with F.ThreadPoolExecutor(16) as pool:
    wrong = [w for w in [*pool.map(refused, BAD.items()), *pool.map(works, good.items())] if w]
print(*wrong, sep='\n')
print(f'{"FAIL" if wrong else "PASS"} characters: {len(BAD)} broken files, {len(good)} good ones, {len(wrong)} wrong')
sys.exit(bool(wrong))
