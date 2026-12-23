"""Transforma modelos 3D CC0 em sprites de beira de estrada.

    blender -b --factory-startup -P arte/cenario.py -- pasta modelo.gltf nome altura giro clima ...
"""
import math
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
out, rest = args[0], args[1:]
# sol (cor, força, ângulos), céu (cor, força)
LIGHT = {
    "dia": ((1, .95, .85), 3.4, (45, -35, 0), (.6, .75, 1), .8),
    "poente": ((1, .55, .3), 4.2, (62, -55, 0), (.75, .4, .7), .65),
    "chuva": ((.75, .85, 1), 1.4, (20, -10, 0), (.55, .68, .8), .9),
    "noite": ((.9, .3, .9), 1.3, (60, 50, 0), (.2, .22, .6), .8),
}
for n in range(0, len(rest), 5):
    path, name, height, turn, mood = rest[n:n + 5]
    height = int(height)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    scene = bpy.context.scene
    meshes = [o for o in scene.objects if o.type == "MESH"]
    pivot = bpy.data.objects.new("p", None)
    scene.collection.objects.link(pivot)
    for o in list(scene.objects):
        if o.parent is None and o is not pivot:
            o.parent = pivot
    pivot.rotation_euler = (0, 0, math.radians(float(turn)))
    for m in bpy.data.materials:
        for node in (m.node_tree.nodes if m.node_tree else ()):
            if node.type == "BSDF_PRINCIPLED":
                node.inputs["Roughness"].default_value = .9
                node.inputs["Metallic"].default_value = 0
    bpy.context.view_layer.update()
    points = [o.matrix_world @ v.co for o in meshes for v in o.data.vertices]
    low = Vector([min(p[i] for p in points) for i in range(3)])
    high = Vector([max(p[i] for p in points) for i in range(3)])
    color, power, angles, sky, ambient = LIGHT[mood]
    sun = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN"))
    scene.collection.objects.link(sun)
    sun.data.color, sun.data.energy = color, power
    sun.rotation_euler = [math.radians(a) for a in angles]
    world = scene.world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (*sky, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = ambient
    camera = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type = "ORTHO"
    tall, wide = high.z - low.z, high.x - low.x
    width = max(8, round(height * wide / tall))
    camera.data.ortho_scale = max(tall, wide) * 1.02
    camera.location = ((low.x + high.x) / 2, low.y - 50, (low.z + high.z) / 2)
    camera.rotation_euler = (math.radians(90), 0, 0)
    camera.data.clip_end = 1000
    render = scene.render
    render.engine, scene.cycles.samples = "CYCLES", 24
    scene.cycles.transparent_max_bounces = 24
    render.film_transparent, render.filter_size = True, .6
    scene.view_settings.view_transform = "Standard"
    render.resolution_x, render.resolution_y = width, height
    render.filepath = f"{out}/{name}.png"
    bpy.ops.render.render(write_still=True)
