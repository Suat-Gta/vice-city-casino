"""The casino hall, in metres: x to the east, y to the north, z up, zero in the middle of the floor.
Gives triangles for each surface, and boxes for what is solid."""
import math, sys
from pathlib import Path
CASINO = Path(__file__).resolve().parents[1] / 'props'
sys.path.insert(0, str(CASINO))
import shapes
from glb import Glb

X, Y, H = 15.0, 11.0, 6.0          # half width, half depth, height
DOME_R, DOME_H, RING = 4.6, 8.2, 5.0
PODIUM_R, PODIUM_H = 2.9, 0.30
BJ = [(-10.6, 4.6, math.pi / 2), (-10.6, -3.4, math.pi / 2)]
SEATS = [(0, -1.18, 0), (-1.15, -.75, -.77), (1.15, -.75, .77)]  # across, ahead, turned
ROULETTE = (10.4, -5.4, 0.0)
SLOTS = [(14.3, 2.0 + 1.45 * i, -math.pi / 2) for i in range(5)] + [(8.7, 2.0 + 1.45 * i, math.pi / 2) for i in range(5)]
CAGE = (-10.9, -8.8, math.pi)
BAR_Y, BAR_X = 8.7, 5.2
STOOLS = [(-4.2 + 1.2 * i, 7.75) for i in range(8)]
COLUMNS = [(sx * 6.4, sy * 6.0) for sx in (-1, 1) for sy in (-1, 1)]
LAMPS = [(x, y, H) for x in (-12.5, -7.5, 7.5, 12.5) for y in (-8.25, -2.75, 2.75, 8.25)] + [(-2.5, -8.25, H), (2.5, -8.25, H), (-2.5, 8.25, H), (2.5, 8.25, H)]
DOME_LAMPS = [(2.4 * math.cos(a), 2.4 * math.sin(a), DOME_H + 0.35) for a in (0.5, 0.5 + 2 * math.pi / 3, 0.5 + 4 * math.pi / 3)]
ACCENTS = [(11.5, 9.9, H), (14.2, 0.3, H), (-13.4, 0.6, H), (0.0, 9.9, H)]

TABLE_LAMPS = [(-10.4, 4.6, 2.75), (-10.4, -3.4, 2.75), (10.4, -5.5, 2.75)]  # hanging low over the felt

T = {}       # surface -> [(3 points, 3 normals, 3 uvs)]
SOLID = []   # (low corner, high corner)
sub = lambda a, b: tuple(p - q for p, q in zip(a, b))
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def unit(v): l = math.sqrt(sum(c * c for c in v)) or 1; return tuple(c / l for c in v)
def tri(s, p, uv, n=None):
    n = n or [unit(cross(sub(p[1], p[0]), sub(p[2], p[0])))] * 3
    T.setdefault(s, []).append((p, n, uv))
def quad(s, p, uv, n=None):
    tri(s, [p[0], p[1], p[2]], [uv[0], uv[1], uv[2]], n and [n[0], n[1], n[2]]); tri(s, [p[0], p[2], p[3]], [uv[0], uv[2], uv[3]], n and [n[0], n[2], n[3]])
def solid(x0, y0, z0, x1, y1, z1): SOLID.append(((min(x0, x1), min(y0, y1), min(z0, z1)), (max(x0, x1), max(y0, y1), max(z0, z1))))

def flat(s, x0, y0, x1, y1, z, size, up=True, step=2.5):  # split up, so that light and culling work well
    nx, ny = max(1, round((x1 - x0) / step)), max(1, round((y1 - y0) / step))
    for i in range(nx):
        for j in range(ny):
            a, b = x0 + (x1 - x0) * i / nx, x0 + (x1 - x0) * (i + 1) / nx; c, d = y0 + (y1 - y0) * j / ny, y0 + (y1 - y0) * (j + 1) / ny
            p = [(a, c, z), (b, c, z), (b, d, z), (a, d, z)]; uv = [(q[0] / size, -q[1] / size) for q in p]
            quad(s, p if up else p[::-1], uv if up else uv[::-1])
