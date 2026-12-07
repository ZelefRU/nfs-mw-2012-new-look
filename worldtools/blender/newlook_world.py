"""NewLook World: own models in NFS Most Wanted 2012 track units (Blender 3.6 add-on, on top of DGIorio's add-ons).

Panel: 3D View > N sidebar > NewLook.
  1. Open unit         - imports HAWAII/TRK_UNITnnn.BNDL (DGIorio importer, right options).
  2. Prepare model     - selected mesh objects (the active one = origin, put it at the model's base) -> a game model:
                         triangles, vertices split where UV / normal differ, materials made from the unit's own game
                         materials with your textures (leaves -> tree leaf shader with alpha cut, the rest -> plain
                         diffuse shader), textures resized to powers of two; plus a collision shape.
  3. Replace selected  - selected game objects (empties of TRK_UNITnnn_list, e.g. trees) -> the prepared model at the
                         same place and turn (old trunk collision removed at export, the model's own added).
     Place at cursor   - one more copy at the 3D cursor. Copies can be moved / turned (G, R Z) like any object.
  4. Export & install  - collision of every copy built and cut into soups (<= 250 vertices and faces each), the
                         unit exported, checked (no game resource lost) and installed (game closed), backups kept.

Coordinates: game (x, y up, z) = Blender (x, -z, y); a game object is an empty turned +90 deg on X with its mesh in
game axes. Collision tag (u32 = tag1 << 16 | tag0, from the top: unit 12 bits | surface 7 | reserved 3 | flags 10):
wall C000/1 (surface 14, no flags), tree trunk E000/5 (surface 47). 2007 = kerb (drivable): cars pass through.
"""
bl_info = {
    "name": "NewLook World (NFS MW 2012)",
    "author": "NewLook",
    "version": (1, 0, 0),
    "blender": (3, 6, 0),
    "location": "View3D > Sidebar > NewLook",
    "description": "Own models, tree replacement and auto-split collision for NFS MW 2012 track units",
    "category": "Import-Export",
}

import bpy, bmesh, os, sys, zlib, math, shutil, subprocess, time, collections
import numpy as np
from mathutils import Vector, Matrix

RX = Matrix.Rotation(math.radians(90.0), 4, 'X')        # game-axes mesh -> Blender
RXI = Matrix.Rotation(math.radians(-90.0), 4, 'X')      # Blender -> game axes
LEAF_SHADER = 'Tree_Translucent_1Bit_Doublesided_InstanceTint'
SOLID_SHADER = 'World_Diffuse_Specular_Singlesided'
TAG_WALL = ('C000', 1)
TAG_TRUNK = ('E000', 5)
SOUP_MAX = 250


# ---------------------------------------------------------------- helpers

def game_dir(context):
    return bpy.path.abspath(context.scene.nl_game_dir)


def worldtools(context):
    return os.path.join(game_dir(context), '_NFSLight', 'worldtools')


def addons_dir():
    return os.path.join(os.environ['APPDATA'], 'Blender Foundation', 'Blender', '%d.%d' % bpy.app.version[:2], 'scripts', 'addons')


def res_id(name):
    h = '%08X' % (zlib.crc32(name.lower().encode()) & 0xffffffff)
    return '_'.join(h[::-1][x:x + 2][::-1] for x in range(0, 8, 2))


def used_names():
    """names / ids in use; a prepared model's id counts too (two models with one id would be one resource in game)"""
    return set(o.name.split('.')[0] for o in bpy.data.objects) | set(m.name for m in bpy.data.materials) | \
        set(i.name for i in bpy.data.images) | set(m.name for m in bpy.data.meshes) | \
        set(m['nl_model_id'] for m in bpy.data.meshes if m.get('nl_model_id'))


def new_id(tag, used):
    k = 0
    while True:
        i = res_id('newlook_' + tag + ('' if k == 0 else '_%d' % k))
        if i not in used:
            used.add(i)
            return i
        k += 1


def unit_collections():
    """(main collection, instance list collection, soup collection) of the open unit"""
    for mc in bpy.context.scene.collection.children:
        if mc.get('resource_type') == 'InstanceList':
            lst = col = None
            for c in mc.children:
                if c.get('resource_type') == 'InstanceList':
                    lst = c
                elif c.get('resource_type') in ('PolygonSoupList', 'Collision'):
                    col = c
            return mc, lst, col
    return None, None, None


def pv(v):
    return list(v) if hasattr(v, '__len__') and not isinstance(v, str) else v


def prop_collection():
    """the open unit's prop list collection (game props, as the importer shows them)"""
    mc, lst, col = unit_collections()
    if mc:
        for c in mc.children:
            if c.get('resource_type') == 'PropInstanceList':
                return c
    return None


def id_int(s):
    """'C2_99_DA_C3' (the importer's way) -> 0xC3DA99C2"""
    return int(''.join(reversed(s.split('.')[0].split('_'))), 16)


def prop_of(o):
    """the game prop (its empty) an object belongs to, or None"""
    for x in (o, o.parent):
        if x is not None and x.get('PropObjectId'):
            return x
    return None


_LIKE = []


def prop_like_items(self, context):
    """the open unit's game prop kinds for the "Like" list: id, copies, size (from the first copy's mesh)"""
    pc = prop_collection()
    kinds = {}
    if pc:
        for e in pc.objects:
            if e.type == 'EMPTY' and e.get('PropObjectId'):
                kinds.setdefault(e['PropObjectId'], []).append(e)
    items = []
    for k, es in sorted(kinds.items(), key=lambda kv: -len(kv[1])):
        m = next((c for e in es for c in e.children if c.type == 'MESH'), None)
        d = m.dimensions if m else None
        size = '%.1f x %.1f x %.1f m' % (d.x, d.z, d.y) if d else 'no mesh'
        items.append((k, '%s  %s, %d copies' % (k.split('.')[0], size, len(es)),
                      'game prop kind %s: picking it puts the 3D cursor on one of its copies and centres the view there' % k))
    _LIKE[:] = items or [('NONE', 'open a unit with props', '')]
    return _LIKE


def like_update(self, context):
    """picking a kind in the list selects (and frames) one of its copies so you can see what it is"""
    pc = prop_collection()
    if not pc:
        return
    e = next((e for e in pc.objects if e.type == 'EMPTY' and e.get('PropObjectId') == self.nl_prop_like), None)
    if e is None:
        return
    sc = context.scene
    sc.cursor.location = e.matrix_world.translation
    try:
        for a in context.screen.areas:
            if a.type == 'VIEW_3D':
                with context.temp_override(area=a, region=next(r for r in a.regions if r.type == 'WINDOW')):
                    bpy.ops.view3d.view_center_cursor()
    except Exception:
        pass


def nl_props_collection(context):
    c = bpy.data.collections.get('NL_props')
    if c is None:
        c = bpy.data.collections.new('NL_props')
    if c.name not in context.scene.collection.children:
        context.scene.collection.children.link(c)
    return c


BLENDER_TO_GAME = Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, -1, 0, 0), (0, 0, 0, 1)))


def find_template(lst, shader, want_inst=False):
    """(instance empty, its mesh child, material) using a game material with this shader; the instance chosen with
    one part and 7 LOD slots (a simple non-shared model) when possible"""
    best = None
    for o in lst.objects:
        if o.type != 'EMPTY':
            continue
        for ch in o.children:
            if ch.type != 'MESH':
                continue
            for s in ch.material_slots:
                m = s.material
                if m and m.get('shader_type') == shader:
                    simple = len(o.children) == 1 and len(o.get('renderable_indices', [])) == 7 and not o.get('is_shared_asset', True)
                    if simple:
                        return o, ch, m
                    if best is None:
                        best = (o, ch, m)
    return best


def upstream_image(node_input):
    """first image texture node feeding this socket (through any nodes)"""
    seen = set()
    stack = [l.from_node for l in node_input.links]
    while stack:
        n = stack.pop(0)
        if n in seen:
            continue
        seen.add(n)
        if n.type == 'TEX_IMAGE' and n.image:
            return n
        for i in n.inputs:
            stack.extend(l.from_node for l in i.links)
    return None


def pow2(n, cap):
    p = 1
    while p * 2 <= n and p * 2 <= cap:
        p *= 2
    return max(p, 4)


def image_rgba(img, w, h):
    """float RGBA array (h, w, 4) of img resized to w x h (img itself untouched)"""
    c = img.copy()
    try:
        if tuple(c.size) != (w, h):
            c.scale(w, h)
        a = np.empty(w * h * 4, np.float32)
        c.pixels.foreach_get(a)
    finally:
        bpy.data.images.remove(c)
    return a.reshape(h, w, 4)


def is_leaf_material(m):
    if m is None:
        return False
    n = m.name.lower()
    if any(k in n for k in ('leaf', 'leaves', 'foliage', 'twig', 'needle', 'branch', 'grass', 'ivy')):
        return True
    if m.blend_method != 'OPAQUE':
        return True
    if m.use_nodes:
        for nd in m.node_tree.nodes:
            if nd.type == 'BSDF_PRINCIPLED' and nd.inputs['Alpha'].links:
                return True
            if nd.type == 'GROUP' and any(i.links and i.name.lower() in ALPHA_IN for i in nd.inputs):
                return True
    return False


BASE_IN = ('base color', 'diffuse', 'color', 'albedo', 'basecolor', 'base_color', 'col')
ALPHA_IN = ('alpha', 'opacity', 'mask', 'transparency')
BASE_FILE = ('diff', 'albedo', 'basecolor', 'base_color', 'color', '_col')
ALPHA_FILE = ('alpha', 'opacity')


