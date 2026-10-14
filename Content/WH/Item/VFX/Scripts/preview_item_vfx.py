"""Render the actual item materials on an existing character; writes only item preview assets.
Run in UnrealEditor-Cmd with -ExecutePythonScript=<this file> -RenderOffscreen -unattended.
"""
from pathlib import Path
import re
import time
import traceback
import unreal

OUTPUT = Path(unreal.Paths.project_content_dir()) / "WH/Item/VFX/Preview"
OUTPUT.mkdir(parents=True, exist_ok=True)
unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

floor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, -10))
floor.set_actor_scale3d(unreal.Vector(14, 14, 0.2))
floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
floor.static_mesh_component.set_material(0, unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial"))

light = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 500), unreal.Rotator(-50, -35, 0))
light.light_component.set_editor_property("intensity", 3.0)
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 400))
sky.light_component.set_editor_property("intensity", 0.7)

character_class = unreal.load_class(None, "/Game/WH/Characters/Heroes/BattleMage/BP_WHBattleMage.BP_WHBattleMage_C")
pawn = actors.spawn_actor_from_class(character_class, unreal.Vector(0, 0, 96))
pawn.set_actor_location(unreal.Vector(0, 0, pawn.capsule_component.get_scaled_capsule_half_height()), False, False)
unreal.log(f"ITEM_VFX_PREVIEW_MESH {pawn.mesh.get_relative_transform()}")
for skeletal_component in pawn.get_components_by_class(unreal.SkeletalMeshComponent):
    skeletal_component.set_update_animation_in_editor(True)
pawn.mesh.set_editor_property("receives_decals", False)
visual = actors.spawn_actor_from_class(unreal.WHItemEffectVisualActor, unreal.Vector(0, 0, 90))
visual.set_effect_state(pawn, 400.0, True)

capture = actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(650, -650, 520))
component = capture.get_component_by_class(unreal.SceneCaptureComponent2D)
target = unreal.RenderingLibrary.create_render_target2d(world, 1280, 960, unreal.TextureRenderTargetFormat.RTF_RGBA8)
component.set_editor_property("texture_target", target)
component.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
component.set_editor_property("capture_every_frame", False)
component.set_editor_property("capture_on_movement", False)
component.set_editor_property("fov_angle", 50.0)
settings = component.get_editor_property("post_process_settings")
settings.set_editor_property("override_auto_exposure_method", True)
settings.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
settings.set_editor_property("override_auto_exposure_bias", True)
settings.set_editor_property("auto_exposure_bias", 1.0)
component.set_editor_property("post_process_settings", settings)
unreal.EditorLoadingAndSavingUtils.save_map(world, "/Game/WH/Item/VFX/Preview/L_ItemVFXPreview")

shots = [
    ("DefenseGround", unreal.Vector(650, -650, 680), {"DefenseRadius": 400.0}),
    ("ZombieAura", unreal.Vector(390, -390, 155), {"bZombieAura": True}),
    ("Both", unreal.Vector(650, -650, 520), {"DefenseRadius": 400.0, "bZombieAura": True}),
    ("SuppressionGround", unreal.Vector(800, -800, 900), {"SuppressionRadius": 500.0}),
    ("SuppressionAura", unreal.Vector(390, -390, 155), {"SuppressionRadius": 500.0}),
    ("AllEffects", unreal.Vector(800, -800, 850), {"DefenseRadius": 400.0, "bZombieAura": True, "SuppressionRadius": 500.0}),
    ("PlagueGround", unreal.Vector(650, -650, 680), {"PlagueRadius": 400.0}),
    ("PlagueAura", unreal.Vector(390, -390, 155), {"PlagueRadius": 400.0}),
    ("PsychoAura", unreal.Vector(390, -390, 155), {"bPsychoAura": True}),
    ("PsychoHit", unreal.Vector(390, -390, 155), {"bPsychoAura": True, "PsychoHitAt": "now"}),
    ("SealAura", unreal.Vector(390, -390, 155), {"bSealAura": True, "SealActivatedAt": "now"}),
    ("GrimoireOneStack", unreal.Vector(390, -390, 155), {"GrimoireStacks": 1}),
    ("GrimoireFiveStacks", unreal.Vector(390, -390, 155), {"GrimoireStacks": 5}),
    ("AllSevenEffects", unreal.Vector(800, -800, 850), {"DefenseRadius": 400.0, "bZombieAura": True,
        "SuppressionRadius": 500.0, "PlagueRadius": 400.0, "bPsychoAura": True, "bSealAura": True, "GrimoireStacks": 5}),
]
shot_match = re.search(r"-ItemVFXShots=([A-Za-z0-9_,]+)", unreal.SystemLibrary.get_command_line())
if shot_match:
    selected = set(shot_match.group(1).split(","))
    shots = [shot for shot in shots if shot[0] in selected]
    if not shots:
        raise RuntimeError("No matching item VFX preview shots")
started = time.monotonic()
stage = 0
last = started


def tick(delta):
    global stage, last
    try:
        elapsed = time.monotonic() - started
        if elapsed < 25 or time.monotonic() - last < 3:
            return
        if stage >= len(shots) * 2:
            unreal.unregister_slate_post_tick_callback(callback)
            unreal.log("ITEM_VFX_PREVIEW_SUCCESS")
            unreal.SystemLibrary.quit_editor()
            return
        name, position, values = shots[stage // 2]
        if stage % 2 == 0:
            state = unreal.WHItemVisualState()
            state.set_editor_property("TargetPawn", pawn)
            for key, value in values.items():
                state.set_editor_property(key, unreal.GameplayStatics.get_time_seconds(world) if value == "now" else value)
            visual.set_visual_state(state)
            unreal.log(f"ITEM_VFX_PREVIEW_STATE {name} {visual.get_effect_state()}")
            capture.set_actor_location(position, False, False)
            capture.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(position, unreal.Vector(0, 0, 85)), False)
            component.capture_scene()
        else:
            component.capture_scene()
            unreal.RenderingLibrary.export_render_target(world, target, str(OUTPUT), name + ".png")
            unreal.log(f"ITEM_VFX_CAPTURE {name}")
        stage += 1
        last = time.monotonic()
    except Exception:
        unreal.log_error(traceback.format_exc())
        unreal.unregister_slate_post_tick_callback(callback)
        unreal.SystemLibrary.quit_editor()


callback = unreal.register_slate_post_tick_callback(tick)
unreal.EditorPythonScripting.set_keep_python_script_alive(True)
unreal.log("ITEM_VFX_PREVIEW_READY")
