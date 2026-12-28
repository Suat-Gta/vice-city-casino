"""Makes the casino hall a building of GTA VI. Writes nothing to the game.

    python build_hall.py <vicerpf.exe> <game folder> <names.txt> <template map mod: the aceking stream folder> <furniture models> <out folder>

The template's model file is used as a container only: all its shapes and its collision are replaced by those of hall.py,
and after the conversion (`vicerpf gta5 addon-map`) its pictures by those in tex/.
"""
import json, math, re, shutil, struct, subprocess, sys
from pathlib import Path
sys.dont_write_bytecode = True
import hall
from rsc import Rsc

VICERPF, GAME, NAMES, TEMPLATE, MODELS, OUT = (Path(a).resolve() for a in sys.argv[1:7])
HERE = Path(__file__).resolve().parent
EXE = ['--exe', str(GAME / 'game_scarlett_master.exe')]
AT = (-120.0, 3107.0, 400.0)                      # the middle of the floor in GTA VI
MILO = (99.67733001708984, -225.53970336914062, 55.85702133178711)  # where the template places its interior
HEADING = 2.79613                                  # and how it is turned
WARM = (255, 206, 150)


def run(*args):
    r = subprocess.run([str(VICERPF), *map(str, args)], capture_output=True)
    if r.returncode: sys.exit('vicerpf %s\n%s%s' % (' '.join(map(str, args))[:400], r.stdout.decode(errors='replace')[-1500:], r.stderr.decode(errors='replace')[-1500:]))
    return r.stdout.decode(errors='replace')


world = lambda p: (AT[0] + p[0] * math.cos(HEADING) - p[1] * math.sin(HEADING), AT[1] + p[0] * math.sin(HEADING) + p[1] * math.cos(HEADING), AT[2] + p[2])
surfaces, solid = hall.build(MODELS)
if OUT.exists(): shutil.rmtree(OUT)
src = OUT / 'work/src'; src.mkdir(parents=True)

# ---------- Surfaces into parts of at most 60,000 corners ----------
parts = []
for name, tris in surfaces.items():
    for i in range(0, len(tris), 20000): parts.append((name, tris[i:i + 20000]))

# ---------- The model ----------
r = Rsc(TEMPLATE / 'brown_casinoclub_shell.ydr')
lod = r.p(0x50); models = r.p(lod); model = r.p(models); shapes_at = r.p(model + 8); count = r.u(model + 16, 'H')[0]; boxes = r.p(model + 0x18); shaders = r.p(model + 0x20)
plain = [g for g in range(count) if r.u(r.p(shapes_at + 8 * g) + 0x70, 'H')[0] == 36]
group = r.p(r.p(0x10) + 0x10)


def diffuse(g):  # the first picture of the shape's shader
    sh = r.p(group + 8 * r.u(shaders + 2 * g, 'H')[0]); at = r.p(sh)
    for k in range(r.u(sh + 0x10, 'B')[0]):
        if r.u(at + 16 * k, 'B')[0] == 0 and r.u(at + 16 * k + 8, 'Q')[0]:
            o = r.p(r.p(at + 16 * k + 8) + 0x28); return bytes(r.d[o:r.d.index(0, o)]).decode()


# Each surface needs a slot with a picture of its own; the two furniture parts may share one. Slot 1 of 0x59 is plain.
wanted, use, taken = [{'slots': 'furniture'}.get(n, n) for n, _ in parts], [], {}
for w in wanted:
    for g in [2, 9, 11, 12, 13, 14, 16, 18, 22, 28, 31, 32, 33, 0, 17, 27, 29, 30, 34]:
        if g not in plain or g in use: continue
        pic = diffuse(g)
        if pic and (taken.get(pic, w) == w) and (w not in taken.values() or taken.get(pic) == w or w == 'furniture'):
            use.append(g); taken[pic] = w; break
