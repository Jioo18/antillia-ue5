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
        # Alterung wie am Rumpf: nie reines Schwarz (Lampenschwarz), senkrechte Laufspuren, Abrieb
        floor_c = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -300, 200)
        floor_c.set_editor_property("constant", unreal.LinearColor(0.022, 0.019, 0.016, 1.0))
        mx = MEL.create_material_expression(mat, unreal.MaterialExpressionMax, -150, 100)
        MEL.connect_material_expressions(mul, "", mx, "A")
        MEL.connect_material_expressions(floor_c, "", mx, "B")
        lp = MEL.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -900, 300)
        sv = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -900, 420)
        sv.set_editor_property("constant", unreal.LinearColor(0.05, 0.05, 0.004, 1.0))
        st = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -750, 350)
        MEL.connect_material_expressions(lp, "", st, "A")
        MEL.connect_material_expressions(sv, "", st, "B")
        streak = MEL.create_material_expression(mat, unreal.MaterialExpressionNoise, -600, 350)
        streak.set_editor_property("scale", 1.0)
        streak.set_editor_property("levels", 3)
        streak.set_editor_property("output_min", 0.72)
        streak.set_editor_property("output_max", 1.05)
        MEL.connect_material_expressions(st, "", streak, "Position")
        m2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 0, 100)
        MEL.connect_material_expressions(mx, "", m2, "A")
        MEL.connect_material_expressions(streak, "", m2, "B")
        MEL.connect_material_property(m2, "", unreal.MaterialProperty.MP_BASE_COLOR)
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

    # Wind: zwei laufende Wellen entlang des Tuchs, zum freien Ende hin staerker (am Stock ruhig)
    #   w = (sin(t*3.1 - u*7) * 38 + sin(t*5.7 - u*13 + v*2.5) * 12) * u   (cm, entlang der Normalen)
    tc = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1600, 400)
    mask = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1450, 400)
    for k, val in (("r", True), ("g", False), ("b", False), ("a", False)):
        mask.set_editor_property(k, val)
    MEL.connect_material_expressions(tc, "", mask, "")
    vmask = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1450, 520)
    for k, val in (("r", False), ("g", True), ("b", False), ("a", False)):
        vmask.set_editor_property(k, val)
    MEL.connect_material_expressions(tc, "", vmask, "")
    tm = MEL.create_material_expression(mat, unreal.MaterialExpressionTime, -1450, 650)

    def wave(t_mul, u_mul, v_mul, amp, y):
        mt = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1300, y)
        mt.set_editor_property("const_b", t_mul)
        MEL.connect_material_expressions(tm, "", mt, "A")
        mu = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1300, y + 60)
        mu.set_editor_property("const_b", u_mul)
        MEL.connect_material_expressions(mask, "", mu, "A")
        sub = MEL.create_material_expression(mat, unreal.MaterialExpressionSubtract, -1150, y)
        MEL.connect_material_expressions(mt, "", sub, "A")
        MEL.connect_material_expressions(mu, "", sub, "B")
        arg = sub
        if v_mul:
            mv = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1150, y + 60)
            mv.set_editor_property("const_b", v_mul)
            MEL.connect_material_expressions(vmask, "", mv, "A")
            ad = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -1050, y)
            MEL.connect_material_expressions(sub, "", ad, "A")
            MEL.connect_material_expressions(mv, "", ad, "B")
            arg = ad
        sn = MEL.create_material_expression(mat, unreal.MaterialExpressionSine, -950, y)
        sn.set_editor_property("period", 6.283185)
        MEL.connect_material_expressions(arg, "", sn, "")
        am = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -850, y)
        am.set_editor_property("const_b", amp)
        MEL.connect_material_expressions(sn, "", am, "A")
        return am

    w1 = wave(3.1, 7.0, 0.0, 38.0, 400)
    w2 = wave(5.7, 13.0, 2.5, 12.0, 560)
    ws = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -700, 450)
    MEL.connect_material_expressions(w1, "", ws, "A")
    MEL.connect_material_expressions(w2, "", ws, "B")
    amp2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -550, 450)
    MEL.connect_material_expressions(ws, "", amp2, "A")
    MEL.connect_material_expressions(mask, "", amp2, "B")
    nrm = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -500, 600)
    wpo = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -350, 500)
    MEL.connect_material_expressions(nrm, "", wpo, "A")
    MEL.connect_material_expressions(amp2, "", wpo, "B")
    MEL.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("Material %s erstellt" % path)


def _fresh_material(name):
    path = "/Game/Materials/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        MEL.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    return mat, path


def _custom(mat, idx, x, y):
    c = MEL.create_material_expression(mat, unreal.MaterialExpressionPerInstanceCustomData, x, y)
    c.set_editor_property("data_index", idx)
    return c


