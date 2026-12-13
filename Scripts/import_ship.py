# Antillia - importiert ein Schiffsmodell (glTF/GLB/FBX) und fasst es zu EINEM Static Mesh zusammen.
# Aufruf:
#   UnrealEditor.exe Antillia.uproject -ExecutePythonScript="<Pfad>\Scripts\import_ship.py"
# Quelle und Name stehen unten in SOURCE / NAME (oder Umgebungsvariablen ANTILLIA_SHIP_SRC / ANTILLIA_SHIP_NAME).
#
# Ergebnis: /Game/Ships/<NAME>/SM_<NAME> mit Nanite, Pivot im Weltursprung (Modellkoordinaten).
# Ausrichtung, Massstab und Wasserlinie setzt setup_testmap.py ueber MeshOffset (siehe SHIP_FIT dort).

import os
import unreal

SOURCE = os.environ.get("ANTILLIA_SHIP_SRC", r"D:\BrowserDownloads\swedish_royal_yacht_amadis.glb")
NAME = os.environ.get("ANTILLIA_SHIP_NAME", "Amadis")
DEST = "/Game/Ships/" + NAME
RAW = DEST + "/Import"
MERGED = DEST + "/SM_" + NAME


def log(m):
    unreal.log("[Antillia] " + m)


# Teile, deren Name eines dieser Woerter enthaelt, weglassen (z.B. eine mitgelieferte Meeresflaeche)
EXCLUDE = [w for w in os.environ.get("ANTILLIA_SHIP_EXCLUDE", "ocean,water").lower().split(",") if w]
# "1": nicht neu importieren, nur die schon importierten Teile neu zusammenfuehren
SKIP_IMPORT = os.environ.get("ANTILLIA_SHIP_SKIP_IMPORT", "") == "1"

# 1. Import
if not SKIP_IMPORT:
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", SOURCE)
    task.set_editor_property("destination_path", RAW)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

reg = unreal.AssetRegistryHelpers.get_asset_registry()
meshes = [unreal.load_asset(str(a.package_name)) for a in reg.get_assets_by_path(RAW, recursive=True)
          if str(a.asset_class_path.asset_name) == "StaticMesh"
          and not any(w in str(a.asset_name).lower() for w in EXCLUDE)]
log("%s: %d Teil-Meshes (ohne %s)" % (NAME, len(meshes), EXCLUDE))

# 2. Alle Teile in eine leere Karte setzen und zu einem Mesh verschmelzen
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
# Die Teile kommen in die gerade offene Karte; die Karte wird danach NICHT gespeichert.
parts = []
for m in meshes:
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    a.static_mesh_component.set_static_mesh(m)
    parts.append(a)

settings = unreal.MeshMergingSettings()
# Pivot im Weltursprung = Ursprung des Modells (in UE 5.9 ueber pivot_type CUSTOM + Ort 0)
pivot_enum = type(settings.get_editor_property("pivot_type"))
custom = [m for m in dir(pivot_enum) if "CUSTOM" in m.upper()]
log("Pivot-Typen: %s" % [m for m in dir(pivot_enum) if m.isupper()])
settings.set_editor_property("pivot_type", getattr(pivot_enum, custom[0]))
settings.set_editor_property("custom_pivot_location", unreal.Vector(0, 0, 0))
settings.set_editor_property("merge_materials", False)
opts = unreal.MergeStaticMeshActorsOptions()
opts.set_editor_property("base_package_name", DEST + "/" + NAME)  # UE setzt "SM_" selbst davor
opts.set_editor_property("destroy_source_actors", True)
opts.set_editor_property("spawn_merged_actor", False)
opts.set_editor_property("mesh_merging_settings", settings)
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
res = sme.merge_static_mesh_actors(parts, opts)
log("Merge-Ergebnis: %s" % (res,))
for a in reg.get_assets_by_path(DEST, recursive=False, include_only_on_disk_assets=False):
    log("  in %s: %s (%s)" % (DEST, a.package_name, a.asset_class_path.asset_name))

mesh = unreal.load_asset(MERGED)
if mesh is None:
    unreal.log_error("[Antillia] Zusammenfuehren fehlgeschlagen: " + MERGED)
else:
    # 3. Nanite an
    try:
        ns = mesh.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", True)
        sme.set_nanite_settings(mesh, ns, True)
    except Exception as e:
        unreal.log_warning("[Antillia] Nanite nicht gesetzt: %s" % e)
    unreal.EditorAssetLibrary.save_asset(MERGED)
    b = mesh.get_bounding_box()
    log("Mesh %s gespeichert, Grenzen min=(%.0f, %.0f, %.0f) max=(%.0f, %.0f, %.0f)" % (
        MERGED, b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z))