print(dict(zip(use, zip(wanted, map(diffuse, use)))))
assert len(use) == len(parts), (len(parts), len(use))
blob = bytearray(); places = []
for name, tris in parts:
    while len(blob) % 16: blob.append(0)
    v = len(blob)
    for a, b, c in tris:
        for p, n, u in zip(a, b, c): blob += struct.pack('<6fI2f', *p, *n, 0xFFFFFFFF, *u)
    while len(blob) % 16: blob.append(0)
    i = len(blob); n = 3 * len(tris); blob += struct.pack('<%dH' % n, *range(n)); places.append((v, i, n))
# more room in the file's first half: 4 pages of 2 MB
old = r.vsize; new = 8 << 20
assert old + len(blob) <= new, (old, len(blob))
r.d = r.d[:old] + blob + bytearray(new - old - len(blob)) + r.d[old:]
r.vsize = new
flags = (4 << 17) | 8 | (struct.unpack('<I', r.head[8:12])[0] & 0xF0000000)
r.head = r.head[:8] + struct.pack('<I', flags) + r.head[12:]
ptr = lambda o: 0x50000000 + o
lo, hi = [min(p[k] for t in surfaces.values() for a in t for p in a[0]) for k in range(3)], [max(p[k] for t in surfaces.values() for a in t for p in a[0]) for k in range(3)]
pointers = [r.u(shapes_at + 8 * g, 'Q')[0] for g in use]; shader = [r.u(shaders + 2 * g, 'H')[0] for g in use]
for k, ((name, tris), (v, i, n)) in enumerate(zip(parts, places)):
    r.w(shapes_at + 8 * k, 'Q', pointers[k]); r.w(shaders + 2 * k, 'H', shader[k])
    G = (pointers[k] & 0x0FFFFFFF); vb, ib = r.p(G + 0x18), r.p(G + 0x38)
    r.w(G + 0x58, '2I', n, n // 3); r.w(G + 0x60, 'H', n); r.w(G + 0x78, 'Q', ptr(old + v))
    r.w(vb + 0x10, 'Q', ptr(old + v)); r.w(vb + 0x18, 'I', n); r.w(vb + 0x20, 'Q', ptr(old + v)); r.w(ib + 8, 'I', n); r.w(ib + 0x10, 'Q', ptr(old + i))
    a, b = [min(p[q] for t in tris for p in t[0]) for q in range(3)], [max(p[q] for t in tris for p in t[0]) for q in range(3)]
    r.w(boxes + 32 * k, '8f', *a, 0, *b, 0)
r.w(model + 16, '2H', len(parts), len(parts))
mid = [(a + b) / 2 for a, b in zip(lo, hi)]
r.w(0x20, '4f', *mid, math.dist(mid, hi)); r.w(0x30, '3f', *lo); r.w(0x40, '3f', *hi)
r.save(src / 'brown_casinoclub_shell.ydr')

# ---------- What is solid: each box as twelve triangles, in the template's own triangle collision ----------
c = Rsc(TEMPLATE / 'brown_casinoclub_col.ybn')
kid = c.p(c.p(0x70) + 8)
verts, polys = [], []
for p, q in solid:
    o = len(verts); verts += [(x, y, z) for z in (p[2], q[2]) for x, y in ((p[0], p[1]), (q[0], p[1]), (q[0], q[1]), (p[0], q[1]))]
    for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)): polys += [[o + f[0], o + f[1], o + f[2]], [o + f[0], o + f[2], o + f[3]]]
assert len(verts) <= c.u(kid + 0xD0, 'I')[0] and len(polys) <= c.u(kid + 0xD4, 'I')[0]
a, b = [min(v[k] for v in verts) for k in range(3)], [max(v[k] for v in verts) for k in range(3)]
m = [(x + y) / 2 for x, y in zip(a, b)]; step = [(y - x) / 2 / 32767 for x, y in zip(a, b)]
c.w(kid + 0x90, '3f', *step); c.w(kid + 0xA0, '3f', *m); c.w(kid + 0xD0, '2I', len(verts), len(polys)); c.w(kid + 0x84, 'I', 0)
at_v, at_p, at_m = c.p(kid + 0xB0), c.p(kid + 0x88), c.p(kid + 0x118)
for i, v in enumerate(verts): c.w(at_v + 6 * i, '3h', *[round((x - y) / z) for x, y, z in zip(v, m, step)])
for i, t in enumerate(polys):
    e = hall.cross(hall.sub(verts[t[1]], verts[t[0]]), hall.sub(verts[t[2]], verts[t[0]])); size = struct.unpack('<I', struct.pack('<f', math.sqrt(sum(x * x for x in e)) / 2))[0] & ~7
    c.w(at_p + 16 * i, 'I3H3h', size, *t, -1, -1, -1); c.w(at_m + i, 'B', 0)
