#!/usr/bin/env python3
"""One-shot: parse Godot world.tscn lights/areas into C++ tables."""

from __future__ import annotations

import math
import re
from pathlib import Path

TSCN = Path(r"E:\Godot Projects\dogwalk-repo\pro\game\source\levels\world.tscn")
OUT_H = Path(
    r"E:\Dev\Blunder-Engine\engine\src\runtime\function\scene\dogwalk_world_look_data.h"
)
OUT_CC = Path(
    r"E:\Dev\Blunder-Engine\engine\src\runtime\function\scene\dogwalk_world_look_data.cpp"
)

NODE_RE = re.compile(
    r'^\[node name="([^"]+)" type="([^"]+)" parent="([^"]+)"'
)
NODE_ROOT_RE = re.compile(r'^\[node name="([^"]+)" type="([^"]+)"(?! parent=)')
XFORM_RE = re.compile(r"^transform = Transform3D\((.+)\)")
COLOR_RE = re.compile(r"^light_color = Color\((.+)\)")
FLOAT_RE = re.compile(r"^-?\d+(?:\.\d+)?(?:e[+-]?\d+)?$", re.I)
SUB_CYL_RE = re.compile(
    r'^\[sub_resource type="CylinderShape3D" id="([^"]+)"\]'
)
SHAPE_REF_RE = re.compile(r'^shape = SubResource\("([^"]+)"\)')


def parse_floats(blob: str) -> list[float]:
    return [float(x.strip()) for x in blob.split(",") if x.strip()]


def cpp_f(v: float) -> str:
    s = f"{v:.7g}"
    if s in ("0", "-0"):
        return "0.0f"
    if "." not in s and "e" not in s and "E" not in s:
        s += ".0"
    return s + "f"


def godot_xform_to_mat(vals: list[float]) -> list[list[float]]:
    # Godot Transform3D: x_axis.x, y_axis.x, z_axis.x, x_axis.y, y_axis.y,
    # z_axis.y, x_axis.z, y_axis.z, z_axis.z, origin.
    xx, yx, zx, xy, yy, zy, xz, yz, zz, ox, oy, oz = vals
    return [
        [xx, yx, zx, ox],
        [xy, yy, zy, oy],
        [xz, yz, zz, oz],
        [0.0, 0.0, 0.0, 1.0],
    ]


def mat_mul(a: list[list[float]], b: list[list[float]]) -> list[list[float]]:
    out = [[0.0] * 4 for _ in range(4)]
    for i in range(4):
        for j in range(4):
            out[i][j] = sum(a[i][k] * b[k][j] for k in range(4))
    return out


def mat_vec(m: list[list[float]], v: tuple[float, float, float, float]):
    x = m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2] + m[0][3] * v[3]
    y = m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2] + m[1][3] * v[3]
    z = m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2] + m[2][3] * v[3]
    return (x, y, z)


def identity() -> list[list[float]]:
    return [
        [1.0, 0.0, 0.0, 0.0],
        [0.0, 1.0, 0.0, 0.0],
        [0.0, 0.0, 1.0, 0.0],
        [0.0, 0.0, 0.0, 1.0],
    ]


def yup_to_zup(p: tuple[float, float, float]) -> tuple[float, float, float]:
    # Match basisGltfToEngine3: (x, y, z)_godot -> (x, -z, y)_engine.
    return (p[0], -p[2], p[1])


class Node:
    def __init__(self, name: str, ntype: str, parent_path: str | None):
        self.name = name
        self.ntype = ntype
        self.parent_path = parent_path
        self.local = identity()
        self.world = identity()
        self.path = name if parent_path in (None, ".") else f"{parent_path}/{name}"
        self.energy = 1.0
        self.color = (1.0, 1.0, 1.0)
        self.negative = False
        self.range = 10.0
        self.angle = 45.0
        self.shadow = False
        self.invert = False
        self.fade_time = 5.0
        self.dim_factor = 0.0
        self.shape_id: str | None = None
        self.props: dict[str, str] = {}