def material_images(m):
    """(base colour image node, alpha image node, flat colour) of a material: a Principled BSDF's inputs, else the
    inputs of node groups (Poly Haven: Diffuse / Alpha), else image nodes by file name (diff / alpha)"""
    base = alpha = None
    col = (0.5, 0.5, 0.5, 1.0)
    if not (m and m.use_nodes):
        return base, alpha, col
    nodes = m.node_tree.nodes
    for nd in nodes:
        if nd.type == 'BSDF_PRINCIPLED':
            base = base or upstream_image(nd.inputs['Base Color'])
            alpha = alpha or upstream_image(nd.inputs['Alpha'])
            if not nd.inputs['Base Color'].links:
                col = tuple(nd.inputs['Base Color'].default_value)
    for nd in nodes:
        if nd.type == 'GROUP':
            for i in nd.inputs:
                if not i.links:
                    continue
                n = i.name.lower()
                if not base and n in BASE_IN:
                    base = upstream_image(i)
                if not alpha and n in ALPHA_IN:
                    alpha = upstream_image(i)
    imgs = [nd for nd in nodes if nd.type == 'TEX_IMAGE' and nd.image]
    def by_name(keys):
        for nd in imgs:
            f = (nd.image.name + ' ' + os.path.basename(nd.image.filepath)).lower()
            if any(k in f for k in keys) and 'nor' not in f and 'rough' not in f:
                return nd
    base = base or by_name(BASE_FILE)
    alpha = alpha or by_name(ALPHA_FILE)
    return base, alpha, col


def make_texture(m, leaf, tex_id, out_dir, cap):
    """our diffuse PNG (power of two, alpha for leaves) from material m's Base Color (+ Alpha); returns path"""
    base, alpha, col = material_images(m)
    if base:
        w, h = pow2(base.image.size[0], cap), pow2(base.image.size[1], cap)
        px = image_rgba(base.image, w, h)
    else:
        w = h = 16
        px = np.tile(np.array(col, np.float32), (h, w, 1))
    if leaf:
        if alpha and (not base or alpha.image != base.image):    # a separate opacity map
            ap = image_rgba(alpha.image, w, h)
            px[..., 3] = ap[..., 3] if (alpha.image.channels == 4 and ap[..., 3].min() < 0.99) else ap[..., 0]
        cut = px[..., 3] < 0.5
        if cut.any() and (~cut).any():     # colour of the leaves into the cut-out texels: no dark fringe in mips
            px[cut, :3] = px[~cut, :3].mean(axis=0)
    else:
        px[..., 3] = 1.0
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, tex_id + '.png')
    img = bpy.data.images.new('nl_tmp_' + tex_id, w, h, alpha=True)
    img.pixels.foreach_set(px.ravel())
    img.filepath_raw = path
    img.file_format = 'PNG'
    img.save()
    bpy.data.images.remove(img)
    return path


def joined_mesh(context, objs, origin):
    """one mesh in game axes (y up) of the objects' evaluated meshes, relative to origin's place and turn
    (origin's scale kept: the model is as big as you see it)"""
    dg = context.evaluated_depsgraph_get()
    loc, rot, _ = origin.matrix_world.decompose()
    base_inv = (Matrix.Translation(loc) @ rot.to_matrix().to_4x4()).inverted()
    bm = bmesh.new()
    mats = []
    for o in objs:
        me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        me.transform(RXI @ base_inv @ o.matrix_world)
        if (o.matrix_world.determinant() < 0):
            me.flip_normals()
        remap = []
        for m in me.materials:
            if m not in mats:
                mats.append(m)
            remap.append(mats.index(m))
        if not remap:
            if None not in mats:
                mats.append(None)
            remap = [mats.index(None)]
        uv = me.uv_layers.active
        if uv and uv.name != 'UVMap':
            uv.name = 'UVMap'
        for p in me.polygons:
            p.material_index = remap[p.material_index] if p.material_index < len(remap) else remap[0]
        bm.from_mesh(me)
        bpy.data.meshes.remove(me)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    out = bpy.data.meshes.new('nl_join')
    bm.to_mesh(out)
    bm.free()
    return out, mats


def unweld(src, name):
    """a mesh whose vertices are split wherever UV or normal differ (the exporter keeps one of each per vertex)"""
    src.calc_normals_split()
    uvl = src.uv_layers.get('UVMap') or (src.uv_layers[0] if src.uv_layers else None)
    nl = len(src.loops)
    lv = np.empty(nl, np.int32); src.loops.foreach_get('vertex_index', lv)
    ln = np.empty(nl * 3, np.float32); src.loops.foreach_get('normal', ln); ln = ln.reshape(-1, 3)
    if uvl:
        luv = np.empty(nl * 2, np.float32); uvl.data.foreach_get('uv', luv); luv = luv.reshape(-1, 2)
    else:
        luv = np.zeros((nl, 2), np.float32)
    co = np.empty(len(src.vertices) * 3, np.float32); src.vertices.foreach_get('co', co); co = co.reshape(-1, 3)
    key = np.concatenate([lv[:, None].astype(np.float64), np.round(luv * 4096), np.round(ln * 64)], axis=1)
    uniq, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.ravel()
    first = np.zeros(len(uniq), np.int64); first[inv[::-1]] = np.arange(nl)[::-1]
    nco = co[lv[first]]
    nn = ln[first]
    npoly = len(src.polygons)
    mi = np.empty(npoly, np.int32); src.polygons.foreach_get('material_index', mi)
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(nco)); me.vertices.foreach_set('co', nco.ravel())
    me.loops.add(nl); me.loops.foreach_set('vertex_index', inv.astype(np.int32))
    me.polygons.add(npoly)
    me.polygons.foreach_set('loop_start', np.arange(0, nl, 3, dtype=np.int32))
    me.polygons.foreach_set('loop_total', np.full(npoly, 3, np.int32))
    me.polygons.foreach_set('material_index', mi)
    me.polygons.foreach_set('use_smooth', np.ones(npoly, bool))
    me.update(calc_edges=True)
    for nm in ('UVMap', 'UV2Map'):
        l = me.uv_layers.new(name=nm)
        l.data.foreach_set('uv', luv.ravel())
    me.use_auto_smooth = True
    me.normals_split_custom_set_from_vertices([tuple(v) for v in nn])
    vc = me.attributes.new('VColor1', 'BYTE_COLOR', 'CORNER')
    vc.data.foreach_set('color', np.ones(nl * 4, np.float32))
    for k in (1, 2, 3, 4):
        me.attributes.new('blend_weight%d' % k, 'FLOAT', 'POINT')
        me.attributes.new('blend_index%d' % k, 'INT', 'POINT')
    return me


def collision_shape(kind, render_me, leaf_mats, col_objs, origin, context):
    """collision mesh in model game axes, with face attributes nl_t0 / nl_t1 (tag0 as int, tag1)"""
    bm = bmesh.new()
    t0l = bm.faces.layers.int.new('nl_t0')
    t1l = bm.faces.layers.int.new('nl_t1')
    tag = TAG_WALL
    if kind == 'OBJECTS' and col_objs:
        me, _ = joined_mesh(context, col_objs, origin)
        bm.from_mesh(me); bpy.data.meshes.remove(me)
        t0l = bm.faces.layers.int.get('nl_t0') or bm.faces.layers.int.new('nl_t0')
        t1l = bm.faces.layers.int.get('nl_t1') or bm.faces.layers.int.new('nl_t1')
    elif kind == 'TRUNK':
        tag = TAG_TRUNK
        pts = []
        for p in render_me.polygons:
            if p.material_index in leaf_mats:
                continue
            for v in p.vertices:
                c = render_me.vertices[v].co
                pts.append((c.x, c.y, c.z))
        pts = np.array(pts) if pts else np.array([(v.co.x, v.co.y, v.co.z) for v in render_me.vertices])
        low = pts[pts[:, 1] < pts[:, 1].min() + 1.0]
        cx, cz = np.median(low[:, 0]), np.median(low[:, 2])
        r = float(np.clip(np.percentile(np.hypot(low[:, 0] - cx, low[:, 2] - cz), 80), 0.1, 1.5))
        y0 = float(pts[:, 1].min()) - 0.3
        y1 = float(min(pts[:, 1].max(), pts[:, 1].min() + 3.0))
        ring = [(cx + r * math.cos(a), cz + r * math.sin(a)) for a in [i * math.pi / 4 for i in range(8)]]
        lo = [bm.verts.new((x, y0, z)) for x, z in ring]
        hi = [bm.verts.new((x, y1, z)) for x, z in ring]
        for i in range(8):
            j = (i + 1) % 8
            bm.faces.new([lo[i], lo[j], hi[j], hi[i]])
        bm.faces.new(hi)
    elif kind in ('BOX', 'HULL', 'MESH'):
        co = [v.co.copy() for v in render_me.vertices]
        if kind == 'BOX':
            mn = Vector((min(c.x for c in co), min(c.y for c in co) - 0.3, min(c.z for c in co)))
            mx = Vector((max(c.x for c in co), max(c.y for c in co), max(c.z for c in co)))
            res = bmesh.ops.create_cube(bm, size=1.0)
            for v in bm.verts:
                v.co = Vector(((mn.x + mx.x) / 2 + v.co.x * (mx.x - mn.x), (mn.y + mx.y) / 2 + v.co.y * (mx.y - mn.y),
                               (mn.z + mx.z) / 2 + v.co.z * (mx.z - mn.z)))
        elif kind == 'HULL':
            vs = [bm.verts.new(c) for c in co]
            bmesh.ops.convex_hull(bm, input=vs)
            bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
        else:
            bm.from_mesh(render_me)
            bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=0.01)
            t0l = bm.faces.layers.int.get('nl_t0') or bm.faces.layers.int.new('nl_t0')
            t1l = bm.faces.layers.int.get('nl_t1') or bm.faces.layers.int.new('nl_t1')
    if kind == 'NONE' or not bm.faces:
        bm.free()
        return None
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bm.normal_update()
    if kind in ('TRUNK', 'BOX', 'HULL'):
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        cen = sum((v.co for v in bm.verts), Vector()) / len(bm.verts)
        inward = sum(1 for f in bm.faces if f.normal.dot(f.calc_center_median() - cen) < 0)
        if inward * 2 > len(bm.faces):     # collision is one-sided: faces must look out
            for f in bm.faces:
                f.normal_flip()
            bm.normal_update()
    for f in bm.faces:
        if f[t0l] == 0 and f[t1l] == 0:
            f[t0l] = int(tag[0], 16); f[t1l] = tag[1]
    me = bpy.data.meshes.new('nl_col')
    bm.to_mesh(me)
    bm.free()
    return me


