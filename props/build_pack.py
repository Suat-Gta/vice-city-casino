"""Builds the casino props of GTA VI: 52 playing cards from your own copy of the game, and the furniture of shapes.py.
Writes nothing to the game.

    python build_pack.py <vicerpf.exe> <game folder> <names.txt> <template pack> <furniture models> <out folder>

The template pack is any pack made by `vicerpf gta5 addon-map` (own/rpf/pack/v/v.rpf): one of its small one-picture props
is copied and reshaped for each of ours. Result:
    <out>/own/rpf/pack/k/k.rpf    goes into the mods folder as rpf/pack/k/k.rpf
    <out>/package                 for `vicerpf mod install`: the picture, and the line that mounts the pack
"""
import re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'cards'))
from card_obj import card
import shapes
from glb import Glb

VICERPF, GAME, NAMES, TEMPLATE, MODELS, OUT = (Path(a).resolve() for a in sys.argv[1:7])
EXE = ['--exe', str(GAME / 'game_scarlett_master.exe')]
CARDS = ['casino_card_%s%02d' % (s, r) for s in 'shdc' for r in range(1, 14)]
PICTURE = 'casino_cards_d'
NAME = 'k'  # the pack's name: one letter, as the mount table holds it (not c or d, a drive; not v, the converted map's)
FURNITURE = 'casino_furniture_d'
OBJ = {c: card(i) for i, c in enumerate(CARDS)}
OBJ.update({k: o.text() for k, o in shapes.all_shapes(MODELS).items()})
PROPS = list(OBJ)
picture_of = lambda n: PICTURE if n in CARDS else FURNITURE
SHEET = 'levels.rpf/levels/americas/props/commercial/am_casino.rpf/prop_am_playing_cards_01b.zft'
SHEET_NAME = 'd7736a894f2dee4a'
work = OUT / 'work'


def run(*args, quiet=True, data=False):
    r = subprocess.run([str(VICERPF), *map(str, args)], capture_output=True)
    if r.returncode:
        sys.exit('vicerpf %s\n%s%s' % (' '.join(map(str, args)), r.stdout.decode(errors='replace')[-1500:], r.stderr.decode(errors='replace')[-1500:]))
    return r.stdout if data else r.stdout.decode(errors='replace')


def hashes(kind, names):
    lines = run('hash', kind, *names).split()
    assert len(lines) == len(names)
    return {n: int(h, 16) for n, h in zip(names, lines)}


if OUT.exists():
    shutil.rmtree(OUT)
work.mkdir(parents=True)

n64 = hashes('name64', PROPS + [PICTURE, FURNITURE])
joaat = hashes('joaat', PROPS + [PICTURE, FURNITURE, 'casino_cards', NAME, 'casino_mod_k_folder', 'casino_mod_k_archive', 'casino_mod_k_pack'])
guid = hashes('name64', ['guid_' + c for c in PROPS])
file64 = lambda n: '%016x' % n64[n]

# ---------- 1. The picture ----------
run('convert', GAME / SHEET, '-o', work / 'sheet', '--names', NAMES, *EXE)
glb = next((work / 'sheet').rglob('*.glb')).read_bytes()
import json, struct
size = struct.unpack('<I', glb[12:16])[0]
head, body = json.loads(glb[20:20 + size]), glb[28 + size:]
image = next(i for i in head['images'] if i['name'] == SHEET_NAME)
view = head['bufferViews'][image['bufferView']]
at = view.get('byteOffset', 0)
(work / 'sheet.png').write_bytes(body[at:at + view['byteLength']])
store = OUT / 'package/pack/core_restofworld/data/ttdb/props/ttdb_props.ttpf'
store.mkdir(parents=True)
subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(HERE.parent / 'cards/make_faces.ps1'), str(work / 'sheet.png'), str(store / (PICTURE + '.png'))], check=True)

own = work / 'pictures'
own.mkdir()
for f, i, n in (('blackjack-table', 0, 'wood'), ('blackjack-table', 2, 'bj'), ('slot-machine', 1, 'topper'), ('slot-machine', 2, 'belly')):
    (own / (n + '.jpg')).write_bytes(Glb(str(MODELS / (f + '.glb'))).image(i)[1])
(own / 'colours.txt').write_text('\n'.join('%d %d %d' % c for c in shapes.COLOURS))
subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(HERE / 'make_picture.ps1'), str(own), str(own / 'colours.txt'), str(store / (FURNITURE + '.png'))], check=True)

