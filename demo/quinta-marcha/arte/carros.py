"""Transforma o cupê 3D (CC0) nas folhas de sprites dos carros.

    blender -b --factory-startup -P arte/carros.py -- Car.fbx CarTexture.png pasta modelo

Os quadros de corrida usam a mesma câmera da estrada (mundo.lua): foco 300, altura 3,33 m, eixo
traseiro a 7,1 m. O carro gira em torno desse eixo, que cai sempre em (88, 80) do quadro.
Cada modelo muda proporções e peças; cada pintura gera uma folha com 13 ângulos por 2 linhas
(luz normal e luz de freio). Os quadros saem em PNG; arte/folhas.py os junta.
"""
import math
import sys

import bpy
from mathutils import Vector

fbx, texture, out, which = sys.argv[-4:]
# escala x, y, z; aerofólio; grade no vidro; faixa; pinturas (corpo, faixa)
MODELS = {
    "vulto": ((1, 1, 1), 1.0, True, False, [("c01818", 0), ("e8e4dc", 0), ("1f8f5f", 0)]),
    "raia": ((1.05, 1.08, .88), 0, True, False, [("1c56d8", 0), ("e0a010", 0), ("40404c", 0)]),
    "tatu": ((.97, .86, 1.12), 0, False, True, [("f0a818", "202028"), ("2aa8b8", "f0f0f0"), ("d85a9a", "f4e8f0")]),
    "cometa": ((1.02, 1.0, .95), 1.25, False, True, [("f0f0f4", "d02020"), ("6a2fb8", "f0c020"), ("d84a10", "18181c")]),
}
scale, wing, grille, striped, paints = MODELS[which]

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=fbx)
scene = bpy.context.scene
image = bpy.data.images.load(texture)


def srgb(text):
    return [(int(text[i:i + 2], 16) / 255) ** 2.2 for i in (0, 2, 4)] + [1]


