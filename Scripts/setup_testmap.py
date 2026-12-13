# Antillia - richtet die Testkarte automatisch ein.
# Im Editor: Werkzeuge > Python-Skript ausfuehren, oder
# UnrealEditor.exe Antillia.uproject -ExecutePythonScript="<Pfad>\Scripts\setup_testmap.py"
#
# 1. importiert die CSV-Dateien aus Content/Data als DataTables
# 2. baut die Karte /Game/Maps/Testkarte: Ozean, Sonne, Mond, Himmel, Wolken, Nebel, Tageszeit
# 3. setzt einen Schoner (Platzhalter-Rumpf, bis ein echtes Modell da ist)

import os
import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
DATA_DIR = os.path.join(PROJECT_DIR, "Content", "Data")
MAP_PATH = "/Game/Maps/Testkarte"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def log(msg):
    unreal.log("[Antillia] " + msg)


# ---------- 1. DataTables ----------
TABLES = {
    "DT_Ships": "ShipClassRow",
    "DT_Woods": "WoodRow",
    "DT_Ports": "PortRow",
    "DT_Goods": "GoodRow",
    "DT_Nations": "NationRow",
}


def import_tables():
    tasks = []
    for name, struct_name in TABLES.items():
        struct = unreal.load_object(None, "/Script/Antillia." + struct_name)
        if struct is None:
            unreal.log_error("[Antillia] Struktur nicht gefunden: " + struct_name)
            continue
        factory = unreal.CSVImportFactory()
        settings = factory.get_editor_property("automated_import_settings")
        settings.set_editor_property("import_row_struct", struct)
        settings.set_editor_property("import_type", unreal.CSVImportType.ECSV_DATA_TABLE)
        factory.set_editor_property("automated_import_settings", settings)

        task = unreal.AssetImportTask()
        task.set_editor_property("filename", os.path.join(DATA_DIR, name + ".csv"))
        task.set_editor_property("destination_path", "/Game/Data")
        task.set_editor_property("destination_name", name)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", True)
        task.set_editor_property("factory", factory)
        tasks.append(task)
    asset_tools.import_asset_tasks(tasks)
    for name in TABLES:
        ok = unreal.EditorAssetLibrary.does_asset_exist("/Game/Data/" + name)
        log("DataTable %s: %s" % (name, "ok" if ok else "FEHLT"))


# ---------- 2. Karte ----------
def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(*rot))
    if a and label:
        a.set_actor_label(label)
    return a


def build_map():
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        levels.load_level(MAP_PATH)
        for a in actors.get_all_level_actors():
            actors.destroy_actor(a)
    else:
        levels.new_level(MAP_PATH)

    # Wasser: Zone + Ozean
    try:
        zone = spawn(unreal.WaterZone, label="WaterZone")
        ocean = spawn(unreal.WaterBodyOcean, label="Ozean")
        # Ein Ozean fuellt die Wasserzone AUSSERHALB seiner Kuesten-Spline. Ohne Insel
        # schrumpfen wir die Spline auf eine winzige Schleife weit weg, damit rund um
        # das Schiff ueberall Wasser ist, und vergroessern die Zone (8 x 8 km).
        try:
            spline = ocean.get_water_spline()
            spline.clear_spline_points(False)
            for x, y in ((-390000, -390000), (-389000, -390000), (-389000, -389000), (-390000, -389000)):
                spline.add_spline_point(unreal.Vector(x, y, 0), unreal.SplineCoordinateSpace.WORLD, False)
            spline.set_closed_loop(True, True)
            zone.set_editor_property("zone_extent", unreal.Vector2D(800000, 800000))
            oc = ocean.get_water_body_component()
            # Ozean-Flaeche so gross wie die Zone, Kollision passend dazu
            oc.set_editor_property("ocean_extents", unreal.Vector2D(800000, 800000))
            oc.set_editor_property("collision_extents", unreal.Vector(400000, 400000, 10000))
            # Ohne Landschaft nimmt das Wasser diese feste Tiefe fuer Farbe und Truebung.
            # Standard sind 5 m: dann ist das Wasser glasklar und man sieht ins Leere.
            oc.set_editor_property("fixed_water_depth", 100000.0)
        except Exception as e:
            unreal.log_warning("[Antillia] Ozean-Kueste nicht angepasst: %s" % e)
        log("Ozean gesetzt")
    except Exception as e:
        unreal.log_warning("[Antillia] Ozean konnte nicht automatisch gesetzt werden: %s" % e)

    # Sonne (Atmosphaeren-Licht 0) und Mond (Atmosphaeren-Licht 1)
    sun = spawn(unreal.DirectionalLight, (0, 0, 2000), (-40, 90, 0), "Sonne")
    sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sc.set_editor_property("atmosphere_sun_light", True)
    sc.set_editor_property("atmosphere_sun_light_index", 0)
    sc.set_editor_property("intensity", 10.0)
    sc.set_editor_property("light_color", unreal.Color(255, 244, 228, 255))

    moon = spawn(unreal.DirectionalLight, (0, 0, 2100), (40, 270, 0), "Mond")
    mc = moon.get_component_by_class(unreal.DirectionalLightComponent)
    mc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    mc.set_editor_property("atmosphere_sun_light", True)
    mc.set_editor_property("atmosphere_sun_light_index", 1)
    mc.set_editor_property("intensity", 0.25)
    mc.set_editor_property("light_color", unreal.Color(170, 195, 255, 255))
    mc.set_editor_property("cast_shadows", True)

    spawn(unreal.SkyAtmosphere, label="Himmel")
    spawn(unreal.VolumetricCloud, label="Wolken")
    fog = spawn(unreal.ExponentialHeightFog, label="Dunst")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("fog_density", 0.004)
    fc.set_editor_property("enable_volumetric_fog", True)

    sky = spawn(unreal.SkyLight, (0, 0, 1500), label="Himmelslicht")
    skc = sky.get_component_by_class(unreal.SkyLightComponent)
    skc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    skc.set_editor_property("real_time_capture", True)

    spawn(unreal.PostProcessVolume, label="Nachbearbeitung").set_editor_property("unbound", True)

    tod = spawn(unreal.AntilliaTimeOfDay, label="Tageszeit")
    tod.set_editor_property("sun", sun)
    tod.set_editor_property("moon", moon)
    tod.set_editor_property("sky_light", sky)
    tod.set_editor_property("hour", 15.0)

    # Schoner mit Platzhalter-Rumpf (Wuerfel in Schiffsgroesse), bis ein echtes Modell eingesetzt ist
    ship = spawn(unreal.AntilliaShip, (0, 0, 0), (0, 0, 0), "Fortuna (Schoner)")
    ship.set_editor_property("ship_table", unreal.load_asset("/Game/Data/DT_Ships"))
    ship.set_editor_property("wood_table", unreal.load_asset("/Game/Data/DT_Woods"))
    ship.set_editor_property("ship_class", "schooner")
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    ship.get_editor_property("hull_mesh").set_static_mesh(cube)
    ship.set_editor_property("mesh_offset", unreal.Transform(
        location=unreal.Vector(0, 0, 50), rotation=unreal.Rotator(0, 0, 0), scale=unreal.Vector(27, 7.5, 3)))
    ship.set_editor_property("auto_possess_player", unreal.AutoReceiveInput.PLAYER0)

    levels.save_current_level()
    log("Testkarte gespeichert: " + MAP_PATH)


import_tables()
build_map()
log("Fertig. Play druecken: A/D Ruder, W/S Segel, 1/2/3 Zeitraffer, rechte Maustaste Kamera.")
