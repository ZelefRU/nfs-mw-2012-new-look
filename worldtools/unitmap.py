"""unitmap.py: a top-down map of the track units (HAWAII/TRK_UNITnnn.BNDL) from their collision (PolygonSoupList).
Each unit gets its own colour; roads (collision flag ROAD) are darker; unit borders black; numbers at the centres.
Also writes unitmap.csv: unit, centre x/z, bounds, ground area, road share, collision faces.
Map axes (turned 90 deg clockwise from the Blender top view): game x down, game z to the left.
unitmap_ids.npz: the unit number of every map pixel (for the Blender add-on's "Pick on map").
Usage: python unitmap.py [metres per pixel, default 2]   -> worldtools/unitmap/unitmap.png, .csv, _ids.npz"""
import os, sys, glob, re, colorsys, csv
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import soups

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.normpath(os.path.join(HERE, '..', '..'))
MPP = float(sys.argv[1]) if len(sys.argv) > 1 else 2.0
OUT = os.path.join(HERE, 'unitmap')
os.makedirs(OUT, exist_ok=True)

units = []
for p in sorted(glob.glob(os.path.join(GAME, 'HAWAII', 'TRK_UNIT*.BNDL'))):
    m = re.match(r'TRK_UNIT(\d+)\.BNDL$', os.path.basename(p), re.I)
    if not m:
        continue
    try:
        L = soups.parse(soups.load(p))
    except StopIteration:
        print('no collision:', p); continue
    tris, roads = [], []
    for s in L['soups']:
        vs = np.array(s['vs'])
        for t0, t1, idx, ec in s['ps']:
            ids = [i for i in idx if i != 0xFF] if idx[3] == 0xFF else list(idx)
            if len(ids) < 3:
                continue
            q = vs[ids]
            n = np.cross(q[1] - q[0], q[2] - q[0])
            ln = np.linalg.norm(n)
            if ln == 0 or abs(n[1]) / ln < 0.5:     # walls, kerb sides: not ground
                continue
            poly = q[:, [0, 2]]
            tris.append(poly)
            roads.append(bool(t0 & 0x2))
    units.append(dict(n=int(m.group(1)), tris=tris, roads=roads, faces=sum(s['npol'] for s in L['soups'])))
    print('unit', m.group(1), len(tris), 'ground faces')

allp = np.concatenate([np.concatenate(u['tris']) for u in units if u['tris']])
x0, z0 = allp.min(0) - 50
x1, z1 = allp.max(0) + 50
W, H = int((x1 - x0) / MPP) + 1, int((z1 - z0) / MPP) + 1
print('world x %.0f..%.0f z %.0f..%.0f -> %dx%d px' % (x0, x1, z0, z1, W, H))

lab = Image.new('I', (W, H), 0)
road = Image.new('L', (W, H), 0)
dl, dr = ImageDraw.Draw(lab), ImageDraw.Draw(road)
for k, u in enumerate(units, 1):
    for poly, rd in zip(u['tris'], u['roads']):
        pts = [((px - x0) / MPP, (pz - z0) / MPP) for px, pz in poly]
        dl.polygon(pts, fill=k)
        if rd:
            dr.polygon(pts, fill=255)
lab = np.array(lab, np.int32)
road = np.array(road) > 0

# colours: golden-ratio hues, shuffled so neighbours differ
rng = np.random.default_rng(7)
order = rng.permutation(len(units))
pal = np.zeros((len(units) + 1, 3), np.float32)
pal[0] = (0.12, 0.12, 0.14)
for k in range(len(units)):
    h = (order[k] * 0.618034) % 1.0
    pal[k + 1] = colorsys.hsv_to_rgb(h, 0.45, 0.85)
img = pal[lab]
img[road & (lab > 0)] *= 0.55
edge = np.zeros_like(lab, bool)
edge[1:, :] |= lab[1:, :] != lab[:-1, :]
edge[:, 1:] |= lab[:, 1:] != lab[:, :-1]
img[edge & (lab > 0)] = 0
# turned 90 degrees clockwise: screen right = -z, screen down = +x; original pixel (X col, Z row) -> (H-1-Z, X)
def scr(X, Z):
    return H - 1 - Z, X
im = Image.fromarray((np.rot90(img, k=-1) * 255).astype(np.uint8))
d = ImageDraw.Draw(im)

# 500 m grid with coordinates
try:
    font = ImageFont.truetype('arialbd.ttf', max(12, int(40 / MPP)))
    small = ImageFont.truetype('arial.ttf', max(10, int(24 / MPP)))
except OSError:
    font = small = ImageFont.load_default()
for gx in range(int(np.ceil(x0 / 500)) * 500, int(x1), 500):
    Y = (gx - x0) / MPP
    d.line([(0, Y), (H, Y)], fill=(70, 70, 80), width=1)
    d.text((3, Y + 3), 'x %d' % gx, fill=(200, 200, 210), font=small)
for gz in range(int(np.ceil(z0 / 500)) * 500, int(z1), 500):
    X = H - 1 - (gz - z0) / MPP
    d.line([(X, 0), (X, W)], fill=(70, 70, 80), width=1)
    d.text((X + 3, 3), 'z %d' % gz, fill=(200, 200, 210), font=small)

rows = []
for k, u in enumerate(units, 1):
    ys, xs = np.nonzero(lab == k)
    if not len(xs):
        continue
    cx, cz = xs.mean(), ys.mean()
    # put the number on a pixel of the unit nearest its centre
    j = np.argmin((xs - cx) ** 2 + (ys - cz) ** 2)
    tx, ty = xs[j], ys[j]
    t = str(u['n'])
    d.text(scr(tx, ty), t, fill=(255, 255, 255), font=font, anchor='mm', stroke_width=3, stroke_fill=(0, 0, 0))
    area = len(xs) * MPP * MPP
    rows.append(dict(unit=u['n'], centre_x=round(x0 + cx * MPP), centre_z=round(z0 + cz * MPP),
                     min_x=round(x0 + xs.min() * MPP), max_x=round(x0 + xs.max() * MPP),
                     min_z=round(z0 + ys.min() * MPP), max_z=round(z0 + ys.max() * MPP),
                     ground_km2=round(area / 1e6, 3), road_share=round(float(road[ys, xs].mean()), 2),
                     collision_faces=u['faces']))
im.save(os.path.join(OUT, 'unitmap.png'))
# unit number per pixel for the Blender add-on's map picker (0 = none)
nums = np.array([0] + [u['n'] for u in units], np.uint16)
np.savez_compressed(os.path.join(OUT, 'unitmap_ids.npz'), ids=np.rot90(nums[lab], k=-1), x0=x0, z0=z0, mpp=MPP, rot=1)
with open(os.path.join(OUT, 'unitmap.csv'), 'w', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
    w.writeheader()
    w.writerows(sorted(rows, key=lambda r: r['unit']))
print('written', os.path.join(OUT, 'unitmap.png'), len(rows), 'units')