def box(s, x0, y0, z0, x1, y1, z1, uv=1.0, faces='nsewtb', cell=None):
    P = {'s': [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], 'n': [(x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)], 'w': [(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)],
         'e': [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], 't': [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], 'b': [(x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0)]}
    for f in faces:
        p = P[f]
        if cell: uvs = cell
        else:
            w = math.dist(p[0], p[1]) / uv; h = math.dist(p[1], p[2]) / uv; uvs = [(0, h), (w, h), (w, 0), (0, 0)]
        quad(s, p, uvs)
def lathe(s, cx, cy, profile, n=32, uv=1.0, cell=None):  # profile: (r, z) from bottom to top, seen from outside
    for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
        dr, dz = r1 - r0, z1 - z0; l = math.hypot(dr, dz) or 1; nr, nz = dz / l, -dr / l
        for i in range(n):
            a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            pt = lambda t, r, z: (cx + r * math.cos(t), cy + r * math.sin(t), z); nm = lambda t: (nr * math.cos(t), nr * math.sin(t), nz)
            k = max(r0, r1) / uv
            uvs = cell or [(a * k, -z0 / uv + r0 / uv), (b * k, -z0 / uv + r0 / uv), (b * k, -z1 / uv + r1 / uv), (a * k, -z1 / uv + r1 / uv)]
            quad(s, [pt(a, r0, z0), pt(b, r0, z0), pt(b, r1, z1), pt(a, r1, z1)], uvs, [nm(a), nm(b), nm(b), nm(a)])
# colours at the bottom of the bar picture
def swatch(k): u = (k + 0.5) / 8; return [(u, 0.952)] * 4
WARM, PINK, BLUE, BLACK, RED, RED2, WALNUT, CREAM = range(8)

def model(obj, x, y, turn, z=0.0, surface='furniture'):  # a shapes.Obj, in glTF's axes
    c, s = math.cos(turn), math.sin(turn)
    g = lambda v: (v[0] * c + v[2] * s, v[0] * s - v[2] * c, v[1])  # (x, -z, y), then turned
    for a in obj.f:
        p = [tuple(q + o for q, o in zip(g(obj.p[i - 1]), (x, y, z))) for i in a]
        tri(surface, p, [(obj.t[i - 1][0], 1 - obj.t[i - 1][1]) for i in a], [g(obj.n[i - 1]) for i in a])
def turned_box(x, y, turn, x0, y0, x1, y1, z0, z1):  # quarter turns only
    c, s = round(math.cos(turn)), round(math.sin(turn))
    a, b = (x + x0 * c - y0 * s, y + x0 * s + y0 * c), (x + x1 * c - y1 * s, y + x1 * s + y1 * c)
    solid(a[0], a[1], z0, b[0], b[1], z1)

