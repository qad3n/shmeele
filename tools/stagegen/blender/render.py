"""Renders an hsdgen export of any stage archive: blender -b -P render.py -- job.json

job.json: {"scene": export dir, "shots": [{"out": png, "gobjs": [ids] or null,
"joints": {gobj: [ids]} or null, "camera": {"x", "y", "width", "pitch", "yaw"} or
null to frame the selection, "size": [w, h], "hidden": false}]}
"""

import base64
import json
import math
import os
import sys

import bpy
import numpy as np

# gamecube shows vertex and texel values as they are, blender treats emission as linear
DISPLAY_GAMMA = 2.2
FIELD_OF_VIEW = math.radians(30.0)
CLIP_START = 1.0
CLIP_END = 60000.0
DEFAULT_SIZE = (640, 480)
FRAME_MARGIN = 1.15
# stand in for the stage lights on lit materials: direction in game space, ambient share
LIGHT = np.array([0.3, 0.75, 0.6]) / np.linalg.norm([0.3, 0.75, 0.6])
LIGHT_AMBIENT = 0.6
LIGHT_DIFFUSE = 0.5
ALPHA_CLIP = 0.5
COLOR_LAYER = "Col"
BACKDROP = (0.02, 0.02, 0.03)
EXTENSIONS = {"CLAMP": "EXTEND", "MIRROR": "MIRROR", "REPEAT": "REPEAT"}


def arguments() -> list:
    return sys.argv[sys.argv.index("--") + 1 :]


def unpack(text: str, width: int) -> np.ndarray:
    return np.frombuffer(base64.b64decode(text), dtype=np.float32).reshape(-1, width)


def to_blender(points: np.ndarray) -> np.ndarray:
    """Game space is x right, y up, z toward the viewer."""
    return np.stack([points[:, 0], -points[:, 2], points[:, 1]], axis=1)


def base_colors(mesh: dict, normals: np.ndarray, colors: np.ndarray) -> np.ndarray:
    """Color and alpha before textures, per corner."""
    render = mesh["render"]
    diffuse = np.array(mesh["diffuse"], dtype=np.float32) / 255.0
    count = len(colors)
    result = np.ones((count, 4), dtype=np.float32)
    if "DIFFUSE" in render:
        lengths = np.linalg.norm(normals, axis=1, keepdims=True)
        unit = normals / np.maximum(lengths, 1e-6)
        shade = LIGHT_AMBIENT + LIGHT_DIFFUSE * np.clip(unit @ LIGHT, 0.0, 1.0)
        result[:, :3] = np.clip(diffuse[:3] * shade[:, None], 0.0, 1.0)
        if "VERTEX" in render and mesh["colored"]:
            result *= colors
    elif "VERTEX" in render and mesh["colored"]:
        result[:] = colors
    elif "CONSTANT" in render:
        result[:, :3] = diffuse[:3]
    result[:, 3] *= mesh["alpha"]
    return result


def texture_node(nodes, links, folder: str, texture: dict, layer: str):
    node = nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.load(
        os.path.join(folder, texture["file"]), check_existing=True
    )
    node.image.colorspace_settings.name = "Non-Color"
    node.image.alpha_mode = "CHANNEL_PACKED"
    wraps = {texture["wrap_s"], texture["wrap_t"]}
    wrap = (
        "MIRROR" if "MIRROR" in wraps else "CLAMP" if wraps == {"CLAMP"} else "REPEAT"
    )
    node.extension = EXTENSIONS[wrap]
    coordinates = nodes.new("ShaderNodeUVMap")
    coordinates.uv_map = layer
    links.new(coordinates.outputs["UV"], node.inputs["Vector"])
    return node


def mix(nodes, links, kind: str, factor, first, second):
    node = nodes.new("ShaderNodeMix")
    node.data_type = "RGBA"
    node.blend_type = kind
    if isinstance(factor, float):
        node.inputs["Factor"].default_value = factor
    else:
        links.new(factor, node.inputs["Factor"])
    links.new(first, node.inputs["A"])
    links.new(second, node.inputs["B"])
    return node.outputs["Result"]


def multiply(nodes, links, first, second):
    node = nodes.new("ShaderNodeMath")
    node.operation = "MULTIPLY"
    links.new(first, node.inputs[0])
    if isinstance(second, float):
        node.inputs[1].default_value = second
    else:
        links.new(second, node.inputs[1])
    return node.outputs["Value"]


