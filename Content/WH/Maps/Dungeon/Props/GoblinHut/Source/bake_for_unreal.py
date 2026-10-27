"""Turn GoblinHut_<Variant>.blend into one game-ready mesh for Unreal.

Run headless (variant = Intact | Ruined):
  blender --background GoblinHut_Intact.blend --python bake_for_unreal.py -- Intact
Writes ./Unreal/SM_GoblinHut_<V>.fbx with UCX_ collision. Each surface keeps its own material slot
(MI_GoblinHut_<Surface>) and real-scale UVs for tiling photo textures; ambient occlusion is baked
into the 'Col' vertex colour together with the soot/dirt/stain tint.
"""
import bpy, bmesh, sys, math
import numpy as np
from mathutils import Vector
from pathlib import Path

VARIANT = sys.argv[sys.argv.index('--') + 1]
OUT = Path(bpy.data.filepath).resolve().parent / 'Unreal'
OUT.mkdir(exist_ok=True)
NAME = 'SM_GoblinHut_' + VARIANT

sc = bpy.context.scene
asset = bpy.data.collections['ASSET_GoblinHut_' + VARIANT]

# ---------------------------------------------------------------- one mesh, modifiers applied
bpy.ops.object.select_all(action='DESELECT')
dep = bpy.context.evaluated_depsgraph_get()
parts = []
for o in asset.all_objects:
    if o.type != 'MESH':
        continue
    me = bpy.data.meshes.new_from_object(o.evaluated_get(dep))
    me.transform(o.matrix_world)
    c = bpy.data.objects.new(o.name + '_baked', me)
    sc.collection.objects.link(c)
    parts.append(c)
for p in parts:
    p.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.join()
hut = bpy.context.active_object
hut.name = hut.data.name = NAME
# hide the editable source so only the bake mesh renders
asset.hide_render = True
for c in bpy.data.collections:
    if c.name == 'PREVIEW_ONLY_not_asset':
        c.hide_render = True

# ---------------------------------------------------------------- AO -> vertex colour
me = hut.data
col = me.color_attributes['Col']
ao_attr = me.color_attributes.new('AO', 'BYTE_COLOR', 'CORNER')
me.color_attributes.active_color = me.color_attributes['AO']
bpy.ops.object.select_all(action='DESELECT')
hut.select_set(True)
bpy.context.view_layer.objects.active = hut
sc.render.engine = 'CYCLES'
sc.cycles.device = 'CPU'
sc.cycles.samples = 64
if sc.world is None:
    sc.world = bpy.data.worlds.new('BakeWorld')
sc.world.light_settings.distance = 0.45
sc.render.bake.target = 'VERTEX_COLORS'
bpy.ops.object.bake(type='AO')
n = len(me.loops)
c = np.empty(n * 4, dtype=np.float32); me.color_attributes['Col'].data.foreach_get('color', c)
o = np.empty(n * 4, dtype=np.float32); me.color_attributes['AO'].data.foreach_get('color', o)
c, o = c.reshape(-1, 4), o.reshape(-1, 4)
occ = 0.15 + 0.85 * o[:, :1]          # keep a little light in the deepest creases
c[:, :3] *= occ
me.color_attributes['Col'].data.foreach_set('color', c.ravel())
me.color_attributes.remove(me.color_attributes['AO'])
me.color_attributes.active_color = me.color_attributes['Col']
print('BAKED AO into vertex colour; mean occlusion %.2f' % float(o[:, 0].mean()), flush=True)
print('SLOTS', [m.name for m in me.materials], flush=True)

# ---------------------------------------------------------------- simple convex collision (hut + berm skirt)
pts = []
dep = bpy.context.evaluated_depsgraph_get()
cover = next(o for o in asset.all_objects if o.name.startswith('Cover_Felt_Under'))
berm = next(o for o in asset.all_objects if o.name.startswith('Mud_Berm'))
for src in (cover, berm):
    me = src.evaluated_get(dep).to_mesh()
    pts += [src.matrix_world @ v.co for v in me.vertices]
    src.evaluated_get(dep).to_mesh_clear()
bm = bmesh.new()
step = max(1, len(pts) // 1500)
for p in pts[::step]:
    bm.verts.new(p)
res = bmesh.ops.convex_hull(bm, input=bm.verts)
bmesh.ops.delete(bm, geom=list({g for g in res['geom_interior'] + res['geom_unused'] if isinstance(g, bmesh.types.BMVert)}), context='VERTS')
# UE convex hulls are capped at 256 verts: decimate down
cme = bpy.data.meshes.new('UCX_' + NAME + '_00')
bm.to_mesh(cme)
bm.free()
col = bpy.data.objects.new('UCX_' + NAME + '_00', cme)
sc.collection.objects.link(col)
dec = col.modifiers.new('dec', 'DECIMATE')
dec.ratio = min(1.0, 200 / max(1, len(cme.vertices)))
bpy.context.view_layer.update()
cme2 = bpy.data.meshes.new_from_object(col.evaluated_get(bpy.context.evaluated_depsgraph_get()))
col.modifiers.clear()
col.data = cme2
bm = bmesh.new()
bm.from_mesh(cme2)
bmesh.ops.convex_hull(bm, input=bm.verts)
bm.to_mesh(cme2)
bm.free()
print('UCX verts', len(col.data.vertices), flush=True)

bpy.ops.object.select_all(action='DESELECT')
hut.select_set(True)
col.select_set(True)
bpy.ops.export_scene.fbx(filepath=str(OUT / (NAME + '.fbx')), use_selection=True, object_types={'MESH'},
                         apply_scale_options='FBX_SCALE_UNITS', axis_forward='-Y', axis_up='Z',
                         mesh_smooth_type='FACE', use_tspace=True, add_leaf_bones=False, colors_type='SRGB')
print('EXPORTED', NAME, len(hut.data.polygons), 'faces', flush=True)