def build(models):
    T.clear(); SOLID.clear()
    # ---------- Floor ----------
    for r in ((-X, -Y, -RING, Y), (RING, -Y, X, Y), (-RING, RING, RING, Y), (-RING, -Y, -2, -RING), (2, -Y, RING, -RING)): flat('carpet', r[0], r[1], r[2], r[3], 0, 2.8)
    flat('floor', -2, -Y, 2, -RING, 0, 2.0)
    for i in range(4):
        for j in range(4):
            a, b, c, d = -5 + 2.5 * i, -2.5 + 2.5 * i, -5 + 2.5 * j, -2.5 + 2.5 * j
            quad('medallion', [(a, c, 0), (b, c, 0), (b, d, 0), (a, d, 0)], [(1 - abs(x) / 5, 1 - abs(y) / 5) for x, y in ((a, c), (b, c), (b, d), (a, d))])
    for x0, y0, x1, y1 in ((-2.05, -Y, -1.95, -RING), (1.95, -Y, 2.05, -RING), (-RING - .05, -RING - .05, -1.95, -RING + .05), (1.95, -RING - .05, RING + .05, -RING + .05), (-RING - .05, RING - .05, RING + .05, RING + .05), (-RING - .05, -RING, -RING + .05, RING), (RING - .05, -RING, RING + .05, RING)):
        box('gold', x0, y0, -0.01, x1, y1, 0.006, 0.5, 't')
    solid(-X - 1, -Y - 1, -1.0, X + 1, Y + 1, 0)
    # ---------- Walls, 4 m of picture at a time ----------
    def wall(x0, y0, x1, y1):
        n = max(1, round(math.hypot(x1 - x0, y1 - y0) / 2.5)); rows = 3
        L = math.hypot(x1 - x0, y1 - y0); reps = max(1, round(L / 3.75))
        for i in range(n):
            for k in range(rows):
                a, b = i / n, (i + 1) / n; z0, z1 = H * k / rows, H * (k + 1) / rows; P = lambda t, z: (x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, z)
                quad('wall', [P(a, z0), P(b, z0), P(b, z1), P(a, z1)], [(a * reps, 1 - z0 / H), (b * reps, 1 - z0 / H), (b * reps, 1 - z1 / H), (a * reps, 1 - z1 / H)])
    wall(-X, Y, X, Y) if False else None
    wall(X, Y, -X, Y) if False else None
    # seen from inside: walk the room clockwise from above
    wall(-X, Y, X, Y); wall(X, Y, X, -Y); wall(X, -Y, -X, -Y); wall(-X, -Y, -X, Y)
    solid(-X - 1, Y, -1, X + 1, Y + 1, H + 1); solid(-X - 1, -Y - 1, -1, X + 1, -Y, H + 1); solid(X, -Y, -1, X + 1, Y, H + 1); solid(-X - 1, -Y, -1, -X, Y, H + 1)
    # Pilasters with a gold foot and head
    for sx in (-1, 1):
        for y in (-5.5, 0.0, 5.5) if sx < 0 else (-8.6, -2.6, 0.6, 9.6):
            a, b = sorted((sx * X, sx * (X - 0.16))); box('column', a, y - .3, 0, b, y + .3, H, 2.0, 'nsew')
            a, b = sorted((sx * X, sx * (X - 0.22))); box('gold', a, y - .36, 0, b, y + .36, .35, .8); box('gold', a, y - .36, H - .55, b, y + .36, H - .2, .8)
    for sy in (-1, 1):
        for x in (-12.6, -7.0, 7.0, 12.6) if sy > 0 else (-4.6, 4.6, 9.6):
            a, b = sorted((sy * Y, sy * (Y - 0.16))); box('column', x - .3, a, 0, x + .3, b, H, 2.0, 'nsew')
            a, b = sorted((sy * Y, sy * (Y - 0.22))); box('gold', x - .36, a, 0, x + .36, b, .35, .8); box('gold', x - .36, a, H - .55, x + .36, b, H - .2, .8)
    # A cornice, and warm light behind it
    for x0, y0, x1, y1, f in ((-X, Y - .34, X, Y, 's'), (-X, -Y, X, -Y + .34, 'n'), (-X, -Y, -X + .34, Y, 'e'), (X - .34, -Y, X, Y, 'w')):
        box('gold', x0, y0, H - .42, x1, y1, H - .2, .6, f + 'b'); box('bar', x0, y0, H - .2, x1, y1, H - .06, 1, f + 't', swatch(WARM))
    # ---------- Ceiling: coffers with beams, a round opening and a dome ----------
    for i in range(6):
        for j in range(4):
            a, c = -15 + 5 * i, -11 + 5.5 * j
            if i in (2, 3) and j in (1, 2): continue
            p = [(a, c), (a + 5, c), (a + 5, c + 5.5), (a, c + 5.5)]
            quad('ceiling', [(x, y, H) for x, y in p[::-1]], [(0, 0), (1, 0), (1, 1), (0, 1)])
    for i in range(7): box('gold', -15 + 5 * i - .14, -Y, H - .22, -15 + 5 * i + .14, -5.5 if i == 3 else Y, H, .8, 'ewb')
    if True: box('gold', -.14, 5.5, H - .22, .14, Y, H, .8, 'ewb')
    for j in range(5):
        for x0, x1 in ((-X, -5), (5, X)) if j == 2 else ((-X, X),): box('gold', x0, -11 + 5.5 * j - .14, H - .22, x1, -11 + 5.5 * j + .14, H, .8, 'nsb')
    n = 48  # from the rectangle (10 x 11) to the circle
    def edge(t):
        c, s = math.cos(t), math.sin(t); k = min(5 / abs(c) if abs(c) > 1e-6 else 1e9, 5.5 / abs(s) if abs(s) > 1e-6 else 1e9); return (c * k, s * k)
    cream = lambda p: ((p[0] / 60) % 1 * 0 + .06 + p[0] * .002, .06 + p[1] * .002)
    for i in range(n):
        a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        o0, o1 = edge(a), edge(b); i0, i1 = (DOME_R * math.cos(a), DOME_R * math.sin(a)), (DOME_R * math.cos(b), DOME_R * math.sin(b))
        p = [o1, o0, i0, i1]; quad('ceiling', [(x, y, H) for x, y in p], [cream(q) for q in p])
    inner = [(DOME_R, H - .1), (DOME_R, H + .5), (DOME_R - .25, H + .5), (DOME_R - .25, H + .62)]
    lathe('gold', 0, 0, [(DOME_R + .22, H), (DOME_R + .22, H - .1), (DOME_R, H - .1)][::-1], 48, .8); lathe('gold', 0, 0, inner[::-1], 48, .8)
    lathe('bar', 0, 0, [(DOME_R - .02, H + .62), (DOME_R - .02, H + .86)][::-1], 48, 1, swatch(WARM))
    rings = 7
    for k in range(rings):  # the shell of the dome, with ribs of gold
        t0, t1 = k / rings * math.pi / 2, (k + 1) / rings * math.pi / 2
        r0, z0, r1, z1 = DOME_R * math.cos(t0), H + .8 + (DOME_H - H) * math.sin(t0), DOME_R * math.cos(t1), H + .8 + (DOME_H - H) * math.sin(t1)
        for i in range(n):
            a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n; pt = lambda t, r, z: (r * math.cos(t), r * math.sin(t), z)
            nm = lambda t, u: unit((-math.cos(t) * math.cos(u), -math.sin(t) * math.cos(u), -math.sin(u)))
            uv = lambda t, r: (.5 + .5 * r / DOME_R * math.cos(t), .5 + .5 * r / DOME_R * math.sin(t))
            quad('medallion' if False else 'ceiling', [pt(b, r0, z0), pt(a, r0, z0), pt(a, r1, z1), pt(b, r1, z1)], [uv(b, r0), uv(a, r0), uv(a, r1), uv(b, r1)], [nm(b, t0), nm(a, t0), nm(a, t1), nm(b, t1)])
    # A chandelier of three gold rings with a glowing band
    for r, z in ((2.6, 6.6), (1.8, 6.1), (1.0, 5.6)):
        lathe('gold', 0, 0, [(r, z), (r + .07, z), (r + .07, z + .2), (r, z + .2)], 40, .5); lathe('bar', 0, 0, [(r + .02, z - .05), (r + .055, z - .05), (r + .055, z), (r + .02, z)], 40, 1, swatch(WARM)); lathe('gold', 0, 0, [(r, z + .2), (r, z)], 40, .5)
        for q in range(4):
            a = q * math.pi / 2 + r; x, y = (r + .03) * math.cos(a), (r + .03) * math.sin(a); box('gold', x - .012, y - .012, z + .2, x + .012, y + .012, DOME_H + .55, .5, 'nsew')
    for q in range(24):
        a = 2 * math.pi * q / 24; x, y = 2.635 * math.cos(a), 2.635 * math.sin(a); lathe('bar', x, y, [(0, 6.25), (.045, 6.33), (.045, 6.5), (0, 6.6)], 6, 1, swatch(WARM))
    solid(-X - 1, -Y - 1, H + 3, X + 1, Y + 1, H + 4); solid(-X, -Y, H, -DOME_R, Y, H + .5); solid(DOME_R, -Y, H, X, Y, H + .5)
    # ---------- Podium ----------
    lathe('column', 0, 0, [(PODIUM_R + .12, 0), (PODIUM_R + .12, .1), (PODIUM_R, .12), (PODIUM_R, PODIUM_H)], 48, 2.0)
    lathe('gold', 0, 0, [(PODIUM_R + .03, PODIUM_H - .06), (PODIUM_R + .03, PODIUM_H + .012), (PODIUM_R - .14, PODIUM_H + .012)], 48, .8)
    lathe('bar', 0, 0, [(PODIUM_R + .135, .03), (PODIUM_R + .135, .075)], 48, 1, swatch(PINK))
    lathe('column', 0, 0, [(PODIUM_R - .14, PODIUM_H + .008), (1.4, PODIUM_H + .008), (0, PODIUM_H + .008)], 48, 2.0)
    for k in (0, 1, 2):  # three turned squares make a round step
        c = PODIUM_R * (1.0, .92, .72)[k]; d = math.sqrt(max(0, PODIUM_R ** 2 - (PODIUM_R * (.38, .62, .72)[k]) ** 2)) if False else PODIUM_R * (.36, .60, .72)[k]
        solid(-c, -d, 0, c, d, PODIUM_H); solid(-d, -c, 0, d, c, PODIUM_H)
    for q in range(12):  # posts and red ropes around it
        a, b = 2 * math.pi * q / 12, 2 * math.pi * (q + 1) / 12; R = PODIUM_R + .75; x, y = R * math.cos(a), R * math.sin(a); x2, y2 = R * math.cos(b), R * math.sin(b)
        lathe('gold', x, y, [(.16, 0), (.16, .03), (.03, .05), (.03, .92), (.055, .95), (.055, 1.0), (0, 1.03)], 12, .4); solid(x - .08, y - .08, 0, x + .08, y + .08, 1.0)
        prev = None
        for k in range(9):
            t = k / 8; p = (x + (x2 - x) * t, y + (y2 - y) * t, .88 - .24 * math.sin(math.pi * t))
            if prev:
                d = unit(sub(p, prev)); sd = unit(cross(d, (0, 0, 1))); u = cross(sd, d); rr = .028
                ringp = lambda o, w: tuple(o[i] + rr * (math.cos(w) * sd[i] + math.sin(w) * u[i]) for i in range(3))
                for w in range(5):
                    w0, w1 = 2 * math.pi * w / 5, 2 * math.pi * (w + 1) / 5; quad('bar', [ringp(prev, w1), ringp(prev, w0), ringp(p, w0), ringp(p, w1)], swatch(RED2))
            prev = p
    # ---------- Columns ----------
    for x, y in COLUMNS:
        lathe('column', x, y, [(.42, .5), (.42, H - .8)], 28, 2.0)
        lathe('gold', x, y, [(.62, 0), (.62, .16), (.56, .22), (.56, .4), (.47, .46), (.44, .52)], 28, .8); lathe('gold', x, y, [(.44, H - .82), (.47, H - .76), (.5, H - .5), (.66, H - .3), (.66, H - .0)], 28, .8)
        lathe('bar', x, y, [(.435, 2.9), (.45, 2.9), (.45, 3.0), (.435, 3.0)], 28, 1, swatch(WARM)); solid(x - .42, y - .42, 0, x + .42, y + .42, H)
    # ---------- Bar ----------
    b0, b1 = BAR_Y - .3, BAR_Y + .3
    n2 = 8
    for i in range(n2):
        a, b = -BAR_X + 2 * BAR_X * i / n2, -BAR_X + 2 * BAR_X * (i + 1) / n2
        quad('wall', [(a, b0, 0), (b, b0, 0), (b, b0, 1.04), (a, b0, 1.04)], [(i * .5, 1.0), (i * .5 + .5, 1.0), (i * .5 + .5, .58), (i * .5, .58)])
    box('column', -BAR_X, b0, 0, BAR_X, b1, 1.04, 2.0, 'ewn'); box('column', -BAR_X - .12, b0 - .16, 1.04, BAR_X + .12, b1 + .06, 1.10, 2.0); box('gold', -BAR_X - .13, b0 - .17, 1.02, BAR_X + .13, b0 - .15, 1.115, .6)
    box('bar', -BAR_X, b0 - .02, .98, BAR_X, b0, 1.02, 1, 's', swatch(PINK)); box('gold', -BAR_X, b0 - .3, .2, BAR_X, b0 - .26, .24, .5)
    solid(-BAR_X - .1, b0 - .1, 0, BAR_X + .1, b1, 1.1); solid(-BAR_X - .1, b1, 0, -BAR_X + .2, Y, 1.1)
    solid(BAR_X - .2, b1, 0, BAR_X + .1, Y, 1.1); box('column', -BAR_X - .1, b1, 0, -BAR_X + .2, Y, 1.1, 2.0, 'ewt'); box('column', BAR_X - .2, b1, 0, BAR_X + .1, Y, 1.1, 2.0, 'ewt')
    y = Y - .34; box('column', -BAR_X, y - .1, 0, BAR_X, Y, .95, 2.0, 'st')
    for i in range(3):
        a, b = -4.8 + 3.2 * i, -4.8 + 3.2 * (i + 1); quad('bar', [(a, y, .98), (b, y, .98), (b, y, 3.2), (a, y, 3.2)], [(.008, .533), (.992, .533), (.992, .008), (.008, .008)])
    box('gold', -4.95, y - .08, .95, -4.78, Y, 3.36, .6); box('gold', 4.78, y - .08, .95, 4.95, Y, 3.36, .6); box('gold', -4.95, y - .08, 3.2, 4.95, Y, 3.36, .6)
    quad('bar', [(-3.0, y, 3.42), (3.0, y, 3.42), (3.0, y, 5.52), (-3.0, y, 5.52)], [(.004, .893), (.996, .893), (.996, .544), (.004, .544)]); box('gold', -3.08, y + .01, 3.36, 3.08, Y, 5.58, .6, 'ewt')
    for x, y in STOOLS:
        lathe('gold', x, y, [(.22, 0), (.22, .03), (.03, .06), (.03, .70)], 14, .4); lathe('gold', x, y, [(.15, .28), (.17, .28), (.17, .31), (.15, .31)], 14, .4)
        lathe('bar', x, y, [(.17, .70), (.2, .73), (.2, .79), (.17, .82), (0, .825)], 16, 1, swatch(RED2)); solid(x - .17, y - .17, 0, x + .17, y + .17, .8)
    # ---------- Entrance: tall doors that stay shut (the key opens them) ----------
    for sx in (-1, 1):
        a, b = sorted((sx * .04, sx * 1.5)); box('bar', a, -Y, 0, b, -Y + .10, 3.2, 1, 'newt', swatch(WALNUT))
        for z0, z1 in ((.25, 1.35), (1.55, 2.95)):
            a, b = sorted((sx * .22, sx * 1.32)); box('gold', a, -Y + .10, z0, b, -Y + .115, z1, .6, 'n'); a, b = sorted((sx * .27, sx * 1.27)); box('bar', a, -Y + .115, z0 + .05, b, -Y + .12, z1 - .05, 1, 'n', swatch(RED))
        lathe('gold', sx * .16, -Y + .17, [(.025, .9), (.025, 1.7)], 8, .3)
    box('gold', -1.75, -Y, 0, -1.5, -Y + .2, 3.45, .6); box('gold', 1.5, -Y, 0, 1.75, -Y + .2, 3.45, .6); box('gold', -1.75, -Y, 3.2, 1.75, -Y + .2, 3.45, .6)
    # ---------- Furniture: the models of vinish.dev ----------
    bj, ro, sl, ca = (Glb(str(Path(models) / (n + '.glb'))) for n in ('blackjack-table', 'roulette-table', 'slot-machine', 'casino-cashier-cage'))
    # The tables have pictures of their own, with room for sharp numbers
    shapes.PLACE.update(bj=(0, 0, 2048, 1344), wood=(0, 1408, 640, 640)); s = shapes.all_shapes(models)
    for x, y, t in BJ:
        for k in ('casino_bj_table', 'casino_bj_rail'): model(s[k], x, y, t, surface='cards')
        turned_box(x, y, t, -1.15, -.55, 1.15, .42, 0, .86); turned_box(x, y, t, -.7, -.84, .7, -.55, .7, .86)
    shapes.PLACE.update(board=(0, 0, 2048, 1344)); s = shapes.all_shapes(models)
    model(s['casino_roulette_table'], *ROULETTE, surface='tables'); turned_box(*ROULETTE, -1.42, -.62, 1.4, .62, 0, .86)
    cage = shapes.Obj(); shapes.take(cage, ca, 'Casino_Cashier_Cage', ('Wood_Dark', 'Gold', 'Cabinet_Black', 'Lamp_Shade', 'Marble', 'Wall_Cream', 'Sign_Blank', 'Rope_Red'), {'Wood_Dark': 'wood'})
    shapes.PLACE.update(shapes.SHARED); s = shapes.all_shapes(models)
    for x, y, t in SLOTS:
        model(s['casino_slot'], x, y, t, surface='slots'); turned_box(x, y, t, -.35, -.34, .35, .33, 0, 1.9)
    model(cage, *CAGE, surface='tables'); turned_box(*CAGE, -1.75, -.15, 1.75, 2.05, 0, 2.7)
    # Chairs at the blackjack tables: a round red cushion, a curved back, gold legs. Not solid: people sit on them.
    def chair(x, y, t):
        for q in range(4):
            a = t + math.pi / 4 + q * math.pi / 2; lathe('gold', x + .17 * math.cos(a), y + .17 * math.sin(a), [(.022, 0), (.014, .02), (.02, .40)], 8, .3)
        lathe('gold', x, y, [(.23, .385), (.245, .40), (.23, .415)], 20, .4); lathe('bar', x, y, [(.225, .41), (.245, .43), (.235, .46), (.17, .475), (0, .48)], 20, 1, swatch(RED2))
        n = 10
        for i in range(n):  # behind whoever looks along T
            a, b = t - math.pi / 2 - 1.15 + 2.3 * i / n, t - math.pi / 2 - 1.15 + 2.3 * (i + 1) / n
            pt = lambda w, r, z: (x + r * math.cos(w), y + r * math.sin(w), z)
            quad('bar', [pt(b, .235, .47), pt(a, .235, .47), pt(a, .265, .86), pt(b, .265, .86)], swatch(RED2)); quad('bar', [pt(a, .27, .44), pt(b, .27, .44), pt(b, .30, .86), pt(a, .30, .86)], swatch(RED))
            quad('gold', [pt(b, .26, .86), pt(a, .26, .86), pt(a, .26, .885), pt(b, .26, .885)], [(0, 0), (.1, 0), (.1, .1), (0, .1)]); quad('gold', [pt(a, .305, .86), pt(b, .305, .86), pt(b, .305, .885), pt(a, .305, .885)], [(0, 0), (.1, 0), (.1, .1), (0, .1)])
            quad('gold', [pt(b, .26, .885), pt(a, .26, .885), pt(a, .305, .885), pt(b, .305, .885)], [(0, 0), (.1, 0), (.1, .1), (0, .1)])
    for x, y, t in BJ:
        for across, ahead, turned in SEATS: chair(x + across * math.cos(t) - ahead * math.sin(t), y + across * math.sin(t) + ahead * math.cos(t), t + turned)
    for x, y, z in TABLE_LAMPS:
        lathe('gold', x, y, [(.52, z - .12), (.50, z - .06), (.20, z + .16), (.05, z + .22), (.012, z + .24), (.012, H)], 28, .6)
        lathe('bar', x, y, [(.20, z + .15), (.50, z - .07), (.515, z - .12)], 28, 1, swatch(WARM))
    # The outside, never seen: it keeps the daylight out.
    box('column', -X - .4, -Y - .4, -.3, X + .4, Y + .4, H + 3.2, 6.0)
    # a stool at each machine
    for x, y, t in SLOTS:
        c, q = math.cos(t), math.sin(t); sx, sy = x + .98 * q, y - .98 * c
        lathe('gold', sx, sy, [(.2, 0), (.2, .03), (.03, .06), (.03, .5)], 12, .4); lathe('bar', sx, sy, [(.17, .5), (.2, .53), (.2, .6), (.17, .63), (0, .635)], 14, 1, swatch(RED2))
    return T, SOLID

if __name__ == '__main__':
    t, s = build(sys.argv[1]); Path(CASINO.parent / 'src/hall_solid.inc').write_text('// Made by hall/hall.py: what is solid in the hall, for the tests.\n' + ''.join('{%gf, %gf, %gf, %gf, %gf, %gf},\n'.replace('%gf','%.3ff') % (a + b) for a, b in s)); print({k: len(v) for k, v in t.items()}, sum(len(v) for v in t.values()), len(s), 'boxes', len(shapes.COLOURS), 'colours')
