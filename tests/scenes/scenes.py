# Builds the renderer's test scenes, writes them as glTF and, if asked, renders what they should look like.
#   blender -b --factory-startup -P scenes.py -- <folder for .glb> [--reference <folder>] [--samples 64] [--threads 4] [scene ...]
import argparse
import math
import os
import sys

import bpy
import numpy as np

WIDTH, HEIGHT = 640, 360


def material(name, color=(0.8, 0.8, 0.8), metal=0.0, rough=0.8, alpha=1.0, blend=False):
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    node = made.node_tree.nodes["Principled BSDF"]
    node.inputs["Base Color"].default_value = (*color, 1.0)
    node.inputs["Metallic"].default_value = metal
    node.inputs["Roughness"].default_value = rough
    node.inputs["Alpha"].default_value = alpha
    if blend:
        made.surface_render_method = "BLENDED"
    return made


def picture(name, pixels, color=True):
    # Row 0 of the array is the top of the picture; Blender counts from the bottom.
    height, width = pixels.shape[:2]
    image = bpy.data.images.new(name, width, height, alpha=True)
    image.colorspace_settings.name = "sRGB" if color else "Non-Color"
    image.pixels.foreach_set(np.flipud(pixels).astype(np.float32).ravel())
    image.pack()
    return image


def textured(made, image, socket, output="Color"):
    tree = made.node_tree
    node = tree.nodes.new("ShaderNodeTexImage")
    node.image = image
    node.interpolation = "Linear"
    if socket == "Normal":
        bend = tree.nodes.new("ShaderNodeNormalMap")
        tree.links.new(node.outputs["Color"], bend.inputs["Color"])
        tree.links.new(bend.outputs["Normal"], tree.nodes["Principled BSDF"].inputs["Normal"])
    else:
        tree.links.new(node.outputs[output], tree.nodes["Principled BSDF"].inputs[socket])
    return node


def put(made, *materials, smooth=False):
    for item in materials:
        made.data.materials.append(item)
    for face in made.data.polygons:
        face.use_smooth = smooth
    return made


def box(name, at, size, made, turn=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=at, rotation=(0.0, 0.0, turn))
    bpy.context.object.name = name
    bpy.context.object.scale = size
    return put(bpy.context.object, made)


def ball(name, at, radius, made):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=radius, location=at)
    bpy.context.object.name = name
    return put(bpy.context.object, made, smooth=True)


def plane(name, at, size, made, turn=(0.0, 0.0, 0.0)):
    bpy.ops.mesh.primitive_plane_add(size=size, location=at, rotation=turn)
    bpy.context.object.name = name
    return put(bpy.context.object, made)


def lamp(kind, name, at, energy, color=(1.0, 1.0, 1.0), towards=None, angle=60.0, blend=0.3):
    data = bpy.data.lights.new(name, kind)
    data.energy = energy
    data.color = color
    if kind == "SUN":
        data.angle = 0.0
    else:
        data.shadow_soft_size = 0.0
    if kind == "SPOT":
        data.spot_size = math.radians(angle)
        data.spot_blend = blend
    made = bpy.data.objects.new(name, data)
    made.location = at
    bpy.context.collection.objects.link(made)
    if towards:
        aim(made, towards)
    return made


def aim(made, towards):
    from mathutils import Vector

    made.rotation_euler = (Vector(towards) - made.location).to_track_quat("-Z", "Y").to_euler()


def camera(at, towards, fov=45.0):
    data = bpy.data.cameras.new("Camera")
    data.sensor_fit = "VERTICAL"
    data.angle_y = math.radians(fov)
    data.clip_start = 0.1
    data.clip_end = 500.0
    made = bpy.data.objects.new("Camera", data)
    made.location = at
    bpy.context.collection.objects.link(made)
    aim(made, towards)
    bpy.context.scene.camera = made


# Metal across, roughness along, under one sun: shape and strength of every highlight.
def spheres():
    plane("Floor", (0, 0, 0), 40.0, material("Floor", (0.35, 0.35, 0.37), rough=0.9))
    for row, metal in enumerate((0.0, 0.5, 1.0)):
        for column in range(7):
            rough = 0.1 + column * 0.15
            made = material(f"Metal {metal:.1f} rough {rough:.2f}", (0.9, 0.35, 0.12), metal, rough)
            ball(f"Ball {row}-{column}", (column * 1.2 - 3.6, row * 1.3, 0.5), 0.5, made)
    lamp("SUN", "Sun", (0, 0, 10), 3.0, (1.0, 0.95, 0.85), towards=(3, 5, 0))
    camera((0.0, -7.5, 4.6), (0.0, 1.1, 0.3), 40.0)


