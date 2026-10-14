"""Run with UnrealEditor-Cmd ProjectWH.uproject -run=pythonscript -script=<this file>.
Creates only /Game/WH/Item/VFX materials and updates the zombie item's use fragment.
The shader sources are embedded into the saved material assets; no runtime file IO.
"""
from pathlib import Path
import re
import unreal

ROOT = Path(unreal.Paths.project_content_dir()) / "WH/Item/VFX"
DEST = "/Game/WH/Item/VFX/Materials"
LIB = unreal.MaterialEditingLibrary
refresh_match = re.search(r"-ItemVFXRefresh=([A-Za-z0-9_,]+)", unreal.SystemLibrary.get_command_line())
REFRESH = set(refresh_match.group(1).split(",")) if refresh_match else set()


def expression(material, cls, x, y):
    return LIB.create_material_expression(material, cls, x, y)


def build(name, source, tint, decal=False, brightness=None, motion=None, parameters=None):
    path = f"{DEST}/{name}"
    mat = unreal.load_asset(path)
    if mat is not None:
        if name not in REFRESH:
            # Preserve authored tweaks unless rebuilding this material was explicitly requested.
            unreal.log(f"ITEM_VFX_EXISTS {path}")
            return
        LIB.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError(f"Could not create {path}")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL if decal else unreal.MaterialDomain.MD_SURFACE)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    if not decal:
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        mat.set_editor_property("two_sided", True)
    uv = expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, -200)
    time = expression(mat, unreal.MaterialExpressionTime, -900, -70)
    color = expression(mat, unreal.MaterialExpressionVectorParameter, -900, 80)
    color.set_editor_property("parameter_name", "Tint")
    color.set_editor_property("default_value", unreal.LinearColor(*tint))
    intensity = expression(mat, unreal.MaterialExpressionScalarParameter, -900, 240)
    intensity.set_editor_property("parameter_name", "Intensity")
    intensity.set_editor_property("default_value", brightness if brightness is not None else (2.2 if decal else 2.5))
    speed = expression(mat, unreal.MaterialExpressionScalarParameter, -900, 370)
    speed.set_editor_property("parameter_name", "Speed")
    speed.set_editor_property("default_value", motion if motion is not None else (0.8 if decal else 1.0))
    shader = expression(mat, unreal.MaterialExpressionCustom, -500, -30)
    shader.set_editor_property("description", "Item-owned animated 2D effect")
    shader.set_editor_property("code", (ROOT / "Source" / source).read_text(encoding="utf-8"))
    shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    parameter_nodes = []
    for name, value in (parameters or {}).items():
        node = expression(mat, unreal.MaterialExpressionScalarParameter, -1150, 100 + len(parameter_nodes) * 130)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
        parameter_nodes.append((node, name))
    inputs = []
    for name in ("UV", "T", "Tint", "Intensity", "Speed", *(name for _, name in parameter_nodes)):
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    shader.set_editor_property("inputs", inputs)
    for node, name in ((uv, "UV"), (time, "T"), (color, "Tint"), (intensity, "Intensity"), (speed, "Speed"), *parameter_nodes):
        if not LIB.connect_material_expressions(node, "", shader, name):
            raise RuntimeError(f"Failed to connect {name}")
    rgb = expression(mat, unreal.MaterialExpressionComponentMask, -180, -80)
    for key, value in (("r", True), ("g", True), ("b", True), ("a", False)):
        rgb.set_editor_property(key, value)
    alpha = expression(mat, unreal.MaterialExpressionComponentMask, -180, 100)
    for key, value in (("r", False), ("g", False), ("b", False), ("a", True)):
        alpha.set_editor_property(key, value)
    assert LIB.connect_material_expressions(shader, "", rgb, "")
    assert LIB.connect_material_expressions(shader, "", alpha, "")
    LIB.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    LIB.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    if not decal:
        # Push the sprite behind the body independently for each rendered view.
        camera = expression(mat, unreal.MaterialExpressionCameraPositionWS, -900, 550)
        centre = expression(mat, unreal.MaterialExpressionActorPositionWS, -900, 700)
        direction = expression(mat, unreal.MaterialExpressionSubtract, -650, 550)
        normalize = expression(mat, unreal.MaterialExpressionNormalize, -400, 550)
        assert LIB.connect_material_expressions(camera, "", direction, "A")
        assert LIB.connect_material_expressions(centre, "", direction, "B")
        assert LIB.connect_material_expressions(direction, "", normalize, "")
        offset = expression(mat, unreal.MaterialExpressionMultiply, -180, 400)
        offset.set_editor_property("const_b", -45.0)
        assert LIB.connect_material_expressions(normalize, "", offset, "A")
        LIB.connect_material_property(offset, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    LIB.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    unreal.log(f"ITEM_VFX_CREATED {path}")


build("M_WHRelicDefenseGround", "DefenseGround.hlsl", (0.38, 0.045, 0.72, 1.0), True)
build("M_WHZombieAura", "ZombieAura.hlsl", (0.55, 0.008, 0.018, 1.0))
build("M_WHSuppressionGround", "SuppressionGround.hlsl", (0.015, 0.58, 0.47, 1.0), True, brightness=1.7, motion=0.8)
build("M_WHSuppressionAura", "SuppressionAura.hlsl", (0.02, 0.42, 0.36, 1.0), brightness=1.4, motion=0.7)
build("M_WHPlagueGround", "PlagueGround.hlsl", (0.38, 0.035, 0.025, 1.0), True, brightness=1.9, motion=1.0)
build("M_WHPlagueAura", "PlagueAura.hlsl", (0.28, 0.045, 0.035, 1.0), brightness=1.7, motion=1.0)
build("M_WHPsychoAura", "PsychoAura.hlsl", (0.25, 0.65, 0.85, 1.0), brightness=1.7, motion=0.8, parameters={"Pulse": 0.0})
build("M_WHSealAura", "SealAura.hlsl", (0.9, 0.49, 0.055, 1.0), brightness=1.8, motion=1.3, parameters={"Pulse": 0.0})
build("M_WHGrimoireAura", "GrimoireAura.hlsl", (0.20, 0.09, 0.75, 1.0), brightness=2.2, motion=0.8, parameters={"Stacks": 1.0})

zombie = unreal.load_asset("/Game/WH/Item/Data/DataAsset/ItemDataAsset/DA_WHBuffZombie")
if not zombie:
    raise RuntimeError("Zombie item definition missing")
configured = False
for fragment in zombie.get_editor_property("fragments"):
    if isinstance(fragment, unreal.WHItemUseEffectFragment):
        fragment.set_editor_property("zombie_aura", True)
        configured = True
        unreal.log(f"ITEM_VFX_ZOMBIE_EFFECTS {fragment.get_editor_property('effects')}")
if not configured:
    raise RuntimeError("Zombie use fragment missing")
unreal.EditorAssetLibrary.save_loaded_asset(zombie)
unreal.log("ITEM_VFX_BUILD_SUCCESS")
