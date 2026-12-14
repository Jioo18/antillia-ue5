# Antillia - baut die Karte /Game/Maps/Karibik:
# Gelaende aus Content/Data/World/Caribbean_Height.png (Natural Earth, gemeinfrei), Ozean ueber die ganze Karibik,
# alle Haefen aus DT_Ports an ihrer echten Lage, der Spieler-Schoner vor Port Royal.
# UnrealEditor.exe Antillia.uproject -ExecutePythonScript="<Pfad>\Scripts\setup_caribbean.py"
import os
import unreal

ANTILLIA_LIBRARY = True
_here = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "setup_testmap.py")
exec(open(_here, encoding="utf-8").read(), globals())

CARIB_MAP = "/Game/Maps/Karibik"
START_PORT = "portroyal"


def build_caribbean():
    if unreal.EditorAssetLibrary.does_asset_exist(CARIB_MAP):
        levels.load_level(CARIB_MAP)
        for a in actors.get_all_level_actors():
            actors.destroy_actor(a)
    else:
        levels.new_level(CARIB_MAP)

    # 200 x 200 km Wasser, Dunst duenner fuer weite Sicht
    tod = build_environment(extent_cm=20000000.0, fog_density=0.0012)
    tod.set_editor_property("hour", 9.0)

    terrain = spawn(unreal.AntilliaWorldTerrain, (0, 0, 0), (0, 0, 0), "Karibik-Gelaende")
    terrain.set_editor_property("material", unreal.load_asset("/Game/Materials/M_Terrain"))
    log("Gelaende gesetzt")

    ports = unreal.load_asset("/Game/Data/DT_Ports")
    names = unreal.DataTableFunctionLibrary.get_data_table_row_names(ports)
    start = None
    for name in names:
        p = spawn(unreal.AntilliaPort, (0, 0, 0), (0, 0, 0), "Hafen_" + str(name))
        p.set_editor_property("port_table", ports)
        p.set_editor_property("port_id", name)
        p.rebuild()
        if str(name) == START_PORT:
            start = p
    log("%d Haefen gesetzt" % len(names))

    # Leben auf See: Haendler, Patrouillen und Piraten um den Spieler
    spawn(unreal.AntilliaTraffic, (0, 0, 0), (0, 0, 0), "Seeverkehr")

    # Spieler: ein Werft-Schoner vor Port Royal
    ship = spawn(unreal.AntilliaShip, (0, 0, 0), (0, 0, 0), "Fortuna (Schoner)")
    ship.set_editor_property("ship_table", unreal.load_asset("/Game/Data/DT_Ships"))
    ship.set_editor_property("wood_table", unreal.load_asset("/Game/Data/DT_Woods"))
    ship.set_editor_property("design_table", unreal.load_asset("/Game/Data/DT_ShipDesigns"))
    ship.set_editor_property("ship_design", "pickle")
    ship.set_editor_property("ship_name", unreal.Text("Fortuna"))
    ship.set_editor_property("auto_possess_player", unreal.AutoReceiveInput.PLAYER0)
    if start:
        a = start.get_editor_property("anchorage")
        ship.set_actor_location(unreal.Vector(a.x, a.y, 0.0), False, False)
        # Bug zur See: der Hafen schaut landeinwaerts
        ship.set_actor_rotation(unreal.Rotator(pitch=0.0, yaw=start.get_actor_rotation().yaw + 180.0, roll=0.0), False)
        log("Start vor %s bei %.0f / %.0f" % (START_PORT, a.x, a.y))
    ship.apply_class_stats()

    levels.save_current_level()
    log("Karibik gespeichert: " + CARIB_MAP)


import_tables()
make_materials()
build_caribbean()