# ---------- 2. The models ----------
run('extract', TEMPLATE, '-o', work / 'template', *EXE)
parts = {}
for p in (q for q in (work / 'template').rglob('*.rpf') if q.is_file()):
    listing = run('ls', p, *EXE)
    parts['props' if '.zdr' in listing else 'types' if '.ztyp' in listing else p.name] = (p, listing)
props, listing = parts['props']
run('convert', props, '-o', work / 'donors', *EXE)
prefix = json.loads((TEMPLATE.parents[4] / 'package/vicerpf-mod.json').read_text())['files']
# (vr_flat_n, the flat surface every template prop uses, comes with the tool and is taken along)
pictures = [n for n in (re.search(r'([^/]+)\.png$', f).group(1) for f in prefix if f.endswith('.png')) if not n.endswith('_n')]
old64, old32 = hashes('name64', pictures), hashes('joaat', pictures)
(work / 'try.obj').write_text(OBJ[CARDS[0]])


def donor(g):
    """How many triangles this template prop can carry, and its bytes without its own picture's name."""
    b = g.read_bytes()
    j = json.loads(b[20:20 + struct.unpack('<I', b[12:16])[0]])
    if sum(len(m['primitives']) for m in j['meshes']) != 1 or j['accessors'][j['meshes'][0]['primitives'][0]['indices']]['count'] < 48:
        return None  # more than one part, or too small to try
    r = subprocess.run([str(VICERPF), 'fit', str(g), str(work / 'try.obj'), '-o', str(work / ('try_' + g.name))], capture_output=True, text=True)
    if r.returncode:
        return None
    out = r.stdout + r.stderr
    raw = run('cat', '--loose', str(props) + '/' + g.name[:-4], *EXE, data=True)
    # the picture's name stands in the model as joaat, and 16 bytes further as name64
    used = [p for p in pictures if raw.count(old64[p].to_bytes(8, 'little')) == 1 and raw.count(old32[p].to_bytes(4, 'little')) == 1]
    if len(used) != 1:
        return None
    return int(re.search(r'of (\d+) the donor', out).group(1)), g.name[:-4], raw, used[0]


pool = ThreadPoolExecutor(6)
donors = sorted((d for d in pool.map(donor, (work / 'donors').rglob('*.zdr.glb')) if d), key=lambda d: d[0])
new = work / 'models'
new.mkdir()
for n in PROPS:
    need = OBJ[n].count('\nf ')
    room, name, raw, old = next(d for d in donors if d[0] >= need)
    pic = picture_of(n)
    raw = raw.replace(old64[old].to_bytes(8, 'little'), n64[pic].to_bytes(8, 'little')).replace(old32[old].to_bytes(4, 'little'), joaat[pic].to_bytes(4, 'little'))
    (new / (n + '.zdr')).write_bytes(raw)
stage = work / 'stage'
stage.mkdir()
run('repack', props, new, '--only', '--like', donors[0][1], '-o', stage / 'casino_props.rpf', *EXE)
run('convert', stage / 'casino_props.rpf', '-o', work / 'flat', *EXE)
edit = work / 'edit'
(edit / 'casino_props.rpf').mkdir(parents=True)


def shape(n):
    obj = work / (n + '.obj')
    obj.write_text(OBJ[n])
    name = file64(n) + '.zdr.glb'
    run('fit', work / 'flat/casino_props.rpf' / name, obj, '-o', edit / 'casino_props.rpf' / name)


list(pool.map(shape, PROPS))

# ---------- 3. The type list: how the game knows the props ----------
cvar = 'pack/core_restofworld/core_restofworld.rpf/levels/americas/props/cvar'
run('extract', GAME / 'pack/core_restofworld/core_restofworld.rpf', '-p', '*am_cvar_metadata.rpf', '-o', work / 'cvar', '--names', NAMES, *EXE)
like = next(q for q in (work / 'cvar').rglob('am_cvar_metadata.rpf') if q.is_file())
types, listing = parts['types']
run('convert', types, '-o', work / 'types', *EXE)
source = max((work / 'types').rglob('*.ztyp.xml'), key=lambda p: p.read_text(encoding='utf8').count('type="_0x82D6FC83"'))
entry = run('cat', '--loose', str(types) + '/' + source.name[:-4], *EXE, data=True)
new = work / 'typefile'
new.mkdir()
(new / 'casino_props.ztyp').write_bytes(entry)
run('repack', like, new, '--only', '--like', 'am_cvar.ztyp', '-o', stage / 'casino_props_metadata.rpf', '--names', NAMES, *EXE)
xml = source.read_text(encoding='utf8')
items = re.findall(r'    <Item type="_0x82D6FC83">.*?\n    </Item>\n', xml, re.S)
start, end = xml.index(items[0]), xml.index(items[-1]) + len(items[-1])