# ---------------------------------------------------------------- properties

_MODEL_ITEMS = []


def model_label(m):
    return m.nl_label or m.get('nl_name', m.name)


def model_items(self, context):
    ms = sorted((m for m in bpy.data.meshes if m.get('nl_model_id')), key=lambda m: model_label(m).lower())
    _MODEL_ITEMS[:] = [(m.name, model_label(m), m.get('nl_info', '')) for m in ms] or [('NONE', '(no prepared model)', '')]
    return _MODEL_ITEMS


# ---------------------------------------------------------------- model library (worldtools/nl_library/models.blend)
# every prepared model (its mesh, collision mesh, materials; textures stay files in nl_textures) is written there
# after Prepare / a label change / Forget, and appended into every Blender session (start, file open, Open unit).

def library_path():
    try:
        return os.path.join(worldtools(bpy.context), 'nl_library', 'models.blend')
    except Exception:
        return ''


def library_meshes():
    out = set()
    for m in bpy.data.meshes:
        if m.get('nl_model_id') and not m.get('nl_forgotten'):
            out.add(m)
            c = bpy.data.meshes.get(m.get('nl_col', ''))
            if c is not None:
                out.add(c)
    return out


def save_library():
    """write every prepared model of this session AND of the library (the library's ones this session lacks are
    appended first, so a session without them never wipes them)"""
    p = library_path()
    if not p:
        return
    load_library()
    ms = library_meshes()
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = p + '.tmp'
    bpy.data.libraries.write(tmp, ms, fake_user=True, compress=True)
    os.replace(tmp, p)


def load_library():
    """append the library's models that this session lacks; returns how many"""
    p = library_path()
    if not p or not os.path.isfile(p):
        return 0
    have = {m.name for m in bpy.data.meshes}
    with bpy.data.libraries.load(p, link=False) as (src, dst):
        dst.meshes = [n for n in src.meshes if n not in have]
    n = 0
    for m in dst.meshes:
        if m is None:
            continue
        m.use_fake_user = True
        for mat in m.materials:
            if mat is not None:
                mat.use_fake_user = True
        n += bool(m.get('nl_model_id'))
    for lib in list(bpy.data.libraries):
        if bpy.path.abspath(lib.filepath) == p and not lib.users_id:
            bpy.data.libraries.remove(lib)
    # older versions could give two models one id: a model with no copy placed gets a fresh one
    seen = set()
    for m in sorted((m for m in bpy.data.meshes if m.get('nl_model_id')), key=lambda m: -m.users):
        i = m['nl_model_id']
        if i in seen and m.users <= 1:
            m['nl_model_id'] = new_id('model_' + m.get('nl_name', 'model'), used_names())
        seen.add(m['nl_model_id'])
    return n


def _load_library_soon():
    try:
        load_library()
    except Exception as ex:
        print('NewLook World: model library not loaded:', ex)
    return None


@bpy.app.handlers.persistent
def nl_library_on_load(*args):
    bpy.app.timers.register(_load_library_soon, first_interval=0.5)


def label_update(self, context):
    try:
        save_library()
    except Exception as ex:
        print('NewLook World: model library not saved:', ex)


def register_props():
    bpy.types.Mesh.nl_label = bpy.props.StringProperty(
        name='Name', default='', update=label_update,
        description='Your name for this model (shown in the Model list; kept in the model library)')
    S = bpy.types.Scene
    S.nl_game_dir = bpy.props.StringProperty(name='Game folder', subtype='DIR_PATH',
                                             default=r'F:\Games\Steam\steamapps\common\Need for Speed(TM) Most Wanted')
    S.nl_unit = bpy.props.IntProperty(name='Unit', default=157, min=0, max=9999)
    S.nl_col_kind = bpy.props.EnumProperty(name='Collision', default='AUTO', items=[
        ('AUTO', 'Auto', 'Trees (leaf materials): trunk; otherwise: *_COL objects if selected, else box'),
        ('TRUNK', 'Trunk', 'An 8-sided column around the trunk base, 3 m high (tree surface)'),
        ('BOX', 'Box', 'The model\'s bounding box (wall surface)'),
        ('HULL', 'Hull', 'Convex hull of the model (wall surface)'),
        ('MESH', 'Mesh', 'The visible mesh itself (big: cut into many soups)'),
        ('OBJECTS', '*_COL objects', 'Selected objects whose names end with _COL'),
        ('NONE', 'None', 'No collision')])
    S.nl_tex_max = bpy.props.EnumProperty(name='Texture max', default='1024', items=[
        ('512', '512', ''), ('1024', '1024', ''), ('2048', '2048', '')])
    S.nl_model = bpy.props.EnumProperty(name='Model', items=model_items)
    S.nl_keep_scale = bpy.props.BoolProperty(name='Keep game object scale', default=False,
                                             description='Replace: also take the old object\'s scale (else your model\'s own size)')
    S.nl_install = bpy.props.BoolProperty(name='Install into HAWAII', default=True,
                                          description='Off: only export and check (the file stays in worldtools/nl_out)')
    S.nl_random_turn = bpy.props.BoolProperty(name='Random turn', default=True,
                                              description='Replace / place: turn each copy by a random angle about the vertical')
    S.nl_prop = bpy.props.BoolProperty(name='Physics prop (knocked by cars)', default=False,
                                       description='Prepare as a new prop kind: knocked and moved by cars like the game '
                                                   'prop selected with it (its sound and behaviour), the physical shape a '
                                                   'box around your model')
    S.nl_prop_like = bpy.props.EnumProperty(name='Like', items=prop_like_items, update=like_update,
                                            description='The game prop whose behaviour, sound and mass to copy (the view '
                                                        'jumps to one of its copies)')
    S.nl_select_whole = bpy.props.BoolProperty(
        name='Click selects whole objects', default=True,
        description='A click on a mesh of the unit (or of NL_props) selects its empty instead, so G / R / S move the '
                    'whole object (the game places objects by the empty)')
    S.nl_prop_mass = bpy.props.FloatProperty(name='Mass, kg (0: as the game prop)', default=0.0, min=0.0, max=100000.0)


def unregister_props():
    if hasattr(bpy.types.Mesh, 'nl_label'):
        del bpy.types.Mesh.nl_label
    S = bpy.types.Scene
    for p in ('nl_game_dir', 'nl_unit', 'nl_col_kind', 'nl_tex_max', 'nl_model', 'nl_keep_scale', 'nl_random_turn', 'nl_install',
              'nl_prop', 'nl_prop_mass', 'nl_prop_like', 'nl_select_whole'):
        if hasattr(S, p):
            delattr(S, p)


# ---------------------------------------------------------------- operators

class NL_OT_open(bpy.types.Operator):
    bl_idname = 'newlook.open_unit'
    bl_options = {'REGISTER', 'UNDO'}       # its own undo step: Ctrl+Z after it is safe
    bl_label = 'Open unit'
    bl_description = 'Import HAWAII/TRK_UNITnnn.BNDL (clears the scene; prepared models in this .blend are kept)'

    def execute(self, context):
        sc = context.scene
        name = 'TRK_UNIT%d' % sc.nl_unit
        path = os.path.join(game_dir(context), 'HAWAII', name + '.BNDL')
        if not os.path.isfile(path):
            self.report({'ERROR'}, 'not found: ' + path)
            return {'CANCELLED'}
        save_library()          # the importer's clear_scene deletes prepared models too: keep them in the library first
        keep = [m for m in bpy.data.meshes if m.get('nl_model_id') or m.get('nl_col_of')]
        for m in keep:
            m.use_fake_user = True
        for m in bpy.data.materials:
            if m.get('nl_made'):
                m.use_fake_user = True
        bpy.ops.import_nfsmw2012.data(filepath=path, resource_version='OPT_A', resource_type='OPT_A', is_bundle=True,
                                      clear_scene=True)
        sc['nl_src'] = path
        sc['nl_unit_name'] = name
        load_library()                    # the prepared models back (the import deleted them)
        self.report({'INFO'}, 'opened ' + name)
        return {'FINISHED'}


