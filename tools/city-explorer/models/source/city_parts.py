"""Blender meshes for the City. Keep face and corner order across material changes."""

import json
import math
import struct
from itertools import groupby
from pathlib import Path

import bpy


class Part:
    def __init__(self, name):
        self.name = name
        self.faces = []

    def quad(self, a, b, c, d, paint, light=1):
        points = (a, b, c, d)
        if isinstance(paint, int):
            material, uv = f"ink-{paint}", [(0, 0)] * 4
        else:
            material, project = paint
            uv = [project(*p) for p in points]
        self.faces.append((points, material, uv, light))

    def mesh(self):
        # City +Y points towards Blender -Y. A city level is shorter than 16 Blender units.
        mesh = bpy.data.meshes.new(self.name)
        vertices = [(x, -y, z / math.sqrt(1.5)) for face, *_ in self.faces for x, y, z in face]
        mesh.from_pydata(vertices, [], [range(i, i + 4) for i in range(0, len(vertices), 4)])
        uv = mesh.uv_layers.new()
        light = mesh.color_attributes.new(name="Light", type="FLOAT_COLOR", domain="CORNER")
        for face, (_, name, coords, gain) in zip(mesh.polygons, self.faces, strict=True):
            if name not in mesh.materials:
                mesh.materials.append(bpy.data.materials.get(name) or bpy.data.materials.new(name))
            face.material_index = mesh.materials.find(name)
            # Grey / alpha preserves light above 1 in normalized vertex colours.
            grey, alpha = min(gain, 1), 1 / max(gain, 1)
            for i, (u, v) in zip(face.loop_indices, coords, strict=True):
                uv.data[i].uv = u / 256, 1 - v / 256
                light.data[i].color = grey, grey, grey, alpha
        mesh.update()
        return mesh


def export(filename, parts):
    # Blender's general glTF exporter groups by material and can choose another
    # diagonal. Emit consecutive runs instead so pane strips and seams survive.
    data = bytearray()
    doc = dict(asset={"version": "2.0"}, scene=0, scenes=[{"nodes": []}], nodes=[],
               materials=[], meshes=[], accessors=[], bufferViews=[])

    def accessor(values, kind, fmt, **fields):
        data.extend(bytes(-len(data) % 4))
        raw = b"".join(struct.pack("<" + fmt, *row) for row in values)
        view = len(doc["bufferViews"])
        doc["bufferViews"].append(dict(buffer=0, byteOffset=len(data), byteLength=len(raw)))
        data.extend(raw)
        doc["accessors"].append(dict(bufferView=view, count=len(values), type=kind,
                                     componentType=5126 if fmt.endswith("f") else 5123, **fields))
        return len(doc["accessors"]) - 1

    for number, part in enumerate(parts):
        mesh = part.mesh()
        points = [(v.co.x, v.co.z, -v.co.y) for v in mesh.vertices]
        uv = [(p.uv.x, 1 - p.uv.y) for p in mesh.uv_layers.active.data]
        light = [tuple(round(c * 65535) for c in p.color) for p in mesh.color_attributes["Light"].data]
        attributes = dict(POSITION=accessor(points, "VEC3", "3f", min=list(map(min, zip(*points))),
                                            max=list(map(max, zip(*points)))),
                          COLOR_0=accessor(light, "VEC4", "4H", normalized=True))
        texcoords = None
        primitives = []
        for slot, faces in groupby(mesh.polygons, key=lambda face: face.material_index):
            name = mesh.materials[slot].name
            material = {"name": name}
            if material not in doc["materials"]:
                doc["materials"].append(material)
            attrs = attributes.copy()
            if not name.startswith("ink-"):
                if texcoords is None:
                    texcoords = accessor(uv, "VEC2", "2f")
                attrs["TEXCOORD_0"] = texcoords
            indices = [(face.vertices[i],) for face in faces for i in (0, 1, 2, 0, 2, 3)]
            primitives.append(dict(attributes=attrs, material=doc["materials"].index(material),
                                   indices=accessor(indices, "SCALAR", "H")))
        doc["scenes"][0]["nodes"].append(number)
        doc["nodes"].append(dict(name=part.name, mesh=number, translation=[40 * number, 0, 0]))
        doc["meshes"].append(dict(primitives=primitives))
    doc["buffers"] = [{"byteLength": len(data)}]
    header = json.dumps(doc, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    data.extend(bytes(-len(data) % 4))
    glb = struct.pack("<4sIII4s", b"glTF", 2, 28 + len(header) + len(data), len(header), b"JSON")
    (Path(__file__).resolve().parents[1] / filename).write_bytes(
        glb + header + struct.pack("<I4s", len(data), b"BIN\0") + data)
