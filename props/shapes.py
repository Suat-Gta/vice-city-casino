"""The casino furniture as Wavefront OBJs with one shared picture (make_picture.ps1).
Tables, slot cabinet, lever and wheel: "Blackjack Table", "Roulette Table" and "Slot Machine" by vinish.dev
(https://vinish.dev/free-3d-models/), CC BY 4.0; changed: loose chips, cards and stools taken out, one shared picture,
a roulette layout with numbers. The reels, the ball and the number ring are made here.
glTF axes: x right, y up, the front towards +z. In the game: x right, y = -z ahead, z = y up."""
import math, sys
sys.path.insert(0, str(__import__('pathlib').Path(__file__).resolve().parent))
from glb import Glb

SIZE = 2048.0
PLACE = {'wood': (0, 0, 512, 512), 'bj': (512, 0, 1024, 512), 'board': (0, 512, 1024, 672), 'ring': (512, 1536, 1536, 512), 'strip': (1536, 0, 256, 1280), 'topper': (0, 1536, 512, 128), 'belly': (0, 1664, 512, 256)}
SHARED = dict(PLACE)  # the picture of everything that moves, and of the machines; the tables have others (hall/hall.py)
COLOURS = []


def spot(place, u, v):  # u, v from the top left of that part of the picture; a pixel away from its edge
    x, y, w, h = PLACE[place]
    return (x + 1 + min(1, max(0, u)) * (w - 2)) / SIZE, 1 - (y + 1 + min(1, max(0, v)) * (h - 2)) / SIZE


def colour(rgb):
    if rgb not in COLOURS:
        COLOURS.append(rgb)
    k = COLOURS.index(rgb)
    return (1024 + k % 16 * 64 + 32) / SIZE, 1 - (1408 + k // 16 * 64 + 32) / SIZE


def srgb(f):
    return tuple(round(255 * (12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055)) for c in f[:3])


class Obj:
    def __init__(s): s.p, s.t, s.n, s.f = [], [], [], []

    def tri(s, ps, ts, ns):
        i = len(s.p); s.p += ps; s.t += ts; s.n += ns; s.f.append((i + 1, i + 2, i + 3))

    def quad(s, ps, ts, ns):
        s.tri([ps[0], ps[1], ps[2]], [ts[0], ts[1], ts[2]], [ns[0], ns[1], ns[2]]); s.tri([ps[0], ps[2], ps[3]], [ts[0], ts[2], ts[3]], [ns[0], ns[2], ns[3]])

    def text(s):
        return '\n'.join(['v %.6f %.6f %.6f' % tuple(v) for v in s.p] + ['vt %.6f %.6f' % tuple(v) for v in s.t] + ['vn %.4f %.4f %.4f' % tuple(v) for v in s.n] + ['f %d/%d/%d %d/%d/%d %d/%d/%d' % tuple(x for a in f for x in (a, a, a)) for f in s.f]) + '\n'


def take(obj, g, node, materials, pictures, colours={}):
    nd = next(n for n in g.j['nodes'] if n.get('name') == node)
    for p in g.j['meshes'][nd['mesh']]['primitives']:
        m = g.j['materials'][p['material']]
        if m['name'] not in materials:
            continue
        A = p['attributes']; P, N, I = g.acc(A['POSITION']), g.acc(A['NORMAL']), g.acc(p['indices'])
        U = g.acc(A['TEXCOORD_0']) if m['name'] in pictures else None
        plain = None if U else colour(colours[m['name']]) if m['name'] in colours else colour(srgb(m['pbrMetallicRoughness'].get('baseColorFactor', [1, 1, 1])))
        for k in range(0, len(I), 3):
            c = I[k:k + 3]
            if U:
                uv = [U[i] for i in c]; place = pictures[m['name']]
                if place == 'wood':  # the wood repeats: shift each triangle into the picture, squeeze it if it is too big
                    span = max(1.0, *(max(t[a] for t in uv) - min(t[a] for t in uv) for a in (0, 1)))
                    lo = [min(t[a] for t in uv) for a in (0, 1)]
                    off = [(l % 1.0) if (l % 1.0) + (max(t[a] for t in uv) - l) / span <= 1 else 0 for a, l in enumerate(lo)]
                    uv = [tuple((t[a] - lo[a]) / span + off[a] for a in (0, 1)) for t in uv]
                ts = [spot(place, *t) for t in uv]
            else:
                ts = [plain] * 3
            obj.tri([P[i] for i in c], ts, [N[i] for i in c])


STRIP = [0, 5, 4, 1, 3, 2, 5, 4, 3, 5]  # the symbols of games.h on a reel, from top to bottom
REEL_R, REEL_W = 0.16, 0.16


def reel():
    o, n = Obj(), 40
    for i in range(n):
        a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        # Turning it by a (pitch) brings what is a higher on the front down... stop 0 is at the front (+z), the next stop below it
        pt = lambda t, x: (x, -REEL_R * math.sin(t), REEL_R * math.cos(t)); nm = lambda t: (0, -math.sin(t), math.cos(t))
        v = lambda t: (t / (2 * math.pi) * 10 + 0.5) / 10
        va, vb = v(a), v(b)
        if va >= 1: va, vb = va - 1, vb - 1
        w = REEL_W / 2
        o.quad([pt(a, -w), pt(b, -w), pt(b, w), pt(a, w)], [spot('strip', 0, va), spot('strip', 0, vb), spot('strip', 1, vb), spot('strip', 1, va)], [nm(a), nm(b), nm(b), nm(a)])
        for x, s in ((-w, -1), (w, 1)):
            c = colour((60, 60, 64)); tri = [(x, 0, 0), pt(a, x), pt(b, x)]
            o.tri(tri if s < 0 else [tri[0], tri[2], tri[1]], [c] * 3, [(s, 0, 0)] * 3)
    return o


def ball(r=0.011):
    o, c = Obj(), colour((248, 246, 240))
    at = lambda i, j: (math.sin(math.pi * i / 6) * math.cos(2 * math.pi * j / 8), math.cos(math.pi * i / 6), math.sin(math.pi * i / 6) * math.sin(2 * math.pi * j / 8))
    for i in range(6):
        for j in range(8):
            q = [at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i + 1, j)]
            o.quad([tuple(r * x for x in p) for p in q], [c] * 4, q)
    return o


