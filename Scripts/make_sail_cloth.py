# Segeltuch: Textur T_SailCloth (aus Tools/gen_sail_texture.ps1) importieren und Material M_SailCloth anlegen.
# Grundfarbe = Vertex-Farbe x Tuch-Textur, Licht scheint durch (Two Sided Foliage), Tuch kachelt quer je Bahn.
import os
import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
MEL = unreal.MaterialEditingLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

png = os.path.join(PROJECT_DIR, "Content", "Textures", "Sail", "T_SailCloth.png")
t = unreal.AssetImportTask()
t.set_editor_property("filename", png)
t.set_editor_property("destination_path", "/Game/Textures/Sail")
t.set_editor_property("replace_existing", True)
t.set_editor_property("automated", True)
t.set_editor_property("save", True)
asset_tools.import_asset_tasks([t])
tex = unreal.load_asset("/Game/Textures/Sail/T_SailCloth")
unreal.log("[Segeltuch] Textur: %s" % tex)

path = "/Game/Materials/M_SailCloth"
if unreal.EditorAssetLibrary.does_asset_exist(path):
    mat = unreal.load_asset(path)
    MEL.delete_all_material_expressions(mat)
else:
    mat = asset_tools.create_asset("M_SailCloth", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("two_sided", True)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
vc = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -800, 0)
ts = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -800, 200)
ts.set_editor_property("texture", tex)
mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 0)
MEL.connect_material_expressions(vc, "RGB", mul, "A")
MEL.connect_material_expressions(ts, "RGB", mul, "B")
MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
sssc = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -800, 450)
sssc.set_editor_property("constant", unreal.LinearColor(0.45, 0.38, 0.27, 1.0))
smul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 400)
MEL.connect_material_expressions(sssc, "", smul, "A")
MEL.connect_material_expressions(ts, "RGB", smul, "B")
MEL.connect_material_property(smul, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 250)
rough.set_editor_property("r", 0.95)
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(path)
unreal.log("[Segeltuch] Material %s angelegt" % path)
