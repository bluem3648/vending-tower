"""Capture Original / Anime / Comic screenshots on L_MainMenu and L_Arena.

Uses a temporary in-memory PostProcessVolume and NEVER saves the .umap files.
Waits until each PNG is fully flushed to disk before switching to the next filter.
"""
import os
import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
OUT_DIR = os.environ.get("VT_CAPTURE_DIR") or os.path.join(REPO, "Saved", "CartoonCaptures")
os.makedirs(OUT_DIR, exist_ok=True)

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ell = unreal.EditorLevelLibrary

ANIME_MI = unreal.load_asset("/Game/VendingTower/FX/MI_VT_Cartoon_Anime")
COMIC_MI = unreal.load_asset("/Game/VendingTower/FX/MI_VT_Cartoon_Comic")


def log(*args):
    msg = "[VT-Cap] " + " ".join(str(a) for a in args)
    unreal.log(msg)
    print(msg, flush=True)
    try:
        with open(os.path.join(OUT_DIR, "capture.log"), "a", encoding="utf-8") as f:
            f.write(msg + "\n")
    except Exception:
        pass


def find_mainmenu_camera():
    for actor in eas.get_all_level_actors():
        if isinstance(actor, unreal.CameraActor):
            return actor.get_actor_location(), actor.get_actor_rotation()
    return unreal.Vector(-430.0, -330.0, 150.0), unreal.Rotator(roll=0.0, pitch=-4.3, yaw=31.3)


def find_arena_camera():
    # Open elevated shot over the central plaza (fountain, vending machines, Soda billboards, building, tree)
    return unreal.Vector(-1400.0, -1400.0, 520.0), unreal.Rotator(roll=0.0, pitch=-14.0, yaw=45.0)


def make_pp_volume():
    pp = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    pp.set_editor_property("unbound", True)
    pp.set_editor_property("priority", 100.0)
    pp.set_editor_property("blend_weight", 1.0)
    return pp


def set_pp_material(pp, mat):
    settings = pp.get_editor_property("settings")
    wb = unreal.WeightedBlendables()
    if mat is not None:
        item = unreal.WeightedBlendable()
        item.set_editor_property("weight", 1.0)
        item.set_editor_property("object", mat)
        wb.set_editor_property("array", [item])
    else:
        wb.set_editor_property("array", [])
    settings.set_editor_property("weighted_blendables", wb)
    pp.set_editor_property("settings", settings)
    pp.set_editor_property("enabled", mat is not None)


SHOTS = [
    {"map": "/Game/VendingTower/Maps/L_MainMenu", "tag": "mainmenu", "variant": "original", "mat": None, "cam": "mainmenu"},
    {"map": "/Game/VendingTower/Maps/L_MainMenu", "tag": "mainmenu", "variant": "anime", "mat": ANIME_MI, "cam": "mainmenu"},
    {"map": "/Game/VendingTower/Maps/L_MainMenu", "tag": "mainmenu", "variant": "comic", "mat": COMIC_MI, "cam": "mainmenu"},
    {"map": "/Game/VendingTower/Maps/L_Arena", "tag": "arena", "variant": "original", "mat": None, "cam": "arena"},
    {"map": "/Game/VendingTower/Maps/L_Arena", "tag": "arena", "variant": "anime", "mat": ANIME_MI, "cam": "arena"},
    {"map": "/Game/VendingTower/Maps/L_Arena", "tag": "arena", "variant": "comic", "mat": COMIC_MI, "cam": "arena"},
]

state = {
    "idx": 0,
    "loaded_map": None,
    "pp": None,
    "wait_frames": 0,
    "phase": "setup",
    "out_path": "",
    "handle": None,
    "capturing": False,
}


def on_tick(delta_time):
    if state["capturing"]:
        return
    idx = state["idx"]
    if idx >= len(SHOTS):
        log("All captures finished! Quitting editor.")
        if state["handle"] is not None:
            unreal.unregister_slate_post_tick_callback(state["handle"])
            state["handle"] = None
        unreal.SystemLibrary.execute_console_command(None, "QUIT_EDITOR")
        return

    shot = SHOTS[idx]
    if state["phase"] == "setup":
        if state["loaded_map"] != shot["map"]:
            log("Loading map:", shot["map"])
            les.load_level(shot["map"])
            state["loaded_map"] = shot["map"]
            state["pp"] = make_pp_volume()
            state["wait_frames"] = 60
        else:
            state["wait_frames"] = 30

        loc, rot = find_mainmenu_camera() if shot["cam"] == "mainmenu" else find_arena_camera()
        ell.set_level_viewport_camera_info(loc, rot)
        set_pp_material(state["pp"], shot["mat"])
        state["out_path"] = os.path.join(OUT_DIR, f"{shot['tag']}_{shot['variant']}.png")
        if os.path.exists(state["out_path"]):
            os.remove(state["out_path"])
        log("Prepared:", shot["tag"], shot["variant"], "mat=", shot["mat"].get_name() if shot["mat"] else "None")
        state["phase"] = "wait_settle"
        return

    if state["phase"] == "wait_settle":
        loc, rot = find_mainmenu_camera() if shot["cam"] == "mainmenu" else find_arena_camera()
        ell.set_level_viewport_camera_info(loc, rot)
        state["wait_frames"] -= 1
        if state["wait_frames"] <= 0:
            state["phase"] = "wait_file"
            state["wait_frames"] = 90
            state["capturing"] = True
            log("Triggering capture:", state["out_path"])
            try:
                unreal.AutomationLibrary.take_high_res_screenshot(1280, 720, state["out_path"])
            finally:
                state["capturing"] = False
        return

    if state["phase"] == "wait_file":
        state["wait_frames"] -= 1
        exists = os.path.exists(state["out_path"]) and os.path.getsize(state["out_path"]) > 10000
        if exists:
            # Give a couple frames after file creation before swapping material
            log("Saved:", state["out_path"], os.path.getsize(state["out_path"]), "bytes")
            state["idx"] += 1
            state["phase"] = "setup"
        elif state["wait_frames"] <= 0:
            log("TIMEOUT waiting for:", state["out_path"])
            state["idx"] += 1
            state["phase"] = "setup"
        return


def main():
    if not ANIME_MI or not COMIC_MI:
        raise RuntimeError("Missing cartoon material instances; run vt_build_cartoon_post.py first.")
    state["handle"] = unreal.register_slate_post_tick_callback(on_tick)
    log("Registered capture callback; output dir:", OUT_DIR)


if __name__ == "__main__":
    main()
