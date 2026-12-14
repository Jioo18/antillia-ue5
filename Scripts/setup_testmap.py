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

# Schoner-Modell (Scripts/import_ship.py). Masse in Modell-Einheiten des Imports:
# Rumpf von hull_min bis hull_max entlang der Laengsachse (beim Amadis-Modell Y, Bug bei +Y),
# Kiel bei keel_z. Ziel: Laenge und Tiefgang des Schoners aus DT_Ships (27 m, 3 m).
SHIP_FIT = {
    "mesh": "/Game/Ships/Amadis/SM_Amadis",
    "hull_min": -100849.0, "hull_max": 79286.0, "keel_z": -15973.0,
    "length_cm": 2700.0, "draft_cm": 300.0,
    "yaw": -90,   # dreht Modell-+Y (Bug) nach +X
}

# Weitere freie Modelle (CC BY 4.0, siehe Docs/Assets.md), vor Anker neben den Werft-Schiffen.
# Gleiche Felder wie SHIP_FIT; yaw 0 = Bug liegt im Modell schon bei +X.
# Masse: Soleil Royal Breite ~15 m; Bounty 27,7 m an Deck, 7,3 m breit, ~3,4 m Tiefgang;
# Baltic Cutter (Snapp Opp) laut Museovirasto ~20 m Wasserlinie, ~6 m breit.
IMPORTED = [
    dict(label="Soleil Royal", mesh="/Game/Ships/SoleilRoyal/SM_SoleilRoyal", ship_class="first", nation="FRA",
         hull_min=-7190.0, hull_max=7041.0, keel_z=-1246.0, length_cm=5750.0, draft_cm=550.0, yaw=0),
    dict(label="Bounty", mesh="/Game/Ships/Bounty/SM_Bounty", ship_class="corvette", nation="ENG",
         hull_min=-1511.0, hull_max=1396.0, keel_z=-350.0, length_cm=2800.0, draft_cm=340.0, yaw=0),
    dict(label="Baltic Cutter", mesh="/Game/Ships/BalticCutter/SM_BalticCutter", ship_class="cutter", nation="SWE",
         hull_min=-1073.0, hull_max=867.0, keel_z=-243.0, length_cm=2000.0, draft_cm=200.0, yaw=-90),
]


def fit_transform(fit):
    """MeshOffset: Modell auf Laenge skalieren, Bug nach +X drehen, Wasserlinie auf 0."""
    s = fit["length_cm"] / (fit["hull_max"] - fit["hull_min"])
    mid = (fit["hull_max"] + fit["hull_min"]) / 2.0
    waterline = fit["keel_z"] + fit["draft_cm"] / s
    # Mitte des Rumpfs (in Modell-Laengsachse) nach dem Drehen auf X
    x = {0: s * mid, 180: -s * mid, -90: s * mid, 90: -s * mid}[fit["yaw"]]
    return s, unreal.Transform(
        location=unreal.Vector(-x, 0, -s * waterline),
        rotation=unreal.Rotator(roll=0, pitch=0, yaw=fit["yaw"]),
        scale=unreal.Vector(s, s, s))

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
    "DT_ShipDesigns": "ShipDesignRow",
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


# ---------- 1b. Materialien fuer die Schiffswerft ----------
MEL = unreal.MaterialEditingLibrary


