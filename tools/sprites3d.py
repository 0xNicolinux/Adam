"""Transforma um modelo 3D em folha de sprites: PNG e JSON no formato do Aseprite.

    blender -b --factory-startup -P tools/sprites3d.py -- heroi.glb ../adam-jogos/nome/assets/heroi \\
        --height 48 --clips idle,walk,attack --pixel 24 --outline 1a1423

Sem --pixel sai em alta resolução, com bordas suaves. Com --pixel N, alfa sem meio-termo e uma
paleta única de N cores. Cada animação do modelo vira uma animação da folha; com --angles 8,
ganha o ângulo no nome (walk@0, walk@45...). Registre a licença do modelo em assets/CREDITOS.md.
"""
import argparse
import json
import math
import sys
import tempfile
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

p = argparse.ArgumentParser(prog="sprites3d", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument("model", type=Path, help=".glb, .gltf, .fbx, .obj ou .blend")
p.add_argument("output", type=Path, help="caminho sem extensão")
p.add_argument("--height", type=int, default=64, help="altura do modelo parado, em pixels")
p.add_argument("--yaw", type=float, default=90, help="giro do modelo; 90 costuma deixá-lo de perfil, para a direita")
p.add_argument("--tilt", type=float, default=0, help="câmera de cima para baixo, em graus")
p.add_argument("--angles", type=int, default=1, help="vistas ao redor")
p.add_argument("--clips", default="", help="animações, separadas por vírgula; vazio usa todas; - ignora")
p.add_argument("--fps", type=int, default=12)
p.add_argument("--pixel", type=int, default=0, help="número de cores; 0 é alta resolução")
p.add_argument("--outline", default="", help="cor do contorno, em hexadecimal")
p.add_argument("--samples", type=int, default=24)
p.add_argument("--sun", default="fff2e0:3.2:45,-35", help="cor:força:elevação,lado")
p.add_argument("--sky", default="a8bcff:0.7", help="cor:força da luz ambiente")
p.add_argument("--tint", action="append", default=[], metavar="MATERIAL=COR")
p.add_argument("--hide", default="", help="objetos a esconder, separados por vírgula")
o = p.parse_args(sys.argv[sys.argv.index("--") + 1:])


def rgb(text):
    return [(int(text[i:i + 2], 16) / 255) ** 2.2 for i in (0, 2, 4)]


kind = o.model.suffix.lower()
if kind == ".blend":
    bpy.ops.wm.open_mainfile(filepath=str(o.model.resolve()))
else:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    path = str(o.model.resolve())
    if kind in (".glb", ".gltf"):
        bpy.ops.import_scene.gltf(filepath=path)
    elif kind == ".fbx":
        bpy.ops.import_scene.fbx(filepath=path)
    elif kind == ".obj":
        bpy.ops.wm.obj_import(filepath=path)
    else:
        sys.exit(f"formato não aceito: {kind}")
scene = bpy.context.scene
for thing in list(scene.objects):
    if thing.type in ("CAMERA", "LIGHT"):
        bpy.data.objects.remove(thing)
hidden = set(filter(None, o.hide.split(",")))
for thing in scene.objects:
    # O importador de glTF cria uma esfera para mostrar os ossos.
    thing.hide_render = thing.hide_render or thing.name in hidden or thing.name.startswith("Icosphere")
for pair in o.tint:
    name, color = pair.split("=")
    node = bpy.data.materials[name].node_tree.nodes["Principled BSDF"]
    for link in list(node.inputs["Base Color"].links):
        bpy.data.materials[name].node_tree.links.remove(link)
    node.inputs["Base Color"].default_value = (*rgb(color), 1)

pivot = bpy.data.objects.new("pivô", None)
scene.collection.objects.link(pivot)
for thing in list(scene.objects):
    if thing.parent is None and thing is not pivot:
        thing.parent = pivot
meshes = [m for m in scene.objects if m.type == "MESH" and not m.hide_render]

# --- animações: glTF e FBX chegam como ações, uma por animação
rigs = [r for r in scene.objects if r.animation_data]
for rig in rigs:
    for track in list(rig.animation_data.nla_tracks):
        rig.animation_data.nla_tracks.remove(track)
wanted = [c for c in o.clips.split(",") if c]
actions = {} if o.clips == "-" else {a.name.split("|")[-1]: a for a in bpy.data.actions}
missing = [c for c in wanted if c != "-" and c not in actions]
if missing:
    sys.exit(f"sem a animação {', '.join(missing)}; o modelo tem: {', '.join(sorted(actions)) or 'nenhuma'}")
clips = [(name, actions[name]) for name in (wanted or sorted(actions)) if name in actions] or [("parado", None)]


rest = {rig: rig.matrix_basis.copy() for rig in rigs}


def pose(action, frame):
    if action:
        for rig in rigs:
            # Zera antes: o que esta animação não move ficaria na pose da anterior.
            rig.matrix_basis = rest[rig]
            for bone in rig.pose.bones if rig.pose else ():
                bone.matrix_basis.identity()
            rig.animation_data.action = action
            fits = [s for s in action.slots if s.identifier[2:] == rig.name] or list(action.slots)
            if fits:
                rig.animation_data.action_slot = fits[0]
    scene.frame_set(int(frame), subframe=frame % 1)


def bounds():
    graph = bpy.context.evaluated_depsgraph_get()
    points = []
    for m in meshes:
        e = m.evaluated_get(graph)
        points += [e.matrix_world @ Vector(c) for c in e.bound_box]
    return [min(q[i] for q in points) for i in range(3)], [max(q[i] for q in points) for i in range(3)]


step = scene.render.fps / o.fps
shots = []  # (clipe, ação, quadro)
for name, action in clips:
    first, last = action.frame_range if action else (1, 1)
    count = max(1, round((last - first) / step))
    shots += [(name, action, first + (last - first) * n / count) for n in range(count)]

pose(shots[0][1], shots[0][2])
bpy.context.view_layer.update()
low, high = bounds()
unit = (high[2] - low[2]) / o.height  # metros por pixel
middle = Vector(((low[0] + high[0]) / 2, (low[1] + high[1]) / 2, 0))
radius = 0
for _, action, frame in shots:
    pose(action, frame)
    a, b = bounds()
    radius = max(radius, *(abs(v - c) for v, c in zip((a[0], b[0], a[1], b[1]), (middle.x, middle.x, middle.y, middle.y))),
                 b[2] - low[2], low[2] - a[2])

# --- câmera, luz e render: os pés ficam sempre no mesmo ponto do quadro
over = 1 if o.pixel else 2  # em alta resolução, desenha em dobro e reduz
half = math.ceil(radius / unit * 1.15) + 2
size = 2 * half
camera = bpy.data.objects.new("câmera", bpy.data.cameras.new("câmera"))
scene.collection.objects.link(camera)
scene.camera = camera
camera.data.type, camera.data.ortho_scale, camera.data.clip_end = "ORTHO", size * unit, radius * 40
tilt = math.radians(o.tilt)
aim = Vector((0, 0, low[2]))
camera.location = aim + Vector((0, -math.cos(tilt), math.sin(tilt))) * radius * 15
camera.rotation_euler = (math.pi / 2 - tilt, 0, 0)
color, power, angles = o.sun.split(":")
up, side = map(float, angles.split(","))
sun = bpy.data.objects.new("sol", bpy.data.lights.new("sol", "SUN"))
scene.collection.objects.link(sun)
sun.data.color, sun.data.energy, sun.data.angle = rgb(color), float(power), .3
sun.rotation_euler = (math.radians(90 - up), 0, math.radians(side))
color, power = o.sky.split(":")
world = scene.world = bpy.data.worlds.new("céu")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (*rgb(color), 1)
world.node_tree.nodes["Background"].inputs[1].default_value = float(power)
render = scene.render
render.engine, scene.cycles.samples, scene.cycles.device = "CYCLES", o.samples, "CPU"
scene.cycles.use_denoising = False
render.film_transparent, render.filter_size = True, .6 if o.pixel else 1.2
render.resolution_x = render.resolution_y = size * over
render.resolution_percentage = 100
render.use_persistent_data = True
render.image_settings.file_format, render.image_settings.color_mode = "PNG", "RGBA"
scene.view_settings.view_transform = "Standard"


def load(path):
    image = bpy.data.images.load(path)
    image.colorspace_settings.name = "Non-Color"
    w, h = image.size
    data = np.empty(w * h * 4, np.float32)
    image.pixels.foreach_get(data)
    bpy.data.images.remove(image)
    return data.reshape(h, w, 4)[::-1].copy()  # o Blender guarda de baixo para cima


frames, tags = [], []
with tempfile.TemporaryDirectory() as tmp:
    for turn in range(o.angles):
        yaw = o.yaw + turn * 360 / o.angles
        spin = math.radians(yaw)
        pivot.rotation_euler = (0, 0, spin)
        pivot.location = (-(middle.x * math.cos(spin) - middle.y * math.sin(spin)),
                          -(middle.x * math.sin(spin) + middle.y * math.cos(spin)), 0)
        for name, action, frame in shots:
            pose(action, frame)
            render.filepath = str(Path(tmp) / "q.png")
            bpy.ops.render.render(write_still=True)
            label = f"{name}@{round(turn * 360 / o.angles)}" if o.angles > 1 else name
            if not tags or tags[-1]["name"] != label:
                tags.append({"name": label, "from": len(frames), "to": len(frames), "direction": "forward"})
            tags[-1]["to"] = len(frames)
            frames.append(load(render.filepath))

frames = np.array(frames)
if over > 1:  # média com alfa pré-multiplicado
    n, h, w, _ = frames.shape
    frames[..., :3] *= frames[..., 3:]
    frames = frames.reshape(n, h // over, over, w // over, over, 4).mean((2, 4))
    frames[..., :3] /= np.maximum(frames[..., 3:], 1e-6)
if o.pixel:
    solid = frames[..., 3] > .45
    colors = frames[..., :3][solid]
    pick = np.random.default_rng(1)
    sample = colors[pick.permutation(len(colors))[:20000]]
    centers = sample[:1]  # k-médias, começando pelas cores mais distantes entre si
    for _ in range(min(o.pixel, len(np.unique(sample.round(3), axis=0))) - 1):
        away = np.min(((sample[:, None] - centers[None]) ** 2).sum(2), 1)
        centers = np.vstack([centers, sample[away.argmax()]])
    for _ in range(12):
        near = ((sample[:, None] - centers[None]) ** 2).sum(2).argmin(1)
        centers = np.array([sample[near == k].mean(0) if (near == k).any() else c for k, c in enumerate(centers)])
    frames[..., :3][solid] = centers[((colors[:, None] - centers[None]) ** 2).sum(2).argmin(1)]
    frames[..., 3] = solid
    frames[~solid] = 0
if o.outline:
    alpha = np.pad(frames[..., 3], ((0, 0), (1, 1), (1, 1)))
    grown = np.maximum.reduce([alpha[:, :-2, 1:-1], alpha[:, 2:, 1:-1], alpha[:, 1:-1, :-2], alpha[:, 1:-1, 2:]])
    line = [int(o.outline[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    a = frames[..., 3:]
    edge = np.maximum(grown[..., None] - a, 0)
    total = a + edge
    frames[..., :3] = np.where(total > 0, (frames[..., :3] * a + np.array(line) * edge) / np.maximum(total, 1e-6), 0)
    frames[..., 3:] = total

# --- folha: corta a sobra comum, sem tirar o pé do centro
used = frames[..., 3].max(0) > 0
rows, cols = np.where(used.any(1))[0], np.where(used.any(0))[0]
reach = max(half - cols[0], cols[-1] + 1 - half)
left, right, top, bottom = half - reach, half + reach, rows[0], max(rows[-1] + 1, half)
frames = frames[:, top:bottom, left:right]
n, h, w, _ = frames.shape
across = max(1, min(n, math.ceil(math.sqrt(n * h / w))))
down = math.ceil(n / across)
sheet = np.zeros((down * h, across * w, 4), np.float32)
for k, frame in enumerate(frames):
    y, x = k // across * h, k % across * w
    sheet[y:y + h, x:x + w] = frame
image = bpy.data.images.new("folha", across * w, down * h, alpha=True)
image.colorspace_settings.name = "Non-Color"
image.alpha_mode = "STRAIGHT"
image.pixels.foreach_set(sheet[::-1].ravel())
image.filepath_raw, image.file_format = str(o.output.with_suffix(".png").resolve()), "PNG"
image.save()
ms = round(1000 / o.fps)
o.output.with_suffix(".json").write_text(json.dumps({
    "frames": [{"filename": f"{o.output.name} {k}", "frame": {"x": k % across * w, "y": k // across * h, "w": w, "h": h},
                "spriteSourceSize": {"x": 0, "y": 0, "w": w, "h": h}, "sourceSize": {"w": w, "h": h},
                "duration": ms} for k in range(n)],
    "meta": {"app": "adam sprites3d", "image": o.output.name + ".png", "size": {"w": across * w, "h": down * h},
             "frameTags": tags,
             "slices": [{"name": "pivot", "keys": [{"frame": 0, "bounds": {"x": 0, "y": 0, "w": w, "h": h},
                                                    "pivot": {"x": w // 2, "y": half - int(top)}}]}]}},
    indent=1, ensure_ascii=False) + "\n", encoding="utf8")
print(json.dumps({"output": str(o.output) + ".png", "frames": n, "size": [w, h], "clips": [t["name"] for t in tags]}, ensure_ascii=False))
