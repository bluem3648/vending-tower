"""Import generated temporary WAV audio files into /Game/VendingTower/Audio/.

Headless usage (editor closed), from repo root:
  "/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "$PWD/VendingTower.uproject" \
    -ExecutePythonScript="$PWD/Art/Source/Unreal/vt_import_audio.py" \
    -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities \
    -unattended -nosplash -nullrhi -stdout

Safe to re-run: existing assets are replaced in place.
"""
import os
import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
RAW_DIR = os.path.join(REPO, "Art", "Source", "Audio", "Raw")
DEST_PATH = "/Game/VendingTower/Audio"

LOOPING_NAMES = {
    "SFX_VT_GhostHover",
    "AMB_VT_Arena",
}

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary


def log(*args):
    msg = "[VT-Audio] " + " ".join(str(a) for a in args)
    unreal.log(msg)
    print(msg)


def should_loop(name):
    return name.startswith("BGM_") or name.startswith("AMB_") or name in LOOPING_NAMES


def main():
    if not os.path.isdir(RAW_DIR):
        raise RuntimeError(f"Audio source directory not found: {RAW_DIR}")

    wav_files = sorted(f for f in os.listdir(RAW_DIR) if f.lower().endswith(".wav"))
    if not wav_files:
        raise RuntimeError(f"No .wav files found in {RAW_DIR}")

    tasks = []
    for filename in wav_files:
        name = os.path.splitext(filename)[0]
        task = unreal.AssetImportTask()
        task.filename = os.path.join(RAW_DIR, filename)
        task.destination_path = DEST_PATH
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.replace_existing_settings = True
        task.save = False
        tasks.append(task)

    log(f"Importing {len(tasks)} WAV files into {DEST_PATH}...")
    tools.import_asset_tasks(tasks)

    imported_count = 0
    for filename, task in zip(wav_files, tasks):
        name = os.path.splitext(filename)[0]
        asset_path = f"{DEST_PATH}/{name}"
        sw = unreal.load_asset(asset_path)
        if not sw:
            log("ERROR: failed to load", asset_path)
            continue
        loop_flag = should_loop(name)
        sw.set_editor_property("looping", loop_flag)
        if name.startswith("BGM_"):
            sw.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
        elif name.startswith("AMB_") or name in LOOPING_NAMES:
            sw.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
        eal.save_loaded_asset(sw)
        imported_count += 1
        log(f"OK {name} (loop={loop_flag}, dur={sw.get_editor_property('duration'):.2f}s)")

    # Create a shared distance attenuation asset for 3D world SFX.
    att_name = "ATT_VT_World"
    att_path = f"{DEST_PATH}/{att_name}"
    if eal.does_asset_exist(att_path):
        att = unreal.load_asset(att_path)
    else:
        att = tools.create_asset(att_name, DEST_PATH, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    if att:
        settings = att.get_editor_property("attenuation")
        settings.set_editor_property("attenuate", True)
        settings.set_editor_property("spatialize", True)
        settings.set_editor_property("attenuation_shape", unreal.AttenuationShape.SPHERE)
        settings.set_editor_property("attenuation_shape_extents", unreal.Vector(350.0, 0.0, 0.0))
        settings.set_editor_property("falloff_distance", 2800.0)
        att.set_editor_property("attenuation", settings)
        eal.save_loaded_asset(att)
        log(f"OK {att_name} (inner=350, falloff=2800)")

    log(f"Done: {imported_count}/{len(wav_files)} SoundWaves saved to {DEST_PATH}")


if __name__ == "__main__":
    main()
