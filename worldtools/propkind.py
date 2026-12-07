"""propkind.py: new prop kinds in a track unit: an own model with box physics copied from a game prop, and their
instances. Used by the Blender add-on (blender/newlook_world.py) after the exporter has written the unit.

A prop kind (PropObject 0x217) imports: the model (data +4), the second (broken) model (+8), the physics GenesysObject
(+0xC, type RigidBody.ConvexHullVolume), sometimes an external object (+0x14) and the collision sound (+0x1C).
The physical shape is the box in the physics object (checked in game 2026-12-06: a wider box knocks a planter sooner);
the model is only drawn. A one-box physics object (0x210 bytes, imports at 0, 0x30, 0x60, 0x140):
  0x10 box centre (x, y, z), 0x20 half size; 0x70..0xAC a matrix whose 0xA0 row is the centre of mass;
  0xD0 box centre - centre of mass, 0xE0 half size; 0x180 box centre - centre of mass, 0x190 half size;
  0xFC, 0x100, 0x104 (restitution / friction?), 0x108 mass (kg); its own id inside (0x3C).
Details and the experiment: newprop/NOTES.md."""
import os, sys, json, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bndw, props

HERE = os.path.dirname(os.path.abspath(__file__))
ONE_BOX = [0x0, 0x30, 0x60, 0x140]


def u32(x):
    return x & 0xffffffff


def used_ids(hawaii, cache=os.path.join(HERE, 'newprop', 'used_ids.json')):
    """every resource id and the highest prop instance id over all track units (cached by file size and time)"""
    try:
        c = json.load(open(cache))
    except (OSError, ValueError):
        c = {}
    files = sorted(f for f in os.listdir(hawaii) if f.upper().startswith('TRK_UNIT') and f.upper().endswith('.BNDL'))
    out = {}
    for f in files:
        p = os.path.join(hawaii, f)
        st = os.stat(p)
        key = '%d_%d' % (st.st_size, int(st.st_mtime))
        e = c.get(f)
        if not e or e.get('key') != key:
            b = bndw.Bundle(p)
            mx = 0
            for r in b.res:
                if r.type == 0x218:
                    q = props.Props(r.data(0), r.impoff, r.nimp)
                    mx = max([mx] + [q.inst(i)['id'] for i in range(q.n)])
            e = dict(key=key, ids=[u32(r.id) for r in b.res], max_iid=mx)
        out[f] = e
    os.makedirs(os.path.dirname(cache), exist_ok=True)
    json.dump(out, open(cache, 'w'))
    ids = set()
    for e in out.values():
        ids.update(e['ids'])
    return ids, max(e['max_iid'] for e in out.values())


def phys_of(b, kind):
    po = b.find(kind)
    if po is None:
        return None
    for rid, off in po.imports():
        if (off & 0xffffff) == 0xC:
            return b.find(u32(rid))
    return None


def one_box(r):
    return r is not None and r.type == 0x15 and [i[1] & 0xffffff for i in r.imports()] == ONE_BOX


def kinds(b):
    """the unit's prop kinds: id -> (instances, half size, mass, one box?)"""
    pr = next(r for r in b.res if r.type == 0x218)
    n = {}
    for rid, off in pr.imports():
        n[u32(rid)] = n.get(u32(rid), 0) + 1
    out = {}
    for r in b.res:
        if r.type != 0x217:
            continue
        ph = phys_of(b, u32(r.id))
        if ph is None:
            continue
        d = ph.data(0)
        out[u32(r.id)] = dict(n=n.get(u32(r.id), 0), half=struct.unpack_from('<3f', d, 0x20),
                              mass=struct.unpack_from('<f', d, 0x108)[0], one_box=one_box(ph))
    return out


