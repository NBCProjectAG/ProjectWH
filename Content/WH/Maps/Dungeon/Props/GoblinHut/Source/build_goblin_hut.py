"""Goblin cave hut: crude pit-house / ger hybrid with a narrow, dark entrance.

Run headless:
  blender --background --factory-startup --python build_goblin_hut.py
Writes GoblinHut_{Intact,Ruined}.blend/.fbx and preview PNGs next to this script.
Units: metres, Z up, origin = floor centre, entrance faces -Y.
"""
import bpy, bmesh, math, random, json
from mathutils import Vector, noise
from pathlib import Path

OUT = Path(__file__).resolve().parent
TAU = math.tau

# ---------------------------------------------------------------- shape constants
BASE_A, BASE_B = 1.88, 1.66          # base ellipse radii (x, y)
APEX = Vector((0.16, 0.22, 2.12))    # smoke-hole centre, off-centre on purpose
HOLE_R = 0.20
COVER_Z0 = 0.16                      # cover starts inside the mud berm
DOOR_THETA = -math.pi / 2            # entrance on -Y
DOOR_HALF_W = 0.34                   # half width of the door hole (m)
DOOR_H = 1.02                        # door hole height (m)
PORCH_LEN = 0.62
PORCH_HALF_W = 0.34                  # outer opening half width
PORCH_H = 0.90

RUIN = False
RUIN_THETA = math.radians(-15)       # collapsed sector (front-right)


def nz(x, y=0.0, z=0.0):
    return noise.noise(Vector((x, y, z)))


def wrap(a):
    return (a + math.pi) % TAU - math.pi


def smooth(e0, e1, x):
    s = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return s * s * (3 - 2 * s)


def base_radius(th):
    c, s = math.cos(th), math.sin(th)
    r = BASE_A * BASE_B / math.sqrt((BASE_B * c) ** 2 + (BASE_A * s) ** 2)
    return r * (1 + 0.07 * nz(1.3 * c, 1.3 * s, 0.5))


POLES = []  # frame pole angles, filled in build()


def sag_amount(th, t):
    if not POLES:
        return 0.0
    d = min(abs(wrap(th - p)) for p in POLES)
    gap = TAU / len(POLES)
    k = min(1.0, d / (gap * 0.5))
    return 0.10 * k ** 1.7 * math.sin(math.pi * min(1.0, max(0.0, t))) ** 0.6


def ruin_weight(th, t):
    if not RUIN:
        return 0.0
    w = math.exp(-(wrap(th - RUIN_THETA) / 0.85) ** 2)
    return w * smooth(0.10, 0.85, t)


def surface(th, t, sag=True, lump=True):
    """Outer skin of the hut. t: 0 = base ring, 1 = smoke-hole rim (can go past)."""
    tc = max(-0.2, min(1.0, t))
    f = 1 - max(tc, 0.0) ** 1.55
    r = HOLE_R + (base_radius(th) - HOLE_R) * f
    c, s = math.cos(th), math.sin(th)
    if lump:
        r += 0.08 * nz(1.6 * c + 3, 1.6 * s, 2.0 * tc) + 0.03 * nz(6 * c, 6 * s, 6 * tc + 4)
        # a caved-in spot where a pole slipped (back-left)
        r -= 0.16 * math.exp(-(wrap(th - 2.5) / 0.35) ** 2 - ((tc - 0.42) / 0.16) ** 2)
    if sag:
        r -= sag_amount(th, tc)
    w = ruin_weight(th, tc)
    r *= 1 - 0.38 * w
    cx = APEX.x * max(tc, 0.0)
    cy = APEX.y * max(tc, 0.0)
    z = COVER_Z0 + (APEX.z - COVER_Z0) * tc
    z -= 1.25 * w * tc
    if tc < 0:
        r = base_radius(th) + 0.02
    return Vector((cx + r * c, cy + r * s, z))


def surface_normal(th, t):
    p = surface(th, t)
    a = surface(th + 0.01, t) - p
    b = surface(th, t + 0.01) - p
    n = a.cross(b)
    if n.length < 1e-9:
        return Vector((math.cos(th), math.sin(th), 0))
    n.normalize()
    out = Vector((p.x - APEX.x * t, p.y - APEX.y * t, 0))
    return n if n.dot(out) >= 0 else -n


def skin_uv(th, t):
    r = HOLE_R + (0.5 * (BASE_A + BASE_B) - HOLE_R) * (1 - max(t, 0.0) ** 1.55)
    return (th * r, t * 2.5)


def in_door(th, z, pad=0.0):
    d = wrap(th - DOOR_THETA)
    r = base_radius(DOOR_THETA)
    half = (DOOR_HALF_W + pad + 0.035 * nz(z * 9, 1.7)) / r
    top = DOOR_H + pad + 0.05 * nz(d * 12, 4.1)
    if z > top:
        return False
    arch = math.sqrt(max(0.0, 1 - (max(z, 0) / top) ** 5))
    return abs(d) < half * (0.55 + 0.45 * arch)


def in_ruin_hole(th, t):
    if not RUIN:
        return False
    d = wrap(th - RUIN_THETA)
    e = 0.06 * nz(d * 7, t * 7, 9.3)
    return abs(d) < 0.62 + e - 0.25 * abs(t - 0.62) / 0.2 and 0.36 + e < t < 0.86 + e