def put(item, tag, value):
    out, n = re.subn(r'(<%s(?: hex="1")?>)[^<]*(</%s>)' % (tag, tag), lambda m: m.group(1) + value + m.group(2), item)
    assert n == 1, (tag, n)
    return out


def box(n):  # in the game's axes: x right, y ahead, z up
    v = [tuple(map(float, l.split()[1:])) for l in OBJ[n].splitlines() if l.startswith('v ')]
    v = [(x, -z, y) for x, y, z in v]
    lo, hi = ([f(p[i] for p in v) for i in range(3)] for f in (min, max))
    mid = [(a + b) / 2 for a, b in zip(lo, hi)]
    return lo, hi, mid, max(sum((p[i] - mid[i]) ** 2 for i in range(3)) ** 0.5 for p in v)


three = lambda v: '%.6f, %.6f, %.6f' % tuple(v)


def archetype(c, fresh):
    lo, hi, mid, radius = box(c)
    a, le = items[0], n64[c].to_bytes(8, 'little').hex()
    for tag in ('_0x8BFB6095', '_0x3594390A', '_0x99D56B7B'):
        a = put(a, tag, le)
    for tag in ('_0x66D9CB52', 'name', '_0xD3C717FC', '_0x9A77C7C5'):
        a = put(a, tag, '0x%08X' % joaat[c])
    a = put(a, 'guid', str(guid['guid_' + c]))
    a = put(a, 'ID', guid['guid_' + c].to_bytes(8, 'little').hex())
    a = put(a, '_0xBF74DFA7', '40' if c in CARDS else '80')    # seen from this far, in metres
    a = put(a, '_0xAD5D5B4C', '10')
    a = put(a, '_0xD9EF8236', three(lo))
    a = put(a, '_0xE78AA618', three(hi))
    a = put(a, '_0xD61872FF', three(mid))
    a = put(a, '_0x82E8C5DE', '%.6f' % radius)
    for tag in ('_0xC067A638', 'flags'):  # as the game's own simple props have it
        a = put(a, tag, '16777216')
    return a.replace('<Item type="_0x82D6FC83">', '<Item type="_0x82D6FC83" new="1">', 1) if fresh else a


xml = xml[:start] + ''.join(archetype(c, i >= len(items)) for i, c in enumerate(PROPS)) + xml[end:]
xml, n = re.subn(r'(<\w+ n=")\d+(">\n    <Item type="_0x82D6FC83")', r'\g<1>%d\2' % len(PROPS), xml, count=1)
assert n == 1
entry_name = re.search(r'([0-9a-f]{16}|casino_props)\.ztyp', run('ls', stage / 'casino_props_metadata.rpf', *EXE)).group(0)
(edit / 'casino_props_metadata.rpf').mkdir()
(edit / 'casino_props_metadata.rpf' / (entry_name + '.xml')).write_text(xml, encoding='utf8')
run('mod', 'pack', stage, edit, '-o', work / 'done', *EXE)

# ---------- 4. The pack ----------
pack = work / 'pack'
(pack / 'data').mkdir(parents=True)
(pack / 'changesets').mkdir()
for a in ('casino_props.rpf', 'casino_props_metadata.rpf'):
    shutil.copy(work / 'done' / a, pack / 'data' / a)
loose = {}
for p in (work / 'template').rglob('*.xml'):
    t = p.read_text(encoding='utf-8-sig')
    loose['setup' if '<SSetupData>' in t else 'content' if 'ContentDef>' in t and 'includedChangesets' in t else re.search(r'<id>(\w+)</id>', t).group(1)] = t