def main() -> None:
    text = TSCN.read_text(encoding="utf-8")
    lines = text.splitlines()

    cylinders: dict[str, tuple[float, float]] = {}
    current_cyl: str | None = None
    cyl_h, cyl_r = 2.0, 0.5

    nodes: list[Node] = []
    current: Node | None = None

    for line in lines:
        m = SUB_CYL_RE.match(line)
        if m:
            if current_cyl:
                cylinders[current_cyl] = (cyl_h, cyl_r)
            current_cyl = m.group(1)
            cyl_h, cyl_r = 2.0, 0.5
            current = None
            continue
        if current_cyl:
            if line.startswith("height = "):
                cyl_h = float(line.split("=", 1)[1].strip())
                continue
            if line.startswith("radius = "):
                cyl_r = float(line.split("=", 1)[1].strip())
                continue
            if line.startswith("[") and not line.startswith("[sub_resource"):
                cylinders[current_cyl] = (cyl_h, cyl_r)
                current_cyl = None

        m = NODE_RE.match(line) or NODE_ROOT_RE.match(line)
        if m:
            if current_cyl:
                cylinders[current_cyl] = (cyl_h, cyl_r)
                current_cyl = None
            name = m.group(1)
            ntype = m.group(2)
            parent = m.group(3) if m.lastindex >= 3 and NODE_RE.match(line) else None
            if parent == ".":
                parent = "World"
            current = Node(name, ntype, parent)
            nodes.append(current)
            continue
        if current is None:
            continue
        if line.startswith("["):
            current = None
            continue
        xm = XFORM_RE.match(line)
        if xm:
            current.local = godot_xform_to_mat(parse_floats(xm.group(1)))
            continue
        cm = COLOR_RE.match(line)
        if cm:
            rgba = parse_floats(cm.group(1))
            current.color = (rgba[0], rgba[1], rgba[2])
            continue
        if line.startswith("light_energy = "):
            current.energy = float(line.split("=", 1)[1].strip())
            continue
        if line.startswith("light_negative = true"):
            current.negative = True
            continue
        if line.startswith("shadow_enabled = true"):
            current.shadow = True
            continue
        if line.startswith("spot_range = "):
            current.range = float(line.split("=", 1)[1].strip())
            continue
        if line.startswith("spot_angle = "):
            current.angle = float(line.split("=", 1)[1].strip())
            continue
        if line.startswith("INVERT = true"):
            current.invert = True
            continue
        if line.startswith("FADE_TIME = "):
            current.fade_time = float(line.split("=", 1)[1].strip())
            continue
        if line.startswith("DIMMING_TARGET_FACTOR = "):
            current.dim_factor = float(line.split("=", 1)[1].strip())
            continue
        sm = SHAPE_REF_RE.match(line)
        if sm:
            current.shape_id = sm.group(1)
            continue

    if current_cyl:
        cylinders[current_cyl] = (cyl_h, cyl_r)

    by_path = {n.path: n for n in nodes}

    def world_of(n: Node) -> list[list[float]]:
        if n.parent_path is None:
            return n.local
        parent = by_path.get(n.parent_path)
        if parent is None:
            # parent="WorldEnvironment/..." — World is root
            if n.parent_path.startswith("World/"):
                parent = by_path.get(n.parent_path)
            # tscn parent is relative to scene root World
            alt = "World/" + n.parent_path
            parent = by_path.get(alt) or by_path.get(n.parent_path)
        if parent is None:
            return n.local
        return mat_mul(world_of(parent), n.local)

    # Fix paths: nodes with parent P have path P/name, but root World path is World
    # NODE parent in tscn is relative to scene root, not including World except "."
    # Rebuild paths: parent="." -> World; parent="WorldEnvironment" -> World/WorldEnvironment
    rebuilt: dict[str, Node] = {}
    for n in nodes:
        if n.parent_path is None:
            n.path = n.name
        else:
            n.path = f"{n.parent_path}/{n.name}" if n.parent_path != "World" else f"World/{n.name}"
        rebuilt[n.path] = n
        # also index without World prefix
        if n.path.startswith("World/"):
            rebuilt[n.path[len("World/") :]] = n
        rebuilt[n.name] = n  # last wins; unique-enough for lights

    def resolve_parent(n: Node) -> Node | None:
        if n.parent_path is None:
            return None
        return rebuilt.get(n.parent_path)

    def world_mat(n: Node, stack=None) -> list[list[float]]:
        parent = resolve_parent(n)
        if parent is None:
            return n.local
        return mat_mul(world_mat(parent), n.local)

    dirs: list[Node] = [n for n in nodes if n.ntype == "DirectionalLight3D"]
    spots: list[Node] = [n for n in nodes if n.ntype == "SpotLight3D"]
    areas: list[Node] = [
        n
        for n in nodes
        if n.ntype == "Area3D" and n.name.startswith("LightArea")
    ]

    print(f"directional={len(dirs)} spots={len(spots)} areas={len(areas)}")

    def emit_dir(n: Node) -> str:
        w = world_mat(n)
        origin = mat_vec(w, (0, 0, 0, 1))
        emit = mat_vec(w, (0, 0, -1, 0))  # Godot light -Z
        pe = yup_to_zup(origin)
        de = yup_to_zup(emit)
        ln = math.sqrt(de[0] ** 2 + de[1] ** 2 + de[2] ** 2) or 1.0
        de = (de[0] / ln, de[1] / ln, de[2] / ln)
        contrib = "illuminateAndShadows" if n.shadow else "illuminateOnly"
        parent_area = n.parent_path.split("/")[-1] if n.parent_path else ""
        return (
            f'  {{"{n.name}", "{parent_area}", '
            f"{{{cpp_f(pe[0])}, {cpp_f(pe[1])}, {cpp_f(pe[2])}}}, "
            f"{{{cpp_f(de[0])}, {cpp_f(de[1])}, {cpp_f(de[2])}}}, "
            f"{{{cpp_f(n.color[0])}, {cpp_f(n.color[1])}, {cpp_f(n.color[2])}}}, "
            f"{cpp_f(n.energy)}, {int(n.shadow)}, "
            f"{int(contrib == 'illuminateAndShadows')}}}"
        )

    def emit_spot(n: Node) -> str:
        w = world_mat(n)
        origin = mat_vec(w, (0, 0, 0, 1))
        emit = mat_vec(w, (0, 0, -1, 0))
        pe = yup_to_zup(origin)
        de = yup_to_zup(emit)
        ln = math.sqrt(de[0] ** 2 + de[1] ** 2 + de[2] ** 2) or 1.0
        de = (de[0] / ln, de[1] / ln, de[2] / ln)
        parent_area = n.parent_path.split("/")[-1] if n.parent_path else ""
        return (
            f'  {{"{n.name}", "{parent_area}", '
            f"{{{cpp_f(pe[0])}, {cpp_f(pe[1])}, {cpp_f(pe[2])}}}, "
            f"{{{cpp_f(de[0])}, {cpp_f(de[1])}, {cpp_f(de[2])}}}, "
            f"{{{cpp_f(n.color[0])}, {cpp_f(n.color[1])}, {cpp_f(n.color[2])}}}, "
            f"{cpp_f(n.energy)}, {cpp_f(n.range)}, {cpp_f(n.angle)}, "
            f"{int(n.negative)}}}"
        )

    # volumes: CollisionShape3D under each LightArea
    volume_rows = []
    for n in nodes:
        if n.ntype != "CollisionShape3D" or not n.shape_id:
            continue
        if not n.parent_path or "LightArea" not in n.parent_path:
            continue
        area_name = n.parent_path.split("/")[-1]
        h, r = cylinders.get(n.shape_id, (2.0, 0.5))
        w = world_mat(n)
        origin = mat_vec(w, (0, 0, 0, 1))
        pe = yup_to_zup(origin)
        # Godot cylinder Y-up: height along Y. Engine Z-up: height along Z.
        volume_rows.append(
            f'  {{"{area_name}", {{{cpp_f(pe[0])}, {cpp_f(pe[1])}, {cpp_f(pe[2])}}}, '
            f"{cpp_f(r)}, {cpp_f(h * 0.5)}}}"
        )

    area_rows = []
    for n in areas:
        area_rows.append(
            f'  {{"{n.name}", {int(n.invert)}, {cpp_f(n.fade_time)}, '
            f"{cpp_f(n.dim_factor)}}}"
        )

    hdr = """#pragma once

#include <cstdint>

#include "runtime/core/math/math_types.h"

namespace Blunder {

struct DogWalkAuthoredDirectional {
  const char* name;
  const char* parent_area;
  Vec3 position;
  Vec3 emit;
  Vec3 color;
  float energy;
  int shadows;
  int illuminate_and_shadows;
};

struct DogWalkAuthoredSpot {
  const char* name;
  const char* parent_area;
  Vec3 position;
  Vec3 emit;
  Vec3 color;
  float energy;
  float range;
  float outer_cone_degrees;
  int negative;
};

struct DogWalkAuthoredLightArea {
  const char* name;
  int invert;
  float fade_time;
  float dimming_target_factor;
};

struct DogWalkAuthoredAreaVolume {
  const char* area_name;
  Vec3 center;
  float radius;
  float half_height;
};

extern const DogWalkAuthoredDirectional k_dogwalk_directionals[];
extern const uint32_t k_dogwalk_directional_count;
extern const DogWalkAuthoredSpot k_dogwalk_spots[];
extern const uint32_t k_dogwalk_spot_count;
extern const DogWalkAuthoredLightArea k_dogwalk_light_areas[];
extern const uint32_t k_dogwalk_light_area_count;
extern const DogWalkAuthoredAreaVolume k_dogwalk_area_volumes[];
extern const uint32_t k_dogwalk_area_volume_count;

}  // namespace Blunder
"""

    cc = []
    cc.append('#include "runtime/function/scene/dogwalk_world_look_data.h"\n')
    cc.append("namespace Blunder {\n")
    cc.append("const DogWalkAuthoredDirectional k_dogwalk_directionals[] = {")
    cc.append(",\n".join(emit_dir(n) for n in dirs))
    cc.append("};")
    cc.append(
        f"const uint32_t k_dogwalk_directional_count = {len(dirs)};\n"
    )
    cc.append("const DogWalkAuthoredSpot k_dogwalk_spots[] = {")
    cc.append(",\n".join(emit_spot(n) for n in spots))
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_spot_count = {len(spots)};\n")
    cc.append("const DogWalkAuthoredLightArea k_dogwalk_light_areas[] = {")
    cc.append(",\n".join(area_rows))
    cc.append("};")
    cc.append(
        f"const uint32_t k_dogwalk_light_area_count = {len(areas)};\n"
    )
    cc.append("const DogWalkAuthoredAreaVolume k_dogwalk_area_volumes[] = {")
    cc.append(",\n".join(volume_rows))
    cc.append("};")
    cc.append(
        f"const uint32_t k_dogwalk_area_volume_count = {len(volume_rows)};\n"
    )
    cc.append("}  // namespace Blunder\n")

    OUT_H.write_text(hdr, encoding="utf-8")
    OUT_CC.write_text("\n".join(cc), encoding="utf-8")
    print(f"wrote {OUT_H}")
    print(f"wrote {OUT_CC} volumes={len(volume_rows)}")


if __name__ == "__main__":
    main()