def _soft_edge_opacity(mat, opacity_in, noise_scale, x=-900, y=400, dither=True):
    """Weicher Rand fuer Kugel-Partikel: (1 - Fresnel) * Rauschen * Deckkraft, ueber Dither maskiert
    (TSR glaettet das Raster; keine Sortierprobleme, Rauch wirft Schatten)."""
    fr = MEL.create_material_expression(mat, unreal.MaterialExpressionFresnel, x, y)
    fr.set_editor_property("exponent", 0.9)  # kleiner = breiterer weicher Rand (1.6 sah nach harten Wattebaellchen aus)
    inv = MEL.create_material_expression(mat, unreal.MaterialExpressionOneMinus, x + 150, y)
    MEL.connect_material_expressions(fr, "", inv, "")
    noise = MEL.create_material_expression(mat, unreal.MaterialExpressionNoise, x, y + 150)
    noise.set_editor_property("scale", noise_scale)
    noise.set_editor_property("levels", 4)
    noise.set_editor_property("output_min", 0.0)
    noise.set_editor_property("output_max", 1.3)
    m1 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, x + 300, y)
    MEL.connect_material_expressions(inv, "", m1, "A")
    MEL.connect_material_expressions(noise, "", m1, "B")
    m2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, x + 450, y)
    MEL.connect_material_expressions(m1, "", m2, "A")
    MEL.connect_material_expressions(opacity_in, "", m2, "B")
    if not dither:
        # Durchscheinend (Pulverdampf). Gegen sichtbare Kugelraender ("Ringe"):
        # - Rand ueber (N.V)^2 statt hartem Fresnel ausblenden: die Ballen laufen nach aussen ganz weich aus
        # - DepthFade: wo ein Ballen Wasser oder Rumpf schneidet, keine harte Kante
        # - Rauschen nicht bis 0, sonst entstehen Loecher mit Kanten
        noise.set_editor_property("output_min", 0.45)
        fr.set_editor_property("exponent", 1.0)
        pw = MEL.create_material_expression(mat, unreal.MaterialExpressionPower, x + 225, y - 120)
        pw.set_editor_property("const_exponent", 2.2)
        MEL.connect_material_expressions(inv, "", pw, "Base")
        MEL.connect_material_expressions(pw, "", m1, "A")
        df = MEL.create_material_expression(mat, unreal.MaterialExpressionDepthFade, x + 600, y)
        df.set_editor_property("fade_distance_default", 400.0)
        MEL.connect_material_expressions(m2, "", df, "Opacity")
        MEL.connect_material_property(df, "", unreal.MaterialProperty.MP_OPACITY)
        return
    # DitherTemporalAA ist in UE 5.9 keine Ausdrucksklasse, sondern eine Engine-Materialfunktion
    fn = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
    if fn:
        dith = MEL.create_material_expression(mat, unreal.MaterialExpressionMaterialFunctionCall, x + 600, y)
        dith.set_editor_property("material_function", fn)
        MEL.connect_material_expressions(m2, "", dith, "Alpha Threshold")
        MEL.connect_material_property(dith, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    else:
        log("DitherTemporalAA nicht gefunden, Deckkraft ohne Dither")
        MEL.connect_material_property(m2, "", unreal.MaterialProperty.MP_OPACITY_MASK)


def make_hull_material():
    """Rumpf: Farbe aus Vertex-Farbe, dazu Plankengaenge (~22 cm), versetzte Plankenstoesse, Maserung laengs.
    UV des Rumpfs: U = X/200 cm, V = Z/200 cm (Bordwand) bzw. Y/150 cm (Deck)."""
    mat, path = _fresh_material("M_ShipHull")
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    mat.set_editor_property("two_sided", True)
    E = unreal
    def node(cls, x, y, **props):
        n = MEL.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n
    def mul(a, b, x, y, ai="", bi=""):
        m = node(E.MaterialExpressionMultiply, x, y)
        MEL.connect_material_expressions(a, ai, m, "A")
        MEL.connect_material_expressions(b, bi, m, "B")
        return m
    vc = node(E.MaterialExpressionVertexColor, -400, -300)
    tc = node(E.MaterialExpressionTextureCoordinate, -1800, 0)
    u = node(E.MaterialExpressionComponentMask, -1650, -60, r=True, g=False, b=False, a=False)
    v = node(E.MaterialExpressionComponentMask, -1650, 60, r=False, g=True, b=False, a=False)
    MEL.connect_material_expressions(tc, "", u, "")
    MEL.connect_material_expressions(tc, "", v, "")
    # Plankengaenge: Naht wo frac(V*9) nahe 0
    v9 = node(E.MaterialExpressionMultiply, -1500, 60, const_b=9.0)
    MEL.connect_material_expressions(v, "", v9, "A")
    fv = node(E.MaterialExpressionFrac, -1350, 60)
    MEL.connect_material_expressions(v9, "", fv, "")
    ofv = node(E.MaterialExpressionOneMinus, -1200, 120)
    MEL.connect_material_expressions(fv, "", ofv, "")
    mn = node(E.MaterialExpressionMin, -1050, 60)
    MEL.connect_material_expressions(fv, "", mn, "A")
    MEL.connect_material_expressions(ofv, "", mn, "B")
    sc = node(E.MaterialExpressionMultiply, -900, 60, const_b=28.0)
    MEL.connect_material_expressions(mn, "", sc, "A")
    seam = node(E.MaterialExpressionSaturate, -750, 60)
    MEL.connect_material_expressions(sc, "", seam, "")
    # Plankenstoesse: alle ~6 m, je Gang versetzt
    fl = node(E.MaterialExpressionFloor, -1350, 220)
    MEL.connect_material_expressions(v9, "", fl, "")
    sh = node(E.MaterialExpressionMultiply, -1200, 220, const_b=0.37)
    MEL.connect_material_expressions(fl, "", sh, "A")
    u3 = node(E.MaterialExpressionMultiply, -1500, -60, const_b=0.33)
    MEL.connect_material_expressions(u, "", u3, "A")
    ad = node(E.MaterialExpressionAdd, -1050, 220)
    MEL.connect_material_expressions(u3, "", ad, "A")
    MEL.connect_material_expressions(sh, "", ad, "B")
    fu = node(E.MaterialExpressionFrac, -900, 220)
    MEL.connect_material_expressions(ad, "", fu, "")
    ofu = node(E.MaterialExpressionOneMinus, -750, 280)
    MEL.connect_material_expressions(fu, "", ofu, "")
    mn2 = node(E.MaterialExpressionMin, -600, 220)
    MEL.connect_material_expressions(fu, "", mn2, "A")
    MEL.connect_material_expressions(ofu, "", mn2, "B")
    sc2 = node(E.MaterialExpressionMultiply, -450, 220, const_b=180.0)
    MEL.connect_material_expressions(mn2, "", sc2, "A")
    butt = node(E.MaterialExpressionSaturate, -300, 220)
    MEL.connect_material_expressions(sc2, "", butt, "")
    joint = node(E.MaterialExpressionMin, -150, 120)
    MEL.connect_material_expressions(seam, "", joint, "A")
    MEL.connect_material_expressions(butt, "", joint, "B")
    # 1 auf der Planke, 0.62 in der Fuge
    shade = node(E.MaterialExpressionLinearInterpolate, 0, 120, const_a=0.62, const_b=1.0)
    MEL.connect_material_expressions(joint, "", shade, "Alpha")
    # Maserung: Rauschen, laengs gestreckt (U langsam, V schnell), pro Planke etwas andere Helligkeit
    gx = node(E.MaterialExpressionMultiply, -1500, 400, const_b=1.5)
    MEL.connect_material_expressions(u, "", gx, "A")
    gy = node(E.MaterialExpressionMultiply, -1500, 500, const_b=90.0)
    MEL.connect_material_expressions(v, "", gy, "A")
    ap = node(E.MaterialExpressionAppendVector, -1350, 450)
    MEL.connect_material_expressions(gx, "", ap, "A")
    MEL.connect_material_expressions(gy, "", ap, "B")
    ap3 = node(E.MaterialExpressionAppendVector, -1200, 450, )
    zero = node(E.MaterialExpressionConstant, -1350, 560, r=0.0)
    MEL.connect_material_expressions(ap, "", ap3, "A")
    MEL.connect_material_expressions(zero, "", ap3, "B")
    grain = node(E.MaterialExpressionNoise, -1050, 450, scale=1.0, levels=3, output_min=0.8, output_max=1.08)
    MEL.connect_material_expressions(ap3, "", grain, "Position")
    plank_var = node(E.MaterialExpressionNoise, -1050, 600, scale=0.9, levels=1, output_min=0.88, output_max=1.06)
    fl3 = node(E.MaterialExpressionAppendVector, -1200, 600)
    MEL.connect_material_expressions(fl, "", fl3, "A")
    MEL.connect_material_expressions(u3, "", fl3, "B")
    MEL.connect_material_expressions(fl3, "", plank_var, "Position")
    g2 = mul(grain, plank_var, -850, 500)
    g3 = mul(g2, shade, 150, 200)
    col = mul(vc, g3, 300, 0, ai="RGB")
    # Fugen und Maserung etwas rauer
    rough_add = node(E.MaterialExpressionLinearInterpolate, 300, 200, const_b=1.0)
    MEL.connect_material_expressions(vc, "A", rough_add, "A")
    inv = node(E.MaterialExpressionOneMinus, 150, 300)
    MEL.connect_material_expressions(shade, "", inv, "")
    MEL.connect_material_expressions(inv, "", rough_add, "Alpha")
    # ---- Alterung (Detailproduktion): alles im Material, keine Bildtexturen noetig ----
    # Ortsangaben im Rumpf-Raum: Z = 0 ist die Wasserlinie, X laengs, Y quer
    lp = node(E.MaterialExpressionLocalPosition, -1800, 900)
    lz = node(E.MaterialExpressionComponentMask, -1650, 900, r=False, g=False, b=True, a=False)
    MEL.connect_material_expressions(lp, "", lz, "")
    def c3(x, y, r, g, b):
        n = node(E.MaterialExpressionConstant3Vector, x, y)
        n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
        return n
    def noise_at(scale_vec, x, y, scale, lo, hi, levels=3):
        st = node(E.MaterialExpressionMultiply, x - 150, y)
        MEL.connect_material_expressions(lp, "", st, "A")
        MEL.connect_material_expressions(scale_vec, "", st, "B")
        n = node(E.MaterialExpressionNoise, x, y, scale=scale, levels=levels, output_min=lo, output_max=hi)
        MEL.connect_material_expressions(st, "", n, "Position")
        return n
    def band(zc, half, x, y):
        # 1 bei Hoehe zc, 0 ab +-half
        sub = node(E.MaterialExpressionSubtract, x, y, const_b=zc)
        MEL.connect_material_expressions(lz, "", sub, "A")
        ab = node(E.MaterialExpressionAbs, x + 120, y)
        MEL.connect_material_expressions(sub, "", ab, "")
        dv = node(E.MaterialExpressionMultiply, x + 240, y, const_b=1.0 / half)
        MEL.connect_material_expressions(ab, "", dv, "A")
        om = node(E.MaterialExpressionOneMinus, x + 360, y)
        MEL.connect_material_expressions(dv, "", om, "")
        sat = node(E.MaterialExpressionSaturate, x + 480, y)
        MEL.connect_material_expressions(om, "", sat, "")
        return sat
    def lerp(a, b, alpha, x, y, ai="", bi=""):
        l = node(E.MaterialExpressionLinearInterpolate, x, y)
        MEL.connect_material_expressions(a, ai, l, "A")
        MEL.connect_material_expressions(b, bi, l, "B")
        MEL.connect_material_expressions(alpha, "", l, "Alpha")
        return l

    # 1) Laufspuren: senkrecht gestrecktes Rauschen (Regen, Salzwasser, Rost der Puettings) dunkelt die Farbe
    streak = noise_at(c3(-1500, 1000, 0.05, 0.05, 0.004), -1300, 1000, 1.0, 0.66, 1.06)
    # 2) Ausbleichen der Farbe in der Sonne, grossflaechig fleckig
    fade = noise_at(c3(-1500, 1150, 0.004, 0.004, 0.004), -1300, 1150, 1.0, 0.0, 1.0, levels=2)
    # 3) abgeplatzte Farbe: seltene kleine Flecken, darunter graues, verwittertes Holz
    # groessere, seltene Flecken: feine Flecken mittelten sich aus der Entfernung zu einem grauen Schleier
    chipn = noise_at(c3(-1500, 1300, 0.02, 0.02, 0.02), -1300, 1300, 1.0, 0.0, 1.0, levels=2)
    chs = node(E.MaterialExpressionSubtract, -1100, 1300, const_b=0.87)
    MEL.connect_material_expressions(chipn, "", chs, "A")
    chm = node(E.MaterialExpressionMultiply, -980, 1300, const_b=14.0)
    MEL.connect_material_expressions(chs, "", chm, "A")
    chip = node(E.MaterialExpressionSaturate, -860, 1300)
    MEL.connect_material_expressions(chm, "", chip, "")
    # nur ueber Wasser abplatzen
    above = node(E.MaterialExpressionSaturate, -980, 1450)
    zdiv = node(E.MaterialExpressionMultiply, -1100, 1450, const_b=0.02)
    MEL.connect_material_expressions(lz, "", zdiv, "A")
    MEL.connect_material_expressions(zdiv, "", above, "")
    chip2 = mul(chip, above, -740, 1350)

    base = col  # Farbe mit Plankenfugen und Maserung
    # Lampenschwarz statt Schwarz: Farbe nie unter ein leicht braeunliches Dunkelgrau
    floor_c = c3(-200, 700, 0.022, 0.019, 0.016)
    mx = node(E.MaterialExpressionMax, 0, 650)
    MEL.connect_material_expressions(base, "", mx, "A")
    MEL.connect_material_expressions(floor_c, "", mx, "B")
    # Ausbleichen: bis 30 % heller und grauer
    bleach_t = c3(-200, 800, 0.06, 0.057, 0.052)  # schwarzer Rumpf blieb sonst in der Sonne mittelgrau
    bl_add = node(E.MaterialExpressionAdd, 120, 760)
    MEL.connect_material_expressions(mx, "", bl_add, "A")
    MEL.connect_material_expressions(bleach_t, "", bl_add, "B")
    fade_s = node(E.MaterialExpressionMultiply, 0, 900, const_b=0.25)
    MEL.connect_material_expressions(fade, "", fade_s, "A")
    fade_a = mul(fade_s, above, 120, 900)
    c1 = lerp(mx, bl_add, fade_a, 260, 700)
    c2 = mul(c1, streak, 400, 700)
    # Abplatzer: verwittertes Holz
    old_wood = c3(260, 950, 0.16, 0.12, 0.085)
    c3_ = lerp(c2, old_wood, chip2, 540, 750)

    # 4) Kupfer: wo die Vertex-Farbe kupferrot ist, gruen-tuerkise Patina in Flecken und dunkle Plattenraender
    vr = node(E.MaterialExpressionComponentMask, -400, 1600, r=True, g=False, b=False, a=False)
    vg = node(E.MaterialExpressionComponentMask, -400, 1700, r=False, g=True, b=False, a=False)
    MEL.connect_material_expressions(vc, "RGB", vr, "")
    MEL.connect_material_expressions(vc, "RGB", vg, "")
    vg2 = node(E.MaterialExpressionMultiply, -280, 1700, const_b=1.9)
    MEL.connect_material_expressions(vg, "", vg2, "A")
    cs = node(E.MaterialExpressionSubtract, -160, 1650)
    MEL.connect_material_expressions(vr, "", cs, "A")
    MEL.connect_material_expressions(vg2, "", cs, "B")
    csm = node(E.MaterialExpressionMultiply, -40, 1650, const_b=20.0)
    MEL.connect_material_expressions(cs, "", csm, "A")
    cop_a = node(E.MaterialExpressionSaturate, 80, 1650)
    MEL.connect_material_expressions(csm, "", cop_a, "")
    # zweite Bedingung: Gruen nicht zu schwach (sonst waere rote Farbe, z. B. das Schanzkleid innen, auch "Kupfer")
    vg35 = node(E.MaterialExpressionMultiply, -280, 1780, const_b=3.5)
    MEL.connect_material_expressions(vg, "", vg35, "A")
    cb = node(E.MaterialExpressionSubtract, -160, 1780)
    MEL.connect_material_expressions(vg35, "", cb, "A")
    MEL.connect_material_expressions(vr, "", cb, "B")
    cbm = node(E.MaterialExpressionMultiply, -40, 1780, const_b=20.0)
    MEL.connect_material_expressions(cb, "", cbm, "A")
    cop_b = node(E.MaterialExpressionSaturate, 80, 1780)
    MEL.connect_material_expressions(cbm, "", cop_b, "")
    copper = mul(cop_a, cop_b, 200, 1700)
    pat_n = noise_at(c3(-1500, 1800, 0.012, 0.012, 0.03), -1300, 1800, 1.0, 0.0, 1.0, levels=3)
    pat_s = node(E.MaterialExpressionMultiply, 80, 1800, const_b=0.75)
    MEL.connect_material_expressions(pat_n, "", pat_s, "A")
    # nahe der Wasserlinie (Luftkontakt) staerker
    wl = band(10.0, 70.0, -400, 1900)
    pat_wl = node(E.MaterialExpressionAdd, 220, 1850)
    MEL.connect_material_expressions(pat_s, "", pat_wl, "A")
    wl_s = node(E.MaterialExpressionMultiply, 140, 1950, const_b=0.35)
    MEL.connect_material_expressions(wl, "", wl_s, "A")
    MEL.connect_material_expressions(wl_s, "", pat_wl, "B")
    pat_a = mul(pat_wl, copper, 360, 1800)
    pat_sat = node(E.MaterialExpressionSaturate, 480, 1800)
    MEL.connect_material_expressions(pat_a, "", pat_sat, "")
    patina = c3(400, 1950, 0.10, 0.26, 0.21)
    c4 = lerp(c3_, patina, pat_sat, 700, 900)

    # 5) Salzrand und Schmutz knapp ueber der Wasserlinie
    salt = band(40.0, 30.0, -400, 2100)
    salt_n = noise_at(c3(-1500, 2200, 0.03, 0.03, 0.08), -1300, 2200, 1.0, 0.0, 1.0, levels=2)
    salt_a = mul(salt, salt_n, 260, 2150)
    salt_s = node(E.MaterialExpressionMultiply, 400, 2150, const_b=0.35)
    MEL.connect_material_expressions(salt_a, "", salt_s, "A")
    salt_c = c3(400, 2250, 0.30, 0.29, 0.26)
    c5 = lerp(c4, salt_c, salt_s, 850, 1000)
    # 6) Geteertes Schwarz: dunkle Anstriche (Lampenschwarz mit Teer/Leinoel) glaenzen und spiegeln den Himmel,
    #    statt in der Sonne mittelgrau zu wirken. Maske aus der Helligkeit der Vertex-Farbe, nicht auf Abplatzern und Salz.
    vlum = node(E.MaterialExpressionDotProduct, -400, 2400)
    MEL.connect_material_expressions(vc, "RGB", vlum, "A")
    MEL.connect_material_expressions(c3(-600, 2450, 0.333, 0.333, 0.333), "", vlum, "B")
    tsub = node(E.MaterialExpressionSubtract, -260, 2400, const_a=0.06)
    MEL.connect_material_expressions(vlum, "", tsub, "B")
    tmul = node(E.MaterialExpressionMultiply, -140, 2400, const_b=30.0)
    MEL.connect_material_expressions(tsub, "", tmul, "A")
    tar0 = node(E.MaterialExpressionSaturate, -20, 2400)
    MEL.connect_material_expressions(tmul, "", tar0, "")
    nchip = node(E.MaterialExpressionOneMinus, -20, 2500)
    MEL.connect_material_expressions(chip2, "", nchip, "")
    nsalt = node(E.MaterialExpressionOneMinus, -20, 2600)
    MEL.connect_material_expressions(salt_s, "", nsalt, "")
    tar1 = mul(tar0, nchip, 120, 2450)
    tar = mul(tar1, nsalt, 240, 2500)
    tdark = node(E.MaterialExpressionLinearInterpolate, 400, 2450, const_a=1.0, const_b=0.4)
    MEL.connect_material_expressions(tar, "", tdark, "Alpha")
    c6 = mul(c5, tdark, 1000, 1000)
    MEL.connect_material_property(c6, "", E.MaterialProperty.MP_BASE_COLOR)

    # Rauheit: Kupfer glaenzt, Patina, Salz und Abplatzer stumpf
    r1 = lerp(rough_add, node(E.MaterialExpressionConstant, 700, 1300, r=0.95), chip2, 850, 1250)
    r2 = lerp(r1, node(E.MaterialExpressionConstant, 850, 1450, r=0.9), pat_sat, 1000, 1300)
    # Glanz, aber gedaempft: der helle Tropenhimmel spiegelte sich sonst flaechig hellgrau in der senkrechten Bordwand
    r3 = lerp(r2, node(E.MaterialExpressionConstant, 1000, 1450, r=0.42), tar, 1150, 1300)
    MEL.connect_material_property(r3, "", E.MaterialProperty.MP_ROUGHNESS)
    spec = node(E.MaterialExpressionLinearInterpolate, 1150, 1400, const_a=0.5, const_b=0.22)
    MEL.connect_material_expressions(tar, "", spec, "Alpha")
    MEL.connect_material_property(spec, "", E.MaterialProperty.MP_SPECULAR)
    # Metall: Kupfer (ohne Patina) leicht metallisch
    om_p = node(E.MaterialExpressionOneMinus, 850, 1550)
    MEL.connect_material_expressions(pat_sat, "", om_p, "")
    met = mul(copper, om_p, 1000, 1550)
    met_s = node(E.MaterialExpressionMultiply, 1120, 1550, const_b=0.6)
    MEL.connect_material_expressions(met, "", met_s, "A")
    MEL.connect_material_property(met_s, "", E.MaterialProperty.MP_METALLIC)
    # Fugen als Relief: Normale im Tangentenraum aus dem Fugenprofil (Gangnaehte laufen laengs, V quer dazu).
    # Neben jeder Naht kippt die Normale zur Naht hin: n = (0, s * (1 - seam) * 0.55, 1), s = Seite der Naht.
    # (Eine Bildschirm-Ableitung wie PerturbNormalLQ machte das zweiseitige Deck schwarz.)
    hv = node(E.MaterialExpressionSubtract, 700, 1700, const_a=0.5)
    MEL.connect_material_expressions(fv, "", hv, "B")
    hv2 = node(E.MaterialExpressionMultiply, 820, 1700, const_b=100.0)
    MEL.connect_material_expressions(hv, "", hv2, "A")
    sgn = node(E.MaterialExpressionClamp, 940, 1700, min_default=-1.0, max_default=1.0)
    MEL.connect_material_expressions(hv2, "", sgn, "")
    oms = node(E.MaterialExpressionOneMinus, 820, 1800)
    MEL.connect_material_expressions(seam, "", oms, "")
    tilt = mul(sgn, oms, 1060, 1750)
    tilt2 = node(E.MaterialExpressionMultiply, 1180, 1750, const_b=0.55)
    MEL.connect_material_expressions(tilt, "", tilt2, "A")
    zero = node(E.MaterialExpressionConstant, 1180, 1650, r=0.0)
    one = node(E.MaterialExpressionConstant, 1180, 1850, r=1.0)
    ap1 = node(E.MaterialExpressionAppendVector, 1300, 1700)
    MEL.connect_material_expressions(zero, "", ap1, "A")
    MEL.connect_material_expressions(tilt2, "", ap1, "B")
    ap2 = node(E.MaterialExpressionAppendVector, 1420, 1750)
    MEL.connect_material_expressions(ap1, "", ap2, "A")
    MEL.connect_material_expressions(one, "", ap2, "B")
    nn = node(E.MaterialExpressionNormalize, 1540, 1750)
    MEL.connect_material_expressions(ap2, "", nn, "")
    # Aus: die Tangenten des prozeduralen Rumpfs kippten die Normale zum Himmel, der schwarze Rumpf wirkte
    # dadurch in der Sonne grau wie eine waagerechte Flaeche. Die Fugen bleiben als Farbe sichtbar.
    if os.environ.get("ANTILLIA_HULL_NORMAL", "0") == "1":
        MEL.connect_material_property(nn, "", E.MaterialProperty.MP_NORMAL)
    log("Plankenfugen als Relief (Tangentenraum)")
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("Material %s erstellt (Plankengaenge, Maserung)" % path)


def make_terrain_material():
    """Gelaende der Karibik: Vertex-Farbe (Strand, Wald, Fels, Schelf) mal Rauschen in zwei Groessen."""
    mat, path = _fresh_material("M_Terrain")
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    mat.set_editor_property("two_sided", True)
    vc = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -800, 0)
    n1 = MEL.create_material_expression(mat, unreal.MaterialExpressionNoise, -800, 200)
    n1.set_editor_property("scale", 0.0004)
    n1.set_editor_property("levels", 4)
    n1.set_editor_property("output_min", 0.65)
    n1.set_editor_property("output_max", 1.25)
    n2 = MEL.create_material_expression(mat, unreal.MaterialExpressionNoise, -800, 400)
    n2.set_editor_property("scale", 0.01)
    n2.set_editor_property("levels", 2)
    n2.set_editor_property("output_min", 0.8)
    n2.set_editor_property("output_max", 1.15)
    m1 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -500, 100)
    MEL.connect_material_expressions(vc, "RGB", m1, "A")
    MEL.connect_material_expressions(n1, "", m1, "B")
    m2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 150)
    MEL.connect_material_expressions(m1, "", m2, "A")
    MEL.connect_material_expressions(n2, "", m2, "B")
    MEL.connect_material_property(m2, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(vc, "A", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("Material %s erstellt" % path)


def make_fx_materials():
    """Gefechtseffekte (C++: UAntilliaBattleFX). Daten je Instanz: 0 Deckkraft, 1 Gluehen, 2 Dunkelheit."""
    # Pulverdampf, Brandrauch, Holzstaub
    # Durchscheinend statt geditherter Maske: der Dither wirkte koernig. Pulverdampf ist fast weiss,
    # die Ueberlagerung vieler Ballen ergibt die dichte Wand wie auf den Trafalgar-Gemaelden.
    mat, path = _fresh_material("M_Smoke")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    try:
        mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_PER_VERTEX_DIRECTIONAL)
    except Exception as e:
        log("Lichtmodus Rauch: %s" % e)
    op = _custom(mat, 0, -1100, 400)
    glow = _custom(mat, 1, -700, 0)
    dark = _custom(mat, 2, -700, -200)
    white = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -700, -400)
    white.set_editor_property("constant", unreal.LinearColor(0.86, 0.86, 0.84, 1.0))
    black = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -700, -300)
    black.set_editor_property("constant", unreal.LinearColor(0.05, 0.045, 0.04, 1.0))
    lerp = MEL.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -450, -300)
    MEL.connect_material_expressions(white, "", lerp, "A")
    MEL.connect_material_expressions(black, "", lerp, "B")
    MEL.connect_material_expressions(dark, "", lerp, "Alpha")
    MEL.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
    fire = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -700, 100)
    fire.set_editor_property("constant", unreal.LinearColor(12.0, 5.0, 1.2, 1.0))
    em = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -450, 50)
    MEL.connect_material_expressions(fire, "", em, "A")
    MEL.connect_material_expressions(glow, "", em, "B")
    em_out = em
    # Gegenlicht: Pulverdampf streut Sonnenlicht nach vorn und leuchtet golden, wenn man gegen die Sonne schaut
    try:
        ld = MEL.create_material_expression(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -1100, 700)
        ld.set_editor_property("light_index", 0)
        cv = MEL.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -1100, 800)
        neg = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -950, 800)
        neg.set_editor_property("const_b", -1.0)
        MEL.connect_material_expressions(cv, "", neg, "A")
        dp = MEL.create_material_expression(mat, unreal.MaterialExpressionDotProduct, -800, 750)
        MEL.connect_material_expressions(ld, "", dp, "A")
        MEL.connect_material_expressions(neg, "", dp, "B")
        sat = MEL.create_material_expression(mat, unreal.MaterialExpressionSaturate, -650, 750)
        MEL.connect_material_expressions(dp, "", sat, "")
        pw = MEL.create_material_expression(mat, unreal.MaterialExpressionPower, -500, 750)
        pw.set_editor_property("const_exponent", 8.0)  # enger um die Sonne
        MEL.connect_material_expressions(sat, "", pw, "Base")
        sc = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -500, 650)
        sc.set_editor_property("constant", unreal.LinearColor(0.9, 0.55, 0.22, 1.0))  # 2.4/1.8/1.1 brannte gegen die Sonne zu strukturlosem Weiss aus; waermer und schwaecher
        bl = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -350, 700)
        MEL.connect_material_expressions(sc, "", bl, "A")
        MEL.connect_material_expressions(pw, "", bl, "B")
        # Dunkler Brandrauch leuchtet nicht
        inv_dark = MEL.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -500, 850)
        MEL.connect_material_expressions(dark, "", inv_dark, "")
        bl2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, 750)
        MEL.connect_material_expressions(bl, "", bl2, "A")
        MEL.connect_material_expressions(inv_dark, "", bl2, "B")
        add = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -200, 50)
        MEL.connect_material_expressions(em, "", add, "A")
        MEL.connect_material_expressions(bl2, "", add, "B")
        em_out = add
    except Exception as e:
        log("Gegenlicht im Rauch nicht moeglich: %s" % e)
    MEL.connect_material_property(em_out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    r = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -450, 200)
    r.set_editor_property("r", 1.0)
    MEL.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    _soft_edge_opacity(mat, op, 0.0016, dither=False)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)

    # Muendungsfeuer: unbeleuchtet, additiv
    mat, path = _fresh_material("M_MuzzleFlash")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    k = _custom(mat, 0, -800, 0)
    col = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -800, -150)
    col.set_editor_property("constant", unreal.LinearColor(60.0, 26.0, 7.0, 1.0))
    fr = MEL.create_material_expression(mat, unreal.MaterialExpressionFresnel, -800, 150)
    fr.set_editor_property("exponent", 1.2)
    inv = MEL.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -650, 150)
    MEL.connect_material_expressions(fr, "", inv, "")
    m1 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -500, 0)
    MEL.connect_material_expressions(col, "", m1, "A")
    MEL.connect_material_expressions(k, "", m1, "B")
    m2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -350, 50)
    MEL.connect_material_expressions(m1, "", m2, "A")
    MEL.connect_material_expressions(inv, "", m2, "B")
    MEL.connect_material_property(m2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)

    # Gischt der Einschlaege
    mat, path = _fresh_material("M_Spray")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    op = _custom(mat, 0, -1100, 400)
    col = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, -100)
    col.set_editor_property("constant", unreal.LinearColor(0.78, 0.84, 0.86, 1.0))
    MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 100)
    r.set_editor_property("r", 0.35)
    MEL.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    _soft_edge_opacity(mat, op, 0.006)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)

    # Holzsplitter
    mat, path = _fresh_material("M_Splinter")
    col = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, -100)
    col.set_editor_property("constant", unreal.LinearColor(0.32, 0.22, 0.12, 1.0))
    MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 100)
    r.set_editor_property("r", 0.85)
    MEL.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("Gefechtseffekt-Materialien erstellt (M_Smoke, M_MuzzleFlash, M_Spray, M_Splinter)")