def make_kind(b, tpl_kind, model_id, kind_id, phys_id, bmin, bmax, mass=None):
    """a new prop kind kind_id like tpl_kind (its sound, behaviour numbers, mass), drawn with model_id, its physics
    a box from bmin to bmax (model space, game axes, metres)"""
    tpl = b.find(tpl_kind)
    tph = phys_of(b, tpl_kind)
    assert tpl is not None and tph is not None, 'template kind %08x or its physics not in the unit' % tpl_kind
    base = tph if one_box(tph) else next((phys_of(b, u32(r.id)) for r in b.res if r.type == 0x217
                                          and one_box(phys_of(b, u32(r.id)))), None)
    assert base is not None, 'no one-box physics in this unit to copy'
    td = tph.data(0)
    d = bytearray(base.data(0))
    for o in (0xFC, 0x100, 0x104, 0x108):
        d[o:o + 4] = td[o:o + 4]
    if mass:
        struct.pack_into('<f', d, 0x108, float(mass))
    c = [(bmin[k] + bmax[k]) / 2 for k in range(3)]
    h = [max((bmax[k] - bmin[k]) / 2, 0.05) for k in range(3)]
    t_cy, t_hy, t_my = (struct.unpack_from('<f', td, o)[0] for o in (0x14, 0x24, 0xA4))
    ratio = (t_cy - t_my) / t_hy if t_hy > 1e-3 else 0.0
    ratio = max(-0.9, min(0.9, ratio))
    com = [c[0], c[1] - ratio * h[1], c[2]]
    rel = [c[k] - com[k] for k in range(3)]
    struct.pack_into('<3f', d, 0x10, *c)
    for o in (0x20, 0xE0, 0x190):
        struct.pack_into('<3f', d, o, *h)
    struct.pack_into('<3f', d, 0xA0, *com)
    for o in (0xD0, 0x180):
        struct.pack_into('<3f', d, o, *rel)
    body = bytes(d[:base.impoff]).replace(struct.pack('<I', u32(base.id)), struct.pack('<I', phys_id))
    # the full 64-bit id: the high word (flags, 0x01000001 / 0x01000000 for Genesys objects) as the copied object's.
    # Imports match on all 64 bits: with a high word of 0 the kind's import found nothing and the game's load hung
    # (2026-12-07)
    phys64 = (base.id & 0xffffffff00000000) | phys_id
    b.add(base, phys64, body + bytes(d[base.impoff:]), base.impoff, base.nimp)
    pd = bytearray(tpl.data(0))
    for k in range(tpl.nimp):
        o = tpl.impoff + 16 * k
        rid, off = struct.unpack_from('<QI', pd, o)
        if (off & 0xffffff) in (4, 8):      # keep the high word (flags) of the import id
            struct.pack_into('<I', pd, o, model_id)
        elif (off & 0xffffff) == 0xC:
            struct.pack_into('<Q', pd, o, phys64)    # exactly the new object's entry id
    b.add(tpl, kind_id, bytes(pd), tpl.impoff, tpl.nimp)


def game_matrix(rows):
    """rows: right, up, forward (game axes), position -> the 16 floats of a prop instance (each row's w 1.0)"""
    out = []
    for r in rows:
        out += [float(r[0]), float(r[1]), float(r[2]), 1.0]
    return out


def add_instances(b, kind_id, matrices, first_iid):
    """instances of kind_id at matrices (16 floats each); ids first_iid, +1, ...; returns the last id used"""
    pr = next(r for r in b.res if r.type == 0x218)
    p = props.Props(pr.data(0), pr.impoff, pr.nimp)
    assert p.n > 0, 'the unit has no prop to copy the instance layout from'
    iid = first_iid
    for m in matrices:
        k = p.add(0, m, iid)
        at = p.arr + k * props.INST + 0x40
        p.imps = [(((rid >> 32) << 32) | kind_id if off == at else rid, off) for rid, off in p.imps]
        iid += 1
    data, io, ni = p.build()
    b.set_data(pr, 0, data, io, ni)
    return iid - 1