def material(name: str, mesh: dict, folder: str) -> bpy.types.Material:
    result = bpy.data.materials.new(name)
    result.use_nodes = True
    nodes = result.node_tree.nodes
    links = result.node_tree.links
    nodes.clear()
    attribute = nodes.new("ShaderNodeVertexColor")
    attribute.layer_name = COLOR_LAYER
    color = attribute.outputs["Color"]
    alpha = attribute.outputs["Alpha"]
    cutout = False
    for index, texture in enumerate(mesh["textures"][:2]):
        if "file" not in texture or texture["coord"] != "UV":
            continue
        node = texture_node(nodes, links, folder, texture, f"uv{index}")
        texel = node.outputs["Color"]
        blending = float(texture["blending"])
        operation = texture["color_op"]
        if operation == "MODULATE":
            color = mix(nodes, links, "MULTIPLY", 1.0, color, texel)
        elif operation == "REPLACE":
            color = texel
        elif operation == "BLEND":
            color = mix(nodes, links, "MIX", blending, color, texel)
        elif operation == "ALPHA_MASK":
            color = mix(nodes, links, "MIX", node.outputs["Alpha"], color, texel)
        elif operation == "ADD":
            color = mix(nodes, links, "ADD", 1.0, color, texel)
        operation = texture["alpha_op"]
        if operation == "MODULATE":
            alpha = multiply(nodes, links, alpha, node.outputs["Alpha"])
            cutout = True
        elif operation == "REPLACE":
            alpha = node.outputs["Alpha"]
            cutout = True
    gamma = nodes.new("ShaderNodeGamma")
    gamma.inputs[1].default_value = DISPLAY_GAMMA
    links.new(color, gamma.inputs["Color"])
    emission = nodes.new("ShaderNodeEmission")
    links.new(gamma.outputs["Color"], emission.inputs["Color"])
    transparent = nodes.new("ShaderNodeBsdfTransparent")
    output = nodes.new("ShaderNodeOutputMaterial")
    translucent = "XLU" in mesh["render"]
    additive = translucent and mesh.get("pe", {}).get("dst") == "GX_BL_ONE"
    if additive:
        links.new(alpha, emission.inputs["Strength"])
        add = nodes.new("ShaderNodeAddShader")
        links.new(emission.outputs["Emission"], add.inputs[0])
        links.new(transparent.outputs["BSDF"], add.inputs[1])
        links.new(add.outputs["Shader"], output.inputs["Surface"])
    else:
        if cutout and not translucent:
            clip = nodes.new("ShaderNodeMath")
            clip.operation = "GREATER_THAN"
            clip.inputs[1].default_value = ALPHA_CLIP
            links.new(alpha, clip.inputs[0])
            alpha = clip.outputs["Value"]
        blend = nodes.new("ShaderNodeMixShader")
        links.new(alpha, blend.inputs["Fac"])
        links.new(transparent.outputs["BSDF"], blend.inputs[1])
        links.new(emission.outputs["Emission"], blend.inputs[2])
        links.new(blend.outputs["Shader"], output.inputs["Surface"])
    result.surface_render_method = "BLENDED" if translucent else "DITHERED"
    result.use_backface_culling = culled(mesh)
    return result


def culled(mesh: dict) -> bool:
    return mesh["cull_front"] or mesh["cull_back"]


def corner_order(mesh: dict, count: int) -> np.ndarray:
    """Corner indices wound so the side the game draws is the front face here."""
    order = np.arange(count - count % 3).reshape(-1, 3)
    if mesh["cull_front"]:
        order = order[:, [0, 2, 1]]
    return order.ravel()