for o in (0, kid):
    c.w(o + 0x14, 'f', math.dist(m, b)); c.w(o + 0x20, '3f', *b); c.w(o + 0x30, '3f', *a); c.w(o + 0x40, '3f', *m); c.w(o + 0x50, '3f', *m)
c.w(c.p(0x70), 'Q', ptr(kid)); c.w(0xA0, '2H', 1, 1); box = c.p(0x88); c.w(box, '3f', *a); c.w(box + 16, '3f', *b)
c.save(src / 'brown_casinoclub_col.ybn')
for f in ('brown_casinoclub.ytyp', 'brown_casinoclub_milo_.ymap', 'bkr_biker_int03_txd.ytd', '_manifest.ymf'): shutil.copy(TEMPLATE / f, src / f)

# ---------- Converted by vicerpf ----------
lamps = [('main', p) for p in hall.LAMPS] + [('dome', p) for p in hall.DOME_LAMPS] + [('table', p) for p in hall.TABLE_LAMPS] + [('accent%d' % i, p) for i, p in enumerate(hall.ACCENTS)]
args = [x for _, p in lamps for x in ('--lamp=' + ','.join('%.3f' % q for q in world(p)),)]
done = OUT / 'work/map'
result = json.loads(run('gta5', 'addon-map', src, '--game', GAME, '--name', 'vccasino', '--at=%g,%g,%g' % AT, '--from=%.6f,%.6f,%.6f' % MILO, *args, '-o', done, '--json'))
print({k: result[k] for k in ('placed', 'pictures', 'collision', 'floor', 'refuse', 'low', 'high', 'lamps', 'left_out')})
json.dump({'parts': [(a, len(b)) for a, b in parts], 'result': result}, open(OUT / 'work/result.json', 'w'))

# ---------- Our own pictures ----------
v = done / 'own/rpf/pack/v/v.rpf'
run('extract', v, '-o', OUT / 'work/x', *EXE)
inner = {}
for p in (OUT / 'work/x').rglob('*.rpf'):
    if not p.is_file(): continue
    text = run('ls', p, *EXE)
    inner['models' if '.zdr' in text else 'types' if '.ztyp' in text else 'maps' if '.zmap' in text else 'solid'] = p