write = lambda p, t: p.write_text(t, encoding='utf-8-sig', newline='\r\n')
write(pack / 'setup2.xml', loose['setup'].replace('>v<', '>k<').replace('v_props', 'k_props').replace('v_map', 'k_types'))
write(pack / 'content.xml', loose['content'].replace('v_props', 'k_props').replace('v_map', 'k_types'))
one = loose['v_props']
props_file = re.search(r'\$\(target\)/data/\w+\.rpf', one).group(0)
write(pack / 'changesets/ccs_k_props.meta', one.replace('v_props', 'k_props').replace(props_file, '$(target)/data/casino_props.rpf'))
write(pack / 'changesets/ccs_k_types.meta', one.replace('v_props', 'k_types').replace(props_file, '$(target)/data/casino_props_metadata.rpf'))
own = OUT / 'own/rpf/pack/k'
own.mkdir(parents=True)
run('repack', TEMPLATE, pack, '--only', '-o', own / 'k.rpf', *EXE)

# ---------- 5. The line in the mount table ----------
patch = (TEMPLATE.parents[4] / 'package/appdata0.rpf/install.dat.patch.json').read_text()
keys = re.findall(r'<Item>(0x[0-9A-F]{8})</Item>', patch.split('"replace"')[1])[1:]
for old, name in zip(keys, ('casino_mod_k_folder', 'casino_mod_k_archive', 'casino_mod_k_pack')):
    patch = patch.replace(old, '0x%08X' % joaat[name])
text = lambda s: (s.encode() + b'\0' * (15 - len(s)) + bytes([0x80 + len(s)])).hex()
for s in ('%s_GC:/', '%%ROOT%%/pack/%s/', '%s:/', '%s_GC:/%s.rpf'):
    old, now = (s % ((x,) * (s.count('%s'))) for x in 'vk')
    assert text(old) in patch, old
    patch = patch.replace(text(old), text(now))
v32 = hashes('joaat', ['v'])['v']
assert '0x%08X' % v32 in patch
patch = patch.replace('0x%08X' % v32, '0x%08X' % joaat[NAME])
(OUT / 'package/appdata0.rpf').mkdir(parents=True)
(OUT / 'package/appdata0.rpf/install.dat.patch.json').write_text(patch)
extra = []
for f in prefix:
    if f.endswith('_n.png'):
        (OUT / 'package' / f).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(TEMPLATE.parents[4] / 'package' / f, OUT / 'package' / f)
        extra.append(f)
manifest = json.loads((TEMPLATE.parents[4] / 'package/vicerpf-mod.json').read_text())
manifest.update(name='casino_props', description='Playing cards and casino furniture as props, for the Casino mod', files=['appdata0.rpf/install.dat.patch.json', *('pack/core_restofworld/data/ttdb/props/ttdb_props.ttpf/%s.png' % n for n in (PICTURE, FURNITURE))] + extra)
(OUT / 'package/vicerpf-mod.json').write_text(json.dumps(manifest, indent=2))

# ---------- 6. Read it all back ----------
print(run('verify', own / 'k.rpf', '--data', '--deep', *EXE).strip())
back = work / 'back'
run('convert', own / 'k.rpf', '-r', '-o', back, *EXE)
models, xmls = list(back.rglob('*.zdr.glb')), [p for p in back.rglob('*.ztyp.xml')]
known = set(re.findall(r'<_0x8BFB6095 hex="1">([0-9a-f]{16})<', xmls[0].read_text(encoding='utf8')))
assert len(models) == len(known) == len(PROPS), (len(models), len(known))
assert {p.name[:16] for p in models} == {file64(c) for c in PROPS} == {bytes.fromhex(k)[::-1].hex() for k in known}
for p in models:  # is each one the size it should be?
    n = next(c for c in PROPS if file64(c) == p.name[:16])
    b = p.read_bytes()
    j = json.loads(b[20:20 + struct.unpack('<I', b[12:16])[0]])
    at = [j['accessors'][q['attributes']['POSITION']] for m in j['meshes'] for q in m['primitives']]
    lo, hi, _, _ = box(n)
    for i, (x, sign) in enumerate(((0, 1), (2, -1), (1, 1))):
        ends = sorted((sign * min(a['min'][x] for a in at), sign * max(a['max'][x] for a in at)))
        assert abs(ends[0] - lo[i]) < 0.002 and abs(ends[1] - hi[i]) < 0.002, (n, i, ends, lo[i], hi[i])
print(len(PROPS), 'models, each the right size and with its entry in the type list')
print(run('mod', 'check', GAME, OUT / 'package', '--names', NAMES).strip()[-900:])