class NL_OT_prepare(bpy.types.Operator):
    bl_idname = 'newlook.prepare_model'
    bl_options = {'REGISTER', 'UNDO'}       # its own undo step: Ctrl+Z after it is safe
    bl_label = 'Prepare model'
    bl_description = ('Selected mesh objects -> one game model (the active object\'s origin = the model\'s base). '
                      'Objects named *_COL are its collision only')

    def game_prop_copy(self, context, e):
        me = game_prop_model(e)
        context.scene.nl_model = me.name
        if not me.nl_label:
            me.nl_label = 'Game prop %s' % me['nl_game_kind']
        self.report({'INFO'}, 'game prop %s ready: Place at cursor adds more of it (they break like the original)'
                    % me['nl_game_kind'])
        return {'FINISHED'}

    def execute(self, context):
        sc = context.scene
        mc, lst, col = unit_collections()
        if not lst:
            self.report({'ERROR'}, 'open a unit first')
            return {'CANCELLED'}
        origin = context.active_object
        tpl_props = {prop_of(o) for o in context.selected_objects} - {None}
        sel = [o for o in context.selected_objects if o.type == 'MESH' and prop_of(o) is None]
        tpl_kind = None
        if len(tpl_props) == 1 and not sel:
            return self.game_prop_copy(context, next(iter(tpl_props)))
        if sc.nl_prop:
            if len(tpl_props) > 1:
                self.report({'ERROR'}, 'physics prop: more than one game prop selected (pick one in the "Like" list)')
                return {'CANCELLED'}
            if tpl_props:
                tpl_kind = id_int(next(iter(tpl_props))['PropObjectId'])
            elif sc.nl_prop_like and sc.nl_prop_like != 'NONE':
                tpl_kind = id_int(sc.nl_prop_like)
            else:
                self.report({'ERROR'}, 'physics prop: pick the game prop to copy in the "Like" list (block 2)')
                return {'CANCELLED'}
        elif tpl_props:
            self.report({'ERROR'}, 'a game prop is selected: tick "Physics prop" to use it as the template, or deselect it')
            return {'CANCELLED'}
        if not origin or origin not in sel:
            self.report({'ERROR'}, 'select the model\'s mesh objects, the active one at its base')
            return {'CANCELLED'}
        in_unit = set(lst.all_objects) | (set(col.all_objects) if col else set())
        if any(o in in_unit for o in sel):
            self.report({'ERROR'}, 'game objects selected: select only your model')
            return {'CANCELLED'}
        col_objs = [o for o in sel if o.name.lower().endswith('_col')]
        vis = [o for o in sel if o not in col_objs]
        if not vis:
            self.report({'ERROR'}, 'no visible mesh selected (only *_COL)')
            return {'CANCELLED'}
        leaf_t = find_template(lst, LEAF_SHADER)
        solid_t = find_template(lst, SOLID_SHADER)
        if not solid_t:
            self.report({'ERROR'}, 'this unit has no %s material to copy' % SOLID_SHADER)
            return {'CANCELLED'}
        joined, mats = joined_mesh(context, vis, origin)
        shift = None
        if len(joined.vertices):
            vs_ = np.empty(len(joined.vertices) * 3); joined.vertices.foreach_get('co', vs_)
            ext_ = np.ptp(vs_.reshape(-1, 3), 0).max()
            if not 0.05 <= ext_ <= 2000:
                bpy.data.meshes.remove(joined)
                self.report({'ERROR'}, 'the model is %.3f m across: wrong scale (Sketchfab glTF is often 100x small). '
                            'Scale it (S 100), Ctrl+A All Transforms, Prepare again' % ext_)
                return {'CANCELLED'}
            # the origin far from the geometry (e.g. a block cut out of a big mesh, its origin left at the world's
            # centre): the copies would stand that far away from the cursor, only their axes seen. The base becomes
            # the bottom centre of the geometry (game axes here: y up)
            v3 = vs_.reshape(-1, 3)
            lo, hi = v3.min(0), v3.max(0)
            base = np.array([(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2])
            if np.linalg.norm(base) > max(1.0, 0.5 * ext_):
                shift = Matrix.Translation(Vector((-base).tolist()))
                joined.transform(shift)
                self.report({'WARNING'}, 'the origin of the active object was %.0f m away from the model: its base is now '
                            'the bottom centre of the model' % np.linalg.norm(base))
        leaf = {i for i, m in enumerate(mats) if is_leaf_material(m)}
        if leaf and not leaf_t:
            self.report({'ERROR'}, 'leaf materials found but this unit has no tree to copy the leaf shader from')
            bpy.data.meshes.remove(joined)
            return {'CANCELLED'}
        used = used_names()
        mname = origin.name.split('.')[0]
        model_id = new_id('model_' + mname, used)
        render_id = new_id('render_' + mname, used)
        me = unweld(joined, render_id)
        bpy.data.meshes.remove(joined)
        # per-material vertex limit
        mi = np.empty(len(me.polygons), np.int32); me.polygons.foreach_get('material_index', mi)
        vm = collections.defaultdict(set)
        lv = np.empty(len(me.loops), np.int32); me.loops.foreach_get('vertex_index', lv)
        for k in range(len(mi)):
            vm[mi[k]].update(lv[3 * k: 3 * k + 3].tolist())
        big = {k: len(v) for k, v in vm.items() if len(v) >= 0xFFFF}
        if big:
            bpy.data.meshes.remove(me)
            self.report({'ERROR'}, 'too many vertices per material %s (max 65534): add a Decimate modifier' % big)
            return {'CANCELLED'}
        tex_dir = os.path.join(worldtools(context), 'nl_textures')
        cap = int(sc.nl_tex_max)
        game_mats = []
        for i, m in enumerate(mats):
            is_leaf = i in leaf
            tpl = (leaf_t if is_leaf else solid_t)[2]
            gm = tpl.copy()
            gm.name = new_id('mat_%s_%d' % (mname, i), used)
            gm['is_shared_asset'] = False
            gm['nl_made'] = 1
            node = gm.node_tree.nodes.get('DiffuseTextureSampler')
            tex_id = new_id('tex_%s_%d' % (mname, i), used)
            path = make_texture(m, is_leaf, tex_id, tex_dir, cap)
            bi, ai, _ = material_images(m)
            self.report({'INFO'}, 'material %s: %s, colour %s, alpha %s' % (m.name if m else '-', 'leaves' if is_leaf else 'solid',
                        bi.image.name if bi else 'none (flat colour)', ai.image.name if ai else '-'))
            img = bpy.data.images.load(path, check_existing=False)
            img.name = tex_id
            for k in node.image.keys():
                img[k] = node.image[k]
            img['is_shared_asset'] = False
            node.image = img
            game_mats.append(gm)
        me.materials.clear()
        for gm in game_mats:
            me.materials.append(gm)
        kind = sc.nl_col_kind
        if kind == 'AUTO':
            kind = 'OBJECTS' if col_objs else ('TRUNK' if leaf else 'BOX')
        if tpl_kind is not None:
            kind = 'NONE'            # a prop has its own physics (a box), no collision in the unit's soups
            vs = np.array([v.co[:] for v in me.vertices])
            me['nl_prop_tpl'] = '%08X' % tpl_kind      # a string: ids from 0x80000000 do not fit a Blender int
            me['nl_bmin'] = vs.min(0).tolist()
            me['nl_bmax'] = vs.max(0).tolist()
            me['nl_prop_mass'] = float(sc.nl_prop_mass)
        cme = collision_shape(kind, me, leaf, col_objs, origin, context)
        if cme and shift is not None and kind == 'OBJECTS':
            cme.transform(shift)          # *_COL objects were joined about the old origin
        tpl_inst = (leaf_t if leaf else solid_t)[0]
        me['nl_model_id'] = model_id
        me['nl_name'] = mname
        me['nl_kind'] = kind
        me['nl_inst'] = {k: pv(tpl_inst[k]) for k in tpl_inst.keys()}
        vs = [v.co for v in me.vertices]
        cen = sum(vs, Vector()) / len(vs)
        me['nl_center'] = list(cen)
        me['nl_radius'] = max((v - cen).length for v in vs)
        me['nl_info'] = '%d triangles, %d materials (%d leaf), %s' % (
            len(me.polygons), len(mats), len(leaf),
            'PROP like %08X' % tpl_kind if tpl_kind is not None else 'collision ' + kind)
        me.use_fake_user = True
        me['nl_unit'] = lst.name
        if cme:
            cme.name = 'nl_col_' + model_id
            cme['nl_col_of'] = me.name
            cme.use_fake_user = True
            me['nl_col'] = cme.name
        sc.nl_model = me.name
        me.nl_label = mname           # (saves the library)
        self.report({'INFO'}, 'prepared %s: %s' % (mname, me['nl_info']))
        return {'FINISHED'}


def rebase_materials(me, lst):
    """a model prepared in another unit: its materials made again from this unit's template material (the template's
    other textures, e.g. the specular map, may be a district texture of the other unit only: a reference the game would
    not find here); our colour texture and the material's id are kept"""
    if me.get('nl_unit') == lst.name or me.get('nl_game_kind'):
        return
    for k, gm in enumerate(me.materials):
        if gm is None or not gm.get('nl_made'):
            continue
        leaf = gm.get('shader_type') == LEAF_SHADER
        t = find_template(lst, LEAF_SHADER if leaf else SOLID_SHADER)
        if t is None:
            raise RuntimeError('this unit has no %s material to copy for model %s' % ('leaf' if leaf else 'solid', model_label(me)))
        old_node = gm.node_tree.nodes.get('DiffuseTextureSampler')
        img = old_node.image if old_node else None
        name = gm.name
        nm = t[2].copy()
        gm.name = name + '_old'
        nm.name = name
        nm['is_shared_asset'] = False
        nm['nl_made'] = 1
        node = nm.node_tree.nodes.get('DiffuseTextureSampler')
        if node is not None and img is not None:
            node.image = img
        nm.use_fake_user = True
        me.materials[k] = nm
        gm.use_fake_user = False
        if gm.users == 0:
            bpy.data.materials.remove(gm)
    me['nl_unit'] = lst.name


def place_copy(me, matrix_place, lst, used_index=None, into=None):
    """an instance of prepared model me placed with matrix_place (Blender, z up, model base at its origin); into: the
    collection to put it in (default lst: a static of the unit; NL_props for props)"""
    rebase_materials(me, lst)
    model_id = me['nl_model_id']
    emp = bpy.data.objects.new(model_id, None)
    for k, v in me['nl_inst'].items():
        emp[k] = v
    for k in ('model_samplers_names', 'model_SamplerStateIds', 'model_TextureIds', 'samplers_names', 'SamplerStateIds',
              'TextureIds', 'InstanceAdditiveAndAO', 'AdditiveIntensities'):
        if k in emp:       # the template object's own lightmap / AO data: not ours
            del emp[k]
    if 'diffuseTintColour' not in emp:
        emp['has_tint_data'] = False
    emp['is_shared_asset'] = False
    emp['model_has_tint_data'] = False
    emp['renderable_indices'] = [0, 0, 0, 255, 255, 255, 0]
    if len(emp.get('lod_distances', [])) != 7:
        emp['lod_distances'] = [40000.0, 160000.0, 360000.0, 640000.0, 1000000.0, 1440000.0, 1960000.0]
    empties = [o for o in lst.objects if o.type == 'EMPTY']
    emp['object_index'] = used_index if used_index is not None else max([o.get('object_index', 0) for o in empties] + [0]) + 1
    emp['unknown_0x8'] = max([o.get('unknown_0x8', 0) for o in empties] + [0]) + 1
    emp['nl_model'] = me.name
    emp.empty_display_type = 'ARROWS'
    emp.empty_display_size = 1.0
    emp.matrix_world = matrix_place @ RX
    ch = bpy.data.objects.new(me.name, me)
    ch['object_center'] = list(me['nl_center'])
    ch['object_radius'] = float(me['nl_radius'])
    ch['flags0'] = 0
    ch['flags1'] = -1
    ch['is_shared_asset'] = False
    ch['renderable_index'] = 0
    into = into or lst
    into.objects.link(emp)
    into.objects.link(ch)
    ch.parent = emp
    if me.get('nl_prop_tpl') is not None and into is not lst:
        emp['nl_prop'] = 1
    return emp


def yaw_of(rot):
    """the turn about the vertical (Blender z) of a rotation, its tilt dropped"""
    m = rot.to_matrix()
    for ax in ((1, 0, 0), (0, 1, 0)):
        v = m @ Vector(ax)
        if math.hypot(v.x, v.y) > 0.3:
            return math.atan2(v.y, v.x) - (0 if ax[0] else math.pi / 2)
    return 0.0


def yaw_matrix(loc, rot, scale, random_turn, seed):
    """an upright placement: only the turn about the vertical is kept (objects stand straight up)"""
    yaw = yaw_of(rot) if rot is not None else 0.0
    if random_turn:
        yaw += float(np.random.default_rng(seed).uniform(0, 2 * math.pi))
    m = Matrix.Translation(loc) @ Matrix.Rotation(yaw, 4, 'Z')
    if scale is not None:
        m = m @ Matrix.Diagonal(scale.to_4d())
    return m


def game_prop_model(e):
    """a 'model' standing for an existing game prop kind (a game bench, bin...): its copies are more instances of that
    very kind (same model, physics, breaking), nothing new is built; the mesh only shows it in Blender"""
    kind = '%08X' % id_int(e['PropObjectId'])
    name = 'nl_game_prop_' + kind
    me = bpy.data.meshes.get(name)
    if me is not None:
        return me
    bm = bmesh.new()
    for c in e.children:
        if c.type == 'MESH':
            m = c.data.copy()
            m.transform(c.matrix_parent_inverse @ c.matrix_basis)
            bm.from_mesh(m)
            bpy.data.meshes.remove(m)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me); bm.free()
    for c in e.children:
        if c.type == 'MESH':
            for mt in c.data.materials:
                if mt is not None and mt.name not in [x.name for x in me.materials if x]:
                    me.materials.append(mt)
            break
    vs = [v.co for v in me.vertices] or [Vector()]
    cen = sum(vs, Vector()) / len(vs)
    me['nl_game_kind'] = kind
    me['nl_prop_tpl'] = kind
    me['nl_model_id'] = 'game_prop_' + kind
    me['nl_name'] = 'game prop ' + kind
    me['nl_inst'] = {}
    me['nl_center'] = list(cen)
    me['nl_radius'] = max((v - cen).length for v in vs)
    me['nl_info'] = 'GAME PROP %s: copies break like the original' % kind
    me['nl_unit'] = ''
    me.use_fake_user = True
    return me