def make_material(name, sail=False):
    path = "/Game/Materials/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        # Vorhandenes Material leeren und neu verdrahten (Loeschen scheitert, solange die Karte es nutzt)
        mat = unreal.load_asset(path)
        MEL.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    vc = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -600, 0)
    if sail:
        # Segeltuch: Vertex-Farbe mal feines Leinenmuster, Licht scheint durch (Foliage-Modell)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        MEL.connect_material_property(vc, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
        sss = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, 300)
        sss.set_editor_property("constant", unreal.LinearColor(0.42, 0.36, 0.26, 1.0))
        MEL.connect_material_property(sss, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
        rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 200)
        rough.set_editor_property("r", 0.95)
        MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    else:
        # Holz und Farbe: RGB = Farbe, Alpha = Rauheit; leichte Holzmaserung per Rauschen
        noise = MEL.create_material_expression(mat, unreal.MaterialExpressionNoise, -900, -200)
        noise.set_editor_property("scale", 0.02)
        noise.set_editor_property("output_min", 0.82)
        noise.set_editor_property("output_max", 1.05)
        mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 0)
        MEL.connect_material_expressions(vc, "RGB", mul, "A")
        MEL.connect_material_expressions(noise, "", mul, "B")
        MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
        MEL.connect_material_property(vc, "A", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("Material %s erstellt" % path)


def import_flags():
    """Flaggen-Texturen aus Content/Textures/Flags (PNG) importieren"""
    folder = os.path.join(PROJECT_DIR, "Content", "Textures", "Flags")
    tasks = []
    for fn in sorted(os.listdir(folder)):
        if not fn.lower().endswith(".png"):
            continue
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", os.path.join(folder, fn))
        t.set_editor_property("destination_path", "/Game/Textures/Flags")
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", True)
        tasks.append(t)
    asset_tools.import_asset_tasks(tasks)
    log("%d Flaggen importiert" % len(tasks))


def make_flag_material():
    """Flaggentuch: Textur-Parameter FlagTex, maskiert (Schwalbenschwanz), weht per World Position Offset"""
    name = "M_Flag"
    path = "/Game/Materials/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        # Vorhandenes Material leeren und neu verdrahten (Loeschen scheitert, solange die Karte es nutzt)
        mat = unreal.load_asset(path)
        MEL.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    tex.set_editor_property("parameter_name", "FlagTex")
    default_tex = unreal.load_asset("/Game/Textures/Flags/T_Flag_ENG")
    if default_tex:
        tex.set_editor_property("texture", default_tex)
    MEL.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 200)
    rough.set_editor_property("r", 0.9)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # Welle: sin(Zeit*1.2 - U*1.6) * U * 35 cm entlang der Normalen
    tc = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1400, 400)
    mask = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1250, 400)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", False)
    mask.set_editor_property("b", False)
    mask.set_editor_property("a", False)
    MEL.connect_material_expressions(tc, "", mask, "")
    tm = MEL.create_material_expression(mat, unreal.MaterialExpressionTime, -1250, 550)
    mt = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1100, 550)
    mt.set_editor_property("const_b", 1.2)
    MEL.connect_material_expressions(tm, "", mt, "A")
    mu = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1100, 400)
    mu.set_editor_property("const_b", 1.6)
    MEL.connect_material_expressions(mask, "", mu, "A")
    sub = MEL.create_material_expression(mat, unreal.MaterialExpressionSubtract, -950, 450)
    MEL.connect_material_expressions(mt, "", sub, "A")
    MEL.connect_material_expressions(mu, "", sub, "B")
    sn = MEL.create_material_expression(mat, unreal.MaterialExpressionSine, -800, 450)
    MEL.connect_material_expressions(sub, "", sn, "")
    amp = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -650, 450)
    MEL.connect_material_expressions(sn, "", amp, "A")
    MEL.connect_material_expressions(mask, "", amp, "B")
    amp2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -500, 450)
    amp2.set_editor_property("const_b", 35.0)
    MEL.connect_material_expressions(amp, "", amp2, "A")
    nrm = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -500, 600)
    wpo = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -350, 500)
    MEL.connect_material_expressions(nrm, "", wpo, "A")
    MEL.connect_material_expressions(amp2, "", wpo, "B")
    MEL.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("Material %s erstellt" % path)


def make_materials():
    try:
        make_material("M_ShipWood")
        make_material("M_Sail", sail=True)
        import_flags()
        make_flag_material()
    except Exception as e:
        unreal.log_error("[Antillia] Materialien: %s" % e)


# Schiffe, die die Werft im Code nach echten Daten baut (Schaustuecke vor Anker)
SHOWCASE = ["victory", "santisima", "bucentaure", "constitution", "hermione", "speedy", "queenanne", "pickle",
            "ocean", "redoutable", "serapis", "bonhomme", "dannebroge"]


