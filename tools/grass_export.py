# NewLook grass clumps: cards from the baked atlas (tools/grass_bake.py) -> grass.bin, grass_c.dds, grass_n.dds,
# plus a test field render (field.png).
# Run: blender -b --factory-startup --python tools/grass_export.py -- <build dir> [--no-dds] [--no-field]
#
# grass.bin (little endian):
#   char[4] 'NLGR'; u32 version 1; u32 nPatch; u32 nVert; u32 nIdx
#   nPatch x { u32 firstVert, nVert, firstIdx, nIdx; f32 width_m, height_m; u32 kind (0 grass, 1 flowers, 2 bush); u32 0 }
#   nVert x { f32 pos[3] (x right, y up, z forward; base at y 0); f32 uv[2]; f32 cardRight[2] (x, z); f32 bend (0 root .. 1 top) }
#   nIdx x u16 (triangles)
# DDS: BC3 (DXT5), full mip chain; grass_c: sRGB albedo + alpha (coverage kept per mip), grass_n: card normal rgb + AO a.
import bpy, sys, os, math, json, struct, random
import numpy as np

argv = sys.argv[sys.argv.index('--') + 1:]
OUT = os.path.abspath(argv[0])
L = json.load(open(os.path.join(OUT, 'layout.json')))
AW, AH = L['atlas']


def load_png(fn):
    im = bpy.data.images.load(os.path.join(OUT, fn))
    im.colorspace_settings.name = 'Non-Color'
    a = np.array(im.pixels[:], np.float32).reshape(AH, AW, 4)[::-1].copy()  # top-down
    bpy.data.images.remove(im)
    return a


C = load_png('atlas_c.png')
N = load_png('atlas_n.png')
KIND = {'grass_short': 0, 'grass_mid': 0, 'grass_tall': 0, 'weedy': 1, 'bush': 2}

# ---- cards: one quad per baked view, trimmed to the cell's alpha bounds
verts, idx, patches = [], [], []
for p in L['patches']:
    W, H = p['width_m'], p['height_m']
    v0, i0 = len(verts), len(idx)
    for c in p['cells']:
        a = C[c['y']:c['y'] + c['h'], c['x']:c['x'] + c['w'], 3] > 0.5
        ys, xs = np.nonzero(a)
        if len(xs) == 0:
            continue
        pad = 2
        x0, x1 = max(xs.min() - pad, 0), min(xs.max() + 1 + pad, c['w'])
        y1 = c['h']  # base: always to the cell's bottom
        y0 = max(ys.min() - pad, 0)
        th = c['angle']
        rx, rz = math.cos(th), math.sin(th)  # card's right in the game's x, z (Blender x, y)
        b = len(verts)
        for (px, py) in ((x0, y1), (x1, y1), (x1, y0), (x0, y0)):
            u = (c['x'] + px) / AW
            v = (c['y'] + py) / AH
            s = (px / c['w'] - 0.5) * W
            h = (1 - py / c['h']) * H
            verts.append((s * rx, h, s * rz, u, v, rx, rz, h / H))
        idx += [b, b + 1, b + 2, b, b + 2, b + 3]
    patches.append((v0, len(verts) - v0, i0, len(idx) - i0, W, H, KIND.get(p['name'], 0)))
with open(os.path.join(OUT, 'grass.bin'), 'wb') as f:
    f.write(b'NLGR' + struct.pack('<4I', 1, len(patches), len(verts), len(idx)))
    for pt in patches:
        f.write(struct.pack('<4I2f2I', pt[0], pt[1], pt[2], pt[3], pt[4], pt[5], pt[6], 0))
    for v in verts:
        f.write(struct.pack('<8f', *v))
    f.write(struct.pack('<%dH' % len(idx), *idx))