def make_foam_material():
    """Schaum der Bugwelle und des Kielwassers: durchscheinend, Deckkraft = Vertex-Alpha mal zwei bewegte
    Rauschlagen in Weltkoordinaten (Schaum reisst auf und treibt), weich am Wasser ausgeblendet."""
    mat, path = _fresh_material("M_Foam")
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    # Durchscheinend war im Test ueber dem Wasser unsichtbar: maskiert mit zeitlichem Dither (wie die Segel)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    E = unreal
    def node(cls, x, y, **props):
        n = MEL.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n
    vc = node(E.MaterialExpressionVertexColor, -900, 0)
    wp = node(E.MaterialExpressionWorldPosition, -1400, 200)
    tm = node(E.MaterialExpressionTime, -1400, 350)
    def layer(scale, speed, y):
        drift = node(E.MaterialExpressionMultiply, -1250, y + 60)
        drift.set_editor_property("const_b", speed)
        MEL.connect_material_expressions(tm, "", drift, "A")
        ad = node(E.MaterialExpressionAdd, -1100, y)
        MEL.connect_material_expressions(wp, "", ad, "A")
        MEL.connect_material_expressions(drift, "", ad, "B")
        n = node(E.MaterialExpressionNoise, -950, y, scale=scale, levels=3, output_min=-0.2, output_max=1.3)
        MEL.connect_material_expressions(ad, "", n, "Position")
        return n
    n1 = layer(0.006, 35.0, 200)
    n2 = layer(0.02, -60.0, 400)
    nm = node(E.MaterialExpressionMultiply, -750, 300)
    MEL.connect_material_expressions(n1, "", nm, "A")
    MEL.connect_material_expressions(n2, "", nm, "B")
    nsat = node(E.MaterialExpressionSaturate, -620, 300)
    MEL.connect_material_expressions(nm, "", nsat, "")
    # Schaum nie ganz durchsichtig: Rauschen nur zwischen 45 und 100 % Deckkraft
    ns = node(E.MaterialExpressionLinearInterpolate, -520, 300, const_a=0.45, const_b=1.0)
    MEL.connect_material_expressions(nsat, "", ns, "Alpha")
    op = node(E.MaterialExpressionMultiply, -480, 150)
    MEL.connect_material_expressions(vc, "A", op, "A")
    MEL.connect_material_expressions(ns, "", op, "B")
    fn = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
    if fn:
        dith = node(E.MaterialExpressionMaterialFunctionCall, -300, 150)
        dith.set_editor_property("material_function", fn)
        MEL.connect_material_expressions(op, "", dith, "Alpha Threshold")
        MEL.connect_material_property(dith, "", E.MaterialProperty.MP_OPACITY_MASK)
    else:
        MEL.connect_material_property(op, "", E.MaterialProperty.MP_OPACITY_MASK)
    col = node(E.MaterialExpressionConstant3Vector, -300, -100)
    col.set_editor_property("constant", unreal.LinearColor(0.86, 0.9, 0.92, 1.0))
    MEL.connect_material_property(col, "", E.MaterialProperty.MP_BASE_COLOR)
    r = node(E.MaterialExpressionConstant, -300, 0, r=0.55)
    MEL.connect_material_property(r, "", E.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("Material /Game/Materials/M_Foam erstellt (Bugwelle, Kielwasser)")


def make_materials():
    try:
        make_material("M_ShipWood")
        make_material("M_Sail", sail=True)
        import_flags()
        make_flag_material()
        make_hull_material()
        make_foam_material()
        make_terrain_material()
    except Exception as e:
        unreal.log_error("[Antillia] Materialien: %s" % e)
    try:
        make_fx_materials()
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


def build_environment(extent_cm=800000.0, fog_density=0.004):
    """Ozean, Sonne, Mond, Himmel, Wolken, Dunst, Himmelslicht, Nachbearbeitung, Tageszeit. Gibt die Tageszeit zurueck."""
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
            for x, y in ((-extent_cm * 0.49, -extent_cm * 0.49), (-extent_cm * 0.49 + 1000, -extent_cm * 0.49), (-extent_cm * 0.49 + 1000, -extent_cm * 0.49 + 1000), (-extent_cm * 0.49, -extent_cm * 0.49 + 1000)):
                spline.add_spline_point(unreal.Vector(x, y, 0), unreal.SplineCoordinateSpace.WORLD, False)
            spline.set_closed_loop(True, True)
            zone.set_editor_property("zone_extent", unreal.Vector2D(extent_cm, extent_cm))
            oc = ocean.get_water_body_component()
            # Ozean-Flaeche so gross wie die Zone, Kollision passend dazu
            oc.set_editor_property("ocean_extents", unreal.Vector2D(extent_cm, extent_cm))
            oc.set_editor_property("collision_extents", unreal.Vector(extent_cm / 2, extent_cm / 2, 10000))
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
    fc.set_editor_property("fog_density", fog_density)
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
    return tod


def build_map():
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        levels.load_level(MAP_PATH)
        for a in actors.get_all_level_actors():
            actors.destroy_actor(a)
    else:
        levels.new_level(MAP_PATH)

    tod = build_environment()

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
    line_pos = {}
    for key, team, x, dy, yaw in BATTLE:
        b = spawn(unreal.AntilliaShip, (x, BATTLE_Y + dy, 0), (0, yaw, 0), "Gefecht_" + key)
        b.set_editor_property("auto_possess_player", unreal.AutoReceiveInput.DISABLED)
        b.set_editor_property("ship_table", unreal.load_asset("/Game/Data/DT_Ships"))
        b.set_editor_property("wood_table", unreal.load_asset("/Game/Data/DT_Woods"))
        b.set_editor_property("design_table", designs)
        b.set_editor_property("ship_design", key)
        b.set_editor_property("team", team)
        b.set_editor_property("auto_fire", True)
        # Platz in der Kiellinie in Reihenfolge der Liste (Fregatten zaehlen nicht, die KI erkennt sie selbst)
        b.set_editor_property("line_index", line_pos.get(team, 0))
        line_pos[team] = line_pos.get(team, 0) + 1
        b.set_editor_property("show_debug_hud", False)
        b.apply_class_stats()
    cam = spawn(unreal.CameraActor, (0.0, BATTLE_Y - 30000.0, 6000.0), (-10, 70, 0), "Gefechtskamera")
    log("Testgefecht gesetzt (%d Schiffe, Kamera 'Gefechtskamera')" % len(BATTLE))

    levels.save_current_level()
    log("Testkarte gespeichert: " + MAP_PATH)


if not globals().get("ANTILLIA_LIBRARY"):
    import_tables()
    make_materials()
    build_map()
log("Fertig. Play druecken: A/D Ruder, W/S Segel, 1/2/3 Zeitraffer, rechte Maustaste Kamera.")
