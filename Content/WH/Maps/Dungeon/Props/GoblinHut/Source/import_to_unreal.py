"""Import the goblin hut into ProjectWH (run inside UE 5.7, editor closed).

  UnrealEditor-Cmd.exe ProjectWH.uproject -run=pythonscript -script="<this file>" -unattended -nosplash
Creates /Game/WH/Maps/Dungeon/Props/GoblinHut/: SM_GoblinHut_{Intact,Ruined}, M_GoblinHut,
MI_GoblinHut_<Surface> (one per FBX slot) and Textures/T_GoblinHut_<Set>_{BC,N,ARM} from Poly Haven CC0.
Bark/rope reuse the GoblinCage bark textures so both props match.
Re-runs overwrite in place, so actors already placed in levels keep their references.
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
FBX_DIR = os.path.join(HERE, 'Unreal')
TEX_DIR = os.path.join(HERE, 'PolyHaven')
DST = '/Game/WH/Maps/Dungeon/Props/GoblinHut'
TEX_DST = DST + '/Textures'
CAGE_TEX = '/Game/WH/Maps/Dungeon/Props/GoblinCage/Textures'
VARIANTS = ['Intact', 'Ruined']

# Poly Haven set -> short asset name
SETS = {'hessian_230': 'Hessian', 'rough_linen': 'Linen', 'brown_leather': 'Leather', 'fabric_leather_02': 'LeatherDark',
        'thatch_roof_angled': 'Thatch', 'brown_mud_02': 'Mud', 'rock_surface': 'Stone'}
# surface -> (texture key, tint); keep in sync with SURFACES in build_goblin_hut.py
SURFACES = {
    'BarkA': ('cage:BarkA', (0.60, 0.57, 0.53)), 'BarkB': ('cage:BarkB', (0.60, 0.57, 0.53)),
    'Rope': ('cage:BarkB', (0.45, 0.38, 0.30)),
    'Hessian': ('Hessian', (0.42, 0.38, 0.32)), 'Linen': ('Linen', (0.19, 0.15, 0.10)),
    'Leather': ('Leather', (0.42, 0.36, 0.31)), 'LeatherDark': ('LeatherDark', (0.40, 0.36, 0.32)),
    'Thatch': ('Thatch', (0.66, 0.58, 0.44)), 'Mud': ('Mud', (0.62, 0.56, 0.50)),
    'Stone': ('Stone', (0.40, 0.38, 0.35)), 'Soot': ('Mud', (0.03, 0.025, 0.02)),
}

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

# legacy FBX importer keeps UCX_ collision and FbxImportUI options
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')


def run_import(filename, dest, name=None, options=None, factory=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = dest
    if name:
        task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    if options:
        task.options = options
    if factory:
        task.factory = factory  # legacy factory: no Interchange / Content Browser sync (headless-safe)
    tools.import_asset_tasks([task])
    paths = list(task.imported_object_paths)
    if not paths:
        raise RuntimeError('Import failed: ' + filename)
    return unreal.load_asset(paths[0])


def import_textures():
    out = {}
    for ph, short in SETS.items():
        maps = {}
        for suffix, key in (('diff', 'BC'), ('nor_dx', 'N'), ('arm', 'ARM')):
            src = os.path.join(TEX_DIR, ph, '%s_%s_2k.jpg' % (ph, suffix))
            tex = run_import(src, TEX_DST, 'T_GoblinHut_%s_%s' % (short, key), factory=unreal.TextureFactory())
            if key == 'BC':
                tex.set_editor_property('srgb', True)
                tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
            elif key == 'N':  # Poly Haven nor_dx is already DirectX (Unreal) orientation
                tex.set_editor_property('srgb', False)
                tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
                tex.set_editor_property('flip_green_channel', False)
            else:
                tex.set_editor_property('srgb', False)
                tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
            maps[key] = tex
        out[short] = {'BC': maps['BC'], 'N': maps['N'], 'AO': maps['ARM'], 'R': maps['ARM'], 'packed': True}
    for key in ('BarkA', 'BarkB'):
        t = {k: unreal.load_asset('%s/T_GoblinCage_%s_%s' % (CAGE_TEX, key, k)) for k in ('BC', 'N', 'AO', 'R')}
        if not all(t.values()):
            raise RuntimeError('GoblinCage bark textures missing: ' + key)
        t['packed'] = False
        out['cage:' + key] = t
    return out


def make_master(tex):
    """UV photo texture x Tint x vertex colour (AO + soot/dirt baked in Blender). Same idea as M_GoblinCage_Bark."""
    path = DST + '/M_GoblinHut'
    if eal.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)  # instances reference it, so rebuild the graph in place
    else:
        mat = tools.create_asset('M_GoblinHut', DST, unreal.Material, unreal.MaterialFactoryNew())

    def tparam(name, default, x, y, sampler):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
        e.set_editor_property('parameter_name', name)
        e.set_editor_property('sampler_type', sampler)
        e.set_editor_property('texture', default)
        return e

    def sparam(name, value, x, y):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
        e.set_editor_property('parameter_name', name)
        e.set_editor_property('default_value', value)
        return e

    def node(cls, x, y):
        return mel.create_material_expression(mat, cls, x, y)

    S = unreal.MaterialSamplerType
    d = tex['Hessian']
    bc = tparam('Base Color', d['BC'], -1100, -400, S.SAMPLERTYPE_COLOR)
    ao = tparam('AO', d['AO'], -1100, -100, S.SAMPLERTYPE_MASKS)
    rg = tparam('Roughness', d['R'], -1100, 200, S.SAMPLERTYPE_MASKS)
    nm = tparam('Normal', d['N'], -1100, 500, S.SAMPLERTYPE_NORMAL)
    tint = node(unreal.MaterialExpressionVectorParameter, -800, -250)
    tint.set_editor_property('parameter_name', 'Tint')
    tint.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))
    vc = node(unreal.MaterialExpressionVertexColor, -1100, -650)
    vcs = sparam('Vertex Color Strength', 1.0, -1100, -800)
    one = node(unreal.MaterialExpressionConstant, -900, -800); one.set_editor_property('r', 1.0)
    vlerp = node(unreal.MaterialExpressionLinearInterpolate, -700, -700)
    mel.connect_material_expressions(one, '', vlerp, 'A')
    mel.connect_material_expressions(vc, '', vlerp, 'B')
    mel.connect_material_expressions(vcs, '', vlerp, 'Alpha')
    m1 = node(unreal.MaterialExpressionMultiply, -600, -400)
    mel.connect_material_expressions(bc, 'RGB', m1, 'A'); mel.connect_material_expressions(ao, 'R', m1, 'B')
    m2 = node(unreal.MaterialExpressionMultiply, -450, -350)
    mel.connect_material_expressions(m1, '', m2, 'A'); mel.connect_material_expressions(tint, 'RGB', m2, 'B')
    m3 = node(unreal.MaterialExpressionMultiply, -300, -400)
    mel.connect_material_expressions(m2, '', m3, 'A'); mel.connect_material_expressions(vlerp, '', m3, 'B')
    mel.connect_material_property(m3, '', unreal.MaterialProperty.MP_BASE_COLOR)
    # Poly Haven ARM keeps roughness in G; the cage bark has its own roughness map (R)
    rsel = sparam('Roughness From Green', 1.0, -1100, 350)
    rl = node(unreal.MaterialExpressionLinearInterpolate, -700, 200)
    mel.connect_material_expressions(rg, 'R', rl, 'A'); mel.connect_material_expressions(rg, 'G', rl, 'B')
    mel.connect_material_expressions(rsel, '', rl, 'Alpha')
    mel.connect_material_property(rl, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(ao, 'R', unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(nm, 'RGB', unreal.MaterialProperty.MP_NORMAL)
    spec = sparam('Specular', 0.3, -300, 300)
    mel.connect_material_property(spec, '', unreal.MaterialProperty.MP_SPECULAR)
    # set the Nanite usage up front so the asset isn't left dirty on first open
    mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_NANITE)
    mel.recompile_material(mat)
    return mat


def make_instance(surface, parent, tex):
    key, tint = SURFACES[surface]
    t = tex[key]
    name = 'MI_GoblinHut_' + surface
    path = DST + '/' + name
    if eal.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = tools.create_asset(name, DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', parent)
    for p, k in (('Base Color', 'BC'), ('AO', 'AO'), ('Roughness', 'R'), ('Normal', 'N')):
        mel.set_material_instance_texture_parameter_value(mi, p, t[k])
    mel.set_material_instance_vector_parameter_value(mi, 'Tint', unreal.LinearColor(*tint, 1))
    mel.set_material_instance_scalar_parameter_value(mi, 'Roughness From Green', 1.0 if t['packed'] else 0.0)
    mel.update_material_instance(mi)
    return mi


def import_mesh(variant, instances):
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm = ui.get_editor_property('static_mesh_import_data')
    sm.set_editor_property('combine_meshes', True)
    sm.set_editor_property('auto_generate_collision', False)  # UCX_ hull comes from the FBX
    sm.set_editor_property('generate_lightmap_u_vs', True)
    sm.set_editor_property('convert_scene', True)
    sm.set_editor_property('import_uniform_scale', 100.0)  # Blender metres -> UE centimetres
    sm.set_editor_property('vertex_color_import_option', unreal.VertexColorImportOption.REPLACE)
    # a reimport keeps the old slot list; only start fresh when that list predates the per-surface slots
    path = '%s/SM_GoblinHut_%s' % (DST, variant)
    if eal.does_asset_exist(path):
        old = unreal.load_asset(path)
        names = [str(s.get_editor_property('material_slot_name')).replace('MI_GoblinHut_', '') for s in old.get_editor_property('static_materials')]
        if not all(n in instances for n in names):
            unreal.log_warning('GOBLINHUT recreating %s (old slots %s)' % (path, names))
            eal.delete_asset(path)
    mesh = run_import(os.path.join(FBX_DIR, 'SM_GoblinHut_%s.fbx' % variant), DST, options=ui, factory=unreal.FbxFactory())
    mats = mesh.get_editor_property('static_materials')
    for i, slot in enumerate(mats):
        name = str(slot.get_editor_property('material_slot_name'))
        surface = name.replace('MI_GoblinHut_', '').split('.')[0]
        if surface not in instances:
            raise RuntimeError('No material for slot %s' % name)
        slot.set_editor_property('material_interface', instances[surface])
        mats[i] = slot
    mesh.set_editor_property('static_materials', mats)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', True)
    mesh.set_editor_property('nanite_settings', nanite)
    return mesh


textures = import_textures()
master = make_master(textures)
instances = {s: make_instance(s, master, textures) for s in SURFACES}
for v in VARIANTS:
    mesh = import_mesh(v, instances)
    body = mesh.get_editor_property('body_setup')
    hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    bounds = mesh.get_bounding_box()
    size = bounds.max - bounds.min
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    unreal.log_warning('GOBLINHUT %s convex=%d size_cm=(%.0f, %.0f, %.0f) nanite=%s slots=%s' % (
        v, hulls, size.x, size.y, size.z, mesh.get_editor_property('nanite_settings').enabled, slots))

# assets from the earlier single-atlas version that nothing uses any more
for old in ['MI_GoblinHut_Intact', 'MI_GoblinHut_Ruined'] + [
        'Textures/T_GoblinHut_%s_%s' % (v, k) for v in VARIANTS for k in ('BC', 'N', 'ORM')]:
    p = DST + '/' + old
    if eal.does_asset_exist(p):
        refs = eal.find_package_referencers_for_asset(p, False)
        if refs:
            unreal.log_warning('GOBLINHUT keep %s (still referenced by %s)' % (old, list(refs)))
        else:
            eal.delete_asset(p)
            unreal.log_warning('GOBLINHUT removed unused %s' % old)
eal.save_directory(DST, only_if_is_dirty=False, recursive=True)
unreal.log_warning('GOBLINHUT DONE')
