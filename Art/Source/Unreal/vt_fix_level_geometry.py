"""Apply Vending Tower level geometry fixes in Unreal's Python commandlet.

Run after rebuilding L_Arena with vt_build_content.py. Only these two maps
are saved. Re-running the script updates the same actors in place.
"""

import json
from pathlib import Path

import unreal


MAPS = "/Game/VendingTower/Maps/"
EXPLORE_TAG = unreal.Name("VTExploreBounds")
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def save_level():
    if not levels.save_current_level():
        raise RuntimeError("Could not save current level")


def ensure_arena_explore_bounds(layout, actors):
    half_size = layout["size_cm"] / 2
    low_z, high_z = layout["explore_z_cm"]
    center = unreal.Vector(0, 0, (low_z + high_z) / 2)
    extent = unreal.Vector(half_size, half_size, (high_z - low_z) / 2)

    matches = [actor for actor in actors.get_all_level_actors() if actor.actor_has_tag(EXPLORE_TAG)]
    if len(matches) > 1 or (matches and not isinstance(matches[0], unreal.TriggerBox)):
        raise RuntimeError("L_Arena needs a single TriggerBox tagged VTExploreBounds")

    bounds = matches[0] if matches else actors.spawn_actor_from_class(unreal.TriggerBox, center)
    bounds.set_actor_location(center, False, False)
    bounds.set_actor_rotation(unreal.Rotator(), False)
    bounds.set_actor_scale3d(unreal.Vector(1, 1, 1))
    bounds.set_actor_label("ExploreBounds")
    bounds.set_folder_path("Gameplay")
    bounds.set_editor_property("tags", [EXPLORE_TAG])
    box = bounds.get_component_by_class(unreal.BoxComponent)
    box.set_box_extent(extent)
    box.set_collision_profile_name("NoCollision")
    bounds.set_actor_hidden_in_game(True)
    unreal.log(f"VT: Arena exploration bounds center {center}, extent {extent}")


def fix_arena():
    source = Path(__file__).resolve().parent.parent / "Arena" / "arena_layout.json"
    layout = json.loads(source.read_text(encoding="utf-8"))
    if not levels.load_level(MAPS + "L_Arena"):
        raise RuntimeError("Could not load L_Arena")
    ensure_arena_explore_bounds(layout, actors)
    save_level()


def fix_title():
    if not levels.load_level(MAPS + "L_MainMenu"):
        raise RuntimeError("Could not load L_MainMenu")
    by_label = {actor.get_actor_label(): actor for actor in actors.get_all_level_actors()}
    grass = by_label["Title_Grass"]
    road = by_label["Title_Road"]
    grass_center, grass_extent = grass.get_actor_bounds(False)
    grass_top = grass_center.z + grass_extent.z
    road_local_top = road.static_mesh_component.get_local_bounds()[1].z
    location = road.get_actor_location()
    # Separate the visible surfaces while keeping the road seated in the grass.
    road_top = grass_top + 1.0
    location.z = road_top - road_local_top * road.get_actor_scale3d().z
    road.set_actor_location(location, False, False)
    save_level()
    unreal.log(f"VT: Title road top {road_top:.2f}, grass top {grass_top:.2f}")


if __name__ == "__main__":
    fix_arena()
    fix_title()
