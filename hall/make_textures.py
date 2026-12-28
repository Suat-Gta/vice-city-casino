"""Draws every picture of the hall into hall/tex. python make_textures.py <folder with the furniture models>"""
import subprocess, sys
from pathlib import Path
sys.dont_write_bytecode = True
import hall

MODELS, HERE = Path(sys.argv[1]).resolve(), Path(__file__).resolve().parent
tex, parts = HERE / 'tex', HERE / 'tex/parts'
parts.mkdir(parents=True, exist_ok=True)
hall.build(MODELS)
for model, i, name in (('blackjack-table', 0, 'wood'), ('blackjack-table', 2, 'bj'), ('slot-machine', 1, 'topper'), ('slot-machine', 2, 'belly')):
    (parts / (name + '.jpg')).write_bytes(hall.Glb(str(MODELS / (model + '.glb'))).image(i)[1])
(parts / 'colours.txt').write_text('\n'.join('%d %d %d' % c for c in hall.shapes.COLOURS))
ps = ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File']
jobs = [subprocess.Popen(ps + [str(HERE.parent / 'props/make_picture.ps1'), str(parts), str(parts / 'colours.txt'), str(tex / (n + '.png')), n]) for n in ('furniture', 'tables', 'cards')]
jobs += [subprocess.Popen(ps + [str(HERE / 'surfaces.ps1'), str(tex), n]) for n in ('carpet', 'floor', 'wall', 'ceiling', 'gold', 'column', 'bar')]
if any(j.wait() for j in jobs) or subprocess.run(ps + [str(HERE / 'surfaces.ps1'), str(tex), 'medallion']).returncode:  # the largest by itself
    sys.exit('a picture could not be drawn')
print(len(list(tex.glob('*.png'))), 'pictures in', tex)
