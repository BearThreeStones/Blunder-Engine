#!/usr/bin/env python3
"""Parse Godot world.tscn birds/koi/items/cameras into C++ tables."""

from __future__ import annotations

import math
import re
from pathlib import Path

WORLD = Path(r"E:\Godot Projects\dogwalk-repo\pro\game\source\levels\world.tscn")
CARP = Path(r"E:\Godot Projects\dogwalk-repo\pro\game\source\entities\carp.tscn")
OUT_H = Path(
    r"E:\Dev\Blunder-Engine\engine\src\runtime\function\scene\dogwalk_world_content_data.h"
)
OUT_CC = Path(
    r"E:\Dev\Blunder-Engine\engine\src\runtime\function\scene\dogwalk_world_content_data.cpp"
)

NODE_RE = re.compile(
    r'^\[node name="([^"]+)"(?: type="([^"]+)")? parent="([^"]+)"'
)
EXT_RE = re.compile(r'\[ext_resource .+ path="([^"]+)" id="([^"]+)"\]')
XFORM_RE = re.compile(r"^transform = Transform3D\((.+)\)")
INSTANCE_RE = re.compile(r'instance=ExtResource\("([^"]+)"\)')


def parse_floats(blob: str) -> list[float]:
    return [float(x.strip()) for x in blob.split(",") if x.strip()]


def cpp_f(v: float) -> str:
    s = f"{v:.7g}"
    if s in ("0", "-0"):
        return "0.0f"
    if "." not in s and "e" not in s and "E" not in s:
        s += ".0"
    return s + "f"


def mat_mul(a: list[list[float]], b: list[list[float]]) -> list[list[float]]:
    out = [[0.0] * 3 for _ in range(3)]
    for i in range(3):
        for j in range(3):
            out[i][j] = sum(a[i][k] * b[k][j] for k in range(3))
    return out


def yup_to_zup(p: tuple[float, float, float]) -> tuple[float, float, float]:
    return (p[0], -p[2], p[1])


