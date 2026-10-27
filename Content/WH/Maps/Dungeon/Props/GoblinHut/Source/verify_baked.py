"""Re-import the exported FBX and render it with the photo materials (pipeline check).
  blender --background --factory-startup --python verify_baked.py -- Intact
"""
import bpy, sys
from mathutils import Vector
from pathlib import Path

V = sys.argv[sys.argv.index('--') + 1]
HERE = Path(__file__).resolve().parent
D = HERE / 'Unreal'
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
bpy.ops.import_scene.fbx(filepath=str(D / ('SM_GoblinHut_%s.fbx' % V)))
hut = next(o for o in sc.objects if o.name.startswith('SM_'))
for o in sc.objects:
    if o.name.startswith('UCX_'):
        o.hide_render = True
# swap the empty FBX slots for the real preview materials stored in the source .blend
with bpy.data.libraries.load(str(HERE / ('GoblinHut_%s.blend' % V))) as (src, dst):
    dst.materials = [m for m in src.materials if m.startswith('MI_GoblinHut_')]
real = {m.name.split('.')[0]: m for m in dst.materials}
for i, m in enumerate(hut.data.materials):
    key = m.name.split('.')[0]
    if key in real:
        hut.data.materials[i] = real[key]
print('SLOTS', [m.name for m in hut.data.materials], 'colors', [a.name for a in hut.data.color_attributes], flush=True)
bpy.ops.mesh.primitive_plane_add(size=30)
w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
bg = next(x for x in w.node_tree.nodes if x.type == 'BACKGROUND'); bg.inputs[0].default_value = (.35, .37, .4, 1); bg.inputs[1].default_value = .6
ld = bpy.data.lights.new('k', 'AREA'); ld.energy = 900; ld.size = 5
lo = bpy.data.objects.new('k', ld); sc.collection.objects.link(lo); lo.location = (-3.5, -4.5, 5.5)
lo.rotation_euler = (Vector((0, 0, .8)) - lo.location).to_track_quat('-Z', 'Y').to_euler()
cd = bpy.data.cameras.new('c'); cam = bpy.data.objects.new('c', cd); sc.collection.objects.link(cam); sc.camera = cam
sc.render.engine = 'CYCLES'; sc.cycles.samples = 32; sc.cycles.use_denoising = True
sc.render.resolution_x, sc.render.resolution_y = 1000, 750
sc.view_settings.view_transform = 'AgX'
print('DIMS', [round(x, 2) for x in hut.dimensions], flush=True)
for tag, loc, tgt, lens in (('front', (3.6, -5.6, 3.0), (0, 0, .9), 32), ('close', (1.2, -3.4, 1.3), (0.1, -1.0, 1.0), 35)):
    cam.location = loc; cd.lens = lens
    cam.rotation_euler = (Vector(tgt) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    sc.render.filepath = str(HERE / ('verify_%s_%s.png' % (V, tag)))
    bpy.ops.render.render(write_still=True)