class NL_OT_replace(bpy.types.Operator):
    bl_idname = 'newlook.replace_selected'
    bl_options = {'REGISTER', 'UNDO'}       # its own undo step: Ctrl+Z after it is safe
    bl_label = 'Replace selected'
    bl_description = 'Selected game objects -> copies of the prepared model at their places (the old ones deleted)'

    def execute(self, context):
        sc = context.scene
        me = bpy.data.meshes.get(sc.nl_model)
        mc, lst, col = unit_collections()
        if not me or not me.get('nl_model_id') or not lst:
            self.report({'ERROR'}, 'open a unit and prepare a model first')
            return {'CANCELLED'}
        targets = set()
        for o in context.selected_objects:
            e = o if o.type == 'EMPTY' else o.parent
            if e and e.type == 'EMPTY' and e.name in lst.objects and not e.get('nl_model'):
                targets.add(e)
        if not targets:
            self.report({'ERROR'}, 'select game objects (or their meshes) of %s' % lst.name)
            return {'CANCELLED'}
        made = []
        for k, t in enumerate(sorted(targets, key=lambda o: o.name)):
            loc, rot, sca = (t.matrix_world @ RXI).decompose()
            is_prop = me.get('nl_prop_tpl') is not None
            m = yaw_matrix(loc, rot, sca if sc.nl_keep_scale and not is_prop else None, sc.nl_random_turn, k)
            idx = t.get('object_index')
            gx, gy, gz = loc.x, loc.z, -loc.y
            for ch in list(t.children):
                bpy.data.objects.remove(ch)
            bpy.data.objects.remove(t)
            e = place_copy(me, m, lst, None if is_prop else idx, nl_props_collection(context) if is_prop else None)
            if me.get('nl_kind') == 'TRUNK':
                e['nl_old_base'] = [gx, gy, gz]
            made.append(e)
        for o in context.selected_objects:
            o.select_set(False)
        for e in made:
            e.select_set(True)
        self.report({'INFO'}, 'replaced %d objects' % len(made))
        return {'FINISHED'}


class NL_OT_delete(bpy.types.Operator):
    bl_idname = 'newlook.delete_objects'
    bl_options = {'REGISTER', 'UNDO'}       # its own undo step: Ctrl+Z after it is safe
    bl_label = 'Delete game objects'
    bl_description = ('Delete the selected objects of the unit WITH their empty (deleting only the mesh leaves the '
                      'object in the game: the empty still names its model)')

    def execute(self, context):
        mc, lst, col = unit_collections()
        if not lst:
            self.report({'ERROR'}, 'open a unit first')
            return {'CANCELLED'}
        es = set()
        for o in context.selected_objects:
            e = o if o.type == 'EMPTY' else o.parent
            if e is not None and e.type == 'EMPTY' and e.name in lst.objects and not e.get('nl_anchor'):
                es.add(e)
        if not es:
            self.report({'ERROR'}, 'select objects of %s (props are not deleted here: in game, Ctrl+J, Del, bake)' % lst.name)
            return {'CANCELLED'}
        n = 0
        for e in es:
            meshes = [c for c in e.children if c.type == 'MESH']
            if meshes:
                # other instances of the same model may be dummies using these meshes: give the meshes to one of them
                base = e.name.split('.')[0]
                heir = next((x for x in lst.objects if x.type == 'EMPTY' and x not in es and x.name.split('.')[0] == base
                             and not any(c.type == 'MESH' for c in x.children)), None)
                if heir is not None:
                    for c in meshes:
                        mb = c.matrix_basis.copy()
                        c.parent = heir
                        c.matrix_basis = mb
                    meshes = []
            for c in list(e.children):
                if c in meshes or c.type != 'MESH':
                    bpy.data.objects.remove(c)
            bpy.data.objects.remove(e)
            n += 1
        self.report({'INFO'}, 'deleted %d objects (export & install to take them out of the game)' % n)
        return {'FINISHED'}


def copy_here(lst, me, loc, into=None):
    """an earlier copy of model me standing at loc (Blender) already"""
    for c in (lst, into):
        if c is None:
            continue
        for e in c.objects:
            if e.type == 'EMPTY' and e.get('nl_model') == me.name and not e.get('nl_anchor')                     and (e.matrix_world.translation - loc).length < 0.3:
                return e
    return None


class NL_OT_forget(bpy.types.Operator):
    bl_idname = 'newlook.forget_model'
    bl_options = {'REGISTER', 'UNDO'}
    bl_label = 'Forget model'
    bl_description = 'Take the chosen model out of the model library and this file (copies already placed stay)'

    def invoke(self, context, event):
        return context.window_manager.invoke_confirm(self, event)

    def execute(self, context):
        me = bpy.data.meshes.get(context.scene.nl_model)
        if not me or not me.get('nl_model_id'):
            return {'CANCELLED'}
        name = model_label(me)
        me['nl_forgotten'] = 1
        save_library()
        if me.users <= 1:                 # only its fake user: no copy uses it
            c = bpy.data.meshes.get(me.get('nl_col', ''))
            bpy.data.meshes.remove(me)
            if c is not None and c.users <= 1:
                bpy.data.meshes.remove(c)
        else:
            me.use_fake_user = False
            del me['nl_model_id']
        self.report({'INFO'}, 'forgot %s' % name)
        return {'FINISHED'}


