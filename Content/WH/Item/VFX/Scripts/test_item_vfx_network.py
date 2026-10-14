"""Dedicated server + two-client PIE verification of ground-only item VFX.
Only item preview assets are saved; changed play settings are restored before exit.
"""
import time
import traceback
import unreal

unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property("default_game_mode", unreal.GameModeBase)
editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
floor = editor_actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, -10))
floor.set_actor_scale3d(unreal.Vector(14, 14, 0.2))
floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
editor_actors.spawn_actor_from_class(unreal.Character, unreal.Vector(0, 0, 90))
editor_actors.spawn_actor_from_class(unreal.WHItemEffectVisualActor, unreal.Vector(0, 0, 90))
unreal.EditorLoadingAndSavingUtils.save_map(world, "/Game/WH/Item/VFX/Preview/L_ItemVFXNetworkTest")
settings = unreal.get_default_object(unreal.load_class(None, "/Script/UnrealEd.LevelEditorPlaySettings"))
keys = ("PlayNumberOfClients", "RunUnderOneProcess", "bLaunchSeparateServer")
previous = {key: settings.get_editor_property(key) for key in keys}
# The project uses Play As Client, with an explicit dedicated server.
settings.set_editor_property("PlayNumberOfClients", 2)
settings.set_editor_property("RunUnderOneProcess", True)
settings.set_editor_property("bLaunchSeparateServer", True)
level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
level.editor_request_begin_play()
started = time.monotonic()
stage = 0
last = started
visual = None
pawn = None
server = None
clients = []
component_paths = {}
phases = [
    {"DefenseRadius": 400.0, "bZombieAura": True, "SuppressionRadius": 500.0,
     "PlagueRadius": 400.0, "bPsychoAura": True, "bSealAura": True, "GrimoireStacks": 5},
    {"PlagueRadius": 400.0, "bPsychoAura": True, "bSealAura": True, "GrimoireStacks": 1},
    {},
    {"SuppressionRadius": 500.0, "PlagueRadius": 400.0, "bPsychoAura": True,
     "bSealAura": True, "GrimoireStacks": 3},
]
# Repeat the final persistent state to exercise an isolated hit update without ForceNetUpdate.
phases.append(phases[-1].copy())


def apply(values):
    previous_state = visual.get_effect_state()
    state = unreal.WHItemVisualState()
    state.set_editor_property("TargetPawn", pawn)
    for key, value in values.items():
        state.set_editor_property(key, value)
    if values.get("bPsychoAura"):
        state.set_editor_property("PsychoHitAt", unreal.GameplayStatics.get_time_seconds(server))
    if values.get("bSealAura"):
        started_at = (previous_state.get_editor_property("SealActivatedAt")
                      if previous_state.get_editor_property("bSealAura")
                      else unreal.GameplayStatics.get_time_seconds(server))
        state.set_editor_property("SealActivatedAt", started_at)
    visual.set_visual_state(state)


def finish(success):
    level.editor_request_end_play()
    for key, value in previous.items():
        settings.set_editor_property(key, value)
    unreal.unregister_slate_post_tick_callback(callback)
    if success:
        unreal.log("ITEM_VFX_NETWORK_SUCCESS dedicated_server=1 clients=2 ground=3 character_auras=0")
    unreal.SystemLibrary.quit_editor()


def tick(delta):
    global stage, last, visual, pawn, server, clients
    try:
        now = time.monotonic()
        if now - started > 120:
            raise RuntimeError("Network test timed out")
        if now - started < 10 or now - last < 3:
            return
        worlds = unreal.EditorLevelLibrary.get_pie_worlds(True)
        if stage == 0:
            servers = [w for w in worlds if unreal.SystemLibrary.is_dedicated_server(w)]
            clients = [w for w in worlds if not unreal.SystemLibrary.is_dedicated_server(w)]
            if len(servers) != 1 or len(clients) != 2:
                return
            server = servers[0]
            pawn = unreal.GameplayStatics.get_all_actors_of_class(server, unreal.Character)[0]
            visual = unreal.GameplayStatics.get_all_actors_of_class(server, unreal.WHItemEffectVisualActor)[0]
            apply(phases[0])
            assert visual.get_component_by_class(unreal.MaterialBillboardComponent) is None, "Server allocated a billboard"
            assert visual.get_component_by_class(unreal.DecalComponent) is None, "Server allocated a decal"
            unreal.log("ITEM_VFX_NETWORK_SERVER_STATE ground=3 character_auras=0")
        elif 1 <= stage <= len(phases):
            expected = phases[stage - 1]
            for index, client in enumerate(clients):
                instances = unreal.GameplayStatics.get_all_actors_of_class(client, unreal.WHItemEffectVisualActor)
                assert len(instances) == 1, f"Client {index}: wrong visual actor count"
                instance = instances[0]
                state = instance.get_effect_state()
                assert state.get_editor_property("TargetPawn") is not None, "Pawn reference failed to replicate"
                for key in ("DefenseRadius", "SuppressionRadius", "PlagueRadius", "bZombieAura", "bPsychoAura", "bSealAura", "GrimoireStacks"):
                    assert state.get_editor_property(key) == expected.get(key, 0), f"Client {index}: {key} did not replicate"
                billboards = {c.get_name(): c for c in instance.get_components_by_class(unreal.MaterialBillboardComponent)}
                decals = {c.get_name(): c for c in instance.get_components_by_class(unreal.DecalComponent)}
                assert not billboards, f"Client {index}: character aura billboard was created"
                for name, key in (("DefenseGround", "DefenseRadius"), ("SuppressionGround", "SuppressionRadius"), ("PlagueGround", "PlagueRadius")):
                    assert name in decals and decals[name].is_visible() == bool(expected.get(key, 0)), f"Client {index}: {name} visibility"
                paths = {name: c.get_path_name() for name, c in {**billboards, **decals}.items()}
                if stage == 1:
                    component_paths[index] = paths
                else:
                    assert paths == component_paths[index], "Reactivation duplicated/replaced components"
                if expected.get("bPsychoAura"):
                    assert state.get_editor_property("PsychoHitAt") == visual.get_effect_state().get_editor_property("PsychoHitAt"), "Latest hit timestamp did not replicate on the normal schedule"
                unreal.log(f"ITEM_VFX_NETWORK_CLIENT {index} stage={stage} passed ground=3 character_auras=0")
            if stage < len(phases):
                apply(phases[stage])
            else:
                visual.destroy_actor()
        elif stage == len(phases) + 1:
            for client in clients:
                assert not unreal.GameplayStatics.get_all_actors_of_class(client, unreal.WHItemEffectVisualActor), "Destroyed actor remains on client"
            finish(True)
            return
        stage += 1
        last = now
    except Exception:
        unreal.log_error(traceback.format_exc())
        finish(False)


callback = unreal.register_slate_post_tick_callback(tick)
unreal.EditorPythonScripting.set_keep_python_script_alive(True)
unreal.log("ITEM_VFX_NETWORK_READY")
