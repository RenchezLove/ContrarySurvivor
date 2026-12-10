"""Run in the UE editor with /Game/Maps/L_World_C open and saved. Changes one mesh only."""
from pathlib import Path
import unreal as u

RADIO_DIR = '/Game/Environment/Props/PumpStation'
NEW_MESH = RADIO_DIR + '/SM_FieldRadioRecorder'
OLD_MESH = '/Game/Environment/Props/ScientistBase/SM_Radio'
LEVEL = '/Game/Maps/L_World_C'

def art_path(asset):
    return asset.get_path_name().split('.')[0]

def place_field_radio():
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if world.get_outermost().get_name() != LEVEL:
        raise RuntimeError('Open the pump station gameplay map before replacing the receiver.')
    actors = u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
    markers = [a for a in actors if 'MarevoPumpRadio' in [str(tag) for tag in a.tags]]
    if len(markers) != 1:
        raise RuntimeError('Expected exactly one pump radio quest marker, got %d' % len(markers))
    marker = markers[0]
    receiver = marker.get_attach_parent_actor()
    if not receiver or not isinstance(receiver, u.StaticMeshActor):
        raise RuntimeError('Radio quest marker has no static mesh actor parent.')
    component = receiver.static_mesh_component
    old = component.static_mesh
    if not old or art_path(old) not in (NEW_MESH, OLD_MESH):
        raise RuntimeError('Pump radio has an unexpected mesh; preserving manual edits.')
    new = u.load_asset(NEW_MESH)
    if not new:
        raise RuntimeError('Install the field radio mesh and material first.')
    location = receiver.get_actor_transform().export_text()
    target_location = marker.get_actor_transform().export_text()
    tags = list(marker.tags)
    parent = receiver.get_attach_parent_actor()
    if art_path(old) != NEW_MESH:
        with u.ScopedEditorTransaction('Place field radio at pump station'):
            receiver.modify()
            component.modify()
            component.set_editor_property('static_mesh', new)
        if not u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level():
            raise RuntimeError('Saving L_World_C failed')
    assert component.static_mesh == new
    assert marker.get_attach_parent_actor()==receiver and receiver.get_attach_parent_actor()==parent
    assert marker.get_actor_transform().export_text()==target_location and marker.tags==tags
    assert receiver.get_actor_transform().export_text()==location
    return {'world':world.get_outermost().get_name(), 'actor':receiver.get_path_name(), 'mesh':art_path(new), 'quest_marker':marker.get_path_name(),'receiver_transform':location,'target_transform':target_location}

if __name__ == '__main__':
    print(place_field_radio())
