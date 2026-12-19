#!/usr/bin/env python3
"""Download the CC0 assets used by the scene from Poly Haven (https://polyhaven.com, CC0 licence).
Run once:  python3 tools/fetch_assets.py
Re-running skips files that already exist."""
import json, os, sys, urllib.request

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets")
UA = {"User-Agent": "opengl-student-project"}

MODELS = ["wicker_basket_01", "lantern_chandelier_01", "throw_pillows_01", "tea_set_01",
          "potted_plant_02", "brass_vase_01", "ceramic_vase_01"]  # glTF models (1k textures)
TEXTURES = ["white_stucco", "marble_01", "dense_sand", "dark_wood", "wood_table_worn", "palm_tree_bark"]
HDRIS = ["quarry_01"]             # .hdr sky (4k: the background needs ~1024 px per cube face)

def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers=UA)).read()

def save(url, path):
    if os.path.exists(path):
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    print("  ", os.path.relpath(path, ROOT))
    data = get(url)
    with open(path, "wb") as f:
        f.write(data)

def files(asset):
    return json.loads(get(f"https://api.polyhaven.com/files/{asset}"))

for m in MODELS:
    print("model", m)
    g = files(m)["gltf"]["1k"]["gltf"]
    base = os.path.join(ROOT, "models", m)
    save(g["url"], os.path.join(base, m + ".gltf"))
    for rel, inc in g["include"].items():
        save(inc["url"], os.path.join(base, rel))

for t in TEXTURES:
    print("texture", t)
    d = files(t)
    for kind, name in [("Diffuse", "diff"), ("nor_gl", "nor_gl"), ("arm", "arm")]:
        save(d[kind]["2k"]["jpg"]["url"], os.path.join(ROOT, "textures", t, f"{name}.jpg"))

for h in HDRIS:
    print("hdri", h)
    save(files(h)["hdri"]["4k"]["hdr"]["url"], os.path.join(ROOT, "hdri", h + ".hdr"))

print("done")