store = done / 'package/pack/core_restofworld/data/ttdb/props/ttdb_props.ttpf'
names = [p.stem for p in store.glob('*.png') if not p.stem.endswith('_n')]
hashes = {n: int(h, 16).to_bytes(8, 'little') for n, h in zip(names, run('hash', 'name64', *names).split())}
run('convert', inner['models'], '-o', OUT / 'work/models', *EXE)
picture = {}
for g in (OUT / 'work/models').rglob('*.zdr.glb'):
    b = g.read_bytes(); j = json.loads(b[20:20 + struct.unpack('<I', b[12:16])[0]])
    tris = sum(j['accessors'][q['indices']]['count'] // 3 for q in j['meshes'][0]['primitives'])  # the first is the near view, the second the same for far away
    raw = subprocess.run([str(VICERPF), 'cat', str(inner['models']) + '/' + g.name[:-4], *EXE], capture_output=True).stdout
    mine = [n for n, h in hashes.items() if h in raw]
    # which of our parts is it? the one with the same box
    at_ = [j['accessors'][q['attributes']['POSITION']] for m in j['meshes'] for q in m['primitives']]
    box = [min(a['min'][0] for a in at_), min(-a['max'][2] for a in at_), min(a['min'][1] for a in at_), max(a['max'][0] for a in at_), max(-a['min'][2] for a in at_), max(a['max'][1] for a in at_)]
    def off(k):
        ps = [p for t in parts[k][1] for p in t[0]]
        return sum(abs(x - y) for x, y in zip(box, [min(p[q] for p in ps) for q in range(3)] + [max(p[q] for p in ps) for q in range(3)]))
    k = min(range(len(parts)), key=off)
    assert off(k) < 0.1 and len(mine) == 1, (g.name, off(k), mine)
    whole = sum(math.hypot(*hall.cross(hall.sub(t[0][1], t[0][0]), hall.sub(t[0][2], t[0][0]))) > 1e-9 for t in parts[k][1])
    assert whole <= tris <= len(parts[k][1]), (parts[k][0], 'went in', whole, 'came out', tris)
    name = {'slots': 'furniture'}.get(parts[k][0], parts[k][0])
    assert picture.setdefault(mine[0], name) == name, 'two surfaces share the picture %s: %s %s' % (mine[0], picture, name)
print(picture)
assert set(picture.values()) == {{'slots': 'furniture'}.get(n, n) for n in surfaces}
for theirs, ours in picture.items(): shutil.copy(HERE / 'tex' / (ours + '.png'), store / (theirs + '.png'))

# ---------- The lights ----------
run('convert', inner['types'], '-o', OUT / 'work/types', *EXE); run('convert', inner['maps'], '-o', OUT / 'work/maps', *EXE)
types = next(p for p in (OUT / 'work/types').rglob('*.xml') if '_0x27922C43' in p.read_text(encoding='utf8'))
maps = next(p for p in (OUT / 'work/maps').rglob('*.xml') if p.name.split('.')[0] == types.name.split('.')[0])
x = types.read_text(encoding='utf8')
lamp = re.search(r'    <Item type="_0x82D6FC83">.*?\n    </Item>\n', x, re.S).group(0)
old64, old32 = re.search(r'<_0x8BFB6095 hex="1">(\w+)<', lamp).group(1), re.search(r'<name>(0x\w+)</name>', lamp).group(1)
KINDS = {  # colour, brightness, reach in metres, half angle of the cone
    'main': (WARM, 8500, 13, 80), 'dome': ((255, 224, 178), 15000, 17, 80),
    'table': ((255, 226, 185), 4200, 6, 62),
    'accent0': ((255, 70, 190), 1500, 8, 70), 'accent1': ((190, 80, 255), 1500, 8, 70), 'accent2': ((170, 90, 255), 1500, 8, 70), 'accent3': ((255, 170, 90), 6500, 10, 75)}
kinds = list(KINDS); ids = dict(zip(kinds, run('hash', 'name64', *('vccasino_lamp_' + k for k in kinds)).split())); ids32 = dict(zip(kinds, run('hash', 'joaat', *('vccasino_lamp_' + k for k in kinds)).split()))
le = lambda h: int(h, 16).to_bytes(8, 'little').hex()


def lit(item, kind):
    rgb, power, reach, cone = KINDS[kind]
    def light(m):
        t = m.group(0); far = float(re.search(r'<_0xCC6806E8>([^<]*)<', t).group(1))
        for tag in ('_0x8822FBCE', '_0x3A615DEA', '_0x5BDC13E3'):
            t = re.sub(r'(<%s n="3">\s*<Item>)\d+(</Item>\s*<Item>)\d+(</Item>\s*<Item>)\d+' % tag, lambda q: '%s%d%s%d%s%d' % (q.group(1), rgb[0], q.group(2), rgb[1], q.group(3), rgb[2]), t)
        if far > 3:
            t = re.sub(r'<intensity>[^<]*<', '<intensity>%d<' % power, t); t = re.sub(r'<_0xCC6806E8>[^<]*<', '<_0xCC6806E8>%g<' % reach, t); t = re.sub(r'<_0xF8D9E344>[^<]*<', '<_0xF8D9E344>%g<' % cone, t)
        return t
    parts_ = re.split(r'(?=<Item type="_0xF54B227B">)', item)
    out = parts_[0] + ''.join(light(re.match(r'.*', p, re.S)) for p in parts_[1:])
    out = out.replace(old64, le(ids[kind])).replace('<_0x66D9CB52>%s<' % old32, '<_0x66D9CB52>%s<' % ids32[kind]).replace('<name>%s<' % old32, '<name>%s<' % ids32[kind], 1)
    g = int(ids[kind], 16) ^ 0x5A5A5A5A5A5A5A5A
    out = re.sub(r'<guid>\d+</guid>\n      <ID hex="1">\w+</ID>', '<guid>%d</guid>\n      <ID hex="1">%s</ID>' % (g, g.to_bytes(8, 'little').hex()), out)
    return out if kind == 'main' else out.replace('<Item type="_0x82D6FC83">', '<Item type="_0x82D6FC83" new="1">', 1)


x = x.replace(lamp, ''.join(lit(lamp, k) for k in kinds)); x, n1 = re.subn(r'(<\w+ n=")1(">\n    <Item type="_0x82D6FC83")', r'\g<1>%d\2' % len(kinds), x, count=1); assert n1 == 1
m = maps.read_text(encoding='utf8'); seen = []


def hang(q):
    t = q.group(0); p = [float(z) for z in re.search(r'<position>([^<]*)<', t).group(1).split(',')]
    kind = min(lamps, key=lambda l: math.dist(world(l[1]), p))[0]; seen.append(kind)
    t = t.replace(old64, le(ids[kind])).replace('<_0xA023A02C>%s<' % old32, '<_0xA023A02C>%s<' % ids32[kind])
    return re.sub(r'<_0xBF74DFA7>[^<]*<', '<_0xBF74DFA7>90<', t)


m = re.sub(r'    <Item type="_0xCE501483">.*?\n    </Item>\n', hang, m, flags=re.S)
assert sorted(seen) == sorted(k for k, _ in lamps), seen
work = OUT / 'work/edit'
for f, p, t in ((types, inner['types'], x), (maps, inner['maps'], m)):
    q = work / 'v.rpf' / p.name; q.mkdir(parents=True); (q / f.name).write_text(t, encoding='utf8')
game = OUT / 'work/stage'; game.mkdir(); shutil.copy(v, game / 'v.rpf')
run('mod', 'pack', game, work, '-o', OUT / 'work/new', *EXE)
shutil.copy(OUT / 'work/new/v.rpf', v)
for d_ in ('own', 'package'): shutil.copytree(done / d_, OUT / d_)
info = json.loads((OUT / 'package/vicerpf-mod.json').read_text(encoding='utf8')); info['name'] = 'vccasino'  # vicerpf calls every map 'map'
(OUT / 'package/vicerpf-mod.json').write_text(json.dumps(info, indent=2), encoding='utf8')
from concurrent.futures import ThreadPoolExecutor
back = OUT / 'work/back'; own = OUT / 'own/rpf/pack/v/v.rpf'
with ThreadPoolExecutor(3) as pool:  # three checks that don't need each other
    jobs = [pool.submit(run, 'verify', own, '--data', '--deep', *EXE), pool.submit(run, 'mod', 'check', GAME, OUT / 'package', '--names', NAMES), pool.submit(subprocess.run, [str(VICERPF), 'convert', str(own), '-r', '-o', str(back), *EXE], capture_output=True)]
    print(jobs[0].result().splitlines()[-1]); print(jobs[1].result().splitlines()[-1]); jobs[2].result()  # it can't draw the outer collision list and says so
t = next(p for p in back.rglob(types.name)).read_text(encoding='utf8')
print(t.count('type="_0x82D6FC83"'), 'kinds of lamps;', {k: t.count('<intensity>%d<' % KINDS[k][1]) for k in kinds})

# ---------- Is the floor solid where people walk? ----------
g = next(back.rglob('*.zbn.glb')).read_bytes(); n_ = struct.unpack('<I', g[12:16])[0]; j = json.loads(g[20:20 + n_]); print('collision:', sum(j['accessors'][q['indices']]['count'] // 3 for w in j['meshes'] for q in w['primitives']), 'triangles of', len(polys))
