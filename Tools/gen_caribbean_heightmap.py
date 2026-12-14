# Heightmap der Karibik aus Natural Earth (gemeinfrei). 25 m Welt-Zelle, Massstab wie GeoToWorld (4 km je Grad).
import json, numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
LON0, LON1, LAT0, LAT1 = -99.0, -58.0, 8.0, 31.0
CM_PER_DEG = 400000.0
CELL_CM = 2500.0
PX_PER_DEG = CM_PER_DEG / CELL_CM  # 160
W = int(round((LON1 - LON0) * PX_PER_DEG)); H = int(round((LAT1 - LAT0) * PX_PER_DEG))
print("size", W, H)
SS = 2  # Supersampling fuers Rastern
img = Image.new("L", (W * SS, H * SS), 0)
dr = ImageDraw.Draw(img)
def tr(lon, lat):
    return ((lon - LON0) * PX_PER_DEG * SS, (LAT1 - lat) * PX_PER_DEG * SS)
def draw_poly(rings):
    ext = rings[0]
    xs = [p[0] for p in ext]; ys = [p[1] for p in ext]
    if max(xs) < LON0 or min(xs) > LON1 or max(ys) < LAT0 or min(ys) > LAT1: return
    dr.polygon([tr(*p) for p in ext], fill=255)
    for hole in rings[1:]:
        dr.polygon([tr(*p) for p in hole], fill=0)
for fn in ["/tmp/ne/land.geojson", "/tmp/ne/minor.geojson"]:
    for f in json.load(open(fn))["features"]:
        g = f["geometry"]
        if g["type"] == "Polygon": draw_poly(g["coordinates"])
        elif g["type"] == "MultiPolygon":
            for p in g["coordinates"]: draw_poly(p)
land = np.asarray(img.resize((W, H), Image.BILINEAR), dtype=np.float32) / 255.0
mask = land > 0.5
print("land cells", mask.sum())
# Abstand zur Kueste in Metern (Welt): innen positiv, aussen negativ
din = ndimage.distance_transform_edt(mask) * (CELL_CM / 100.0)
dout = ndimage.distance_transform_edt(~mask) * (CELL_CM / 100.0)
rng = np.random.default_rng(1715)
def fbm(octaves, base):
    out = np.zeros((H, W), np.float32); amp = 1.0; tot = 0
    for o in range(octaves):
        n = base * 2 ** o
        small = rng.random((H // n + 2, W // n + 2)).astype(np.float32)
        up = np.asarray(Image.fromarray(small).resize(((W // n + 2) * n, (H // n + 2) * n), Image.BICUBIC))[:H, :W]
        out += up * amp; tot += amp; amp *= 0.5
    return out / tot
n_big = fbm(3, 256)     # Gebirgsregionen
n_mid = fbm(5, 24)      # Huegel und Taeler
# Hoehe ueber Wasser (m, Welt): Strand flach, dann Anstieg ins Bergland
peak = 40 + 520 * np.clip((n_big - 0.35) * 2.2, 0, 1) ** 1.5
rise = 1 - np.exp(-np.maximum(din - 40, 0) / 900.0)
h_land = 1.5 + np.minimum(din, 40) * 0.05 + peak * rise * (0.55 + 0.9 * n_mid)
# Unter Wasser: Schelf faellt zur Tiefe ab
h_sea = -np.minimum(dout * 0.12, 4) - np.clip(dout - 30, 0, None) * 0.08
h = np.where(mask, h_land, np.maximum(h_sea, -100))
enc = np.clip((h + 100.0) * 50.0, 0, 65535).astype(np.uint16)
Image.fromarray(enc).save("/tmp/mapgen/Caribbean_Height.png")
print("h range", h.min(), h.max())
