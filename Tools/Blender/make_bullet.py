"""Builds the LAST ROUND recallable bullet and exports it as FBX.

Run from the project root:
    blender --background --factory-startup --python Tools/Blender/make_bullet.py -- [preview.png]

Units are centimetres. +X is the nose, and the origin is the centre of the bullet.
Material slots: Steel (nose), Plate (bands and side armour), Graphite (body).
"""
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

CM = 0.01
OUTPUT = Path(__file__).resolve().parent / "Export" / "SM_Bullet.fbx"

SIDES = 24              # Facets around the body.
PLATE_REPEATS = 3       # The side armour repeats this many times around the bullet.
BODY_RADIUS = 2.15
GIRTH = 0.88            # Scales every radius to set how slim the bullet is.

# name: (sRGB colour, metallic, roughness)
PALETTE = {
    "Steel": ("#D6D1C7", 1.0, 0.30),
    "Plate": ("#BCB9B2", 1.0, 0.40),
    "Graphite": ("#3A3C40", 0.55, 0.48),
}


def linear_color(hex_color):
    channels = [int(hex_color[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in channels] + [1.0]


def make_materials():
    materials = {}
    for name, (color, metallic, roughness) in PALETTE.items():
        material = bpy.data.materials.new(name)
        material.use_nodes = True
        shader = material.node_tree.nodes["Principled BSDF"]
        shader.inputs["Base Color"].default_value = linear_color(color)
        shader.inputs["Metallic"].default_value = metallic
        shader.inputs["Roughness"].default_value = roughness
        materials[name] = material
    return materials


def around(x, radius, degrees):
    angle = math.radians(degrees)
    radius *= GIRTH
    return Vector((x, radius * math.cos(angle), radius * math.sin(angle))) * CM


def finish_part(name, builder, material, bevel, smooth_angle=None):
    bmesh.ops.recalc_face_normals(builder, faces=builder.faces)
    mesh = bpy.data.meshes.new(name)
    builder.to_mesh(mesh)
    builder.free()
    mesh.materials.append(material)

    part = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(part)
    bpy.context.view_layer.objects.active = part
    if bevel > 0:
        modifier = part.modifiers.new("Bevel", "BEVEL")
        modifier.width = bevel * CM
        modifier.segments = 1
        modifier.limit_method = "ANGLE"
        modifier.angle_limit = math.radians(35)  # Leave the body facets unbevelled.
        bpy.ops.object.modifier_apply(modifier=modifier.name)

    if smooth_angle is not None:
        for polygon in part.data.polygons:
            polygon.use_smooth = True
        part.data.set_sharp_from_angle(angle=math.radians(smooth_angle))
    return part


def lathe(name, profile, material, sides=SIDES, bevel=0.0, smooth_angle=None):
    """Revolves (x, radius) points around the bullet axis and closes both ends."""
    builder = bmesh.new()
    rings = [[builder.verts.new(around(x, radius, 360 * i / sides)) for i in range(sides)]
             for x, radius in profile]
    for near, far in zip(rings, rings[1:]):
        for i in range(sides):
            builder.faces.new((near[i], near[(i + 1) % sides], far[(i + 1) % sides], far[i]))
    builder.faces.new(rings[0])
    builder.faces.new(rings[-1])
    return finish_part(name, builder, material, bevel, smooth_angle)


def rear_band(material):
    """A wide collar whose front edge points forward under each set of side plates."""
    builder = bmesh.new()
    period = 360 / PLATE_REPEATS
    columns = []
    for i in range(SIDES):
        degrees = 360 * i / SIDES
        offset = (degrees + period / 2) % period - period / 2
        point = max(0.0, min(1.0, (45 - abs(offset)) / 30))
        back, front = -4.55, -2.9 + 0.75 * point
        columns.append([builder.verts.new(around(x, radius, degrees))
                        for x, radius in ((back, 2.0), (back, 2.55), (front, 2.55), (front, 2.0))])
    for i in range(SIDES):
        near, far = columns[i], columns[(i + 1) % SIDES]
        for edge in range(4):
            builder.faces.new((near[edge], far[edge], far[(edge + 1) % 4], near[(edge + 1) % 4]))
    return finish_part("RearBand", builder, material, 0.14)


def wrapped_plate(name, outline, turn, outer_radius, material, bevel=0.1):
    """Wraps a flat (x, degrees) outline onto the faceted body and gives it thickness."""
    step = 360 / SIDES
    builder = bmesh.new()
    face = builder.faces.new([builder.verts.new((x, degrees + turn, 0.0)) for x, degrees in outline])

    # Cut along every facet edge so the plate bends where the body bends.
    low = min(d for _, d in outline) + turn
    high = max(d for _, d in outline) + turn
    for index in range(math.floor(low / step) + 1, math.ceil(high / step)):
        geometry = builder.verts[:] + builder.edges[:] + builder.faces[:]
        bmesh.ops.bisect_plane(builder, geom=geometry, plane_co=(0, index * step, 0), plane_no=(0, 1, 0))

    extruded = bmesh.ops.extrude_face_region(builder, geom=builder.faces[:])
    for vertex in (g for g in extruded["geom"] if isinstance(g, bmesh.types.BMVert)):
        vertex.co.z = 1.0

    inner_radius = BODY_RADIUS - 0.1
    for vertex in builder.verts:
        x, degrees, outer = vertex.co
        radius = outer_radius if outer > 0.5 else inner_radius
        # Keep points between facet edges on the flat facet rather than on a circle.
        from_centre = (degrees % step) - step / 2
        radius *= math.cos(math.radians(step / 2)) / math.cos(math.radians(from_centre))
        vertex.co = around(x, radius, degrees)
    return finish_part(name, builder, material, bevel)


def build_parts(m):
    steel, plate, graphite = m["Steel"], m["Plate"], m["Graphite"]
    parts = [
        lathe("RearCap", [(-6.0, 1.5), (-5.6, 2.2), (-4.85, 2.4), (-4.45, 2.4)],
              graphite, sides=12, bevel=0.12),
        rear_band(plate),
        lathe("Body", [(-4.5, BODY_RADIUS), (1.4, BODY_RADIUS)], graphite),
        lathe("NeckCollar", [(1.3, 2.28), (1.8, 2.28)], graphite, bevel=0.08),
        lathe("NoseSeat", [(1.75, 2.34), (2.05, 2.34)], plate, bevel=0.07),
        lathe("Nose", [(2.0, 2.24), (2.6, 2.07), (3.35, 1.72), (4.15, 1.3), (4.75, 0.96), (5.02, 0.8)],
              steel, sides=48, smooth_angle=40),
        # A shallow groove separates the tip from the nose cone.
        lathe("TipGroove", [(4.97, 0.72), (5.11, 0.67)], graphite, sides=48, smooth_angle=40),
        lathe("Tip", [(5.07, 0.76), (5.45, 0.53), (5.8, 0.29), (5.96, 0.14), (6.0, 0.04)],
              steel, sides=48, smooth_angle=40),
    ]

    # Side armour, drawn as (x, degrees around the axis).
    bent_plate = [(1.35, -10), (1.35, 17), (0.2, 48), (-2.55, 48), (-2.55, 24),
                  (-0.5, 24), (0.45, -1), (0.6, -10)]
    side_panel = [(-2.5, -8), (-2.05, 15), (-0.7, 15), (0.12, -8), (-0.38, -27), (-2.1, -27)]
    lower_strip = [(-2.65, -48), (0.38, -48), (1.35, -29), (1.35, -18), (0.18, -36), (-2.65, -36)]
    for repeat in range(PLATE_REPEATS):
        turn = 360 * repeat / PLATE_REPEATS
        parts.append(wrapped_plate(f"BentPlate{repeat}", bent_plate, turn, 2.46, plate))
        parts.append(wrapped_plate(f"SidePanel{repeat}", side_panel, turn, 2.38, graphite, 0.12))
        parts.append(wrapped_plate(f"LowerStrip{repeat}", lower_strip, turn, 2.36, plate, 0.07))
    return parts


def assemble(parts):
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    bullet = bpy.context.view_layer.objects.active
    bullet.name = bullet.data.name = "SM_Bullet"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")
    return bullet


def export(bullet):
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    bullet.select_set(True)
    bpy.ops.export_scene.fbx(
        filepath=str(OUTPUT),
        use_selection=True,
        object_types={"MESH"},
        apply_unit_scale=True,
        axis_forward="-Z",
        axis_up="Y",
        mesh_smooth_type="FACE",
        add_leaf_bones=False,
    )


def render_preview(path):
    """Studio render from roughly the angle of the concept art."""
    scene = bpy.context.scene
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.location = Vector((17.0, 25.0, 11.0)) * CM
    camera.rotation_euler = (-camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.lens = 80
    camera.data.clip_start = 0.01

    world = bpy.data.worlds.new("Studio")
    scene.world = world
    world.use_nodes = True
    background = world.node_tree.nodes["Background"]
    background.inputs["Color"].default_value = linear_color("#B4B3B6")
    background.inputs["Strength"].default_value = 0.9

    for location, energy in (((10, 15, 30), 0.35), ((30, -5, 8), 0.15), ((-25, 10, 15), 0.12)):
        light = bpy.data.objects.new("Light", bpy.data.lights.new("Light", "AREA"))
        scene.collection.objects.link(light)
        light.location = Vector(location) * CM
        light.rotation_euler = (-light.location).to_track_quat("-Z", "Y").to_euler()
        light.data.energy = energy
        light.data.size = 12 * CM

    scene.render.engine = "BLENDER_EEVEE"
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 800
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()

    bullet = assemble(build_parts(make_materials()))
    export(bullet)
    size = [round(d / CM, 2) for d in bullet.dimensions]
    triangles = sum(len(p.vertices) - 2 for p in bullet.data.polygons)
    print(f"BULLET size_cm={size} triangles={triangles} -> {OUTPUT}")

    extra = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if extra:
        render_preview(extra[0])


main()