# ---------------------------------------------------------------- materials
def noise_mat(name, cols, kind, inner=False):
    """Procedural stand-in material (preview environment only)."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.diffuse_color = (*cols[1], 1)
    nt = m.node_tree
    n, l = nt.nodes, nt.links
    n.clear()
    out = n.new('ShaderNodeOutputMaterial')
    bs = n.new('ShaderNodeBsdfPrincipled')
    l.new(bs.outputs['BSDF'], out.inputs['Surface'])
    if inner:
        bs.inputs['Base Color'].default_value = (*cols[0], 1)
        bs.inputs['Roughness'].default_value = 1.0
        return m
    tc = n.new('ShaderNodeTexCoord')
    scale = {'straw': 6, 'wood': 6, 'hide': 3.5, 'felt': 5, 'mud': 2.5, 'stone': 4, 'rope': 20, 'dirt': 1.5}[kind]
    big = n.new('ShaderNodeTexNoise')
    big.inputs['Scale'].default_value = scale
    big.inputs['Detail'].default_value = 6
    big.inputs['Roughness'].default_value = 0.65
    if kind == 'straw':
        st = n.new('ShaderNodeVectorMath'); st.operation = 'MULTIPLY'
        st.inputs[1].default_value = (9, 9, 0.6)
        l.new(tc.outputs['Object'], st.inputs[0]); l.new(st.outputs['Vector'], big.inputs['Vector'])
    else:
        l.new(tc.outputs['Object'], big.inputs['Vector'])
    ramp = n.new('ShaderNodeValToRGB')
    e = ramp.color_ramp.elements
    e[0].position, e[0].color = 0.30, (*cols[0], 1)
    e[1].position, e[1].color = 0.72, (*cols[2], 1)
    e.new(0.5).color = (*cols[1], 1)
    l.new(big.outputs['Fac'], ramp.inputs[0])
    # soot near the smoke hole, ground grime at the bottom
    sep = n.new('ShaderNodeSeparateXYZ')
    l.new(tc.outputs['Object'], sep.inputs[0])
    soot = n.new('ShaderNodeMapRange')
    soot.inputs['From Min'].default_value = 2.45
    soot.inputs['From Max'].default_value = 1.55
    soot.inputs['To Min'].default_value = 0.25
    soot.inputs['To Max'].default_value = 1.0
    l.new(sep.outputs['Z'], soot.inputs['Value'])
    grime = n.new('ShaderNodeMapRange')
    grime.inputs['From Min'].default_value = 0.0
    grime.inputs['From Max'].default_value = 0.55
    grime.inputs['To Min'].default_value = 0.45
    grime.inputs['To Max'].default_value = 1.0
    l.new(sep.outputs['Z'], grime.inputs['Value'])
    mul = n.new('ShaderNodeMath'); mul.operation = 'MULTIPLY'
    l.new(soot.outputs[0], mul.inputs[0]); l.new(grime.outputs[0], mul.inputs[1])
    mix = n.new('ShaderNodeMixRGB'); mix.blend_type = 'MULTIPLY'; mix.inputs[0].default_value = 1
    l.new(ramp.outputs['Color'], mix.inputs[1]); l.new(mul.outputs[0], mix.inputs[2])
    l.new(mix.outputs[0], bs.inputs['Base Color'])
    rough = n.new('ShaderNodeMapRange')
    rough.inputs['To Min'].default_value = 0.55 if kind in ('hide', 'stone') else 0.8
    rough.inputs['To Max'].default_value = 0.95
    l.new(big.outputs['Fac'], rough.inputs['Value']); l.new(rough.outputs[0], bs.inputs['Roughness'])
    fine = n.new('ShaderNodeTexNoise')
    fine.inputs['Scale'].default_value = {'straw': 90, 'wood': 60, 'hide': 45, 'felt': 160, 'mud': 30, 'stone': 25, 'rope': 140, 'dirt': 40}[kind]
    fine.inputs['Detail'].default_value = 4
    l.new(tc.outputs['Object'], fine.inputs['Vector'])
    bump = n.new('ShaderNodeBump')
    bump.inputs['Strength'].default_value = {'stone': 0.8, 'mud': 0.7, 'wood': 0.55}.get(kind, 0.35)
    bump.inputs['Distance'].default_value = 0.01
    l.new(fine.outputs['Fac'], bump.inputs['Height']); l.new(bump.outputs['Normal'], bs.inputs['Normal'])
    if kind == 'felt':
        bs.inputs['Sheen Weight'].default_value = 0.3
    return m


TEX = OUT / 'PolyHaven'   # CC0 photo textures (see PolyHaven/LICENSE.txt); bark = same set as GoblinCage

# surface slot -> (texture set, uses packed ARM, real tile size in metres, tint)
# Slot names are the Unreal material instance names, so the FBX maps 1:1.
SURFACES = {
    'BarkA':       ('bark_brown_02', False, 1.67, (0.60, 0.57, 0.53)),   # tint/scale match MI_GoblinCage_BarkA
    'BarkB':       ('bark_willow_02', False, 1.67, (0.60, 0.57, 0.53)),
    'Rope':        ('bark_willow_02', False, 1.67, (0.45, 0.38, 0.30)),  # same trick as MI_GoblinCage_Rope
    'Hessian':     ('hessian_230', True, 0.42, (0.42, 0.38, 0.32)),      # weave scaled up: coarse goblin sackcloth
    'Linen':       ('rough_linen', True, 0.38, (0.19, 0.15, 0.10)),  # white linen, so tint hard toward grubby yellow
    'Leather':     ('brown_leather', True, 0.40, (0.42, 0.36, 0.31)),
    'LeatherDark': ('fabric_leather_02', True, 0.50, (0.40, 0.36, 0.32)),
    'Thatch':      ('thatch_roof_angled', True, 0.65, (0.66, 0.58, 0.44)),
    'Mud':         ('brown_mud_02', True, 1.30, (0.62, 0.56, 0.50)),
    'Stone':       ('rock_surface', True, 0.35, (0.40, 0.38, 0.35)),
    'Soot':        ('brown_mud_02', True, 1.30, (0.03, 0.025, 0.02)),   # inner faces: nearly black
}

# legacy part keys -> (surface slot, vertex-colour tint that varies the photo texture per part)
KEYS = {
    'Wood': ('BarkA', (1.0, 1.0, 1.0)), 'Wood_Grey': ('BarkB', (0.92, 0.92, 0.9)), 'Rope': ('Rope', (1.0, 1.0, 1.0)),
    'Felt_Grey': ('Hessian', (1.0, 1.0, 1.0)), 'Felt_Moldy': ('Hessian', (0.78, 0.86, 0.66)),
    'Hide_Raw': ('Linen', (0.9, 0.84, 0.72)), 'Hide_Brown': ('Leather', (1.0, 1.0, 1.0)),
    'Hide_Dark': ('LeatherDark', (1.0, 1.0, 1.0)), 'Straw': ('Thatch', (1.0, 1.0, 1.0)),
    'Mud': ('Mud', (1.0, 1.0, 1.0)), 'Floor_Dirt': ('Mud', (0.35, 0.32, 0.3)), 'Stone': ('Stone', (1.0, 1.0, 1.0)),
    'Soot': ('Soot', (1.0, 1.0, 1.0)),
}


class Slot:
    def __init__(self, mat, tile, vc):
        self.mat, self.tile, self.vc = mat, tile, vc


def photo_mat(name, tex_set, packed, tint):
    """Blender preview of the Unreal material: UV photo texture x tint x vertex colour."""
    m = bpy.data.materials.new('MI_GoblinHut_' + name)
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    n.clear()
    out = n.new('ShaderNodeOutputMaterial')
    bs = n.new('ShaderNodeBsdfPrincipled')
    l.new(bs.outputs['BSDF'], out.inputs['Surface'])
    d = TEX / tex_set

    def img(suffix, color):
        t = n.new('ShaderNodeTexImage')
        t.image = bpy.data.images.load(str(d / ('%s_%s_2k.jpg' % (tex_set, suffix))), check_existing=True)
        t.image.colorspace_settings.name = 'sRGB' if color else 'Non-Color'
        return t
    bc = img('diff', True)
    vc = n.new('ShaderNodeVertexColor'); vc.layer_name = 'Col'
    mul = n.new('ShaderNodeMixRGB'); mul.blend_type = 'MULTIPLY'; mul.inputs[0].default_value = 1
    l.new(bc.outputs['Color'], mul.inputs[1]); l.new(vc.outputs['Color'], mul.inputs[2])
    mul2 = n.new('ShaderNodeMixRGB'); mul2.blend_type = 'MULTIPLY'; mul2.inputs[0].default_value = 1
    l.new(mul.outputs[0], mul2.inputs[1]); mul2.inputs[2].default_value = (*tint, 1)
    if packed:
        arm = img('arm', False)
        sep = n.new('ShaderNodeSeparateColor'); l.new(arm.outputs['Color'], sep.inputs[0])
        ao, rough = sep.outputs['Red'], sep.outputs['Green']
    else:
        ao, rough = img('ao', False).outputs['Color'], img('rough', False).outputs['Color']
    mao = n.new('ShaderNodeMixRGB'); mao.blend_type = 'MULTIPLY'; mao.inputs[0].default_value = 1
    l.new(mul2.outputs[0], mao.inputs[1]); l.new(ao, mao.inputs[2])
    l.new(mao.outputs[0], bs.inputs['Base Color']); l.new(rough, bs.inputs['Roughness'])
    # DirectX normal (what Unreal uses) -> flip green for Blender
    nm = img('nor_dx', False)
    sp = n.new('ShaderNodeSeparateColor'); l.new(nm.outputs['Color'], sp.inputs[0])
    inv = n.new('ShaderNodeMath'); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0
    l.new(sp.outputs['Green'], inv.inputs[1])
    cb = n.new('ShaderNodeCombineColor')
    l.new(sp.outputs['Red'], cb.inputs[0]); l.new(inv.outputs[0], cb.inputs[1]); l.new(sp.outputs['Blue'], cb.inputs[2])
    nmap = n.new('ShaderNodeNormalMap'); l.new(cb.outputs['Color'], nmap.inputs['Color'])
    l.new(nmap.outputs['Normal'], bs.inputs['Normal'])
    return m


MATS = {}


def build_materials():
    mats = {k: photo_mat(k, v[0], v[1], v[3]) for k, v in SURFACES.items()}
    for key, (surf, vc) in KEYS.items():
        MATS[key] = Slot(mats[surf], SURFACES[surf][2], vc)


# ---------------------------------------------------------------- mesh helpers
CATS = {}
ROOT = None


def grime(co):
    """Soot toward the smoke hole, ground dirt at the bottom, blotchy stains (baked AO is multiplied in later)."""
    soot = 0.3 + 0.7 * smooth(2.45, 1.55, co.z)
    dirt = 0.5 + 0.5 * smooth(0.0, 0.6, co.z)
    stain = 0.62 + 0.38 * smooth(-0.35, 0.35, nz(co.x * 2.3 + 11, co.y * 2.3, co.z * 2.3))
    streak = 0.85 + 0.15 * nz(co.x * 9, co.y * 9, co.z * 1.5)  # drips run downward
    return soot * dirt * stain * streak


def add_mesh(name, verts, faces, slots, cat, smooth_shade=True, face_mat=None, uv=None, uv_faces=None):
    """uv / uv_faces are in metres (per vertex / per face corner); scaled by the slot's tile size.
    Without either, a box projection is used. Writes a 'Col' corner colour = part tint x grime."""
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], faces)
    for sl in slots:
        me.materials.append(sl.mat)
    if face_mat:
        for p, mi in zip(me.polygons, face_mat):
            p.material_index = mi
    for p in me.polygons:
        p.use_smooth = smooth_shade
    main = slots[0]
    scale = 1.0 / main.tile
    off = (random.random(), random.random())
    me.uv_layers.new(name='UVMap')
    me.color_attributes.new('Col', 'BYTE_COLOR', 'CORNER')
    # fetch both only after creating both: adding a layer reallocates the other's data
    lay = me.uv_layers['UVMap']
    col = me.color_attributes['Col']
    shade = random.uniform(0.82, 1.06)
    tint = [c * shade for c in main.vc]
    for pi, poly in enumerate(me.polygons):
        nrm = poly.normal
        ax = max(range(3), key=lambda i: abs(nrm[i]))
        for k, li in enumerate(poly.loop_indices):
            vi = me.loops[li].vertex_index
            co = me.vertices[vi].co
            if uv_faces is not None:
                u, v = uv_faces[pi][k]
            elif uv is not None:
                u, v = uv[vi]
            else:
                u, v = [(co.y, co.z), (co.x, co.z), (co.x, co.y)][ax]
            lay.data[li].uv = (u * scale + off[0], v * scale + off[1])
            g = grime(co)
            col.data[li].color = (min(1, tint[0] * g), min(1, tint[1] * g), min(1, tint[2] * g), 1.0)
    me.validate(clean_customdata=False)
    me.update()
    o = bpy.data.objects.new(name, me)
    CATS[cat].objects.link(o)
    o['part'] = cat
    o.parent = ROOT
    return o


def solidify(o, thick, offset=-1.0, inner_mat=True):
    s = o.modifiers.new('Thickness', 'SOLIDIFY')
    s.thickness = thick
    s.offset = offset
    s.use_even_offset = False
    if inner_mat:
        s.material_offset = len(o.data.materials) - 1
        s.material_offset_rim = len(o.data.materials) - 1
    return s


def tube(name, path, r0, r1, mat, cat='Frame', sides=8, cap=True):
    """Crooked branch / rope along a polyline, radius tapering r0 -> r1. UV: V runs along the branch."""
    path = [Vector(p) for p in path]
    verts, faces, uvf = [], [], []
    tang = [(path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized() for i in range(len(path))]
    ref = Vector((0, 0, 1)) if abs(tang[0].z) < 0.9 else Vector((1, 0, 0))
    nrm = tang[0].cross(ref).normalized()
    seed = random.uniform(0, 100)
    along = [0.0]
    for i in range(1, len(path)):
        along.append(along[-1] + (path[i] - path[i - 1]).length)
    circ = TAU * (r0 + r1) * 0.5
    for i, p in enumerate(path):
        t = tang[i]
        nrm = (nrm - t * nrm.dot(t)).normalized()
        bi = t.cross(nrm)
        u = i / (len(path) - 1)
        rad = r0 + (r1 - r0) * u
        for k in range(sides):
            a = TAU * k / sides
            rr = rad * (1 + 0.12 * nz(seed + u * 6, k * 0.7))
            verts.append(p + (nrm * math.cos(a) + bi * math.sin(a)) * rr)
    n = len(path)
    for i in range(n - 1):
        for k in range(sides):
            a = i * sides + k
            b = i * sides + (k + 1) % sides
            faces.append((a, b, b + sides, a + sides))
            u0, u1 = circ * k / sides, circ * (k + 1) / sides
            uvf.append([(u0, along[i]), (u1, along[i]), (u1, along[i + 1]), (u0, along[i + 1])])
    if cap:
        for ring in (list(reversed(range(sides))), [(n - 1) * sides + k for k in range(sides)]):
            faces.append(tuple(ring))
            uvf.append([(r0 * math.cos(TAU * (j % sides) / sides), r0 * math.sin(TAU * (j % sides) / sides)) for j in ring])
    return add_mesh(name, verts, faces, [mat], cat, uv_faces=uvf)


def crooked(a, b, segs=7, wobble=0.05, seed=None):
    a, b = Vector(a), Vector(b)
    seed = random.uniform(0, 100) if seed is None else seed
    d = (b - a)
    side = d.cross(Vector((0, 0, 1)))
    if side.length < 1e-6:
        side = Vector((1, 0, 0))
    side.normalize()
    up = side.cross(d).normalized()
    pts = []
    for i in range(segs + 1):
        u = i / segs
        env = math.sin(math.pi * u)
        p = a + d * u + side * wobble * env * nz(seed, u * 2.5) * 2 + up * wobble * env * nz(seed + 7, u * 2.5) * 2
        pts.append(p)
    return pts


def rope(name, pts, r=0.013):
    return tube(name, pts, r, r * 0.9, MATS['Rope'], 'Bindings', sides=6, cap=False)


def wrap_lash(center, axis, radius, turns=4, length=0.09):
    axis = Vector(axis).normalized()
    q = axis.to_track_quat('Z', 'Y')
    pts = []
    steps = turns * 10
    for k in range(steps + 1):
        u = k / steps
        a = u * turns * TAU
        pts.append(Vector(center) + q @ Vector((radius * math.cos(a), radius * math.sin(a), length * (u - 0.5))))
    rope('Lashing', pts, 0.011)
    tail = [pts[-1], pts[-1] + q @ Vector((0.03, 0.01, -0.06)), pts[-1] + q @ Vector((0.04, -0.01, -0.16))]
    rope('Lashing_Tail', tail, 0.009)


def rock(name, center, size, mat, cat='Stones', squash=0.5):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.0)
    seed = random.uniform(0, 100)
    sx, sy = size * random.uniform(0.8, 1.3), size * random.uniform(0.7, 1.1)
    rot = random.uniform(0, TAU)
    verts = []
    for v in bm.verts:
        p = v.co.copy()
        p *= 1 + 0.35 * nz(p.x * 1.1 + seed, p.y * 1.1, p.z * 1.1)
        p = Vector((p.x * sx, p.y * sy, p.z * size * squash))
        c, s = math.cos(rot), math.sin(rot)
        p = Vector((p.x * c - p.y * s, p.x * s + p.y * c, p.z))
        verts.append(Vector(center) + p)
    faces = [[v.index for v in f.verts] for f in bm.faces]
    bm.free()
    return add_mesh(name, verts, faces, [mat], cat)


# ---------------------------------------------------------------- hut parts
def build_berm():
    """Mud-and-stone ring around the base (pit-house rim), open at the door."""
    nth, nc = 140, 8
    gap = 0.28
    verts, faces, uv = [], [], []
    ths = []
    for i in range(nth + 1):
        d = gap + (TAU - 2 * gap) * i / nth
        ths.append(DOOR_THETA + d)
    for i, th in enumerate(ths):
        endfade = min(1.0, min(i, nth - i) / 6)
        r_in = base_radius(th) - 0.14
        width = 0.62 + 0.12 * nz(math.cos(th) * 2, math.sin(th) * 2, 3)
        h = (0.38 + 0.13 * nz(math.cos(th) * 2, math.sin(th) * 2, 7) + 0.07 * nz(th * 4, 2, 9)) * (0.35 + 0.65 * endfade)
        for j in range(nc + 1):
            s = j / nc
            r = r_in + width * s
            z = h * math.sin(math.pi * min(1, s * 1.15)) ** 0.7 if s < 0.87 else 0.0
            z += 0.05 * nz(th * 7, s * 4, 1) + 0.025 * nz(th * 19, s * 9, 4)
            r += 0.08 * nz(th * 4, s * 2, 2) * s
            verts.append(Vector((r * math.cos(th), r * math.sin(th), max(z, -0.02))))
            uv.append((th * 1.9, s * width))
    for i in range(nth):
        for j in range(nc):
            a = i * (nc + 1) + j
            faces.append((a, a + 1, a + nc + 2, a + nc + 1))  # outward (UE culls back faces)
    add_mesh('Mud_Berm', verts, faces, [MATS['Mud']], 'Earth', uv=uv)
    # stones pushed into the berm, heavier around the entrance
    for k in range(44):
        th = DOOR_THETA + random.uniform(gap + 0.05, TAU - gap - 0.05)
        r = base_radius(th) + random.uniform(-0.05, 0.62)
        rock('Berm_Stone', (r * math.cos(th), r * math.sin(th), random.uniform(0.0, 0.22)),
             random.choice([0.07, 0.09, 0.12, 0.15, 0.2]) * random.uniform(0.8, 1.2), MATS['Stone'])
    for side in (-1, 1):
        for k in range(5):
            x = side * (PORCH_HALF_W + 0.12 + random.uniform(0, 0.18))
            y = -base_radius(DOOR_THETA) - random.uniform(0.0, PORCH_LEN + 0.15)
            rock('Door_Stone', (x, y, random.uniform(0.04, 0.12)), random.uniform(0.11, 0.2), MATS['Stone'])


def build_floor():
    verts, faces = [Vector((0, 0, 0.004))], []
    n = 48
    for i in range(n):
        th = TAU * i / n
        r = base_radius(th) - 0.05
        verts.append(Vector((r * math.cos(th), r * math.sin(th), 0.004)))
    for i in range(n):
        faces.append((0, 1 + i, 1 + (i + 1) % n))
    add_mesh('Floor_Dirt_Inside', verts, faces, [MATS['Floor_Dirt']], 'Earth')


def build_frame():
    for idx, th in enumerate(POLES):
        if in_door(th, 0.5, 0.02):
            continue
        broken = RUIN and ruin_weight(th, 0.6) > 0.55
        n_in = 0.07
        pts = []
        for i in range(13):
            t = -0.06 + 1.06 * i / 12
            p = surface(th, t, sag=False) - surface_normal(th, max(t, 0)) * n_in
            pts.append(p)
        # poles poke out of the smoke hole at messy angles
        d = (pts[-1] - pts[-3]).normalized()
        d = (d + Vector((random.uniform(-.25, .25), random.uniform(-.25, .25), random.uniform(0, .3)))).normalized()
        ext = random.uniform(0.25, 0.65)
        pts += [pts[-1] + d * ext * 0.5, pts[-1] + d * ext]
        r0 = random.uniform(0.045, 0.07) * (1.35 if idx % 5 == 2 else 1)
        if broken:
            cut = random.randint(5, 7)
            tube('Pole_Snapped_Stump', pts[:cut], r0, r0 * 0.8, MATS['Wood'])
            a = pts[cut - 1] + Vector((0, 0, -0.1))
            far = Vector((math.cos(th) * 2.4, math.sin(th) * 2.4, 0.06))
            tube('Pole_Fallen', crooked(a, far, 6, 0.04), r0 * 0.8, r0 * 0.5, MATS['Wood'], 'Debris')
            continue
        tube('Frame_Pole', pts, r0, r0 * 0.55, random.choice([MATS['Wood'], MATS['Wood_Grey']]))
    # bundle lashing at the apex
    if not RUIN or True:
        c = APEX + Vector((0, 0, -0.04))
        wrap_lash(c, (0, 0, 1), HOLE_R + 0.06, turns=3, length=0.12)


def build_cover():
    """Continuous felt underlayer (keeps the inside pitch black) + overlapping hide patches."""
    nth, nt = 84, 26
    verts, faces, uvf = [], [], []
    for j in range(nt + 1):
        t = j / nt
        for i in range(nth):
            th = TAU * i / nth
            verts.append(surface(th, t))
    for j in range(nt):
        for i in range(nth):
            th = TAU * (i + 0.5) / nth
            t = (j + 0.5) / nt
            pc = surface(th, t)
            if in_door(th, pc.z, 0.0) or in_ruin_hole(th, t):
                continue
            a = j * nth + i
            b = j * nth + (i + 1) % nth
            faces.append((a, b, b + nth, a + nth))
            t0, t1 = j / nt, (j + 1) / nt
            th0, th1 = TAU * i / nth, TAU * (i + 1) / nth
            uvf.append([skin_uv(th0, t0), skin_uv(th1, t0), skin_uv(th1, t1), skin_uv(th0, t1)])
    o = add_mesh('Cover_Felt_Under', verts, faces, [MATS['Felt_Grey'], MATS['Soot']], 'Cover', uv_faces=uvf)
    solidify(o, 0.025)

    rows = [(0.0, 0.34, 7), (0.27, 0.58, 6), (0.50, 0.80, 5), (0.72, 1.0, 4)]
    hide_mats = ['Felt_Grey', 'Felt_Moldy', 'Hide_Raw', 'Hide_Brown', 'Felt_Grey', 'Hide_Raw', 'Hide_Dark']
    pid = 0
    for row, (t0, t1, count) in enumerate(rows):
        start = random.uniform(0, TAU)
        widths = [random.uniform(0.7, 1.3) for _ in range(count)]
        tot = sum(widths)
        acc = start
        for k in range(count):
            w = TAU * widths[k] / tot
            th0, th1 = acc - 0.10, acc + w + 0.10
            acc += w
            if random.random() < 0.12 and row > 0:
                continue  # missing patch: felt shows through
            mat = MATS[random.choice(hide_mats)]
            off = 0.018 + 0.014 * row + 0.005 * (k % 2)
            seed = random.uniform(0, 100)
            skew = random.uniform(-0.22, 0.22)  # patches hung crooked, not on a grid
            pt0 = t0 + random.uniform(-0.03, 0.03)
            nu = max(8, int((th1 - th0) * 1.4 / 0.04))
            nv = max(6, int((t1 - pt0) * 34))

            # ragged outline: remap grid so edges follow noise (no stair-stepped notches)
            def edge(x, salt):
                e = 0.05 * abs(nz(seed + salt, x * 6)) + 0.035 * abs(nz(seed + salt + 9, x * 19))
                if nz(seed + salt + 4, x * 4) > 0.45:
                    e += 0.12 * (nz(seed + salt + 4, x * 4) - 0.45) * 4  # occasional deep tear
                return e

            pv, pf, puv = [], [], []
            for j in range(nv + 1):
                v0 = j / nv
                for i in range(nu + 1):
                    u0 = i / nu
                    eb, et = edge(u0, 1), edge(u0, 2)
                    v = eb + (1 - eb - et) * v0
                    el, er = edge(v, 3), edge(v, 5)
                    u = el + (1 - el - er) * u0
                    t = pt0 + (t1 - pt0) * v
                    th = th0 + (th1 - th0) * u + skew * (v - 0.5)
                    p = surface(th, t) + surface_normal(th, t) * off
                    # bottom edge of each patch hangs loose
                    hang = (1 - v) ** 3 * (0.03 + 0.03 * nz(seed + u * 5, 1))
                    p += surface_normal(th, t) * hang
                    p.z -= 0.025 * (1 - v) ** 4
                    pv.append(p)
                    puv.append(skin_uv(th, t))
            for j in range(nv):
                for i in range(nu):
                    a = j * (nu + 1) + i
                    pc = (pv[a] + pv[a + nu + 2]) / 2
                    th = math.atan2(pc.y, pc.x)
                    v = (j + 0.5) / nv
                    t = pt0 + (t1 - pt0) * v
                    if in_door(th, pc.z, 0.03) or in_ruin_hole(th, t):
                        continue
                    if random.random() < 0.004:
                        continue  # small rips
                    pf.append((a, a + 1, a + nu + 2, a + nu + 1))
            po = add_mesh('Cover_Patch_%02d' % pid, pv, pf, [mat, MATS['Soot']], 'Cover', uv=puv)
            solidify(po, 0.008)
            pid += 1
            # a few clumsy, unevenly spaced stitches along the left edge
            if random.random() < 0.5:
                t = pt0 + random.uniform(0.06, 0.12)
                while t < t1 - 0.08:
                    v = (t - pt0) / (t1 - pt0)
                    tha = th0 + 0.11 + skew * (v - 0.5)
                    l1, l2 = random.uniform(0.02, 0.05), random.uniform(0.03, 0.07)
                    p1 = surface(tha - l1, t) + surface_normal(tha, t) * (off + 0.01)
                    p2 = surface(tha + l2, t + random.uniform(-0.02, 0.035)) + surface_normal(tha, t) * (off + 0.012)
                    t += random.uniform(0.04, 0.11)
                    if random.random() < 0.2:
                        continue
                    if in_door(tha, p1.z, 0.08) or in_ruin_hole(tha, t):
                        continue
                    rope('Stitch', [p1, (p1 + p2) / 2 + surface_normal(tha, t) * 0.006, p2], 0.0045)


def build_thatch():
    """Two shaggy straw tiers around the smoke hole (pit-house roof), ragged fringe."""
    nth, nv = 150, 8
    for tier, (tb, tt, off0) in enumerate([(0.60, 0.86, 0.085), (0.80, 1.0, 0.13)]):
        verts, faces, uvf = [], [], []
        bottoms = []
        for i in range(nth):
            b = tb - 0.04 * abs(nz(i * 0.21, 3.3 + tier)) - 0.09 * max(0.0, nz(i * 0.9, 7.1 + tier))
            bottoms.append(b)
        for j in range(nv + 1):
            v = j / nv
            for i in range(nth):
                th = TAU * i / nth
                t = bottoms[i] + (tt - bottoms[i]) * v
                # bundled straw: ridges running downslope
                off = off0 + 0.035 * (1 - v) + 0.018 * nz(th * 22, 0.3 * v, 8 + tier) + 0.012 * nz(th * 55, v, 3)
                p = surface(th, t) + surface_normal(th, t) * off
                p.z -= 0.06 * (1 - v) ** 2  # straw droops at the tips
                verts.append(p)
        for j in range(nv):
            for i in range(nth):
                th = TAU * (i + 0.5) / nth
                if RUIN and abs(wrap(th - RUIN_THETA)) < 0.7 + 0.1 * nz(i * 0.5, 2 + tier):
                    continue
                a = j * nth + i
                b = j * nth + (i + 1) % nth
                faces.append((a, b, b + nth, a + nth))
                i1 = (i + 1) % nth
                ta = [bottoms[i] + (tt - bottoms[i]) * jj / nv for jj in (j, j + 1)]
                tb_ = [bottoms[i1] + (tt - bottoms[i1]) * jj / nv for jj in (j, j + 1)]
                th0, th1 = TAU * i / nth, TAU * (i + 1) / nth
                uvf.append([skin_uv(th0, ta[0]), skin_uv(th1, tb_[0]), skin_uv(th1, tb_[1]), skin_uv(th0, ta[1])])
        o = add_mesh('Thatch_Tier_%d' % tier, verts, faces, [MATS['Straw'], MATS['Soot']], 'Cover', uv_faces=uvf)
        solidify(o, 0.04)
    # loose straw tufts stuffed into gaps further down
    for k in range(10):
        th = random.uniform(0, TAU)
        if abs(wrap(th - DOOR_THETA)) < 0.5 or (RUIN and abs(wrap(th - RUIN_THETA)) < 0.8):
            continue
        t = random.uniform(0.35, 0.65)
        base = surface(th, t) + surface_normal(th, t) * 0.07
        for s in range(5):
            d = surface_normal(th, t) * 0.5 + Vector((random.uniform(-.4, .4), random.uniform(-.4, .4), random.uniform(-.6, .1)))
            tube('Straw_Tuft', [base, base + d.normalized() * random.uniform(0.12, 0.22)], 0.012, 0.003,
                 MATS['Straw'], 'Cover', sides=4)


def build_bindings():
    # sagging rope bands (ger style), tied off at the door posts
    for band, t_mid in enumerate((0.24, 0.55)):
        pts = []
        tilt = random.uniform(0, TAU)
        for i in range(97):
            th = DOOR_THETA + 0.30 + (TAU - 0.60) * i / 96
            t = t_mid + 0.05 * math.sin(th + tilt) + 0.015 * nz(th * 3, band)  # tied on crooked
            if in_ruin_hole(th, t + 0.02) or (band == 1 and 1.2 < wrap(th - DOOR_THETA) < 1.9):
                if len(pts) > 2:
                    rope('Rope_Band', pts, 0.016)
                pts = []
                continue
            off = 0.085 + 0.012 * nz(th * 4, t)
            pts.append(surface(th, t) + surface_normal(th, t) * off)
        if len(pts) > 2:
            rope('Rope_Band', pts, 0.016)
    # tie-down ropes from the top to weight stones on the berm
    for k, th in enumerate([0.35, 1.55, 2.6, 3.7, 5.3]):
        if RUIN and abs(wrap(th - RUIN_THETA)) < 0.6:
            continue
        pts = [surface(th, t) + surface_normal(th, t) * 0.10 for t in [0.93, 0.8, 0.65, 0.5, 0.35, 0.2, 0.06]]
        r = base_radius(th) + 0.42
        end = Vector((r * math.cos(th), r * math.sin(th), 0.22))
        pts.append(end)
        rope('Rope_TieDown', pts, 0.013)
        rock('TieDown_Weight', end + Vector((0, 0, -0.05)), random.uniform(0.17, 0.24), MATS['Stone'])


def build_weight_poles():
    """Branches leaned over the hides to pin them down (adds crude silhouette)."""
    for k in range(9):
        th = random.uniform(0, TAU)
        if abs(wrap(th - DOOR_THETA)) < 0.55:
            continue
        r = base_radius(th) + random.uniform(0.30, 0.48)
        a = Vector((r * math.cos(th), r * math.sin(th), 0.05))
        th2 = th + random.uniform(-0.35, 0.35)
        tt = random.uniform(0.62, 0.95)
        if RUIN and abs(wrap(th2 - RUIN_THETA)) < 0.7:
            tt = random.uniform(0.25, 0.40)
        b = surface(th2, tt) + surface_normal(th2, tt) * 0.13
        over = (b - a).normalized() * random.uniform(0.1, 0.45)
        tube('Weight_Pole', crooked(a, b + over, 7, 0.045), random.uniform(0.035, 0.05), 0.022,
             random.choice([MATS['Wood'], MATS['Wood_Grey']]))


def build_entrance():
    """Low, narrow porch tunnel with a crooked frame and a hide flap half-closing it."""
    rd = base_radius(DOOR_THETA)
    yw = -rd + 0.10        # wall line at the door
    yf = -rd - PORCH_LEN   # front of porch
    hw = PORCH_HALF_W
    wood = MATS['Wood']
    # door frame posts at the hut wall (lean in like the wall does)
    for side, h in ((-1, 1.12), (1, 1.06)):
        x = side * (DOOR_HALF_W + 0.05)
        tube('Door_Post', crooked((x, yw - 0.02, -0.05), (x * 0.92, yw + 0.30, h), 6, 0.03), 0.055, 0.045, wood)
    tube('Door_Lintel', crooked((-DOOR_HALF_W - 0.2, yw + 0.24, 1.10), (DOOR_HALF_W + 0.22, yw + 0.26, 1.03), 5, 0.025),
         0.045, 0.04, MATS['Wood_Grey'])
    # front posts: uneven heights, one leaning
    fl = Vector((-hw - 0.02, yf, PORCH_H + 0.03))
    fr = Vector((hw + 0.04, yf + 0.05, PORCH_H - 0.06))
    tube('Porch_Post', crooked((-hw - 0.06, yf - 0.02, -0.05), fl + Vector((0, 0, 0.06)), 5, 0.025), 0.05, 0.04, wood)
    tube('Porch_Post', crooked((hw + 0.12, yf - 0.04, -0.05), fr + Vector((0, 0, 0.06)), 5, 0.03), 0.048, 0.04, wood)
    tube('Porch_Lintel', crooked(fl + Vector((-0.14, 0, 0.0)), fr + Vector((0.16, 0, 0.01)), 5, 0.02), 0.04, 0.035, wood)
    wrap_lash(fl, (1, 0, 0), 0.06, 3, 0.08)
    wrap_lash(fr, (1, 0, 0), 0.06, 3, 0.08)
    back_z = 1.20
    # roof sticks from hut wall down to the front lintel
    for k in range(6):
        x = -hw - 0.05 + (2 * hw + 0.12) * k / 5 + random.uniform(-0.03, 0.03)
        a = Vector((x * 1.1, yw + 0.35, back_z + random.uniform(-0.03, 0.05)))
        b = Vector((x, yf - 0.12, PORCH_H + 0.05 - 0.04 * (x > 0)))
        tube('Porch_Roof_Stick', crooked(a, b, 4, 0.02), 0.028, 0.022, MATS['Wood_Grey'])
    # porch roof + side hides: one draped sheet folded over the frame
    nu, nv = 18, 16
    pv, pf = [], []
    seed = random.uniform(0, 100)
    for j in range(nv + 1):
        v = j / nv  # 0 = left bottom edge, 0.5 = roof ridge, 1 = right bottom
        for i in range(nu + 1):
            u = i / nu  # 0 = hut wall, 1 = front
            y = yw + 0.40 - (yw + 0.40 - (yf - 0.16)) * u
            top = back_z + 0.06 + (PORCH_H + 0.10 - back_z - 0.06) * u
            sidex = hw + 0.10
            if v < 0.3:
                s = v / 0.3
                x = -sidex - 0.02 * (1 - s)
                z = 0.12 + 0.05 * nz(seed + u * 5, 1) + (top - 0.2 - 0.12) * s
            elif v > 0.7:
                s = (1 - v) / 0.3
                x = sidex + 0.02 * (1 - s)
                z = 0.10 + 0.05 * nz(seed + u * 5, 2) + (top - 0.2 - 0.10) * s
            else:
                s = (v - 0.3) / 0.4
                x = -sidex + 2 * sidex * s
                z = top - 0.2 + 0.2 * math.sin(math.pi * s) ** 0.5 - 0.04 * math.sin(math.pi * u) * math.sin(math.pi * s)
            x += 0.02 * nz(seed + u * 4, v * 4)
            pv.append(Vector((x, y, z)))
    for j in range(nv):
        for i in range(nu):
            u = (i + 0.5) / nu
            v = (j + 0.5) / nv
            if u > 0.93 - 0.06 * abs(nz(seed + v * 9, 3)):
                continue  # torn front edge
            a = j * (nu + 1) + i
            pf.append((a, a + 1, a + nu + 2, a + nu + 1))
    puv = [(v.y, (k // (nu + 1)) / nv * 2.2) for k, v in enumerate(pv)]
    po = add_mesh('Porch_Hide', pv, pf, [MATS['Hide_Dark'], MATS['Soot']], 'Cover', uv=puv)
    solidify(po, 0.01, offset=0)
    # side stakes (palisade) under the side hides
    for side in (-1, 1):
        for k in range(3):
            y = yw + 0.05 - (PORCH_LEN + 0.05) * (k + 0.5) / 3
            x = side * (hw + 0.14)
            tube('Porch_Stake', crooked((x, y, -0.05), (x * 0.96, y, random.uniform(0.6, 0.85)), 3, 0.015),
                 0.03, 0.022, MATS['Wood_Grey'])
    # door flap: hangs from the front lintel, covering the left ~60%
    nu, nv = 16, 18
    pv, pf = [], []
    x0, x1 = -hw - 0.04, hw * 0.25
    for j in range(nv + 1):
        v = j / nv  # 0 top, 1 bottom
        for i in range(nu + 1):
            u = i / nu
            x = x0 + (x1 - x0) * u - 0.12 * v * v * u  # bottom corner pulled aside
            x += 0.03 * nz(seed + v * 5, u * 2) * (u in (0, 1) and 1 or 0.3)
            z = PORCH_H + 0.02 - (PORCH_H - 0.05) * v
            # heavy hide: deep vertical folds that grow toward the bottom
            y = yf - 0.07 + (0.015 + 0.045 * v) * math.sin(u * 13 + 1.3 * nz(seed, u * 3)) + 0.07 * v * u
            if v > 0.8:
                z += 0.09 * (v - 0.8) / 0.2 * abs(nz(seed + u * 7, 7))  # chewed-up bottom edge
            pv.append(Vector((x, y, z)))
    for j in range(nv):
        for i in range(nu):
            if j >= nv - 2 and nz(seed + i * 0.6, 11) > 0.25:
                continue
            a = j * (nu + 1) + i
            pf.append((a, a + 1, a + nu + 2, a + nu + 1))
    fo = add_mesh('Door_Flap_Hide', pv, pf, [MATS['Hide_Brown'], MATS['Soot']], 'Cover', uv=[(v.x, v.z) for v in pv])
    solidify(fo, 0.008, offset=0)


def build_ruin_debris():
    if not RUIN:
        return
    for k in range(5):
        th = RUIN_THETA + random.uniform(-0.6, 0.6)
        r = base_radius(th) + random.uniform(0.5, 1.2)
        a = Vector((r * math.cos(th), r * math.sin(th), 0.04))
        b = a + Vector((random.uniform(-.8, .8), random.uniform(-.8, .8), 0.02))
        tube('Debris_Stick', crooked(a, b, 4, 0.03), 0.035, 0.022, MATS['Wood_Grey'], 'Debris')
    # a hide that slid off and lies crumpled on the ground
    th = RUIN_THETA
    c = Vector((math.cos(th) * 2.35, math.sin(th) * 2.35, 0))
    pv, pf = [], []
    n = 10
    seed = 41.0
    for j in range(n + 1):
        for i in range(n + 1):
            x = (i / n - 0.5) * 1.1
            y = (j / n - 0.5) * 0.8
            z = 0.03 + 0.09 * max(0, nz(seed + x * 3, y * 3)) + 0.06 * math.exp(-((x - .2) ** 2 + y * y) * 8)
            pv.append(c + Vector((x * math.cos(th + 1) - y * math.sin(th + 1), x * math.sin(th + 1) + y * math.cos(th + 1), z)))
    for j in range(n):
        for i in range(n):
            if (i in (0, n - 1) or j in (0, n - 1)) and random.random() < 0.4:
                continue
            a = j * (n + 1) + i
            pf.append((a, a + 1, a + n + 2, a + n + 1))
    po = add_mesh('Debris_Fallen_Hide', pv, pf, [MATS['Hide_Raw'], MATS['Soot']], 'Debris', uv=[(v.x, v.y) for v in pv])
    solidify(po, 0.008, offset=0)
    for k in range(4):
        th = RUIN_THETA + random.uniform(-0.5, 0.5)
        r = base_radius(th) + random.uniform(0.6, 1.1)
        rock('Debris_Stone', (r * math.cos(th), r * math.sin(th), 0.06), random.uniform(0.1, 0.18), MATS['Stone'])


def build(ruin):
    global RUIN, ROOT, POLES
    RUIN = ruin
    random.seed(7331)
    noise.seed_set(1234)
    tag = 'Ruined' if ruin else 'Intact'
    asset = bpy.data.collections.new('ASSET_GoblinHut_' + tag)
    bpy.context.scene.collection.children.link(asset)
    CATS.clear()
    for c in ['Frame', 'Cover', 'Bindings', 'Earth', 'Stones', 'Debris']:
        col = bpy.data.collections.new(tag + '_' + c)
        asset.children.link(col)
        CATS[c] = col
    ROOT = bpy.data.objects.new('GoblinHut_%s_Origin' % tag, None)
    asset.objects.link(ROOT)
    # 13 frame poles, unevenly spaced; two flank the door
    POLES = [DOOR_THETA - 0.30, DOOR_THETA + 0.30]
    n_rest = 11
    span = TAU - 0.60
    for k in range(n_rest):
        POLES.append(DOOR_THETA + 0.30 + span * (k + 1) / (n_rest + 1) + random.uniform(-0.12, 0.12))
    build_berm()
    build_floor()
    build_frame()
    build_cover()
    build_thatch()
    build_bindings()
    build_weight_poles()
    build_entrance()
    build_ruin_debris()
    return asset, ROOT


# ---------------------------------------------------------------- preview / output
def setup_preview():
    sc = bpy.context.scene
    studio = bpy.data.collections.new('PREVIEW_ONLY_not_asset')
    sc.collection.children.link(studio)
    rockm = noise_mat('Preview_CaveRock', [(.012, .012, .011), (.035, .033, .030), (.08, .075, .068)], 'stone')
    groundm = noise_mat('Preview_CaveFloor', [(.010, .009, .008), (.028, .025, .021), (.06, .055, .047)], 'mud')
    # floor: flat near the hut, rubble-bumpy further out
    n, size = 90, 22.0
    verts, faces = [], []
    for j in range(n + 1):
        for i in range(n + 1):
            x = -size / 2 + size * i / n
            y = -size / 2 + size * j / n
            d = math.hypot(x, y)
            z = -0.01 + smooth(3.0, 6.0, d) * 0.35 * nz(x * 0.5, y * 0.5, 9) - 0.02
            verts.append((x, y, z))
    for j in range(n):
        for i in range(n):
            a = j * (n + 1) + i
            faces.append((a, a + 1, a + n + 2, a + n + 1))
    me = bpy.data.meshes.new('Preview_Floor'); me.from_pydata(verts, [], faces); me.materials.append(groundm)
    for p in me.polygons: p.use_smooth = True
    fo = bpy.data.objects.new('Preview_Floor', me); studio.objects.link(fo)
    # cave chamber shell
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=64, v_segments=32, radius=1.0)
    verts = []
    for v in bm.verts:
        p = v.co.copy()
        rr = 1 + 0.12 * nz(p.x * 2.5, p.y * 2.5, p.z * 2.5) + 0.05 * nz(p.x * 7, p.y * 7, p.z * 7)
        verts.append((p.x * 10.5 * rr, p.y * 10.0 * rr + 0.8, p.z * 5.0 * rr + 0.6))
    faces = [[v.index for v in f.verts] for f in bm.faces]
    bm.free()
    me = bpy.data.meshes.new('Preview_CaveShell'); me.from_pydata(verts, [], faces); me.materials.append(rockm)
    for p in me.polygons: p.use_smooth = True
    cave = bpy.data.objects.new('Preview_CaveShell', me); studio.objects.link(cave)
    world = bpy.data.worlds.new('Preview_World'); sc.world = world; world.use_nodes = True
    bg = next(nd for nd in world.node_tree.nodes if nd.type == 'BACKGROUND')

    def light(name, kind, loc, energy, color, size=0.1):
        d = bpy.data.lights.new(name, kind); d.energy = energy; d.color = color
        if kind == 'AREA': d.size = size
        else: d.shadow_soft_size = size
        o = bpy.data.objects.new(name, d); studio.objects.link(o); o.location = loc
        o.rotation_euler = (Vector((0, 0, 0.8)) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
        return o
    cave_lights = [
        light('Torch_Front', 'POINT', (-1.7, -3.2, 1.35), 260, (1.0, 0.52, 0.20), 0.12),
        light('Torch_Back', 'POINT', (3.0, 2.2, 1.25), 140, (1.0, 0.55, 0.22), 0.12),
        light('Cave_Bounce', 'AREA', (0.5, -1.5, 3.6), 70, (0.55, 0.65, 0.85), 6.0),
    ]
    studio_lights = [
        light('Studio_Key', 'AREA', (-3.5, -4.5, 5.5), 900, (1, .93, .85), 5),
        light('Studio_Fill', 'AREA', (4.5, -1.5, 3.5), 350, (.85, .9, 1), 4),
        light('Studio_Rim', 'AREA', (0.5, 5.0, 4.5), 600, (1, .95, .88), 3),
    ]
    camd = bpy.data.cameras.new('Preview_Cam'); cam = bpy.data.objects.new('Preview_Cam', camd)
    studio.objects.link(cam); sc.camera = cam
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = 48
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 6
    sc.render.resolution_x, sc.render.resolution_y = 1280, 960
    sc.view_settings.view_transform = 'AgX'
    try:
        sc.view_settings.look = 'AgX - Punchy'
    except TypeError:
        pass

    def mode(cave_mode):
        cave.hide_render = not cave_mode
        for o in cave_lights: o.hide_render = not cave_mode
        for o in studio_lights: o.hide_render = cave_mode
        bg.inputs[0].default_value = (0.0, 0.0, 0.0, 1) if cave_mode else (0.35, 0.37, 0.40, 1)
        bg.inputs[1].default_value = 0.0 if cave_mode else 0.6
        sc.view_settings.exposure = 0.6 if cave_mode else 0.0

    def shoot(path, loc, target=(0, 0, 0.95), lens=30):
        cam.location = loc; camd.lens = lens
        cam.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = str(path)
        bpy.ops.render.render(write_still=True)
    return studio, mode, shoot


def to_mesh_report(col):
    dep = bpy.context.evaluated_depsgraph_get()
    tris, lo, hi = 0, [1e9] * 3, [-1e9] * 3
    n = 0
    for o in col.all_objects:
        if o.type != 'MESH':
            continue
        n += 1
        eo = o.evaluated_get(dep)
        me = eo.to_mesh()
        me.calc_loop_triangles()
        tris += len(me.loop_triangles)
        for v in me.vertices:
            p = o.matrix_world @ v.co
            for i in range(3):
                lo[i] = min(lo[i], p[i]); hi[i] = max(hi[i], p[i])
        eo.to_mesh_clear()
    return {'mesh_objects': n, 'triangles': tris, 'dimensions_m': [round(hi[i] - lo[i], 2) for i in range(3)]}


def openness(col):
    """Fraction of rays from the hut interior that escape, and where they escape."""
    dep = bpy.context.evaluated_depsgraph_get()
    hidden = []
    for c in bpy.context.scene.collection.children:
        if c != col and not c.hide_viewport:
            c.hide_viewport = True; hidden.append(c)
    bpy.context.view_layer.update()
    dep = bpy.context.evaluated_depsgraph_get()
    rnd = random.Random(5)
    origin = Vector((0.0, 0.1, 0.55))
    esc = {'door': 0, 'smoke_hole': 0, 'other': 0}
    N = 3000
    for _ in range(N):
        d = Vector((rnd.gauss(0, 1), rnd.gauss(0, 1), abs(rnd.gauss(0, 1))))
        d.normalize()
        hit, *_ = bpy.context.scene.ray_cast(dep, origin, d, distance=12)
        if hit:
            continue
        th = math.atan2(d.y, d.x)
        if d.z > 0.75:
            esc['smoke_hole'] += 1
        elif abs(wrap(th - DOOR_THETA)) < 0.5 and d.z < 0.45:
            esc['door'] += 1
        else:
            esc['other'] += 1
    for c in hidden:
        c.hide_viewport = False
    return {k: round(v / N * 100, 2) for k, v in esc.items()}


def main():
    report = {}
    for ruin in (False, True):
        # fresh file per variant so each .blend holds only its own asset
        bpy.ops.wm.read_factory_settings(use_empty=True)
        sc = bpy.context.scene
        sc.unit_settings.system = 'METRIC'
        MATS.clear()
        build_materials()
        tag = 'Ruined' if ruin else 'Intact'
        col, root = build(ruin)
        studio, mode, shoot = setup_preview()
        bpy.context.view_layer.update()
        report[tag] = to_mesh_report(col)
        report[tag]['escaping_rays_percent'] = openness(col)
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT / ('GoblinHut_%s.blend' % tag)), check_existing=False)
        # FBX: asset only, modifiers applied
        bpy.ops.object.select_all(action='DESELECT')
        for o in col.all_objects:
            o.select_set(True)
        bpy.ops.export_scene.fbx(filepath=str(OUT / ('SM_GoblinHut_%s.fbx' % tag)), use_selection=True,
                                 object_types={'MESH', 'EMPTY'}, use_mesh_modifiers=True,
                                 apply_scale_options='FBX_SCALE_UNITS', axis_forward='-Y', axis_up='Z',
                                 mesh_smooth_type='FACE', add_leaf_bones=False)
        mode(True)
        shoot(OUT / ('GoblinHut_%s_Cave_Front.png' % tag), (2.6, -6.0, 1.7), (0, -0.2, 0.9), 30)
        shoot(OUT / ('GoblinHut_%s_Cave_Door.png' % tag), (0.55, -3.9, 0.75), (0, -1.6, 0.55), 30)
        mode(False)
        shoot(OUT / ('GoblinHut_%s_Shape_Front.png' % tag), (3.6, -5.6, 3.0), (0, 0, 0.9), 32)
        shoot(OUT / ('GoblinHut_%s_Shape_Back.png' % tag), (-3.8, 5.4, 3.2), (0, 0, 0.9), 32)
        print('DONE', tag, json.dumps(report[tag]), flush=True)
    (OUT / 'goblin_hut_report.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print('COMPLETE', json.dumps(report), flush=True)


main()