C = [[1.0, 0.0, 0.0], [0.0, 0.0, -1.0], [0.0, 1.0, 0.0]]
CINV = [[1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [0.0, -1.0, 0.0]]


def godot_basis_to_engine(
    vals: list[float],
) -> tuple[tuple[float, float, float, float], tuple[float, float, float]]:
    xx, yx, zx, xy, yy, zy, xz, yz, zz = vals[:9]
    g = [[xx, yx, zx], [xy, yy, zy], [xz, yz, zz]]
    e = mat_mul(mat_mul(C, g), CINV)
    sx = math.sqrt(e[0][0] ** 2 + e[1][0] ** 2 + e[2][0] ** 2) or 1.0
    sy = math.sqrt(e[0][1] ** 2 + e[1][1] ** 2 + e[2][1] ** 2) or 1.0
    sz = math.sqrt(e[0][2] ** 2 + e[1][2] ** 2 + e[2][2] ** 2) or 1.0
    r = [
        [e[0][0] / sx, e[0][1] / sy, e[0][2] / sz],
        [e[1][0] / sx, e[1][1] / sy, e[1][2] / sz],
        [e[2][0] / sx, e[2][1] / sy, e[2][2] / sz],
    ]
    trace = r[0][0] + r[1][1] + r[2][2]
    if trace > 0.0:
        s = math.sqrt(trace + 1.0) * 2.0
        qw = 0.25 * s
        qx = (r[2][1] - r[1][2]) / s
        qy = (r[0][2] - r[2][0]) / s
        qz = (r[1][0] - r[0][1]) / s
    elif r[0][0] > r[1][1] and r[0][0] > r[2][2]:
        s = math.sqrt(1.0 + r[0][0] - r[1][1] - r[2][2]) * 2.0
        qw = (r[2][1] - r[1][2]) / s
        qx = 0.25 * s
        qy = (r[0][1] + r[1][0]) / s
        qz = (r[0][2] + r[2][0]) / s
    elif r[1][1] > r[2][2]:
        s = math.sqrt(1.0 + r[1][1] - r[0][0] - r[2][2]) * 2.0
        qw = (r[0][2] - r[2][0]) / s
        qx = (r[0][1] + r[1][0]) / s
        qy = 0.25 * s
        qz = (r[1][2] + r[2][1]) / s
    else:
        s = math.sqrt(1.0 + r[2][2] - r[0][0] - r[1][1]) * 2.0
        qw = (r[1][0] - r[0][1]) / s
        qx = (r[0][2] + r[2][0]) / s
        qy = (r[1][2] + r[2][1]) / s
        qz = 0.25 * s
    n = math.sqrt(qw * qw + qx * qx + qy * qy + qz * qz) or 1.0
    return (qx / n, qy / n, qz / n, qw / n), (sx, sy, sz)


def parse_nodes(text: str):
    ext = {}
    for m in EXT_RE.finditer(text):
        ext[m.group(2)] = m.group(1)
    nodes = []
    current = None
    for line in text.splitlines():
        m = NODE_RE.search(line)
        if m:
            current = {
                "name": m.group(1),
                "ntype": m.group(2) or "",
                "parent": m.group(3),
                "xform": [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0],
                "instance": "",
                "custom_rotation": False,
                "fov": 25.0,
                "far": 25.0,
            }
            im = INSTANCE_RE.search(line)
            if im:
                current["instance"] = ext.get(im.group(1), "")
            nodes.append(current)
            continue
        if current is None:
            continue
        if line.startswith("["):
            current = None
            continue
        xm = XFORM_RE.match(line.strip())
        if xm:
            current["xform"] = parse_floats(xm.group(1))
            continue
        if line.strip() == "custom_rotation = true":
            current["custom_rotation"] = True
            continue
        if line.startswith("fov = "):
            current["fov"] = float(line.split("=", 1)[1].strip())
            continue
        if line.startswith("far = "):
            current["far"] = float(line.split("=", 1)[1].strip())
    return nodes


def trs_from_node(node) -> tuple:
    vals = node["xform"]
    pos = yup_to_zup((vals[9], vals[10], vals[11]))
    quat, scale = godot_basis_to_engine(vals)
    return pos, quat, scale


def vec_cpp(v) -> str:
    return f"{{{cpp_f(v[0])}, {cpp_f(v[1])}, {cpp_f(v[2])}}}"


def quat_cpp(q) -> str:
    # Blunder Quat(w, x, y, z). Python tuple is (x, y, z, w).
    return f"Quat({cpp_f(q[3])}, {cpp_f(q[0])}, {cpp_f(q[1])}, {cpp_f(q[2])})"


def parse_carp_curve() -> list[tuple]:
    text = CARP.read_text(encoding="utf-8")
    m = re.search(r'"points": PackedVector3Array\((.+)\)', text)
    if not m:
        raise SystemExit("carp curve missing")
    nums = parse_floats(m.group(1))
    points = []
    for i in range(0, len(nums), 9):
        inn = yup_to_zup((nums[i], nums[i + 1], nums[i + 2]))
        out = yup_to_zup((nums[i + 3], nums[i + 4], nums[i + 5]))
        pos = yup_to_zup((nums[i + 6], nums[i + 7], nums[i + 8]))
        points.append((pos, inn, out))
    return points


def main() -> None:
    nodes = parse_nodes(WORLD.read_text(encoding="utf-8"))
    birds = []
    carps = []
    items = []
    cameras = []
    for node in nodes:
        parent = node["parent"]
        name = node["name"]
        inst = node["instance"]
        if parent == "birds":
            kind = 1
            if "bird_02" in inst:
                kind = 2
            elif "bird_03" in inst:
                kind = 3
            pos, quat, scale = trs_from_node(node)
            birds.append((name, kind, int(node["custom_rotation"]), pos, quat, scale))
        elif parent == "PondFish":
            pos, quat, scale = trs_from_node(node)
            carps.append((name, pos, quat, scale))
        elif parent == "Items" and name.startswith("PR-"):
            item_id = {
                "PR-branch": 11,
                "PR-tennis_ball": 12,
                "PR-shovel": 13,
                "PR-traffic_cone": 14,
            }.get(name)
            if item_id is None:
                continue
            pos, quat, scale = trs_from_node(node)
            items.append((name, item_id, pos, quat, scale))
        elif name in ("MenuCamera", "EndingCamera") and parent in (".", "World"):
            pos, quat, scale = trs_from_node(node)
            kind = 0 if name == "MenuCamera" else 1
            cameras.append((name, kind, node["fov"], node["far"], pos, quat))

    curve = parse_carp_curve()
    if len(birds) < 40:
        raise SystemExit(f"expected 40+ birds, got {len(birds)}")

    # Gate from SL-fence-props.gltf; snowman hub identity.
    gate_godot = [
        0.642788,
        0.0,
        -0.766045,
        0.0,
        1.0,
        0.0,
        0.766045,
        0.0,
        0.642788,
        40.461433,
        0.0,
        29.34391,
    ]
    gate_pos, gate_quat, gate_scale = trs_from_node({"xform": gate_godot})

    h_lines = [
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        '#include "runtime/core/math/math_types.h"',
        "",
        "namespace Blunder {",
        "",
        "struct DogWalkAuthoredXform {",
        "  Vec3 position;",
        "  Quat rotation;",
        "  Vec3 scale;",
        "};",
        "",
        "struct DogWalkAuthoredBird {",
        "  const char* name;",
        "  int type;",
        "  int custom_rotation;",
        "  DogWalkAuthoredXform xform;",
        "};",
        "",
        "struct DogWalkAuthoredCarp {",
        "  const char* name;",
        "  DogWalkAuthoredXform xform;",
        "};",
        "",
        "struct DogWalkAuthoredCollectible {",
        "  const char* name;",
        "  int item_id;",
        "  DogWalkAuthoredXform xform;",
        "};",
        "",
        "struct DogWalkAuthoredCameraShot {",
        "  const char* name;",
        "  int ending;",
        "  float fov_degrees;",
        "  float far_clip;",
        "  DogWalkAuthoredXform xform;",
        "};",
        "",
        "struct DogWalkAuthoredCurvePoint {",
        "  Vec3 position;",
        "  Vec3 in_handle;",
        "  Vec3 out_handle;",
        "};",
        "",
        "extern const DogWalkAuthoredBird k_dogwalk_birds[];",
        "extern const uint32_t k_dogwalk_bird_count;",
        "extern const DogWalkAuthoredCarp k_dogwalk_carps[];",
        "extern const uint32_t k_dogwalk_carp_count;",
        "extern const DogWalkAuthoredCollectible k_dogwalk_collectibles[];",
        "extern const uint32_t k_dogwalk_collectible_count;",
        "extern const DogWalkAuthoredCameraShot k_dogwalk_camera_shots[];",
        "extern const uint32_t k_dogwalk_camera_shot_count;",
        "extern const DogWalkAuthoredCurvePoint k_dogwalk_carp_curve[];",
        "extern const uint32_t k_dogwalk_carp_curve_count;",
        "extern const DogWalkAuthoredXform k_dogwalk_snowman_xform;",
        "extern const DogWalkAuthoredXform k_dogwalk_gate_xform;",
        "",
        "}  // namespace Blunder",
        "",
    ]
    OUT_H.write_text("\n".join(h_lines), encoding="utf-8")

    cc = [
        '#include "runtime/function/scene/dogwalk_world_content_data.h"',
        "",
        "namespace Blunder {",
        "",
        "const DogWalkAuthoredBird k_dogwalk_birds[] = {",
    ]
    for name, kind, custom, pos, quat, scale in birds:
        cc.append(
            "    {"
            f'"{name}", {kind}, {custom}, '
            f"{{{vec_cpp(pos)}, {quat_cpp(quat)}, {vec_cpp(scale)}}}"
            "},"
        )
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_bird_count = {len(birds)};")
    cc.append("")
    cc.append("const DogWalkAuthoredCarp k_dogwalk_carps[] = {")
    for name, pos, quat, scale in carps:
        cc.append(
            f'    {{"{name}", {{{vec_cpp(pos)}, {quat_cpp(quat)}, {vec_cpp(scale)}}}}},'
        )
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_carp_count = {len(carps)};")
    cc.append("")
    cc.append("const DogWalkAuthoredCollectible k_dogwalk_collectibles[] = {")
    for name, item_id, pos, quat, scale in items:
        cc.append(
            f'    {{"{name}", {item_id}, {{{vec_cpp(pos)}, {quat_cpp(quat)}, {vec_cpp(scale)}}}}},'
        )
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_collectible_count = {len(items)};")
    cc.append("")
    cc.append("const DogWalkAuthoredCameraShot k_dogwalk_camera_shots[] = {")
    for name, kind, fov, far, pos, quat in cameras:
        cc.append(
            "    {"
            f'"{name}", {kind}, {cpp_f(fov)}, {cpp_f(far)}, '
            f"{{{vec_cpp(pos)}, {quat_cpp(quat)}, {{1.0f, 1.0f, 1.0f}}}}"
            "},"
        )
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_camera_shot_count = {len(cameras)};")
    cc.append("")
    cc.append("const DogWalkAuthoredCurvePoint k_dogwalk_carp_curve[] = {")
    for pos, inn, out in curve:
        cc.append(f"    {{{vec_cpp(pos)}, {vec_cpp(inn)}, {vec_cpp(out)}}},")
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_carp_curve_count = {len(curve)};")
    cc.append("")
    cc.append(
        "const DogWalkAuthoredXform k_dogwalk_snowman_xform = "
        "{{0.0f, 0.0f, 0.0f}, Quat(1.0f, 0.0f, 0.0f, 0.0f), {1.0f, 1.0f, 1.0f}};"
    )
    cc.append(
        "const DogWalkAuthoredXform k_dogwalk_gate_xform = "
        f"{{{vec_cpp(gate_pos)}, {quat_cpp(gate_quat)}, {vec_cpp(gate_scale)}}};"
    )
    cc.append("")
    cc.append("}  // namespace Blunder")
    cc.append("")
    OUT_CC.write_text("\n".join(cc), encoding="utf-8")
    print(
        f"birds={len(birds)} carps={len(carps)} items={len(items)} "
        f"cams={len(cameras)} curve={len(curve)}"
    )


if __name__ == "__main__":
    main()
