# NewLook grass clumps: compose Poly Haven (CC0) scans into small patches and bake each from 3 angles into an atlas.
# Run: blender -b --factory-startup --python tools/grass_bake.py -- <out dir>
# Writes <out>/atlas_c.png (albedo rgb, alpha a), atlas_n.png (card-space normal rgb, AO a), layout.json, preview.png
import bpy, sys, os, math, json, random
import numpy as np
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'assets_src', 'polyhaven')
OUT = os.path.abspath(sys.argv[sys.argv.index('--') + 1])
TMP = os.path.join(OUT, '_cells')
os.makedirs(TMP, exist_ok=True)
AW, AH = 2048, 2048
G1 = 'grass_medium_01'
G2 = 'grass_medium_02'
# patch: name, width m, height m, cell px w, h, scatter radius m, elements [(file, object, count, scale lo, hi)]
PATCHES = [
    ('grass_short', 0.8, 0.4, 512, 256, 0.32, [
        (G1, G1 + '_large_a_LOD0', 2, .9, 1.2), (G1, G1 + '_large_b_LOD0', 2, .9, 1.2), (G1, G1 + '_large_c_LOD0', 2, .9, 1.2),
        (G1, G1 + '_mid_b_LOD0', 2, .9, 1.1), (G1, G1 + '_small_a_LOD0', 3, .9, 1.2), (G1, G1 + '_small_b_LOD0', 3, .9, 1.2)]),
    ('grass_mid', 0.8, 0.4, 512, 256, 0.30, [
        (G1, G1 + '_mid_a_LOD0', 3, .9, 1.2), (G1, G1 + '_mid_c_LOD0', 2, .9, 1.2), (G1, G1 + '_large_a_LOD0', 2, 1, 1.2),
        (G1, G1 + '_tall_a_LOD0', 1, .9, 1.1), (G1, G1 + '_tall_b_LOD0', 2, .9, 1.1), (G2, G2 + '_b', 2, .9, 1.1), (G2, G2 + '_c', 1, .9, 1.0)]),
    ('grass_tall', 0.8, 0.4, 512, 256, 0.28, [
        (G2, G2 + '_d', 2, .85, 1.0), (G2, G2 + '_e', 1, .8, .95), (G2, G2 + '_c', 2, .9, 1.1),
        (G1, G1 + '_tall_c_LOD0', 2, .9, 1.1), (G1, G1 + '_mid_a_LOD0', 2, .9, 1.1)]),
    ('weedy', 0.8, 0.4, 512, 256, 0.30, [
        (G1, G1 + '_mid_b_LOD0', 3, .9, 1.1), (G1, G1 + '_small_a_LOD0', 3, .9, 1.2),
        # (dandelion_01: its leaves bake whitish (the material's colour is not in DiffCol): left out)
        ('weed_plant_02', 'weed_plant_02_a_LOD0', 1, 1, 1.2), ('weed_plant_02', 'weed_plant_02_b_LOD0', 1, 1, 1.2),
        ('shrub_sorrel_01', 'shrub_sorrel_01_d', 3, 1.2, 1.6), ('shrub_sorrel_01', 'shrub_sorrel_01_e', 2, 1.2, 1.6),
        ('nettle_plant', 'nettle_plant_tall_a_LOD0', 1, 1, 1.2)]),
    ('bush', 0.8, 0.8, 512, 512, 0.16, [
        ('shrub_04', 'shrub_04_d_LOD0', 2, 1.8, 2.2), ('shrub_04', 'shrub_04_c_LOD0', 2, 1.8, 2.2), ('shrub_04', 'shrub_04_b_LOD0', 2, 1.7, 2.0),
        ('shrub_03', 'shrub_03_a_LOD0', 2, 1.5, 1.8), (G1, G1 + '_small_a_LOD0', 2, 1, 1.2)]),
]
VIEWS = 3

sc = bpy.context.scene
for o in list(bpy.data.objects):
    bpy.data.objects.remove(o)
lib = {}


def src(f, n):
    k = (f, n)
    if k not in lib:
        with bpy.data.libraries.load(os.path.join(SRC, f + '_2k.blend'), link=False) as (a, b):
            b.objects = [n]
        o = b.objects[0]
        o.parent = None
        o.modifiers.clear()
        o.matrix_world = Matrix.Identity(4)
        lib[k] = o
    return lib[k]


colls = []
for pi, (name, W, H, cw, ch, rad, els) in enumerate(PATCHES):
    rnd = random.Random(1000 + pi)
    c = bpy.data.collections.new(name)
    sc.collection.children.link(c)
    colls.append(c)
    for f, n, cnt, s0, s1 in els:
        base = src(f, n)
        for i in range(cnt):
            o = base.copy()
            c.objects.link(o)
            r = rad * math.sqrt(rnd.random())
            a = rnd.random() * 6.2832
            s = rnd.uniform(s0, s1)
            o.matrix_world = Matrix.Translation((r * math.cos(a), r * math.sin(a), 0)) @ Matrix.Rotation(rnd.random() * 6.2832, 4, 'Z') @ Matrix.Scale(s, 4)
for m in bpy.data.materials:
    if m.blend_method != 'OPAQUE':
        m.blend_method = 'CLIP'
        m.shadow_method = 'CLIP'

