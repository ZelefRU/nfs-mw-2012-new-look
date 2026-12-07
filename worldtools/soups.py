"""PolygonSoupList (0x60) reader for NFS MW 2012 PC track units (layout from DGIorio's exporter + checks here).
Header 0x30: min xyz w, max xyz w, u32 soup pointer array, u32 boxes, i32 count, i32 data size.
Boxes: groups of 4 soups, 0x70 bytes: minX[4] minY[4] minZ[4] maxX[4] maxY[4] maxZ[4] mask[4] (i32).
Soup: u32 polygons, u32 vertices, u16 size, i8[3] offset multiplier (x 500 m), u8 quads, u8 polys, u8 verts;
vertex u16[3] (x 500/0x8000 m + multiplier * 500); polygon 12 B: u16 tag0, u16 tag1, u8[4] corners (0xFF 4th = tri),
u8[4] edge cosines.
Usage: python soups.py BUNDLE [soup index ...]"""
import struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bndw

SC = 500 / 0x8000


def parse(d):
    mn = struct.unpack_from('<4f', d, 0); mx = struct.unpack_from('<4f', d, 16)
    pp, pb, n, size = struct.unpack_from('<IIii', d, 32)
    ptr = struct.unpack_from('<%dI' % n, d, pp)
    soups = []
    for i in range(n):
        g = pb + 0x70 * (i // 4) + 4 * (i % 4)
        box = [struct.unpack_from('<f', d, g + 16 * k)[0] for k in range(6)] + [struct.unpack_from('<i', d, g + 96)[0]]
        p = ptr[i]
        pol, ver, dsz = struct.unpack_from('<IIH', d, p)
        mul = struct.unpack_from('<3b', d, p + 10)
        nq, npol, nv = struct.unpack_from('<3B', d, p + 13)
        vs = [tuple(c * SC + mul[k] * 500 for k, c in enumerate(struct.unpack_from('<3H', d, ver + 6 * j))) for j in range(nv)]
        ps = []
        for j in range(npol):
            t0, t1 = struct.unpack_from('<HH', d, pol + 12 * j)
            idx = struct.unpack_from('<4B', d, pol + 12 * j + 4)
            ec = struct.unpack_from('<4B', d, pol + 12 * j + 8)
            ps.append((t0, t1, idx, ec))
        soups.append(dict(i=i, ptr=p, box=box, pol=pol, ver=ver, dsz=dsz, mul=mul, nq=nq, npol=npol, nv=nv, vs=vs, ps=ps))
    return dict(min=mn, max=mx, pp=pp, pb=pb, n=n, size=size, ptr=ptr, soups=soups)


def load(path):
    b = bndw.Bundle(path)
    r = next(r for r in b.res if r.type == 0x60)
    return r.data(0)


if __name__ == '__main__':
    d = load(sys.argv[1])
    L = parse(d)
    print('soups', L['n'], 'size', L['size'], 'len', len(d), 'pp', hex(L['pp']), 'boxes', hex(L['pb']), 'first soup', hex(L['ptr'][0]))
    for a in sys.argv[2:]:
        s = L['soups'][int(a)]
        print(s['i'], 'box', [round(x, 2) for x in s['box'][:6]], 'mask', hex(s['box'][6] & 0xffffffff), 'mul', s['mul'], 'q/p/v', s['nq'], s['npol'], s['nv'])
        for t0, t1, idx, ec in s['ps']:
            print('   %04x %04x' % (t0, t1), idx, ec)