class NL_OT_place(bpy.types.Operator):
    bl_idname = 'newlook.place_cursor'
    bl_options = {'REGISTER', 'UNDO'}       # its own undo step: Ctrl+Z after it is safe
    bl_label = 'Place at cursor'
    bl_description = 'One copy of the prepared model at the 3D cursor (its base on the cursor), standing upright'

    def execute(self, context):
        sc = context.scene
        me = bpy.data.meshes.get(sc.nl_model)
        mc, lst, col = unit_collections()
        if not me or not me.get('nl_model_id') or not lst:
            self.report({'ERROR'}, 'open a unit and prepare a model first')
            return {'CANCELLED'}
        cur = sc.cursor
        is_prop = me.get('nl_prop_tpl') is not None
        old = copy_here(lst, me, cur.location, bpy.data.collections.get('NL_props') if is_prop else None)
        if old is not None:
            self.report({'ERROR'}, 'a copy (%s) already stands at the cursor: move the cursor (two copies in one place '
                        'flicker in game)' % old.name)
            return {'CANCELLED'}
        # the cursor's own rotation is ignored: snapped to a surface it is tilted (a wall, a kerb edge)
        m = yaw_matrix(cur.location.copy(), None, None, sc.nl_random_turn, len(lst.objects))
        e = place_copy(me, m, lst, None, nl_props_collection(context) if me.get('nl_prop_tpl') is not None else None)
        for o in context.selected_objects:
            o.select_set(False)
        e.select_set(True)
        context.view_layer.objects.active = e
        return {'FINISHED'}


def soup_split(faces):
    """faces: [(tag0, tag1, [game xyz, ...])] -> groups with <= SOUP_MAX vertices and faces, < 400 m wide"""
    def nverts(g):
        return len({tuple(round(c, 3) for c in p) for f in g for p in f[2]})
    out = []
    stack = [faces]
    while stack:
        g = stack.pop()
        cs = np.array([np.mean(f[2], axis=0) for f in g])
        ext = cs.max(axis=0) - cs.min(axis=0)
        if len(g) <= SOUP_MAX and nverts(g) <= SOUP_MAX and ext.max() < 400:
            out.append(g)
            continue
        ax = int(np.argmax(ext))
        order = np.argsort(cs[:, ax], kind='stable')
        h = len(g) // 2
        stack.append([g[i] for i in order[:h]])
        stack.append([g[i] for i in order[h:]])
    return out


def soup_material(name):
    m = bpy.data.materials.get(name)
    if m is None:
        m = bpy.data.materials.new(name)
    return m