sc.render.engine = 'BLENDER_EEVEE'
sc.eevee.taa_render_samples = 32
sc.eevee.use_gtao = True
sc.eevee.gtao_distance = 0.15
sc.render.film_transparent = True
sc.render.resolution_percentage = 100
sc.world = bpy.data.worlds.new('w')
sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs[0].default_value = (1, 1, 1, 1)
vl = sc.view_layers[0]
vl.use_pass_diffuse_color = True
vl.use_pass_normal = True
vl.use_pass_ambient_occlusion = True
cam = bpy.data.cameras.new('c')
cam.type = 'ORTHO'
co = bpy.data.objects.new('c', cam)
sc.collection.objects.link(co)
sc.camera = co
sc.use_nodes = True
nt = sc.node_tree
nt.nodes.clear()
rl = nt.nodes.new('CompositorNodeRLayers')
fo = nt.nodes.new('CompositorNodeOutputFile')
fo.format.file_format = 'OPEN_EXR'
fo.format.color_depth = '32'
fo.file_slots.clear()
PASSES = ('DiffCol', 'Normal', 'AO', 'Alpha')
for p in PASSES:
    fo.file_slots.new(p + '_')
    nt.links.new(rl.outputs[p], fo.inputs[len(fo.inputs) - 1])
comp = nt.nodes.new('CompositorNodeComposite')
nt.links.new(rl.outputs['Image'], comp.inputs['Image'])


def load(path, w, h):
    im = bpy.data.images.load(path)
    a = np.array(im.pixels[:], np.float32).reshape(h, w, 4)
    bpy.data.images.remove(im)
    return a


atlasC = np.zeros((AH, AW, 4), np.float32)
atlasN = np.zeros((AH, AW, 4), np.float32)
atlasN[..., :2] = 0.5
atlasN[..., 2] = 1
atlasN[..., 3] = 1
layout = {'atlas': [AW, AH], 'views': VIEWS, 'patches': []}
x = y = rowh = 0
for pi, (name, W, H, cw, ch, rad, els) in enumerate(PATCHES):
    for c in colls:
        c.hide_render = c is not colls[pi]
    cells = []
    for k in range(VIEWS):
        th = k * math.pi / VIEWS
        R = Matrix.Rotation(th, 4, 'Z')
        cam.ortho_scale = max(W, H)
        sc.render.resolution_x, sc.render.resolution_y = cw, ch
        co.location = R @ Vector((0, -5, H / 2))
        co.rotation_euler = (math.pi / 2, 0, th)
        base = os.path.join(TMP, '%s_%d' % (name, k))
        fo.base_path = base
        bpy.ops.render.render(write_still=False)
        d = {}
        for p in PASSES:
            d[p] = load(os.path.join(base, p + '_%04d.exr' % sc.frame_current), cw, ch)
        if x + cw > AW:
            x = 0
            y += rowh
            rowh = 0
        al = (d['Alpha'][..., 0] > 0.5).astype(np.float32)
        right = np.array((R @ Vector((1, 0, 0)))[:])
        out = np.array((R @ Vector((0, -1, 0)))[:])
        Nw = d['Normal'][..., :3]
        tn = np.stack([Nw @ right, Nw[..., 2], Nw @ out], -1)
        tn /= np.maximum(np.linalg.norm(tn, axis=-1, keepdims=True), 1e-5)
        tn[..., 2] = np.abs(tn[..., 2])  # two-sided cards: always facing out
        Y0 = AH - y - ch  # Blender pixels are bottom-up
        atlasC[Y0:Y0 + ch, x:x + cw, :3] = d['DiffCol'][..., :3]
        atlasC[Y0:Y0 + ch, x:x + cw, 3] = al
        atlasN[Y0:Y0 + ch, x:x + cw, :3] = np.where(al[..., None] > 0, tn * 0.5 + 0.5, atlasN[Y0:Y0 + ch, x:x + cw, :3])
        atlasN[Y0:Y0 + ch, x:x + cw, 3] = np.where(al > 0, d['AO'][..., 0], 1)
        cells.append({'x': x, 'y': y, 'w': cw, 'h': ch, 'angle': th})
        x += cw
        rowh = max(rowh, ch)
    layout['patches'].append({'name': name, 'width_m': W, 'height_m': H, 'cells': cells})

# bleed albedo into transparent texels (no dark fringes in the mips)
rgb = atlasC[..., :3].copy()
m = atlasC[..., 3] > 0
for it in range(24):
    acc = np.zeros_like(rgb)
    cnt = np.zeros(m.shape, np.float32)
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
        mm = np.roll(m, (dy, dx), (0, 1))
        acc += np.roll(rgb, (dy, dx), (0, 1)) * mm[..., None]
        cnt += mm
    fill = (~m) & (cnt > 0)
    rgb[fill] = acc[fill] / cnt[fill][:, None]
    m = m | fill
atlasC[..., :3] = rgb


def save(a, fn, srgb):
    im = bpy.data.images.new(fn, AW, AH, alpha=True)
    im.colorspace_settings.name = 'Non-Color'
    b = np.clip(a, 0, 1)
    if srgb:
        c = b[..., :3]
        b[..., :3] = np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)
    im.pixels[:] = b.ravel()
    im.filepath_raw = os.path.join(OUT, fn)
    im.file_format = 'PNG'
    im.save()


save(atlasC, 'atlas_c.png', True)
save(atlasN, 'atlas_n.png', False)
pv = atlasC.copy()
pv[..., :3] = pv[..., :3] * pv[..., 3:] + 0.35 * (1 - pv[..., 3:])
pv[..., 3] = 1
save(pv, 'preview.png', True)
json.dump(layout, open(os.path.join(OUT, 'layout.json'), 'w'), indent=1)
print('ATLAS DONE', len(layout['patches']))
