"""One-time editor script: create the shared preset and wire BP_Village_2FStreet."""
import unreal

PRESET_PACKAGE = '/Game/WH/Maps/Dungeon/Data/GroundDecoration'
PRESET_PATH = PRESET_PACKAGE + '/DA_VillageGroundDecoration'
BP_PATH = '/Game/WH/Maps/Dungeon/Blueprints/Rooms/Village/BP_Village_2FStreet'

assets = unreal.EditorAssetLibrary
if not assets.does_directory_exist(PRESET_PACKAGE):
    assets.make_directory(PRESET_PACKAGE)

if assets.does_asset_exist(PRESET_PATH):
    preset = assets.load_asset(PRESET_PATH)
else:
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', unreal.WHRoomGroundDecorationPreset)
    preset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        'DA_VillageGroundDecoration', PRESET_PACKAGE,
        unreal.WHRoomGroundDecorationPreset, factory)
    if not preset:
        raise RuntimeError('Could not create ground decoration preset')
    assets.save_loaded_asset(preset)

bp = assets.load_asset(BP_PATH)
if not bp:
    raise RuntimeError('Could not load ' + BP_PATH)
subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
handles = subsystem.k2_gather_subobject_data_for_blueprint(bp)
floor_count = 0
component = None
for handle in handles:
    data = subsystem.k2_find_subobject_data_from_handle(handle)
    obj = lib.get_associated_object(data) if data else None
    if isinstance(obj, unreal.WHRoomGroundDecorationComponent):
        component = obj
    if isinstance(obj, unreal.StaticMeshComponent) and obj.get_name().startswith('SMC_Floor'):
        tags = list(obj.get_editor_property('component_tags'))
        if 'DecorFloor' not in [str(tag) for tag in tags]:
            tags.append('DecorFloor')
            obj.set_editor_property('component_tags', tags)
        floor_count += 1

if component is None:
    params = unreal.AddNewSubobjectParams(
        blueprint_context=bp,
        new_class=unreal.WHRoomGroundDecorationComponent,
        parent_handle=handles[0])
    handle, fail_reason = subsystem.add_new_subobject(params)
    if not lib.is_handle_valid(handle):
        raise RuntimeError('Could not add component: ' + str(fail_reason))
    data = subsystem.k2_find_subobject_data_from_handle(handle)
    component = lib.get_associated_object(data)

component.set_editor_property('preset', preset)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
if not assets.save_loaded_asset(bp):
    raise RuntimeError('Could not save village room BP')
unreal.log_warning('GROUND_SETUP preset=' + PRESET_PATH + ' floors=' + str(floor_count) + ' component=' + str(component))
