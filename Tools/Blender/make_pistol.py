"""Builds the placeholder LAST ROUND pistol and exports it as FBX.

Run from the project root:
    blender --background --factory-startup --python Tools/Blender/make_pistol.py -- [preview.png]

Units below are centimetres. +X is forward, +Z is up and the origin sits at the top of the grip.
Material slots: Body (graphite), Frame (steel), Energy (state-driven glow).
"""
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

CM = 0.01
OUTPUT = Path(__file__).resolve().parent / "Export" / "SM_Pistol.fbx"
MUZZLE = (21.6, 0.0, 5.0)
BARREL_Z = 5.0

PALETTE = {
    "Body": "#202831",
    "Frame": "#596774",
    "Energy": "#00D9FF",
}


def linear_color(hex_color):
    channels = [int(hex_color[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in channels] + [1.0]


def make_materials():
    materials = {}
    for name, color in PALETTE.items():
        material = bpy.data.materials.new(name)
        material.diffuse_color = linear_color(color)
        materials[name] = material
    return materials


def add_part(name, vertices, faces, material, bevel):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([Vector(v) * CM for v in vertices], [], faces)
    builder = bmesh.new()
    builder.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(builder, faces=builder.faces)
    builder.to_mesh(mesh)
    builder.free()
    mesh.materials.append(material)

    part = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(part)
    if bevel > 0:
        modifier = part.modifiers.new("Bevel", "BEVEL")
        modifier.width = bevel * CM
        modifier.segments = 1
        bpy.context.view_layer.objects.active = part
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    return part


def prism(name, profile, half_width, material, bevel=0.25, y=0.0):
    """Extrudes a side profile of (x, z) points across the width of the gun."""
    count = len(profile)
    vertices = [(x, y + side, z) for side in (-half_width, half_width) for x, z in profile]
    faces = [list(range(count)), list(range(count, count * 2))]
    faces += [[i, (i + 1) % count, (i + 1) % count + count, i + count] for i in range(count)]
    return add_part(name, vertices, faces, material, bevel)


def box(name, x0, x1, z0, z1, half_width, material, bevel=0.12, y=0.0):
    return prism(name, [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], half_width, material, bevel, y)


def barrel(name, x0, x1, radius, material, bevel=0.15, segments=8):
    """A faceted cylinder lying along the barrel axis."""
    angles = [2 * math.pi * (i + 0.5) / segments for i in range(segments)]
    vertices = [(x, radius * math.cos(a), BARREL_Z + radius * math.sin(a)) for x in (x0, x1) for a in angles]
    faces = [list(range(segments)), list(range(segments, segments * 2))]
    faces += [[i, (i + 1) % segments, (i + 1) % segments + segments, i + segments] for i in range(segments)]
    return add_part(name, vertices, faces, material, bevel)


def build_parts(m):
    body, frame, energy = m["Body"], m["Frame"], m["Energy"]
    parts = [
        # Receiver and lower frame
        prism("RearBlock", [(-7, 2.6), (2.2, 2.6), (2.2, 7.5), (-5, 7.5), (-7, 6.0)], 2.2, body, 0.35),
        prism("LowerFrame", [(-6.2, 0.6), (15, 0.6), (17.5, 2.7), (17.5, 3.1), (-6.2, 3.1)], 1.6, frame),

        # Open projectile chamber: a glowing core held between two collars
        barrel("ChamberCore", 2.6, 9.6, 1.45, energy, 0.1, 12),
        barrel("RearCollar", 2.0, 3.1, 2.45, frame, 0.2),
        barrel("MidCollar", 5.8, 6.4, 1.85, frame, 0.1),
        barrel("FrontCollar", 9.1, 10.2, 2.45, frame, 0.2),

        # Barrel shroud and muzzle
        prism("Shroud", [(10, 2.8), (18, 2.8), (20, 4.0), (20, 6.2), (18.4, 7.4), (10, 7.4)], 2.0, body, 0.35),
        barrel("MuzzleRing", 19.8, 21.5, 1.55, frame),
        barrel("Bore", 21.4, 21.55, 0.75, body, 0.0),

        # Sights
        box("FrontSight", 16.2, 17.6, 7.3, 8.1, 0.25, frame),
        box("RearSightLeft", -4.8, -3.4, 7.4, 8.3, 0.28, frame, y=1.0),
        box("RearSightRight", -4.8, -3.4, 7.4, 8.3, 0.28, frame, y=-1.0),

        # Grip, trigger and guard
        prism("Grip", [(-6.0, 1.0), (-0.6, 1.0), (-3.1, -9.6), (-8.2, -9.6)], 1.45, body, 0.45),
        prism("GripPanel", [(-5.3, -0.6), (-2.1, -0.6), (-3.9, -8.2), (-7.0, -8.2)], 1.62, frame, 0.15),
        prism("GripBase", [(-8.6, -10.6), (-2.9, -10.6), (-2.9, -9.4), (-8.4, -9.4)], 1.7, frame),
        prism("GuardBottom", [(-2.4, -3.7), (4.6, -3.7), (4.6, -3.0), (-2.2, -3.0)], 0.5, frame),
        prism("GuardFront", [(4.0, -3.7), (4.9, -3.7), (6.1, 0.8), (5.1, 0.8)], 0.5, frame),
        prism("Trigger", [(0.6, 0.8), (1.9, 0.8), (1.2, -1.9), (0.4, -1.9)], 0.35, frame, 0.1),

        # Rear status light, facing the player
        box("RearLight", -7.15, -6.85, 3.6, 4.5, 1.1, energy, 0.05),
    ]

    # Thin rails frame the chamber while leaving the core visible from every side.
    for side in (-1, 1):
        parts.append(box(f"TopRail{side}", 2.0, 10.2, 6.65, 7.25, 0.28, body, y=side * 1.65))
        parts.append(box(f"SideLight{side}", 11.2, 17.2, 4.9, 5.35, 0.08, energy, 0.03, y=side * 2.02))
        parts.append(box(f"TopLight{side}", -3.0, 0.8, 7.42, 7.58, 0.18, energy, 0.03, y=side * 1.0))
    return parts


def assemble(parts):
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    gun = bpy.context.view_layer.objects.active
    gun.name = gun.data.name = "SM_Pistol"
    # Put the pivot back on the world origin; joining keeps the first part's origin.
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Unreal imports an empty named SOCKET_<name> as a static mesh socket.
    socket = bpy.data.objects.new("SOCKET_Muzzle", None)
    bpy.context.collection.objects.link(socket)
    socket.location = Vector(MUZZLE) * CM
    socket.parent = gun
    return gun, socket


def export(gun, socket):
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    gun.select_set(True)
    socket.select_set(True)
    bpy.ops.export_scene.fbx(
        filepath=str(OUTPUT),
        use_selection=True,
        object_types={"MESH", "EMPTY"},
        apply_unit_scale=True,
        axis_forward="-Z",
        axis_up="Y",
        mesh_smooth_type="FACE",
        add_leaf_bones=False,
    )


def render_preview(path):
    scene = bpy.context.scene
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    target = Vector((6.0, 0.0, -0.5)) * CM
    camera.location = Vector((-22.0, 48.0, 22.0)) * CM
    camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.lens = 60
    camera.data.clip_start = 0.01

    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "MATERIAL"
    scene.display.shading.show_cavity = True
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 800
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()

    gun, socket = assemble(build_parts(make_materials()))
    export(gun, socket)
    size = [round(d / CM, 2) for d in gun.dimensions]
    print(f"PISTOL size_cm={size} triangles={sum(len(p.vertices) - 2 for p in gun.data.polygons)} -> {OUTPUT}")

    extra = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if extra:
        render_preview(extra[0])


main()