def material(name, color=(0, 0, 0, 1), rough=.35, glow=0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = color
    b.inputs["Roughness"].default_value = rough
    b.inputs["Emission Color"].default_value = color
    b.inputs["Emission Strength"].default_value = glow
    return m


paint, stripe = material("paint", rough=.25), material("stripe", rough=.3)
glass = material("glass", srgb("20304c"), .08)
red = material("red", srgb("d01020"), .4, .4)
black = material("black", srgb("16161c"), .5)
metal = material("metal", srgb("b0b4c0"), .3)
plate = material("plate", srgb("e8e8e0"), .5, .1)

for o in [o for o in scene.objects if o.type == "MESH"]:
    if o.name == "Bumper" or (o.name == "Wing" and not wing):
        bpy.data.objects.remove(o)
        continue
    uv = o.data.uv_layers[0].data
    pixels, (w, h) = image.pixels, image.size
    base = len(o.data.materials)
    for m in (paint, stripe, glass, red, black, metal):
        o.data.materials.append(m)
    width = max(abs(v.co.x) for v in o.data.vertices)
    for p in o.data.polygons:
        u = sum((uv[i].uv for i in p.loop_indices), Vector((0, 0))) / len(p.loop_indices)
        at = (int(u.y % 1 * (h - 1)) * w + int(u.x % 1 * (w - 1))) * 4
        r, g, b = pixels[at:at + 3]
        if o.name == "Wing":
            kind = paint
        elif o.name.startswith("Wheel"):
            kind = metal if max(r, g, b) > .3 else black
        elif r > .6 and g < .3:
            kind = red
        elif b > .5 and r < .4:
            kind = glass
        elif u.y > .8:
            kind = stripe if striped and abs(p.center.x) < width * .26 else paint
        elif max(r, g, b) > .3:
            kind = metal
        else:
            kind = black if grille or u.y > .05 else glass
        p.material_index = base + [paint, stripe, glass, red, black, metal].index(kind)
    if o.name == "Wing":
        o.scale = [s * wing for s in o.scale]

meshes = [o for o in scene.objects if o.type == "MESH"]
bpy.context.view_layer.update()
points = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
low = [min(p[i] for p in points) for i in range(3)]
high = [max(p[i] for p in points) for i in range(3)]
size = 1.9 / (high[0] - low[0])


def empty(parent=None):
    o = bpy.data.objects.new("e", None)
    scene.collection.objects.link(o)
    o.parent = parent
    return o


pivot = empty()
body = empty(pivot)
body.scale = [size * s for s in scale]
centered = [-(low[i] + high[i]) / 2 * size * scale[i] for i in (0, 1)] + [-low[2] * size * scale[2]]
wheels = [(o.matrix_world @ Vector(c)).y for o in meshes if o.name.startswith("Wheel") for c in o.bound_box]
middle = (min(wheels) + max(wheels)) / 2
back = [y for y in wheels if y < middle]
rear = (min(back) + max(back)) / 2
on_axle = [centered[0], -rear * size * scale[1], centered[2]]
front = [y for y in wheels if y > middle]
print("MEDIDAS", which, "entre-eixos", ((min(front) + max(front)) / 2 - rear) * size * scale[1] * 2.15 / 1.9,
      "traseira", (low[1] - rear) * size * scale[1] * 2.15 / 1.9, "frente", (high[1] - rear) * size * scale[1] * 2.15 / 1.9)
for o in list(scene.objects):
    if o.parent is None and o is not pivot:
        o.parent = body

camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
scene.collection.objects.link(camera)
scene.camera = camera
for angles, energy in (((38, -30, 0), 2.5), ((60, 40, 20), .7)):
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    scene.collection.objects.link(sun)
    sun.data.energy, sun.data.angle = energy, .3
    sun.rotation_euler = [math.radians(a) for a in angles]
world = scene.world = bpy.data.worlds.new("w")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (.55, .65, .9, 1)
world.node_tree.nodes["Background"].inputs[1].default_value = .6
render = scene.render
render.engine, scene.cycles.samples = "CYCLES", 24
render.film_transparent = True
render.filter_size = .6
scene.view_settings.view_transform = "Standard"


def color(m, text):
    for name in ("Base Color", "Emission Color"):
        m.node_tree.nodes["Principled BSDF"].inputs[name].default_value = srgb(text)


def race(name, yaw):
    w, h, f, tall, distance, line = 176, 96, 300, 3.33, 7.1, 80
    render.resolution_x, render.resolution_y = w, h
    camera.location = (0, -distance, tall)
    camera.rotation_euler = (math.radians(90), 0, 0)
    camera.data.lens = f / w * camera.data.sensor_width
    camera.data.shift_y = -(tall * f / distance - line + h / 2) / w
    body.location = on_axle
    pivot.scale = [2.15 / 1.9] * 3
    pivot.rotation_euler = (0, 0, math.radians(yaw))
    render.filepath = f"{out}/{name}.png"
    bpy.ops.render.render(write_still=True)


def shoot(name, yaw, w, h, distance, tall, lens):
    render.resolution_x, render.resolution_y = w, h
    camera.location = (0, -distance, tall)
    camera.rotation_euler = (math.radians(90) - math.atan2(tall - .50, distance), 0, 0)
    camera.data.lens, camera.data.shift_y = lens, 0
    body.location, pivot.scale = centered, (1, 1, 1)
    pivot.rotation_euler = (0, 0, math.radians(yaw))
    render.filepath = f"{out}/{name}.png"
    bpy.ops.render.render(write_still=True)


glow = red.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"]
for n, (main, line) in enumerate(paints):
    color(paint, main)
    if line:
        color(stripe, line)
    for brake in (0, 1):
        color(red, "ff2020" if brake else "780810")
        glow.default_value = 2.2 if brake else .1
        for k in range(13):
            race(f"{which}{n + 1}_{brake}{k:02}", 21 - 3.5 * k)
    if n == 0:
        color(red, "780810")
        glow.default_value = .4
        for k in range(16):
            shoot(f"{which}_giro{k:02}", k * 22.5 + 11, 176, 96, 10, 2.6, 104)