# White balls for white surroundings: every one has to vanish in them.
def furnace():
    for row, metal in enumerate((0.0, 0.5, 1.0)):
        for column in range(6):
            made = material(f"White {metal:.1f} {column}", (1.0, 1.0, 1.0), metal, column / 5.0)
            ball(f"Ball {row}-{column}", (column * 1.2 - 3.0, 0.0, row * 1.2 - 1.2), 0.5, made)
    camera((0.0, -8.0, 0.0), (0.0, 0.0, 0.0), 30.0)


# Many lamps on one floor, points in front and spots behind.
def lamps():
    plane("Floor", (0, 0, 0), 30.0, material("Floor", (0.6, 0.6, 0.6), rough=0.7))
    box("Wall", (0, 5.2, 1.5), (12, 0.2, 3), material("Wall", (0.7, 0.68, 0.62), rough=0.9))
    tints = ((1, 0.3, 0.2), (0.3, 1, 0.35), (0.25, 0.45, 1), (1, 0.85, 0.4), (0.9, 0.3, 1), (0.4, 1, 0.95))
    for i, tint in enumerate(tints):
        x = (i - 2.5) * 2.0
        lamp("POINT", f"Point {i}", (x, -1.0, 1.1), 40.0, tint)
        lamp("SPOT", f"Spot {i}", (x, 1.8, 3.0), 260.0, tint[::-1], towards=(x + 0.5, 3.6, 0.0), angle=38.0)
        ball(f"Ball {i}", (x + 1.0, 0.6, 0.35), 0.35, material(f"Ball {i}", (0.8, 0.8, 0.8), rough=0.4))
    camera((0.0, -8.5, 5.2), (0.0, 1.3, 0.6), 42.0)


# Things that stand, float and lean over each other, with one sun and one lamp to throw their shadows.
def shadows():
    plane("Floor", (0, 0, 0), 40.0, material("Floor", (0.62, 0.62, 0.6), rough=0.95))
    stone = material("Stone", (0.55, 0.5, 0.45), rough=0.9)
    box("Block", (-2.6, 0.5, 0.75), (1.5, 1.5, 1.5), stone, 0.5)
    box("Beam", (0.6, 1.6, 2.1), (4.5, 0.25, 0.25), stone, 0.2)
    for i in range(5):
        box(f"Post {i}", (-1.2 + i * 0.9, 1.4 + i * 0.18, 1.0), (0.12, 0.12, 2.0), stone, 0.2)
    ball("Ball", (1.9, -0.9, 0.9), 0.55, material("Ball", (0.7, 0.3, 0.25), rough=0.6))
    box("Slab", (3.6, 1.0, 1.5), (1.4, 1.4, 0.08), stone, 0.3)
    lamp("SUN", "Sun", (0, 0, 10), 2.5, (1.0, 0.96, 0.9), towards=(-4.5, 3.5, 0))
    lamp("POINT", "Lamp", (0.4, -2.6, 1.6), 90.0, (0.45, 0.65, 1.0))
    camera((1.0, -8.0, 4.4), (0.4, 0.8, 0.6), 40.0)


# Glass, holes and cards seen from behind.
def glass():
    checks = np.indices((8, 8)).sum(axis=0) % 2
    tiles = np.ones((64, 64, 4))
    tiles[..., :3] = np.kron(checks, np.ones((8, 8)))[..., None] * 0.55 + 0.2
    floor = material("Tiles", rough=0.8)
    textured(floor, picture("tiles", tiles), "Base Color")
    plane("Floor", (0, 0, 0), 12.0, floor)
    for i, tint in enumerate(((0.9, 0.15, 0.1), (0.1, 0.7, 0.2), (0.15, 0.3, 0.95))):
        pane = material(f"Glass {i}", tint, rough=0.3, alpha=0.4, blend=True)
        pane.use_backface_culling = False
        plane(f"Pane {i}", (-1.6 + i * 0.5, -0.8 + i * 0.7, 1.0), 2.0, pane, (math.pi / 2, 0, 0.15))
    y, x = np.mgrid[0:128, 0:128] / 128.0
    holes = np.ones((128, 128, 4))
    holes[..., :3] = (0.75, 0.6, 0.3)
    holes[..., 3] = np.hypot((x * 4) % 1 - 0.5, (y * 4) % 1 - 0.5) > 0.33
    fence = material("Fence", rough=0.7)
    node = textured(fence, picture("holes", holes), "Base Color")
    keep = fence.node_tree.nodes.new("ShaderNodeMath")
    keep.operation = "GREATER_THAN"
    keep.inputs[1].default_value = 0.5
    fence.node_tree.links.new(node.outputs["Alpha"], keep.inputs[0])
    fence.node_tree.links.new(keep.outputs[0], fence.node_tree.nodes["Principled BSDF"].inputs["Alpha"])
    fence.use_backface_culling = False
    plane("Fence", (1.9, 0.6, 1.0), 2.0, fence, (math.pi / 2, 0, -0.35))
    ball("Ball", (0.2, 2.0, 0.6), 0.6, material("Ball", (0.8, 0.8, 0.8), rough=0.5))
    lamp("SUN", "Sun", (0, 0, 10), 3.0, towards=(3, 4, 0))
    camera((0.2, -6.5, 2.6), (0.2, 0.4, 0.8), 38.0)


