# Geraeusche (aus Tools/gen_sounds.ps1, alle prozedural erzeugt) nach /Game/Audio importieren.
# Schleifen (*_Loop) werden als Schleife markiert.
import os
import glob
import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
src = os.path.join(PROJECT_DIR, "Content", "Audio", "Source")
tasks = []
for wav in sorted(glob.glob(os.path.join(src, "*.wav"))):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", wav)
    t.set_editor_property("destination_path", "/Game/Audio")
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", False)
    tasks.append(t)
asset_tools.import_asset_tasks(tasks)
n = 0
for wav in sorted(glob.glob(os.path.join(src, "*.wav"))):
    name = os.path.splitext(os.path.basename(wav))[0]
    path = "/Game/Audio/" + name
    snd = unreal.load_asset(path)
    if not snd:
        unreal.log_warning("[Klang] fehlt: %s" % path)
        continue
    snd.set_editor_property("looping", name.endswith("_Loop"))
    unreal.EditorAssetLibrary.save_asset(path)
    n += 1
unreal.log("[Klang] %d Geraeusche importiert" % n)
unreal.SystemLibrary.quit_editor()
