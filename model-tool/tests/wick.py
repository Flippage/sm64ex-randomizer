"""Makes Wick, a made-up lantern-headed figure, with its parts already painted. For tests: python wick.py <folder>"""
import json, math, os, sys
from PIL import Image, ImageDraw

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
v, vt, faces, paint = [], [], [], []

def tube(part, look, a, b, ra, rb, sides=8, rings=((0, 0), (0, .8), (.12, 1), (.88, 1), (1, .8), (1, 0)), squash=1.0, face=False):
    """A rounded tube from a to b, ra wide at one end and rb at the other."""
    d = [q - p for p, q in zip(a, b)]; n = math.sqrt(sum(x * x for x in d)); d = [x / n for x in d]
    h = (0, 0, 1) if abs(d[2]) < .9 else (0, 1, 0)
    u = [h[1] * d[2] - h[2] * d[1], h[2] * d[0] - h[0] * d[2], h[0] * d[1] - h[1] * d[0]]
    m = math.sqrt(sum(x * x for x in u)); u = [x / m for x in u]
    w = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]]
    first = len(v)
    for along, wide in rings:
        r = (ra + (rb - ra) * along) * wide
        for s in range(sides + 1):
            t = 2 * math.pi * s / sides
            v.append([a[i] + d[i] * n * along + r * (math.cos(t) * u[i] + math.sin(t) * w[i] * (squash if i == 2 else 1)) for i in range(3)])
            vt.append((s / sides, along) if face else (0, 0))
    for k in range(len(rings) - 1):
        for s in range(sides):
            p = first + k * (sides + 1) + s; q = p + sides + 1
            for tri in ((p, p + 1, q + 1), (p, q + 1, q)):
                if len({tuple(round(c, 5) for c in v[i]) for i in tri}) == 3: faces.append((look, tri)); paint.append(part)

tube(0, 'coat', (0, 30, 0), (0, 40, 0), 11, 12, 10)                      # hips
tube(1, 'coat', (0, 39, 0), (0, 58, 0), 12, 8, 10)                       # chest
tube(1, 'brass', (0, 56, 0), (0, 60, 0), 9, 5, 10)                       # collar
tube(2, 'face', (0, 60, 0), (0, 84, 0), 12, 12, 12, ((0, 0), (0, 1), (1, 1), (1, 0)), face=True)  # glass
tube(2, 'brass', (0, 83, 0), (0, 92, 0), 15, 5, 12)                      # lid
tube(2, 'flame', (0, 92, 0), (0, 101, 0), 3.5, 1, 6)
for s, k in ((1, 0), (-1, 3)):
    tube(3 + k, 'coat', (8 * s, 54, 0), (19 * s, 45, 0), 4.5, 4)
    tube(4 + k, 'coat', (18.5 * s, 45.5, 0), (28 * s, 37, 0), 4, 3.4)
    tube(5 + k, 'glove', (27.5 * s, 37.5, 0), (34 * s, 31, 0), 4.6, 4.4)
    tube(9 + k, 'trousers', (6 * s, 32, 0), (6.5 * s, 18, 0), 5.5, 4.6)
    tube(10 + k, 'trousers', (6.5 * s, 19, 0), (6.5 * s, 6, 0), 4.5, 3.8)
    tube(11 + k, 'boot', (6.5 * s, 4, -5), (6.5 * s, 4, 9), 4, 4.4)

looks = dict(coat=(.10, .48, .50), brass=(.80, .60, .22), face=(1, 1, 1), flame=(1, .5, .1), glove=(.93, .90, .80), trousers=(.33, .20, .42), boot=(.25, .22, .28))
with open(out + '/wick.mtl', 'w') as f:
    for n, c in looks.items(): f.write(f'newmtl {n}\nKd {c[0]} {c[1]} {c[2]}\n' + ('map_Kd wick.png\n' if n == 'face' else ''))
with open(out + '/wick.obj', 'w') as f:
    f.write('mtllib wick.mtl\n' + ''.join('v %.4f %.4f %.4f\n' % tuple(p) for p in v) + ''.join('vt %.4f %.4f\n' % t for t in vt))
    last = None
    for look, tri in faces:
        if look != last: f.write(f'usemtl {look}\n'); last = look
        f.write('f ' + ' '.join(f'{i + 1}/{i + 1}' for i in tri) + '\n')
# the glass, with two eyes and a small mouth, on the side that faces the front
im = Image.new('RGB', (256, 128), (255, 214, 120)); d = ImageDraw.Draw(im)
best = max((p for l, t in faces if l == 'face' for p in t), key=lambda i: v[i][2]); mid = vt[best][0] * 256
for x in range(-256, 257, 256):
    for e in (-16, 16): d.ellipse((mid + x + e - 6, 38, mid + x + e + 6, 66), fill=(60, 35, 25))
    d.arc((mid + x - 12, 62, mid + x + 12, 88), 20, 160, fill=(60, 35, 25), width=4)
im.save(out + '/wick.png')
json.dump(dict(model='wick.obj', turns=[], height=600.0, paint=paint, moved=[None] * 15), open(out + '/wick.obj.paint.json', 'w'))
print(len(faces), 'triangles')