# The same round bumps twice: painted on by a normal map in front, and as geometry behind. A lamp from the side
# shows at once when a map is read the wrong way round.
def bumps():
    size, cells = 256, 4
    y, x = np.mgrid[0:size, 0:size]
    u = (x + 0.5) / size * cells % 1 * 2 - 1
    v = 1 - (y + 0.5) / size * cells % 1 * 2
    radius = 0.7
    inside = np.clip(1 - (u * u + v * v) / (radius * radius), 0, 1)
    slope = np.where(inside > 0, 1.2, 0)
    normal = np.dstack((u * slope, v * slope, np.ones_like(u)))
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    pixels = np.ones((size, size, 4))
    pixels[..., :3] = normal * 0.5 + 0.5
    painted = material("Painted", (0.7, 0.7, 0.7), rough=0.6)
    textured(painted, picture("bumps", pixels, color=False), "Normal")
    plane("Painted", (-2.1, 0, 0), 4.0, painted)
    turned = plane("Painted, turned", (2.1, 0, 0), 4.0, painted)
    turned.rotation_euler = (0, 0, math.radians(90))
    # Mirrored coordinates: the light has to fall on the same side of every bump all the same.
    mirrored = plane("Painted, mirrored", (-2.1, 4.2, 0), 4.0, painted)
    for loop in mirrored.data.uv_layers.active.data:
        loop.uv.x = 1.0 - loop.uv.x
    solid = plane("Solid", (2.1, 4.2, 0), 4.0, material("Solid", (0.7, 0.7, 0.7), rough=0.6))
    for row in range(4):
        for column in range(4):
            # A cap whose edge leans as the painted one does.
            ball(f"Cap {row}-{column}", (0.6 + column, 2.7 + row, -0.42), 0.545, solid.data.materials[0])
    lamp("SUN", "Sun", (0, 0, 10), 3.0, towards=(8, 3, 0))
    camera((0.0, -5.0, 9.0), (0.0, 1.9, 0.0), 42.0)


# A trunk two bones bend, with a ball in its hand and a moon going round it: the file begins in the middle of it.
def moving():
    plane("Floor", (0, 0, 0), 12.0, material("Floor", (0.5, 0.5, 0.5), rough=0.9))
    bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=0.3, depth=3.0, location=(0, 0, 1.5), end_fill_type="NGON")
    trunk = put(bpy.context.object, material("Trunk", (0.3, 0.6, 0.35), rough=0.6))
    trunk.name = "Trunk"
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.bisect(plane_co=(0, 0, 0.75), plane_no=(0, 0, 1))
    for height in (1.0, 1.25, 1.5, 1.75, 2.0, 2.25):
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.bisect(plane_co=(0, 0, height), plane_no=(0, 0, 1))
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.armature_add(location=(0, 0, 0))
    rig = bpy.context.object
    rig.name = "Rig"
    bpy.ops.object.mode_set(mode="EDIT")
    low = rig.data.edit_bones[0]
    low.name, low.head, low.tail = "Low", (0, 0, 0), (0, 0, 1.5)
    high = rig.data.edit_bones.new("High")
    high.head, high.tail, high.parent, high.use_connect = (0, 0, 1.5), (0, 0, 3.0), low, True
    bpy.ops.object.mode_set(mode="OBJECT")
    lower, upper = (trunk.vertex_groups.new(name=name) for name in ("Low", "High"))
    for vertex in trunk.data.vertices:
        share = min(max((vertex.co.z + 0.75) / 1.5, 0.0), 1.0)
        lower.add([vertex.index], 1.0 - share, "REPLACE")
        upper.add([vertex.index], share, "REPLACE")
    trunk.parent = rig
    trunk.modifiers.new("Bend", "ARMATURE").object = rig
    held = ball("Held", (0, 0, 0), 0.25, material("Held", (0.8, 0.25, 0.2), rough=0.4))
    held.parent, held.parent_type, held.parent_bone = rig, "BONE", "High"
    held.location = (0, 0.3, 0)
    centre = bpy.data.objects.new("Centre", None)
    centre.location = (0, 0, 1.5)
    bpy.context.collection.objects.link(centre)
    moon = ball("Moon", (1.8, 0, 0), 0.3, material("Moon", (0.7, 0.7, 0.8), rough=0.5))
    moon.parent = centre
    for frame, angle in ((0, 0.0), (24, 70.0), (48, -40.0)):
        for name, share in (("Low", 0.25), ("High", 1.0)):
            bone = rig.pose.bones[name]
            bone.rotation_mode = "QUATERNION"
            from mathutils import Quaternion

            bone.rotation_quaternion = Quaternion((0, 0, 1), math.radians(angle * share))
            bone.keyframe_insert("rotation_quaternion", frame=frame)
        centre.rotation_euler = (0, 0, math.radians(frame * 5.0))
        centre.keyframe_insert("rotation_euler", frame=frame)
    scene = bpy.context.scene
    scene.render.fps = 24
    scene.frame_start, scene.frame_end = 36, 48
    scene.frame_set(36)
    lamp("SUN", "Sun", (0, 0, 10), 3.0, towards=(-3, 4, 0))
    camera((0.0, -8.0, 3.0), (0.0, 0.0, 1.4), 36.0)


