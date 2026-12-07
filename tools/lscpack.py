"""lscpack.py - the ready-made lamp shadow pack for players (2.2.0-dev.512).

Reads scripts/NewLook_bake_lamps.txt (written by the game with the lamp map: every lamp's place, shadow file hash,
fitting) and scripts/NewLook_lampshadows/*.lsm, keeps for each lit lamp only the faces made for the given settings
(flags = LscFlags, the far plane), and writes a zip whose NewLook_lampshadows/ goes into the game's scripts folder.

    python tools/lscpack.py [--scripts DIR] [--out FILE] [--flags 17] [--far auto] [--report-only]

--far auto: the far plane of most of the newest valid faces. --report-only: coverage only, no zip.
Players need the same lamp map (NewLook_lamps.txt + groups) and default lamp-shadow settings ("small objects" on,
cut-outs off), else their game draws the faces itself as before.
"""
import argparse, os, struct, sys, zipfile, collections, time

HEAD = struct.Struct('<4s3i8f')   # magic, ver, res, face, tan, pos[3], far, near, dist, flags


def read_head(path):
    with open(path, 'rb') as f:
        b = f.read(HEAD.size)
    if len(b) < HEAD.size:
        return None
    m, ver, res, face, tan, px, py, pz, far, near, dist, flags = HEAD.unpack(b)
    if m != b'NLSM' or ver != 2:
        return None
    return dict(face=face, pos=(px, py, pz), far=far, near=near, flags=flags, mtime=os.path.getmtime(path))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument('--scripts', default=os.path.normpath(os.path.join(here, '..', '..', 'scripts')))
    ap.add_argument('--out', default=None)
    ap.add_argument('--flags', type=float, default=17.0)
    ap.add_argument('--far', default='auto')
    ap.add_argument('--report-only', action='store_true')
    a = ap.parse_args()
    lamps_txt = os.path.join(a.scripts, 'NewLook_bake_lamps.txt')
    shdir = os.path.join(a.scripts, 'NewLook_lampshadows')
    lamps = []
    for line in open(lamps_txt, encoding='utf-8', errors='replace'):
        if line.startswith('#'):
            continue
        p = line.split()
        if len(p) < 18:
            continue
        lamps.append(dict(i=int(p[0]), pos=(float(p[1]), float(p[2]), float(p[3])), on=int(p[14]), h=p[16], near=float(p[17])))
    heads = {}
    for f in os.listdir(shdir):
        if f.endswith('.lsm'):
            h = read_head(os.path.join(shdir, f))
            if h:
                heads[f] = h
    far = None
    if a.far == 'auto':
        c = collections.Counter()
        newest = sorted((h for h in heads.values() if h['flags'] == a.flags), key=lambda h: -h['mtime'])[:5000]
        for h in newest:
            c[round(h['far'], 3)] += 1
        far = c.most_common(1)[0][0] if c else None
    else:
        far = float(a.far)
    print(f'lamps {len(lamps)}, face files {len(heads)}, flags {a.flags:.0f}, far {far}')
    keep, full, some, none = [], 0, 0, 0
    missing = []
    for L in lamps:
        if not L['on']:
            continue
        got = []
        for face in range(6):
            name = f"{L['h']}_{face}.lsm"
            h = heads.get(name)
            if not h:
                continue
            ok = (h['face'] == face and all(abs(h['pos'][j] - L['pos'][j]) < 0.02 for j in range(3)) and
                  abs(h['near'] - L['near']) < 1e-3 and h['flags'] == a.flags and far is not None and abs(h['far'] - far) < 1e-3)
            if ok:
                got.append(name)
        if len(got) == 6:
            full += 1
        elif got:
            some += 1
        else:
            none += 1
        if len(got) < 6:
            missing.append(L)
        keep += got
    lit = full + some + none
    size = sum(os.path.getsize(os.path.join(shdir, n)) for n in keep)
    print(f'lit lamps {lit}: all 6 faces {full}, some {some}, none {none}; faces kept {len(keep)} ({size / 2**20:.0f} MB raw)')
    rep = os.path.join(a.scripts, 'NewLook_lampshadows_missing.txt')
    with open(rep, 'w') as f:
        f.write('# lamps lit at night without all 6 faces: index (1-based) x y z\n')
        for L in missing:
            f.write(f"{L['i'] + 1} {L['pos'][0]:.1f} {L['pos'][1]:.1f} {L['pos'][2]:.1f}\n")
    print(f'missing list: {rep}')
    if a.report_only:
        return
    out = a.out or os.path.join(a.scripts, '..', '_NFSLight', 'publish', 'lampshadows', f'NewLook_lampshadows_{time.strftime("%Y%m%d")}.zip')
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.writestr('NewLook_lampshadows/README.txt',
                   f'NewLook lamp shadow pack: {len(keep)} faces of {full + some} lamps, far {far}, flags {a.flags:.0f}.\n'
                   'Put the NewLook_lampshadows folder into the game\'s scripts folder (next to NewLook.asi).\n')
        for k, n in enumerate(keep):
            z.write(os.path.join(shdir, n), 'NewLook_lampshadows/' + n)
            if k % 5000 == 0:
                print(f'  {k} / {len(keep)}', flush=True)
    print(f'wrote {out} ({os.path.getsize(out) / 2**20:.0f} MB)')


if __name__ == '__main__':
    main()