print('BIN', len(patches), 'patches', len(verts), 'verts', len(idx) // 3, 'tris')


# ---- DDS BC3 with mips
def mips(img, coverage_alpha):
    out = [img]
    cov0 = (img[..., 3] > 0.5).mean() if coverage_alpha else None
    while out[-1].shape[0] > 1 or out[-1].shape[1] > 1:
        a = out[-1]
        h, w = max(a.shape[0] // 2, 1), max(a.shape[1] // 2, 1)
        b = a[:h * 2, :w * 2].reshape(h, 2 if a.shape[0] > 1 else 1, w, 2 if a.shape[1] > 1 else 1, 4).mean((1, 3))
        if coverage_alpha:  # keep the share of texels over the clip (0.5) as at level 0: thin blades don't fade away
            lo, hi = 0.0, 8.0
            for _ in range(20):
                m = (lo + hi) / 2
                if (np.clip(b[..., 3] * m, 0, 1) > 0.5).mean() < cov0:
                    lo = m
                else:
                    hi = m
            b[..., 3] = np.clip(b[..., 3] * hi, 0, 1)
        out.append(b)
    return out


def bc3(img):
    h, w = img.shape[:2]
    H4, W4 = (h + 3) // 4, (w + 3) // 4
    p = np.zeros((H4 * 4, W4 * 4, 4), np.float32)
    p[:h, :w] = img
    if h < 4 or w < 4:
        p[:, :] = np.resize(img, p.shape) if img.size else 0
    blk = p.reshape(H4, 4, W4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4)
    # alpha: 8-value mode, a0 > a1
    al = blk[..., 3]
    a0 = np.clip(np.round(al.max(1) * 255), 0, 255).astype(np.int32)
    a1 = np.clip(np.round(al.min(1) * 255), 0, 255).astype(np.int32)
    same = a0 == a1
    a0 = np.where(same & (a0 < 255), a0 + 1, a0)
    a1 = np.where(same & (a0 == a1), a1 - 1, a1)
    a1 = np.maximum(a1, 0)
    t = (al * 255 - a1[:, None]) / np.maximum(a0 - a1, 1)[:, None]
    q = np.clip(np.round(t * 7), 0, 7).astype(np.int64)  # 0 -> a1, 7 -> a0
    code = np.select([q == 7, q == 0], [0, 1], 8 - q)     # codes: 0 a0, 1 a1, 2..7 = (6a0+1a1)/7 .. (1a0+6a1)/7
    bits = np.zeros(len(blk), np.uint64)
    for i in range(16):
        bits |= code[:, i].astype(np.uint64) << np.uint64(3 * i)
    # colour: endpoints from the block's extent along its main axis (fast), 4-colour mode
    rgb = blk[..., :3]
    mean = rgb.mean(1, keepdims=True)
    d = rgb - mean
    cov = np.einsum('bni,bnj->bij', d, d)
    ax = np.ones((len(blk), 3), np.float32)
    for _ in range(6):
        ax = np.einsum('bij,bj->bi', cov, ax)
        ax /= np.maximum(np.linalg.norm(ax, axis=1, keepdims=True), 1e-8)
    pr = np.einsum('bni,bi->bn', d, ax)
    c0 = mean[:, 0] + ax * pr.max(1, keepdims=True)
    c1 = mean[:, 0] + ax * pr.min(1, keepdims=True)

    def to565(c):
        c = np.clip(c, 0, 1)
        return (np.round(c[:, 0] * 31).astype(np.int32) << 11) | (np.round(c[:, 1] * 63).astype(np.int32) << 5) | np.round(c[:, 2] * 31).astype(np.int32)

    def from565(v):
        return np.stack([((v >> 11) & 31) / 31.0, ((v >> 5) & 63) / 63.0, (v & 31) / 31.0], 1)

    e0, e1 = to565(c0), to565(c1)
    sw = e0 < e1
    e0, e1 = np.where(sw, e1, e0), np.where(sw, e0, e1)
    eq = e0 == e1
    e0 = np.where(eq & (e0 < 0xFFFF), e0 + 1, e0)
    e1 = np.where(eq & (e0 == e1), e1 - 1, e1)
    P0, P1 = from565(e0), from565(e1)
    pal = np.stack([P0, P1, (2 * P0 + P1) / 3, (P0 + 2 * P1) / 3], 1)  # (b, 4, 3)
    dist = ((rgb[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(-1)
    ci = dist.argmin(2).astype(np.uint32)
    cbits = np.zeros(len(blk), np.uint32)
    for i in range(16):
        cbits |= ci[:, i] << np.uint32(2 * i)
    out = np.zeros((len(blk), 16), np.uint8)
    out[:, 0] = a0
    out[:, 1] = a1
    for k in range(6):
        out[:, 2 + k] = ((bits >> np.uint64(8 * k)) & np.uint64(255)).astype(np.uint8)
    out[:, 8] = e0 & 255
    out[:, 9] = e0 >> 8
    out[:, 10] = e1 & 255
    out[:, 11] = e1 >> 8
    for k in range(4):
        out[:, 12 + k] = (cbits >> np.uint32(8 * k)) & 255
    return out.tobytes()


def write_dds(fn, levels):
    h, w = levels[0].shape[:2]
    data = b''.join(bc3(l) for l in levels)
    hdr = struct.pack('<4s7I44x', b'DDS ', 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000, h, w, (w // 4) * 16 * (h // 4), 0, len(levels))
    pf = struct.pack('<2I4s5I', 32, 0x4, b'DXT5', 0, 0, 0, 0, 0)
    caps = struct.pack('<5I', 0x1000 | 0x8 | 0x400000, 0, 0, 0, 0)
    with open(os.path.join(OUT, fn), 'wb') as f:
        f.write(hdr + pf + caps + data)
    print('DDS', fn, len(levels), 'mips', len(data) // 1024, 'KB')


if '--no-dds' not in argv:
    write_dds('grass_c.dds', mips(C, True))
    write_dds('grass_n.dds', mips(N, False))

# ---- test field: the cards scattered on a lawn, a car-height view
if '--no-field' not in argv:
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    sc = bpy.context.scene
    img = bpy.data.images.load(os.path.join(OUT, 'atlas_c.png'))
    mat = bpy.data.materials.new('cards')
    mat.use_nodes = True
    mat.blend_method = 'CLIP'
    mat.shadow_method = 'CLIP'
    mat.use_backface_culling = False
    nt = mat.node_tree
    bs = nt.nodes['Principled BSDF']
    tx = nt.nodes.new('ShaderNodeTexImage')
    tx.image = img
    tx.interpolation = 'Linear'
    nt.links.new(tx.outputs['Color'], bs.inputs['Base Color'])
    # cards seen edge-on faded out (the game's shader does the same): alpha x (1 - smoothstep(0.55, 0.75, facing): |N.V| under ~0.35)
    lw = nt.nodes.new('ShaderNodeLayerWeight')
    mr = nt.nodes.new('ShaderNodeMapRange')
    mr.interpolation_type = 'SMOOTHSTEP'
    mr.inputs['From Min'].default_value = 0.55
    mr.inputs['From Max'].default_value = 0.75
    mr.inputs['To Min'].default_value = 1
    mr.inputs['To Max'].default_value = 0
    mu = nt.nodes.new('ShaderNodeMath')
    mu.operation = 'MULTIPLY'
    nt.links.new(lw.outputs['Facing'], mr.inputs['Value'])
    nt.links.new(tx.outputs['Alpha'], mu.inputs[0])
    nt.links.new(mr.outputs['Result'], mu.inputs[1])
    nt.links.new(mu.outputs['Value'], bs.inputs['Alpha'])
    bs.inputs['Roughness'].default_value = 0.8
    meshes = []
    for pt in patches:
        me = bpy.data.meshes.new('p')
        vs = verts[pt[0]:pt[0] + pt[1]]
        me.from_pydata([(v[0], v[2], v[1]) for v in vs], [], [tuple(idx[pt[2] + 3 * t + k] - pt[0] for k in range(3)) for t in range(pt[3] // 3)])
        uvl = me.uv_layers.new()
        for li, l in enumerate(me.loops):
            v = vs[l.vertex_index]
            uvl.data[li].uv = (v[3], 1 - v[4])
        me.materials.append(mat)
        meshes.append(me)
    rnd = random.Random(7)
    weights = [0.30, 0.30, 0.15, 0.17, 0.08]
    S = 0.45
    for gx in range(-14, 15):
        for gy in range(-2, 40):
            x = gx * S + rnd.uniform(-0.2, 0.2)
            y = gy * S + rnd.uniform(-0.2, 0.2)
            k = rnd.choices(range(len(meshes)), weights)[0]
            if k == 4 and rnd.random() < 0.5:
                continue
            o = bpy.data.objects.new('g', meshes[k])
            sc.collection.objects.link(o)
            s = rnd.uniform(0.85, 1.2)
            o.location = (x, y, 0)
            o.rotation_euler = (0, 0, rnd.random() * 6.2832)
            o.scale = (s, s, s)
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 15, 0))
    g = bpy.context.object
    gm = bpy.data.materials.new('ground')
    gm.use_nodes = True
    gb = gm.node_tree.nodes['Principled BSDF']
    gb.inputs[0].default_value = (0.035, 0.045, 0.018, 1)
    gb.inputs['Specular'].default_value = 0.1
    gb.inputs['Roughness'].default_value = 1.0
    g.data.materials.append(gm)
    cam = bpy.data.cameras.new('c')
    cam.lens = 30
    co = bpy.data.objects.new('c', cam)
    sc.collection.objects.link(co)
    sc.camera = co
    co.location = (0, -3.0, 1.2)
    co.rotation_euler = (math.radians(80), 0, 0)
    sun = bpy.data.lights.new('s', 'SUN')
    sun.energy = 3.5
    so = bpy.data.objects.new('s', sun)
    sc.collection.objects.link(so)
    so.rotation_euler = (math.radians(55), 0, math.radians(140))
    sc.world = bpy.data.worlds.new('w')
    sc.world.use_nodes = True
    sc.world.node_tree.nodes['Background'].inputs[0].default_value = (0.55, 0.65, 0.85, 1)
    sc.world.node_tree.nodes['Background'].inputs[1].default_value = 0.8
    sc.render.engine = 'BLENDER_EEVEE'
    sc.eevee.taa_render_samples = 16
    sc.eevee.use_gtao = True
    sc.eevee.use_soft_shadows = True
    sc.render.resolution_x, sc.render.resolution_y = 1600, 900
    sc.render.filepath = os.path.join(OUT, 'field.png')
    bpy.ops.render.render(write_still=True)
    print('FIELD', len(sc.objects))