SCENES = {f.__name__: f for f in (spheres, furnace, lamps, shadows, glass, bumps, moving)}


def write_pfm(path, exr):
    image = bpy.data.images.load(exr)
    image.colorspace_settings.name = "Non-Color"
    width, height = image.size
    pixels = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    with open(path, "wb") as file:
        file.write(f"PF\n{width} {height}\n-1.0\n".encode())
        file.write(pixels.reshape(-1, 4)[:, :3].astype("<f4").tobytes())
    bpy.data.images.remove(image)
    os.remove(exr)


# Blender's blend grows with the cosine and its exporter writes an angle; the reference takes the angle in the file.
def match_spots():
    for light in bpy.data.lights:
        if light.type == "SPOT":
            outer = light.spot_size / 2
            inner = outer * (1 - light.spot_blend)
            light.spot_blend = (math.cos(inner) - math.cos(outer)) / (1 - math.cos(outer))


# Direct light alone, which is all the engine works out itself.
def reference(path, samples, threads):
    match_spots()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.render.threads_mode = "FIXED"
    scene.render.threads = threads
    scene.cycles.use_adaptive_sampling = False
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 0
    scene.cycles.transparent_max_bounces = 16
    scene.cycles.sample_clamp_direct = 0.0
    scene.cycles.sample_clamp_indirect = 0.0
    scene.cycles.pixel_filter_type = "BOX"
    scene.render.use_persistent_data = False
    scene.render.resolution_x, scene.render.resolution_y = WIDTH, HEIGHT
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "OPEN_EXR"
    scene.render.image_settings.color_depth = "32"
    scene.render.filepath = path + ".exr"
    world = bpy.data.worlds.new("Black")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0, 0, 0, 1)
    scene.world = world
    bpy.ops.render.render(write_still=True)
    write_pfm(path + ".pfm", path + ".exr")


def main():
    options = argparse.ArgumentParser(prog="scenes.py")
    options.add_argument("folder")
    options.add_argument("--reference")
    options.add_argument("--samples", type=int, default=64)
    options.add_argument("--threads", type=int, default=4)
    options.add_argument("scenes", nargs="*")
    chosen = options.parse_args(sys.argv[sys.argv.index("--") + 1 :])
    os.makedirs(chosen.folder, exist_ok=True)
    for name in chosen.scenes or SCENES:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        SCENES[name]()
        bpy.context.view_layer.update()
        # COMPAT keeps watts as they are instead of turning them into lumens.
        bpy.ops.export_scene.gltf(
            filepath=os.path.join(chosen.folder, name + ".glb"),
            export_format="GLB",
            export_cameras=True,
            export_lights=True,
            export_apply=True,
            export_animations=name == "moving",
            export_animation_mode="SCENE",
            export_anim_slide_to_zero=True,
            export_import_convert_lighting_mode="COMPAT",
        )
        # Without a lamp there is no direct light to look at.
        if chosen.reference and bpy.data.lights:
            os.makedirs(chosen.reference, exist_ok=True)
            reference(os.path.abspath(os.path.join(chosen.reference, name)), min(chosen.samples, 256), chosen.threads)


main()