def build_mesh(name: str, mesh: dict, folder: str):
    positions = to_blender(unpack(mesh["positions"], 3))
    if len(positions) < 3:
        return None
    order = corner_order(mesh, len(positions))
    positions = positions[order]
    count = len(positions)
    normals = unpack(mesh["normals"], 3)[order]
    colors = base_colors(mesh, normals, unpack(mesh["colors"], 4)[order])
    data = bpy.data.meshes.new(name)
    data.vertices.add(count)
    data.vertices.foreach_set("co", positions.ravel())
    data.loops.add(count)
    data.loops.foreach_set("vertex_index", np.arange(count, dtype=np.int32))
    data.polygons.add(count // 3)
    data.polygons.foreach_set("loop_start", np.arange(0, count, 3, dtype=np.int32))
    data.polygons.foreach_set("loop_total", np.full(count // 3, 3, dtype=np.int32))
    for index, key in enumerate(("uv0", "uv1")):
        layer = data.uv_layers.new(name=f"uv{index}")
        uvs = unpack(mesh[key], 2)[order]
        uvs[:, 1] = 1.0 - uvs[:, 1]
        layer.data.foreach_set("uv", uvs.ravel())
    layer = data.color_attributes.new(COLOR_LAYER, "FLOAT_COLOR", "CORNER")
    layer.data.foreach_set("color", colors.ravel())
    data.update()
    data.validate()
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    data.materials.append(material(name, mesh, folder))
    return obj


def load(folder: str) -> list:
    """Every mesh as (gobj, joint, hidden, order, object)."""
    with open(os.path.join(folder, "scene.json"), encoding="utf-8") as file:
        scene = json.load(file)
    result = []
    for gobj in scene["gobjs"]:
        for number, mesh in enumerate(gobj["meshes"]):
            name = f"g{gobj['index']}_j{mesh['joint']}_{number}"
            obj = build_mesh(name, mesh, folder)
            if obj is not None:
                translucent = "XLU" in mesh["render"]
                result.append(
                    (gobj["index"], mesh["joint"], mesh["hidden"], obj, translucent)
                )
    return result


def setup(size) -> bpy.types.Object:
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x, scene.render.resolution_y = size
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "Standard"
    scene.eevee.taa_render_samples = 16
    if scene.world is None:
        scene.world = bpy.data.worlds.new("world")
    scene.world.use_nodes = False
    scene.world.color = BACKDROP
    data = bpy.data.cameras.new("camera")
    data.sensor_fit = "VERTICAL"
    data.angle_y = FIELD_OF_VIEW
    data.clip_start = CLIP_START
    data.clip_end = CLIP_END
    camera = bpy.data.objects.new("camera", data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    return camera


def aim(camera, x: float, y: float, width: float, pitch: float, yaw: float) -> None:
    """Looks at game point x y on the fight plane so the view is width units wide there."""
    render = bpy.context.scene.render
    aspect = render.resolution_x / render.resolution_y
    distance = width / 2 / math.tan(FIELD_OF_VIEW / 2) / aspect
    tilt = math.radians(pitch)
    turn = math.radians(yaw)
    camera.location = (
        x + distance * math.cos(tilt) * math.sin(turn),
        -distance * math.cos(tilt) * math.cos(turn),
        y + distance * math.sin(tilt),
    )
    camera.rotation_euler = (math.pi / 2 - tilt, 0.0, turn)


def frame(objects: list) -> dict:
    low = np.full(3, np.inf)
    high = np.full(3, -np.inf)
    for obj in objects:
        points = np.empty(len(obj.data.vertices) * 3, dtype=np.float32)
        obj.data.vertices.foreach_get("co", points)
        points = points.reshape(-1, 3)
        low = np.minimum(low, points.min(axis=0))
        high = np.maximum(high, points.max(axis=0))
    render = bpy.context.scene.render
    aspect = render.resolution_x / render.resolution_y
    width = max(high[0] - low[0], (high[2] - low[2]) * aspect, 1.0) * FRAME_MARGIN
    return {
        "x": float(low[0] + high[0]) / 2,
        "y": float(low[2] + high[2]) / 2,
        "width": float(width),
        "pitch": 8.0,
        "yaw": 0.0,
        "bounds": [low.tolist(), high.tolist()],
    }


def shoot(camera, meshes: list, shot: dict) -> None:
    render = bpy.context.scene.render
    render.resolution_x, render.resolution_y = shot.get("size", DEFAULT_SIZE)
    gobjs = shot.get("gobjs")
    joints = shot.get("joints")
    shown = []
    for gobj, joint, hidden, obj, _ in meshes:
        visible = gobjs is None or gobj in gobjs
        if visible and joints is not None and str(gobj) in joints:
            visible = joint in joints[str(gobj)]
        if hidden and not shot.get("hidden", False):
            visible = False
        obj.hide_render = not visible
        if visible:
            shown.append(obj)
    if not shown:
        print(f"stagegen: nothing to render for {shot['out']}")
        return
    view = shot.get("camera") or frame(shown)
    aim(
        camera,
        view["x"],
        view["y"],
        view["width"],
        view.get("pitch", 0.0),
        view.get("yaw", 0.0),
    )
    render.filepath = shot["out"]
    bpy.ops.render.render(write_still=True)
    print(f"stagegen: rendered {shot['out']}")


def main() -> None:
    with open(arguments()[0], encoding="utf-8") as file:
        job = json.load(file)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    meshes = load(job["scene"])
    camera = setup(DEFAULT_SIZE)
    for shot in job["shots"]:
        shoot(camera, meshes, shot)


main()