# Testgefecht: zwei Linien laufen auf Gegenkurs aneinander vorbei und feuern selbststaendig.
# (Team 1 britisch, Team 2 franzoesisch-spanisch; Abstand der Linien ca. 350 m, eine Kabellaenge zwischen den Schiffen)
BATTLE_Y = 130000.0
BATTLE = [
    # (Entwurf, Team, x, y-Versatz, Kurs)
    ("victory", 1, -60000.0, 0.0, 0.0),
    ("temeraire", 1, -78000.0, 0.0, 0.0),
    ("bellerophon", 1, -96000.0, 0.0, 0.0),
    ("pallas", 1, -70000.0, -14000.0, 0.0),
    ("bucentaure", 2, 60000.0, 35000.0, 180.0),
    ("santisima", 2, 78000.0, 35000.0, 180.0),
    ("redoutable", 2, 96000.0, 35000.0, 180.0),
    ("hermione", 2, 70000.0, 49000.0, 180.0),
]


# ---------- 2. Karte ----------
def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None):
    # rot = (Pitch, Yaw, Roll). unreal.Rotator(a, b, c) waere (Roll, Pitch, Yaw): darum benannt uebergeben,
    # sonst stehen Schiffe mit Kurs 180 kopfueber und Kameras schauen in den Himmel.
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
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
        try:
            # Seegang: Die Standardwellen tuermen sich 2-3 m hoch und laufen ueber die Stueckpforten.
            # Eigene Wellen direkt am Ozean mit maessiger Karibik-Duenung (Wellenkaemme um 1 m).
            waves = unreal.new_object(unreal.GerstnerWaterWaves, outer=ocean)
            gen = unreal.new_object(unreal.GerstnerWaterWaveGeneratorSimple, outer=waves)
            gen.set_editor_property("num_waves", 16)
            gen.set_editor_property("min_amplitude", 2.0)
            gen.set_editor_property("max_amplitude", 32.0)
            gen.set_editor_property("min_wavelength", 400.0)
            gen.set_editor_property("max_wavelength", 4500.0)
            gen.set_editor_property("wind_angle_deg", -110.0)
            gen.set_editor_property("large_wave_steepness", 0.15)
            waves.set_editor_property("gerstner_wave_generator", gen)
            ocean.set_editor_property("water_waves", waves)
            log("Seegang gesetzt (max. Amplitude je Welle 32 cm)")
        except Exception as e:
            unreal.log_warning("[Antillia] Seegang nicht gesetzt: %s" % e)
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
    hull = unreal.load_asset(SHIP_FIT["mesh"]) if unreal.EditorAssetLibrary.does_asset_exist(SHIP_FIT["mesh"]) else None
    if hull:
        # Modell (aus Scripts/import_ship.py) auf Schiffslaenge skalieren, Bug nach +X drehen
        # und so absenken, dass der Rumpf mit dem Tiefgang aus DT_Ships im Wasser liegt.
        s, xf = fit_transform(SHIP_FIT)
        ship.get_editor_property("hull_mesh").set_static_mesh(hull)
        ship.set_editor_property("mesh_offset", xf)
        log("Schiffsmodell %s gesetzt (Massstab %.4f)" % (SHIP_FIT["mesh"], s))
    else:
        cube = unreal.load_asset("/Engine/BasicShapes/Cube")
        ship.get_editor_property("hull_mesh").set_static_mesh(cube)
        ship.set_editor_property("mesh_offset", unreal.Transform(
            location=unreal.Vector(0, 0, 50), rotation=unreal.Rotator(0, 0, 0), scale=unreal.Vector(27, 7.5, 3)))
        log("Kein Schiffsmodell gefunden, Platzhalter-Wuerfel gesetzt")
    ship.set_editor_property("auto_possess_player", unreal.AutoReceiveInput.PLAYER0)

    # Historische Schiffe aus der Werft im Code, nebeneinander vor Anker
    designs = unreal.load_asset("/Game/Data/DT_ShipDesigns")
    y = 9000.0
    for key in SHOWCASE:
        s2 = spawn(unreal.AntilliaShip, (2000.0, y, 0), (0, 0, 0), key)
        s2.set_editor_property("auto_possess_player", unreal.AutoReceiveInput.DISABLED)
        s2.set_editor_property("ship_table", unreal.load_asset("/Game/Data/DT_Ships"))
        s2.set_editor_property("wood_table", unreal.load_asset("/Game/Data/DT_Woods"))
        s2.set_editor_property("design_table", designs)
        s2.set_editor_property("ship_design", key)
        s2.set_editor_property("anchored", True)
        s2.set_editor_property("show_debug_hud", False)
        s2.apply_class_stats()  # baut das Schiff mit der Werft (Python kennt rerun_construction_scripts nicht)
        if key == SHOWCASE[0]:
            gen = s2.get_editor_property("generator")
            log("Werft-Materialien: %s / %s" % (
                gen.get_editor_property("wood_material"), gen.get_editor_property("sail_material")))
        y += 6500.0
    log("%d historische Schiffe aus der Werft gesetzt" % len(SHOWCASE))

    # Freie Modelle in einer zweiten Reihe
    y = 9000.0
    for fit in IMPORTED:
        if not unreal.EditorAssetLibrary.does_asset_exist(fit["mesh"]):
            unreal.log_warning("[Antillia] Modell fehlt: " + fit["mesh"])
            continue
        s3 = spawn(unreal.AntilliaShip, (-7000.0, y, 0), (0, 0, 0), fit["label"])
        s3.set_editor_property("auto_possess_player", unreal.AutoReceiveInput.DISABLED)
        s3.set_editor_property("ship_table", unreal.load_asset("/Game/Data/DT_Ships"))
        s3.set_editor_property("wood_table", unreal.load_asset("/Game/Data/DT_Woods"))
        s3.set_editor_property("ship_class", fit["ship_class"])
        s3.set_editor_property("nation", fit["nation"])
        s3.set_editor_property("ship_name", unreal.Text(fit["label"]))
        s3.set_editor_property("anchored", True)
        s3.set_editor_property("show_debug_hud", False)
        s, xf = fit_transform(fit)
        s3.get_editor_property("hull_mesh").set_static_mesh(unreal.load_asset(fit["mesh"]))
        s3.set_editor_property("mesh_offset", xf)
        s3.apply_class_stats()
        log("Modell %s gesetzt (Massstab %.3f)" % (fit["label"], s))
        y += 7000.0

    # Testgefecht
    for key, team, x, dy, yaw in BATTLE:
        b = spawn(unreal.AntilliaShip, (x, BATTLE_Y + dy, 0), (0, yaw, 0), "Gefecht_" + key)
        b.set_editor_property("auto_possess_player", unreal.AutoReceiveInput.DISABLED)
        b.set_editor_property("ship_table", unreal.load_asset("/Game/Data/DT_Ships"))
        b.set_editor_property("wood_table", unreal.load_asset("/Game/Data/DT_Woods"))
        b.set_editor_property("design_table", designs)
        b.set_editor_property("ship_design", key)
        b.set_editor_property("team", team)
        b.set_editor_property("auto_fire", True)
        b.set_editor_property("show_debug_hud", False)
        b.apply_class_stats()
    cam = spawn(unreal.CameraActor, (0.0, BATTLE_Y - 30000.0, 6000.0), (-10, 70, 0), "Gefechtskamera")
    log("Testgefecht gesetzt (%d Schiffe, Kamera 'Gefechtskamera')" % len(BATTLE))

    levels.save_current_level()
    log("Testkarte gespeichert: " + MAP_PATH)


import_tables()
make_materials()
build_map()
log("Fertig. Play druecken: A/D Ruder, W/S Segel, 1/2/3 Zeitraffer, rechte Maustaste Kamera.")