def build_collision(col, lst, report):
    """collision of every NewLook copy -> new soups in col (returned for removal after export); old trunk faces under
    replaced trees deleted from the game's soups"""
    soups = [o for o in col.objects if o.type == 'EMPTY' and o.name.startswith('PolygonSoup')]
    tpl = soups[0] if soups else None
    faces = []
    bases = []
    for e in lst.objects:
        if e.type != 'EMPTY' or not e.get('nl_model'):
            continue
        me = bpy.data.meshes.get(e['nl_model'])
        if not me:
            continue
        if e.get('nl_old_base'):
            bases.append(Vector(e['nl_old_base']))
        cme = bpy.data.meshes.get(me.get('nl_col', ''))
        if not cme:
            continue
        mw = e.matrix_world
        t0 = cme.attributes.get('nl_t0'); t1 = cme.attributes.get('nl_t1')
        for p in cme.polygons:
            pts = []
            for v in p.vertices:
                b = mw @ cme.vertices[v].co
                pts.append((b.x, b.z, -b.y))
            faces.append((t0.data[p.index].value if t0 else 0xC000, t1.data[p.index].value if t1 else 1, pts))
    removed = 0
    if bases:
        for s in soups:
            for ch in s.children:
                sm = ch.data
                names = [m.name.split('.')[0] if m else '' for m in sm.materials]
                bm = bmesh.new(); bm.from_mesh(sm)
                kill = []
                for f in bm.faces:
                    if f.material_index < len(names) and names[f.material_index].upper() == 'E000':
                        c = f.calc_center_median()
                        for b in bases:
                            if math.hypot(c.x - b.x, c.z - b.z) < 1.6 and b.y + 0.2 < c.y < b.y + 8:
                                kill.append(f); break
                if kill:
                    bmesh.ops.delete(bm, geom=kill, context='FACES_ONLY')
                    bm.to_mesh(sm)
                    removed += len(kill)
                bm.free()
    made = []
    if faces:
        groups = soup_split(faces)
        idx = max([int(o.name.replace('PolygonSoup', '').replace('_', '').split('.')[0]) for o in soups] + [-1]) + 1
        for g in groups:
            sm = bpy.data.meshes.new('PolygonSoupMesh_%03d' % idx)
            bm = bmesh.new()
            tl = bm.faces.layers.int.new('collision_tag1')
            ecl = [bm.faces.layers.int.new('edge_cosine%d' % k) for k in (1, 2, 3, 4)]
            vmap = {}
            tags = []
            for t0, t1, pts in g:
                vs = []
                for p in pts:
                    k = tuple(round(c, 3) for c in p)
                    if k not in vmap:
                        vmap[k] = bm.verts.new(p)
                    vs.append(vmap[k])
                if len(set(vs)) < 3:
                    continue
                try:
                    f = bm.faces.new(vs)
                except ValueError:
                    continue
                name = '%04X' % t0
                if name not in tags:
                    tags.append(name)
                f.material_index = tags.index(name)
                f[tl] = t1
                for l in ecl:
                    f[l] = 64
            bm.to_mesh(sm); bm.free()
            for n in tags:
                sm.materials.append(soup_material(n))
            emp = bpy.data.objects.new('PolygonSoup_%03d' % idx, None)
            if tpl:
                emp.matrix_world = tpl.matrix_world.copy()
            else:
                emp.rotation_euler = (math.radians(90), 0, 0)
            ob = bpy.data.objects.new('PolygonSoupMesh_%03d' % idx, sm)
            col.objects.link(emp); col.objects.link(ob)
            ob.parent = emp
            made += [emp, ob]
            idx += 1
    report({'INFO'}, 'collision: %d faces in %d new soups, %d old trunk faces removed' % (len(faces), len(made) // 2, removed))
    return made


def fold_moved_meshes(colls):
    """the exporter places an object by its EMPTY and ignores where its meshes were moved inside it (a click in the
    viewport picks the mesh, so G / R / S move the mesh only): a moved mesh's own transform goes to its empty
    (all the empty's meshes back to it). A fresh import has none moved. Returns the number of objects fixed."""
    I = Matrix.Identity(4)
    off = lambda m: max(abs(m[i][j] - I[i][j]) for i in range(4) for j in range(4))
    n = 0
    for c in colls:
        if c is None:
            continue
        for e in list(c.objects):
            if e.type != 'EMPTY':
                continue
            meshes = [x for x in e.children if x.type == 'MESH']
            moved = [x for x in meshes if off(x.matrix_parent_inverse @ x.matrix_basis) > 1e-5]
            if not moved:
                continue
            local = moved[0].matrix_parent_inverse @ moved[0].matrix_basis
            e.matrix_world = e.matrix_world @ local
            for x in meshes:
                x.matrix_parent_inverse = Matrix.Identity(4)
                x.matrix_basis = Matrix.Identity(4)
            n += 1
    return n


def pending_props():
    c = bpy.data.collections.get('NL_props')
    if not c:
        return []
    return [e for e in c.objects if e.type == 'EMPTY' and e.get('nl_prop') and not e.get('nl_done')
            and bpy.data.meshes.get(e.get('nl_model', ''))]


def ensure_anchors(lst, pend):
    """the exporter writes a model only if a static of the unit uses it: one tiny static (0.001 scale, at the first
    copy's place) per prop model keeps it in the unit; it stays in the scene (and in the unit) for later exports"""
    have = {e.get('nl_anchor') for e in lst.objects if e.type == 'EMPTY'}
    made = 0
    for e in pend:
        me = bpy.data.meshes[e['nl_model']]
        if me.name in have or me.get('nl_game_kind'):     # a game kind: its model is the game's
            continue
        a = place_copy(me, Matrix.Translation(e.matrix_world.translation) @ Matrix.Diagonal((0.001, 0.001, 0.001, 1.0)), lst)
        a['nl_anchor'] = me.name
        have.add(me.name)
        made += 1
    return made


def add_prop_kinds(context, path, pend):
    """after the export: new prop kinds (PropObject + box physics) and their instances into the exported unit"""
    sys.path.insert(0, worldtools(context))
    import importlib, bndw, propkind, props
    for m in (bndw, props, propkind):       # fresh code after fixes (Reload Scripts does not reload these)
        importlib.reload(m)
    ids, max_iid = propkind.used_ids(os.path.join(game_dir(context), 'HAWAII'))
    b = bndw.Bundle(path)
    by = collections.defaultdict(list)
    for e in pend:
        by[e['nl_model']].append(e)
    iid = max_iid + 1
    n_kinds = 0
    for mname, es in by.items():
        me = bpy.data.meshes[mname]
        if me.get('nl_game_kind'):
            kind = int(me['nl_game_kind'], 16)
            if b.find(kind) is None:
                raise RuntimeError('game prop %s is not in this unit' % me['nl_game_kind'])
            mats = []
            for e in es:
                G = BLENDER_TO_GAME @ e.matrix_world
                rows = [G.col[k].to_3d().normalized() for k in range(3)] + [G.col[3].to_3d()]
                mats.append(propkind.game_matrix(rows))
            iid = propkind.add_instances(b, kind, mats, iid) + 1
            continue
        model = id_int(me['nl_model_id'])
        if b.find(model) is None:
            raise RuntimeError('the model of %s is not in the exported unit' % me.get('nl_name', mname))
        tpl = me['nl_prop_tpl']; tpl = int(tpl, 16) if isinstance(tpl, str) else int(tpl) & 0xffffffff
        if b.find(tpl) is None:
            raise RuntimeError('the template prop kind %08X is not in this unit: prepare again with a prop of this unit' % tpl)
        kind = id_int(res_id('newlook_kind_' + me['nl_model_id']))
        if b.find(kind) is None:
            # GenesysObject ids of the game are all small (<= 0x2386EE over every bundle; a hashed one hung the game's
            # load, 2026-12-07): ours from 0x00300000 up (the game's own sequence ends near 0x239000)
            here = {r.id & 0xffffffff for r in b.res}
            phys = 0x00300000
            while phys in ids or phys in here:
                phys += 1
            if kind in ids or phys in ids:
                raise RuntimeError('prop kind id %08X / %08X already used elsewhere in the game' % (kind, phys))
            propkind.make_kind(b, tpl, model, kind, phys, me['nl_bmin'], me['nl_bmax'], me.get('nl_prop_mass') or None)
            n_kinds += 1
        mats = []
        for e in es:
            G = BLENDER_TO_GAME @ e.matrix_world
            rows = [G.col[k].to_3d().normalized() for k in range(3)] + [G.col[3].to_3d()]
            mats.append(propkind.game_matrix(rows))
        iid = propkind.add_instances(b, kind, mats, iid) + 1
    b.write(path)
    return n_kinds, len(pend)


class NL_OT_export(bpy.types.Operator):
    bl_idname = 'newlook.export_install'
    bl_options = {'REGISTER', 'UNDO'}       # its own undo step: Ctrl+Z after it is safe
    bl_label = 'Export & install'
    bl_description = 'Build collision, export the unit, check it and put it into HAWAII (game closed; backups kept)'

    def execute(self, context):
        sc = context.scene
        mc, lst, col = unit_collections()
        if not mc:
            self.report({'ERROR'}, 'open a unit first')
            return {'CANCELLED'}
        unit = mc.name.split('.')[0]
        src = sc.get('nl_src') or os.path.join(game_dir(context), 'HAWAII', unit + '.BNDL')
        sys.path.insert(0, addons_dir())
        from bundle_packer_unpacker import unpack_bundle_mw
        lib = os.path.join(addons_dir(), 'NeedForSpeedMostWanted2012', 'NFSMW_Library_PC', 'TRKs', unit)
        if os.path.isdir(lib):
            shutil.rmtree(lib)
        if unpack_bundle_mw(src, lib, 'IDs_' + unit + '.BNDL') == 1:
            self.report({'ERROR'}, 'could not unpack ' + src)
            return {'CANCELLED'}
        moved = fold_moved_meshes([lst, bpy.data.collections.get('NL_props')])
        if moved:
            context.view_layer.update()
            self.report({'INFO'}, '%d objects moved by their mesh: the move given to their empty' % moved)
        made = []
        lc = None
        if col:
            lc = context.view_layer.layer_collection.children[mc.name].children[col.name]
            was = (lc.hide_viewport, lc.exclude)
            lc.exclude = False
            lc.hide_viewport = False
            for o in col.objects:
                if o.type == 'EMPTY':
                    o.hide_set(False)
            made = build_collision(col, lst, self.report)
        meshed = {e.name.split('.')[0] for e in lst.objects if e.type == 'EMPTY'
                  and any(c.type == 'MESH' for c in e.children)}
        bare = [e.name for e in lst.objects if e.type == 'EMPTY' and e.name.split('.')[0] not in meshed]
        if bare:       # (a fresh import has none: every empty of the unit has its meshes)
            self.report({'ERROR'}, '%d objects have no mesh left but keep their empty, so they would STAY in the game (%s):'
                        ' select them in the Outliner and press Delete game objects' % (len(bare), ', '.join(bare[:5])))
            return {'CANCELLED'}
        pend = pending_props()
        if pend:
            ensure_anchors(lst, pend)
        # the exporter takes every top collection: others (your model's, NL_props) are switched off while it runs
        others = [l for l in context.view_layer.layer_collection.children if l.collection != mc and not l.exclude]
        for l in others:
            l.exclude = True
        out = os.path.join(worldtools(context), 'nl_out')
        if os.path.isdir(os.path.join(out, unit)):
            shutil.rmtree(os.path.join(out, unit))
        os.makedirs(out, exist_ok=True)
        # the exporter unpacks packed images to "textures\" next to the .blend, or next to Blender's current folder
        # when the .blend is not saved (Program Files: not writable). Unpack them ourselves into worldtools first.
        unp = os.path.join(worldtools(context), 'nl_textures', 'unpacked')
        for img in bpy.data.images:
            if img.packed_file is None:
                continue
            os.makedirs(unp, exist_ok=True)
            ext = os.path.splitext(img.filepath)[1] or '.png'
            path = os.path.join(unp, bpy.path.clean_name(img.name) + ext)
            with open(path, 'wb') as f:
                f.write(img.packed_file.data)
            img.filepath = path
            img.unpack(method='REMOVE')        # keep the file just written as its source
        cwd = os.getcwd()
        os.chdir(unp if os.path.isdir(unp) else out)
        try:
            r = bpy.ops.export_nfsmw.data(filepath=out + os.sep, pack_bundle_file=True, ignore_hidden_meshes=False)
        finally:
            os.chdir(cwd)
            for o in made:
                if o.type == 'MESH':
                    me = o.data
                    bpy.data.objects.remove(o)
                    bpy.data.meshes.remove(me)
                else:
                    bpy.data.objects.remove(o)
            if lc:
                lc.hide_viewport, lc.exclude = was
            for l in others:
                l.exclude = False
        new = os.path.join(out, unit, unit + '.BNDL')
        if 'FINISHED' not in r or not os.path.isfile(new):
            self.report({'ERROR'}, 'export failed: see Window > Toggle System Console')
            return {'CANCELLED'}
        if pend:
            try:
                nk, ni = add_prop_kinds(context, new, pend)
            except Exception as ex:
                self.report({'ERROR'}, 'props: %s (not installed)' % ex)
                return {'CANCELLED'}
            self.report({'INFO'}, 'props: %d new kinds, %d copies added' % (nk, ni))
        sys.path.insert(0, worldtools(context))
        import bndw
        nb = bndw.Bundle(new)
        a = {x.id & 0xffffffff for x in bndw.Bundle(src).res}
        b = {x.id & 0xffffffff for x in nb.res}
        lost = a - b
        if lost:
            self.report({'ERROR'}, '%d game resources would be lost: not installed (%s)' % (len(lost), new))
            return {'CANCELLED'}
        # an import must match a resource on all 64 bits: one whose low id is here but not the whole id hangs the
        # game's load (2026-12-07, a new prop's physics with the wrong high word)
        full = {x.id for x in nb.res}
        bad = ['%08X -> %016X' % (x.id & 0xffffffff, i) for x in nb.res for i, o in x.imports()
               if (i & 0xffffffff) in b and i not in full]
        st = [x.stream for x in nb.res]
        if st != sorted(st):
            bad.append('resource entries out of stream order')
        if bad:
            self.report({'ERROR'}, 'broken references in the unit (the game would hang loading): %s; not installed (%s)'
                        % (', '.join(bad[:4]), new))
            return {'CANCELLED'}
        if not sc.nl_install:
            self.report({'INFO'}, 'exported and checked (%d -> %d resources, none lost): %s' % (len(a), len(b), new))
            return {'FINISHED'}
        dst = os.path.join(game_dir(context), 'HAWAII', unit + '.BNDL')
        _PENDING.update(new=new, dst=dst, wt=worldtools(context), unit=unit, props=[e.name for e in pend])
        if game_running():
            msg = 'The game is running: %s will be installed by itself when you close the game' % unit
            self.report({'ERROR'}, msg)
            popup(msg, 'ERROR')
            if not bpy.app.timers.is_registered(_wait_and_install):
                bpy.app.timers.register(_wait_and_install, first_interval=3.0)
            return {'FINISHED'}
        msg = install_pending() + ' (%d -> %d resources)' % (len(a), len(b))
        popup(msg)
        self.report({'INFO'}, msg)
        return {'FINISHED'}


_PENDING = {}


def game_running():
    return 'NFS13.exe' in subprocess.run(['tasklist', '/FI', 'IMAGENAME eq NFS13.exe'], capture_output=True,
                                         text=True, creationflags=0x08000000).stdout


_STATUS = ['', 'INFO']


def popup(msg, icon='INFO'):
    """the message stays in the panel's "4. Game" box (no popup window: they are not safe from a timer)"""
    _STATUS[:] = [time.strftime('%H:%M ') + msg, icon]
    try:
        for w in bpy.context.window_manager.windows:
            for a in w.screen.areas:
                a.tag_redraw()
    except Exception:
        pass


def install_pending():
    """the exported unit into HAWAII (the original kept in orig the first time, the current one in nl_backup)"""
    P = dict(_PENDING)
    _PENDING.clear()
    unit, dst, new, wt = P['unit'], P['dst'], P['new'], P['wt']
    orig = os.path.join(wt, 'orig')
    os.makedirs(orig, exist_ok=True)
    if not os.path.exists(os.path.join(orig, unit + '.BNDL')):
        shutil.copy2(dst, os.path.join(orig, unit + '.BNDL'))
    bk = os.path.join(wt, 'nl_backup')
    os.makedirs(bk, exist_ok=True)
    shutil.copy2(dst, os.path.join(bk, '%s_%s.BNDL' % (unit, time.strftime('%Y%m%d_%H%M%S'))))
    shutil.copy2(new, dst)
    for n in P.get('props', []):
        e = bpy.data.objects.get(n)
        if e is not None:
            e['nl_done'] = 1         # in the game's unit now: not added again by later exports
    return 'installed %s; previous one in nl_backup, original in orig' % unit


def _wait_and_install():
    if not _PENDING:
        return None
    if game_running():
        return 3.0
    try:
        msg = install_pending()
        print('NewLook World:', msg)
        popup(msg + ' (game closed)', 'INFO')
    except Exception as ex:
        print('NewLook World: install failed:', ex)
        popup('install failed: %s' % ex, 'ERROR')
    return None


# ---------------------------------------------------------------- unit map (worldtools/unitmap.py output)

_MAP = {}


def unit_map(context):
    d = os.path.join(worldtools(context), 'unitmap')
    npz, png = os.path.join(d, 'unitmap_ids.npz'), os.path.join(d, 'unitmap.png')
    if not (os.path.isfile(npz) and os.path.isfile(png)):
        return None
    key = (npz, os.path.getmtime(npz))
    if _MAP.get('key') != key:
        z = np.load(npz)
        _MAP.update(key=key, ids=z['ids'], x0=float(z['x0']), z0=float(z['z0']), mpp=float(z['mpp']), png=png,
                    rot=int(z['rot']) if 'rot' in z.files else 0)
    return _MAP


def unit_at(M, u, v):
    """map image coordinates (0..1, v up) -> (unit or 0, game x, game z)"""
    ids = M['ids']
    H, W = ids.shape
    c, r = int(u * W), int((1.0 - v) * H)
    if not (0 <= c < W and 0 <= r < H):
        return 0, None, None
    if M.get('rot'):      # map turned 90 deg clockwise: row = x, column = (last - z)
        return int(ids[r, c]), M['x0'] + (r + 0.5) * M['mpp'], M['z0'] + (W - 1 - c + 0.5) * M['mpp']
    return int(ids[r, c]), M['x0'] + (c + 0.5) * M['mpp'], M['z0'] + (r + 0.5) * M['mpp']


def _close_window(win):
    wm = bpy.context.window_manager
    if win in list(wm.windows):
        with bpy.context.temp_override(window=win):
            bpy.ops.wm.window_close()
    return None


class NL_OT_map(bpy.types.Operator):
    bl_idname = 'newlook.unit_map'
    bl_label = 'Pick on map'
    bl_description = 'Open the unit map in a window: click a unit to set it (wheel: zoom, middle mouse: pan, Esc: close)'

    def execute(self, context):
        M = unit_map(context)
        if not M:
            self.report({'ERROR'}, 'no map yet: run  python worldtools\\unitmap.py  once')
            return {'CANCELLED'}
        img = bpy.data.images.get('nl_unitmap')
        if img is None or os.path.normcase(bpy.path.abspath(img.filepath)) != os.path.normcase(M['png']):
            if img:
                bpy.data.images.remove(img)
            img = bpy.data.images.load(M['png'])
            img.name = 'nl_unitmap'
        else:
            img.reload()
        _MAP['scene'] = context.scene.name
        before = set(context.window_manager.windows[:])
        bpy.ops.screen.userpref_show('INVOKE_DEFAULT')
        win = next((w for w in context.window_manager.windows if w not in before), None)
        if win is None:
            self.report({'ERROR'}, 'could not open a window (close the Preferences window first)')
            return {'CANCELLED'}
        area = win.screen.areas[0]
        area.type = 'IMAGE_EDITOR'
        area.spaces.active.image = img
        region = next(r for r in area.regions if r.type == 'WINDOW')
        with context.temp_override(window=win, area=area, region=region):
            bpy.ops.newlook.unit_map_pick('INVOKE_DEFAULT')
        return {'FINISHED'}


class NL_OT_map_pick(bpy.types.Operator):
    bl_idname = 'newlook.unit_map_pick'
    bl_label = 'Pick unit'
    bl_options = {'INTERNAL'}

    def invoke(self, context, event):
        self.win, self.area, self.fitted = context.window, context.area, 0
        context.window_manager.modal_handler_add(self)
        self.area.header_text_set('Click a unit (wheel: zoom, middle mouse: pan, Esc: close)')
        return {'RUNNING_MODAL'}

    def pick(self, context, event):
        u, v = context.region.view2d.region_to_view(event.mouse_region_x, event.mouse_region_y)
        return unit_at(_MAP, u, v)

    def modal(self, context, event):
        if self.win not in list(context.window_manager.windows) or context.area is None:
            return {'CANCELLED'}
        if self.fitted < 2:              # the region gets its size after the first redraw
            self.fitted += 1
            bpy.ops.image.view_all(fit_view=True)
        if event.type in {'ESC', 'RIGHTMOUSE'} and event.value == 'PRESS':
            bpy.app.timers.register(lambda w=self.win: _close_window(w), first_interval=0.05)
            return {'CANCELLED'}
        if event.type == 'MOUSEMOVE':
            n, x, z = self.pick(context, event)
            if x is not None:
                self.area.header_text_set('%s   (game x %.0f, z %.0f; Blender x %.0f, y %.0f)   click: choose, Esc: close'
                                          % ('Unit %d' % n if n else 'no unit', x, z, x, -z))
            return {'PASS_THROUGH'}
        if event.type == 'LEFTMOUSE' and event.value == 'PRESS':
            n, x, z = self.pick(context, event)
            if not n:
                return {'RUNNING_MODAL'}
            sc = bpy.data.scenes.get(_MAP.get('scene', '')) or context.scene
            sc.nl_unit = n
            for w in context.window_manager.windows:
                for a in w.screen.areas:
                    a.tag_redraw()
            self.report({'INFO'}, 'unit %d chosen: press Open unit' % n)
            bpy.app.timers.register(lambda w=self.win: _close_window(w), first_interval=0.05)
            return {'FINISHED'}
        return {'PASS_THROUGH'}


class NL_PT_panel(bpy.types.Panel):
    bl_label = 'NewLook World'
    bl_idname = 'NL_PT_world'
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = 'NewLook'

    def draw(self, context):
        sc = context.scene
        L = self.layout
        b = L.box(); b.label(text='1. Unit')
        b.prop(sc, 'nl_game_dir')
        r = b.row(); r.prop(sc, 'nl_unit'); r.operator('newlook.unit_map', text='', icon='WORLD')
        r.operator('newlook.open_unit')
        b = L.box(); b.label(text='2. Your model (select it, active = base)')
        b.prop(sc, 'nl_col_kind'); b.prop(sc, 'nl_tex_max')
        b.prop(sc, 'nl_prop')
        if sc.nl_prop:
            b.prop(sc, 'nl_prop_like')
            b.prop(sc, 'nl_prop_mass')
        b.operator('newlook.prepare_model')
        b = L.box(); b.label(text='3. Place')
        r = b.row(align=True); r.prop(sc, 'nl_model', text='Model')
        me = bpy.data.meshes.get(sc.nl_model)
        if me and me.get('nl_model_id'):
            r.operator('newlook.forget_model', text='', icon='X')
            b.prop(me, 'nl_label')
        if me and me.get('nl_info'):
            b.label(text=me['nl_info'])
        b.prop(sc, 'nl_keep_scale'); b.prop(sc, 'nl_random_turn'); b.prop(sc, 'nl_select_whole')
        r = b.row(); r.operator('newlook.replace_selected'); r.operator('newlook.place_cursor')
        b.operator('newlook.delete_objects', icon='TRASH')
        b = L.box(); b.label(text='4. Game')
        b.prop(sc, 'nl_install')
        b.operator('newlook.export_install')
        if _STATUS[0]:
            col_ = b.column()
            col_.alert = _STATUS[1] == 'ERROR'
            words, line = _STATUS[0].split(), ''
            for w in words:              # wrap the message over a few lines
                if len(line) + len(w) > 40:
                    col_.label(text=line); line = ''
                line += w + ' '
            col_.label(text=line)
        if _PENDING and bpy.app.timers.is_registered(_wait_and_install):
            b.label(text='waiting for the game to close...', icon='TIME')


classes = (NL_OT_map, NL_OT_map_pick, NL_OT_open, NL_OT_prepare, NL_OT_forget, NL_OT_replace, NL_OT_delete, NL_OT_place, NL_OT_export, NL_PT_panel)


_redirecting = [False]


@bpy.app.handlers.persistent
def nl_select_redirect(scene, depsgraph=None):
    """a selected mesh of the unit's statics (or of NL_props) -> its empty selected instead"""
    if _redirecting[0] or not getattr(scene, 'nl_select_whole', False):
        return
    ctx = bpy.context
    vl = getattr(ctx, 'view_layer', None)
    if vl is None or (ctx.mode if hasattr(ctx, 'mode') else 'OBJECT') != 'OBJECT':
        return
    mc, lst, col = unit_collections()
    keep = {c for c in (lst, bpy.data.collections.get('NL_props')) if c is not None}
    if not keep:
        return
    swap = []
    for o in vl.objects:
        if o.type == 'MESH' and o.select_get() and o.parent is not None and o.parent.type == 'EMPTY'                 and set(o.parent.users_collection) & keep:
            swap.append(o)
    if not swap:
        return
    _redirecting[0] = True
    try:
        act = vl.objects.active
        for o in swap:
            o.select_set(False)
            o.parent.select_set(True)
        if act in swap:
            vl.objects.active = act.parent
    finally:
        _redirecting[0] = False


def register():
    register_props()
    for c in classes:
        bpy.utils.register_class(c)
    if nl_select_redirect not in bpy.app.handlers.depsgraph_update_post:
        bpy.app.handlers.depsgraph_update_post.append(nl_select_redirect)
    if nl_library_on_load not in bpy.app.handlers.load_post:
        bpy.app.handlers.load_post.append(nl_library_on_load)
    bpy.app.timers.register(_load_library_soon, first_interval=1.0)


def unregister():
    for h in list(bpy.app.handlers.load_post):
        if getattr(h, '__name__', '') == 'nl_library_on_load':
            bpy.app.handlers.load_post.remove(h)
    for h in list(bpy.app.handlers.depsgraph_update_post):
        if getattr(h, '__name__', '') == 'nl_select_redirect':
            bpy.app.handlers.depsgraph_update_post.remove(h)
    for c in reversed(classes):
        bpy.utils.unregister_class(c)
    unregister_props()


if __name__ == '__main__':
    register()
