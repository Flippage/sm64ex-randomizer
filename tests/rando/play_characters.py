"""Character files come from strangers: broken ones must be refused with the reason, before anything is erased, and never crash the game.

Usage: python tests/rando/play_characters.py <folder for saves> [character files that must work]
"""
import concurrent.futures as F, os, struct, subprocess, sys, time, zlib

import drive

OUT = sys.argv[1]
TEXTURE, VERTICES, LIST, GEO = 2, 3, 4, 5
FUNCTION, POINTER = 0x434E5546, 0x52544E50


def fn(n): return struct.pack('<Ii', FUNCTION, n)
def to(name, part=0): return struct.pack('<IB', POINTER, len(name)) + name.encode() + struct.pack('<I', part)
def word(v): return v if isinstance(v, bytes) else struct.pack('<I', v & 0xFFFFFFFF)
def named(kind, name): return struct.pack('<BB', kind, len(name)) + name.encode()
def geo(*words, name='geo'): return named(GEO, name) + struct.pack('<I', len(words)) + b''.join(map(word, words))
def lst(*pairs, name='dl'): return named(LIST, name) + struct.pack('<I', len(pairs)) + b''.join(word(a) + word(b) for a, b in pairs)
def vertices(): return named(VERTICES, 'v') + struct.pack('<I', 3) + b''.join(struct.pack('<6h4B', x, y, 0, 0, 0, 0, 0, 0, 127, 255) for x, y in ((0, 0), (90, 0), (0, 90)))
def texture(data=b'', name='t'): return named(TEXTURE, name) + struct.pack('<I', len(data)) + data
def png(width, height):
    def chunk(kind, data): return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 1, 0, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(((width + 7) // 8 + 1) * height), 9)) + chunk(b'IEND', b'')
def pack(*items): raw = b''.join(items); return b'DYNOSBIN' + struct.pack('<Q', len(raw)) + zlib.compress(raw)


START, OPEN, CLOSE, END, RETURN = 0x0B, 0x04, 0x05, 0x01, 0x03
STOP = (0xDF000000, 0)
DL = lst(STOP)
def inside(*words): return pack(DL, geo(START, OPEN, *words, CLOSE, END))
def draw(name='dl', layer=1): return 0x15 | layer << 8, to(name)
CORNERS, TRIANGLE = (0x01003006, to('v')), (0x05000204, 0)
def drawn(*commands, first=()): return pack(*first, vertices(), lst(*commands, CORNERS, TRIANGLE, STOP), geo(START, OPEN, *draw(), CLOSE, END))
UNLIT, TEXTURED = (0xD9000000, 0), (0xFC127E24, 0xFFFFF9FC)
def load(size, how): return (0xFD000000 | size << 19, to('t')), (0xF5000000, 0x07000000), how
def call(op, f, param=0): return op | param << 16, f


GOOD = {
    'plain': inside(*draw()),
    'every part': inside(0x16 | 99 << 16, 0xB4 | 100 << 16, 0x1D, 0x4000, *call(0x0E, fn(1)), OPEN, *draw(), *draw(), CLOSE,
                         *call(0x18, fn(3)), 0x12, 0, *call(0x18, fn(6), 1), 0x1D, 0x10000, 0x13 | 1 << 8, 0, to('dl'), 0x1C, 0, fn(10)),
    'a branch': pack(DL, geo(*draw(), RETURN, name='piece'), geo(START, OPEN, 0x102, to('piece'), CLOSE, END)),
    'in pieces': pack(DL, geo(*draw(), END, name='piece'), geo(START, OPEN, 0x00, to('piece'), CLOSE, END)),
    # these ask for things that make no sense, which is no reason to crash
    'a texture bigger than its room': drawn(UNLIT, TEXTURED, *load(2, (0xF3000000, 0x07FFF000)), (0xF5101000, 0), first=[texture()]),
    'a texture bigger than itself': drawn(UNLIT, TEXTURED, *load(3, (0xF4000000, 0x07FFFFFF)), (0xF5181000, 0), first=[texture()]),
    'settings and lights the game has no use for': drawn((0xDB060000, 0), (0xDC08FF0A, to('l')), first=[named(1, 'l') + bytes(24)]),
    'a texture without width': drawn(UNLIT, TEXTURED, (0xF5100000, 0)), 'a texture of no known kind': drawn(UNLIT, TEXTURED, (0xF5E00000, 0)),
    'a texture that was never loaded': drawn(UNLIT, (0xFC227E24, 0xFFFFF9FC)),
    'a palette of the wrong size': drawn((0xFD180000, to('t')), (0xF0000000, 0x07000000), first=[texture()]),
    'a picture as a palette': drawn(UNLIT, TEXTURED, (0xFD100000, to('p')), (0xF0000000, 0x07000000), *load(1, (0xF3000000, 0x073FF000)), (0xF5480800, 0), first=[texture(), texture(png(1, 1), 'p')]),
    'a picture after what it is on': pack(vertices(), lst(UNLIT, TEXTURED, *load(2, (0xF3000000, 0x073FF000)), (0xF5101000, 0), CORNERS, TRIANGLE, STOP), texture(png(8, 8)), geo(START, OPEN, *draw(), CLOSE, END)),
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
    'shapes in shapes in shapes': pack(lst(STOP, name='s0'), *[lst((0xDE000000, to(f's{i}')), STOP, name=f's{i + 1}') for i in range(99)], geo(START, OPEN, *[w for i in range(9, 100, 9) for w in draw(f's{i}')], CLOSE, END)),
    'hundreds of lights': drawn((0xDB020000, 24 * 250)), 
    'hundreds of ways to mix colors': drawn(*[(0xFC000000 | a << 20 | c << 15, b << 28 | d << 15) for a in range(1, 6) for b in range(1, 6) for c in range(1, 6) for d in range(1, 6)]),
    'a texture without a name': drawn((0xF3000000, 0x077FF000)), 'a mode past the end': drawn((0xE200FF05, 0)),
    'pictures bigger than memory': pack(*[texture(png(4096, 4096), f't{i}') for i in range(40)], DL, geo(START, OPEN, *draw(), CLOSE, END)),
    'a piece that ends in the wrong way': pack(DL, geo(*draw(), RETURN, name='piece'), geo(START, OPEN, 0x00, to('piece'), CLOSE, END)),
    'a branch that ends everything': pack(DL, geo(END, name='piece'), geo(START, OPEN, *call(0x18, fn(3)), 0x102, to('piece'), 0x12, 0, CLOSE, END)),
    'something to hold too deep': inside(*[START, OPEN] * 23, 0x1C, 0, fn(10), *[CLOSE] * 23),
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