def number_ring(o, r, y):  # a flat ring on the rotor, numbers outside: pocket 0 towards -z (ahead in the game), then clockwise from above
    # Each pocket has a cell of its own in the picture, 13 in a row, drawn upright: many more pixels than a drawn circle
    for i in range(74):
        k, half = i // 2, i % 2
        a, b = 2 * math.pi * (k - 0.5 + half / 2) / 37, 2 * math.pi * (k + half / 2) / 37
        pt = lambda t, q: (q * math.sin(t), y, -q * math.cos(t)); uv = lambda u, v: spot('ring', (k % 13 + 0.02 + 0.96 * u) / 13, (k // 13 + 0.02 + 0.96 * v) / 3)
        o.quad([pt(a, r * 0.8), pt(b, r * 0.8), pt(b, r), pt(a, r)], [uv(half / 2, 1), uv(half / 2 + 0.5, 1), uv(half / 2 + 0.5, 0), uv(half / 2, 0)], [(0, 1, 0)] * 4)


def all_shapes(folder):
    bj, ro, sl = (Glb('%s/%s.glb' % (folder, n)) for n in ('blackjack-table', 'roulette-table', 'slot-machine'))
    s = {}
    s['casino_bj_table'] = o = Obj(); take(o, bj, 'Blackjack_Table', ('Wood_Dark', 'Felt_Blackjack'), {'Wood_Dark': 'wood', 'Felt_Blackjack': 'bj'})
    s['casino_bj_rail'] = o = Obj(); take(o, bj, 'Blackjack_Table', ('Leather_Rail',), {})
    s['casino_roulette_table'] = o = Obj(); take(o, ro, 'Roulette_Table', ('Wood_Dark', 'Leather_Rail', 'Felt_Roulette', 'Felt_Green'), {'Wood_Dark': 'wood', 'Felt_Roulette': 'board'})
    s['casino_wheel'] = o = Obj(); take(o, ro, 'Roulette_Table_Wheel', ('Wood_Dark', 'Wood_Light'), {'Wood_Dark': 'wood'}); number_ring(o, 0.36, 0.099)
    s['casino_wheel_cross'] = o = Obj(); take(o, ro, 'Roulette_Table_Wheel', ('Chrome',), {}, {'Chrome': (222, 180, 98)})
    s['casino_slot'] = o = Obj(); take(o, sl, 'Slot_Machine', ('Chrome', 'Cabinet_Red', 'Cabinet_Black', 'Topper', 'Belly_Glass', 'Button_Red', 'Button_Yellow', 'Button_Green', 'Bulb', 'Lamp_Red'), {'Topper': 'topper', 'Belly_Glass': 'belly'})
    s['casino_slot_lever'] = o = Obj(); take(o, sl, 'Slot_Lever', ('Chrome', 'Button_Red'), {})
    s['casino_reel'] = reel()
    s['casino_ball'] = ball()
    return s


if __name__ == '__main__':
    for k, o in all_shapes(sys.argv[1]).items():
        print(k, len(o.f), 'triangles', [round(min(p[i] for p in o.p), 3) for i in range(3)], [round(max(p[i] for p in o.p), 3) for i in range(3)])
    print(len(COLOURS), 'colours')
