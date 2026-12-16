#!/usr/bin/env python3
"""Parse Godot DogWalk audio into C++ tables (3D sources, zones, music layers)."""

from __future__ import annotations

import math
import re
from pathlib import Path

GAME = Path(r"E:\Godot Projects\dogwalk-repo\pro\game")
WORLD = GAME / "source" / "levels" / "world.tscn"
OUT_H = Path(
    r"E:\Dev\Blunder-Engine\engine\src\runtime\function\audio\dogwalk_audio_data.h"
)
OUT_CC = Path(
    r"E:\Dev\Blunder-Engine\engine\src\runtime\function\audio\dogwalk_audio_data.cpp"
)

NODE_RE = re.compile(
    r'^\[node name="([^"]+)"(?: type="([^"]+)")? parent="([^"]+)"'
)
EXT_RE = re.compile(r'\[ext_resource .+ path="([^"]+)" id="([^"]+)"\]')
SUB_RE = re.compile(r'^\[sub_resource type="([^"]+)" id="([^"]+)"\]')
XFORM_RE = re.compile(r"^transform = Transform3D\((.+)\)")
INSTANCE_RE = re.compile(r'instance=ExtResource\("([^"]+)"\)')
RES_PATH_RE = re.compile(r'^res://(.+)$')


def parse_floats(blob: str) -> list[float]:
    return [float(x.strip()) for x in blob.split(",") if x.strip()]


def cpp_f(v: float) -> str:
    s = f"{v:.7g}"
    if s in ("0", "-0"):
        return "0.0f"
    if "." not in s and "e" not in s and "E" not in s:
        s += ".0"
    return s + "f"


def cpp_str(s: str) -> str:
    return '"' + s.replace("\\", "/").replace('"', '\\"') + '"'


def yup_to_zup(p: tuple[float, float, float]) -> tuple[float, float, float]:
    return (p[0], -p[2], p[1])


def mul_xform(a: list[float], b: list[float]) -> list[float]:
    """Godot Transform3D as 12 floats (basis 9 + origin 3), column-major like tscn."""
    ax, ay, az = a[0:3], a[3:6], a[6:9]
    bx, by, bz = b[0:3], b[3:6], b[6:9]
    ao, bo = a[9:12], b[9:12]

    def mix(col: list[float]) -> list[float]:
        return [
            ax[0] * col[0] + ay[0] * col[1] + az[0] * col[2],
            ax[1] * col[0] + ay[1] * col[1] + az[1] * col[2],
            ax[2] * col[0] + ay[2] * col[1] + az[2] * col[2],
        ]

    ox, oy, oz = mix(bx), mix(by), mix(bz)
    oo = mix(bo)
    oo = [oo[i] + ao[i] for i in range(3)]
    return ox + oy + oz + oo


IDENTITY = [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0]


def xform_origin(x: list[float]) -> tuple[float, float, float]:
    return (x[9], x[10], x[11])


def xform_scale_xz(x: list[float]) -> float:
    sx = math.sqrt(x[0] ** 2 + x[1] ** 2 + x[2] ** 2) or 1.0
    sz = math.sqrt(x[6] ** 2 + x[7] ** 2 + x[8] ** 2) or 1.0
    return max(sx, sz)


def bus_from_name(name: str) -> int:
    n = name.strip("&\"")
    return {"Master": 0, "Music": 1, "Ambience": 2, "SFX": 3, "UI": 4}.get(n, 3)


def clip_key(path: str) -> str:
    p = path.replace("\\", "/")
    if p.startswith("res://"):
        p = p[6:]
    if p.startswith("assets/"):
        p = p[7:]
    return p


class ParsedScene:
    def __init__(self, path: Path):
        self.path = path
        self.text = path.read_text(encoding="utf-8")
        self.ext: dict[str, str] = {}
        for m in EXT_RE.finditer(self.text):
            self.ext[m.group(2)] = m.group(1)
        self.subs: dict[str, dict] = {}
        self.nodes: list[dict] = []
        self.by_path: dict[str, dict] = {}
        self._parse()

    def node_path(self, node: dict) -> str:
        parent = node["parent"]
        if parent in (".", ""):
            return node["name"]
        return parent + "/" + node["name"]

    def _parse(self) -> None:
        current = None
        mode = None
        for line in self.text.splitlines():
            sm = SUB_RE.match(line)
            if sm:
                current = {
                    "stype": sm.group(1),
                    "id": sm.group(2),
                    "props": {},
                    "streams": [],
                    "radius": 1.0,
                    "height": 2.0,
                    "config": {},
                }
                self.subs[sm.group(2)] = current
                mode = "sub"
                continue
            nm = NODE_RE.search(line)
            if nm:
                current = {
                    "name": nm.group(1),
                    "ntype": nm.group(2) or "",
                    "parent": nm.group(3),
                    "xform": IDENTITY[:],
                    "instance": "",
                    "props": {},
                    "stream_ext": "",
                    "stream_sub": "",
                }
                im = INSTANCE_RE.search(line)
                if im:
                    current["instance"] = self.ext.get(im.group(1), "")
                self.nodes.append(current)
                mode = "node"
                continue
            if line.startswith("[") and not line.startswith("[connection"):
                current = None
                mode = None
                continue
            if current is None:
                continue
            raw = line.strip()
            if not raw or raw.startswith("[") or raw.startswith(";"):
                continue
            xm = XFORM_RE.match(raw)
            if xm:
                current["xform"] = parse_floats(xm.group(1))
                continue
            if mode == "sub":
                if raw.startswith("radius = "):
                    current["radius"] = float(raw.split("=", 1)[1].strip())
                elif raw.startswith("height = "):
                    current["height"] = float(raw.split("=", 1)[1].strip())
                elif "stream_" in raw and "/stream = ExtResource(" in raw:
                    mid = re.search(r'ExtResource\("([^"]+)"\)', raw)
                    if mid:
                        current["streams"].append(self.ext.get(mid.group(1), ""))
                elif raw.startswith("configuration = Dictionary"):
                    pass
                else:
                    km = re.match(r"^(\d+):\s*(true|false)\s*,?\s*$", raw)
                    if km:
                        current["config"][int(km.group(1))] = km.group(2) == "true"
                continue
            if "=" not in raw:
                continue
            key, val = raw.split("=", 1)
            key, val = key.strip(), val.strip()
            current["props"][key] = val
            if key == "stream":
                em = re.search(r'ExtResource\("([^"]+)"\)', val)
                sm2 = re.search(r'SubResource\("([^"]+)"\)', val)
                if em:
                    current["stream_ext"] = self.ext.get(em.group(1), "")
                if sm2:
                    current["stream_sub"] = sm2.group(1)

        for node in self.nodes:
            self.by_path[self.node_path(node)] = node

    def world_xform(self, node: dict) -> list[float]:
        chain = []
        cur = node
        seen = set()
        while cur is not None:
            ident = id(cur)
            if ident in seen:
                break
            seen.add(ident)
            chain.append(cur["xform"])
            parent = cur["parent"]
            if parent in (".", ""):
                break
            cur = self.by_path.get(parent)
        acc = IDENTITY[:]
        for xf in reversed(chain):
            acc = mul_xform(acc, xf)
        return acc


def parse_tres_streams(path: Path) -> list[str]:
    if not path.exists():
        return []
    text = path.read_text(encoding="utf-8")
    ext = {m.group(2): m.group(1) for m in EXT_RE.finditer(text)}
    streams = []
    for line in text.splitlines():
        m = re.search(r'stream_\d+/stream = ExtResource\("([^"]+)"\)', line)
        if m:
            streams.append(ext.get(m.group(1), ""))
        m2 = re.search(r'path="(res://assets/[^"]+)"', line)
        if m2 and m2.group(1) not in streams:
            if m2.group(1).endswith((".ogg", ".wav")):
                streams.append(m2.group(1))
    return streams


def resolve_clips(scene: ParsedScene, node: dict, cache: dict) -> list[str]:
    clips: list[str] = []
    if node["stream_ext"]:
        p = node["stream_ext"]
        if p.endswith(".tres"):
            key = str(GAME / p.replace("res://", ""))
            if key not in cache:
                cache[key] = parse_tres_streams(GAME / p.replace("res://", ""))
            clips.extend(cache[key])
        else:
            clips.append(p)
    if node["stream_sub"]:
        sub = scene.subs.get(node["stream_sub"])
        if sub:
            clips.extend(sub["streams"])
    out = []
    seen = set()
    for c in clips:
        k = clip_key(c)
        if k and k not in seen and not k.endswith(".tres"):
            seen.add(k)
            out.append(k)
    return out


def load_music_mask(path: Path) -> tuple[int, int]:
    text = path.read_text(encoding="utf-8")
    bits = 0
    written = 0
    for m in re.finditer(r"^(\d+):\s*(true|false)", text, re.M):
        idx = int(m.group(1))
        written |= 1 << idx
        if m.group(2) == "true":
            bits |= 1 << idx
    return bits, written


def follow_from_file(path: Path) -> tuple[int, str]:
    s = str(path).replace("\\", "/").lower()
    if "chocomel" in s:
        return 1, "Chocomel"
    if "pinda" in s:
        return 2, "Pinda"
    if "leash" in s:
        return 3, "Leash"
    return 0, ""


def collect_player3d(scene: ParsedScene, follow: int, follow_name: str,
                     clip_cache: dict, extras: dict | None = None) -> list[dict]:
    rows = []
    extras = extras or {}
    for node in scene.nodes:
        if node["ntype"] != "AudioStreamPlayer3D":
            continue
        props = node["props"]
        xf = scene.world_xform(node)
        if "world_xform" in extras:
            xf = mul_xform(extras["world_xform"], node["xform"])
        pos = yup_to_zup(xform_origin(xf))
        volume_db = float(props.get("volume_db", "0"))
        pitch = float(props.get("pitch_scale", "1"))
        unit = float(props.get("unit_size", "10"))
        max_db = float(props.get("max_db", "3"))
        max_dist = float(props.get("max_distance", "0"))
        pan = float(props.get("panning_strength", "1"))
        bus = 3
        if "bus" in props:
            bus = bus_from_name(props["bus"].replace("&", "").strip('"'))
        autoplay = props.get("autoplay", "false") == "true"
        clips = resolve_clips(scene, node, clip_cache)
        name = extras.get("name_prefix", "") + node["name"]
        looping = autoplay or any("LOOP" in c.upper() for c in clips)
        random_pitch = 1.0
        if node["stream_sub"] and node["stream_sub"] in scene.subs:
            # Godot randomizer lives on the stream resource, not always inlined.
            pass
        if node["stream_ext"].endswith(".tres"):
            tres_path = GAME / node["stream_ext"].replace("res://", "")
            if tres_path.exists():
                t = tres_path.read_text(encoding="utf-8")
                m = re.search(r"random_pitch = ([0-9.]+)", t)
                if m:
                    random_pitch = float(m.group(1))
        is_foot = "footstep" in name.lower()
        rows.append(
            {
                "name": name,
                "follow": follow,
                "follow_name": extras.get("follow_name", follow_name),
                "pos": pos,
                "volume_db": volume_db,
                "pitch": pitch,
                "unit_size": unit,
                "max_db": max_db,
                "max_distance": max_dist,
                "panning": pan,
                "bus": bus,
                "autoplay": int(autoplay),
                "looping": int(looping),
                "footstep": int(is_foot),
                "random_pitch": random_pitch,
                "clips": clips,
            }
        )
    return rows


def parse_music_zones(world: ParsedScene) -> list[dict]:
    cylinders = {
        sid: sub["radius"]
        for sid, sub in world.subs.items()
        if sub["stype"] == "CylinderShape3D"
    }
    configs = {
        sid: sub["config"]
        for sid, sub in world.subs.items()
        if sub["stype"] == "Resource" and sub["config"]
    }
    zones = []
    for node in world.nodes:
        props = node["props"]
        if "music_zone_layer" not in props and "custom_sync_stream_configuration" not in props:
            if "MusicZone" not in node["parent"] and "MusicZone" not in node["name"]:
                continue
        layer = int(props.get("music_zone_layer", "-1"))
        npath = world.node_path(node)
        xf = world.world_xform(node)
        radius = 1.0
        shape_node = None
        for child in world.nodes:
            if child["parent"] == npath and "CollisionShape" in child["name"]:
                shape_node = child
                break
        if shape_node is None and node["ntype"] != "Area3D":
            area = None
            for child in world.nodes:
                if child["parent"] == npath and (
                    child["ntype"] == "Area3D" or "Area" in child["name"]
                ):
                    area = child
                    break
            if area is not None:
                node = area
                npath = world.node_path(area)
                xf = world.world_xform(area)
                layer = int(area["props"].get("music_zone_layer", str(layer)))
                props = area["props"]
                for child in world.nodes:
                    if child["parent"] == npath and "CollisionShape" in child["name"]:
                        shape_node = child
                        break
        if shape_node is not None:
            sx = world.world_xform(shape_node)
            radius *= xform_scale_xz(sx)
            shp = shape_node["props"].get("shape", "")
            sm = re.search(r'SubResource\("([^"]+)"\)', shp)
            if sm and sm.group(1) in cylinders:
                radius = cylinders[sm.group(1)] * xform_scale_xz(sx)
        else:
            radius *= xform_scale_xz(xf)
        if layer < 0:
            continue
        pos = yup_to_zup(xform_origin(xf))
        custom = 0
        custom_written = 0
        cfg_ref = props.get("custom_sync_stream_configuration", "")
        cm = re.search(r'SubResource\("([^"]+)"\)', cfg_ref)
        if cm and cm.group(1) in configs:
            for idx, on in configs[cm.group(1)].items():
                custom_written |= 1 << idx
                if on:
                    custom |= 1 << idx
        zones.append(
            {
                "name": npath.replace("/", "_"),
                "layer": layer,
                "pos": pos,
                "radius": max(radius, 1.0),
                "custom": custom,
                "custom_written": custom_written,
            }
        )
    return zones


def main() -> None:
    clip_cache: dict[str, list[str]] = {}
    sources: list[dict] = []

    world = ParsedScene(WORLD)
    sources.extend(collect_player3d(world, 0, "", clip_cache))

    for rel, follow, fname in (
        ("source/entities/player_entities/chocomel.tscn", 1, "Chocomel"),
        ("source/entities/player_entities/pinda.tscn", 2, "Pinda"),
        ("source/entities/player_entities/leash.tscn", 3, "Leash"),
    ):
        scene = ParsedScene(GAME / rel)
        sources.extend(collect_player3d(scene, follow, fname, clip_cache))

    bird_templates = {}
    for kind, rel in (
        (1, "assets/char/birds/bird_01.tscn"),
        (2, "assets/char/birds/bird_02.tscn"),
        (3, "assets/char/birds/bird_03.tscn"),
    ):
        bird_templates[kind] = ParsedScene(GAME / rel)

    for node in world.nodes:
        if node["parent"] != "birds":
            continue
        inst = node["instance"]
        kind = 1
        if "bird_02" in inst:
            kind = 2
        elif "bird_03" in inst:
            kind = 3
        tmpl = bird_templates[kind]
        wf = world.world_xform(node)
        sources.extend(
            collect_player3d(
                tmpl,
                4,
                node["name"],
                clip_cache,
                {"world_xform": wf, "name_prefix": node["name"] + "/", "follow_name": node["name"]},
            )
        )

    for rel in (
        "source/audio/sfx/world/bush_sfx_player.tscn",
        "source/audio/sfx/world/topple_sfx_player.tscn",
        "source/audio/sfx/world/untopple_sfx_player.tscn",
    ):
        scene = ParsedScene(GAME / rel)
        sources.extend(collect_player3d(scene, 0, "", clip_cache))

    # Dedup identical name+pos+clips
    uniq = []
    seen = set()
    for s in sources:
        key = (s["name"], round(s["pos"][0], 4), round(s["pos"][1], 4), round(s["pos"][2], 4))
        if key in seen:
            continue
        seen.add(key)
        if not s["clips"]:
            s["clips"] = ["sfx/world/LOOP-wind.ogg"]
        uniq.append(s)
    sources = uniq

    zones = parse_music_zones(world)

    music_dir = GAME / "source" / "audio" / "music"
    movement_masks = {}
    for name in (
        "IDLE",
        "WALK",
        "RUN",
        "SPRINT",
        "PULL",
        "REST",
        "MEDITATE",
        "HEAL",
    ):
        bits, written = load_music_mask(music_dir / f"music_setting_{name}.tres")
        movement_masks[name] = (bits, written)
    zone_masks = {}
    for name, file in (
        ("NONE", "NONE"),
        ("SNOWMAN", "SNOWMAN"),
        ("FOREST", "FOREST"),
        ("FOREST_HEART", "FOREST_HEART"),
        ("FENCE", "FENCE"),
        ("FENCE_HINT", "FENCE_HINT"),
        ("POND", "POND"),
        ("POND_HINT", "POND_HINT"),
    ):
        zone_masks[name] = load_music_mask(music_dir / f"music_setting_{file}.tres")

    layers = [
        "music/IDLE_WALK_RUN_SPRINT.ogg",
        "music/IDLE_WALK_RUN.ogg",
        "music/WALK.ogg",
        "music/WALK_RUN_SPRINT.ogg",
        "music/RUN_SPRINT.ogg",
        "music/SPRINT.ogg",
        "music/PULL.ogg",
        "music/REST_MEDITATE_HEAL.ogg",
        "music/MEDITATE_HEAL.ogg",
        "music/HEAL.ogg",
        "music/FOREST.ogg",
        "music/FENCE.ogg",
        "music/POND.ogg",
        "music/POND_EXTRA.ogg",
    ]

    clip_blobs = []
    clip_index = {}

    def intern_clips(clips: list[str]) -> tuple[int, int]:
        key = tuple(clips)
        if key in clip_index:
            return clip_index[key]
        start = len(clip_blobs)
        clip_blobs.extend(clips)
        clip_index[key] = (start, len(clips))
        return start, len(clips)

    h = []
    h.append("#pragma once")
    h.append("")
    h.append("#include <cstdint>")
    h.append("")
    h.append('#include "runtime/core/math/math_types.h"')
    h.append("")
    h.append("namespace Blunder {")
    h.append("")
    h.append("enum class DogWalkAudioFollow : uint8_t {")
    h.append("  World = 0,")
    h.append("  Chocomel = 1,")
    h.append("  Pinda = 2,")
    h.append("  Leash = 3,")
    h.append("  Named = 4,")
    h.append("};")
    h.append("")
    h.append("struct DogWalkAudioSource {")
    h.append("  const char* name;")
    h.append("  DogWalkAudioFollow follow;")
    h.append("  const char* follow_name;")
    h.append("  Vec3 position;")
    h.append("  float volume_db;")
    h.append("  float pitch;")
    h.append("  float unit_size;")
    h.append("  float max_db;")
    h.append("  float max_distance;")
    h.append("  float panning_strength;")
    h.append("  uint8_t bus;")
    h.append("  uint8_t autoplay;")
    h.append("  uint8_t looping;")
    h.append("  uint8_t footstep;")
    h.append("  float random_pitch;")
    h.append("  uint16_t clip_offset;")
    h.append("  uint16_t clip_count;")
    h.append("};")
    h.append("")
    h.append("struct DogWalkMusicZone {")
    h.append("  const char* name;")
    h.append("  uint8_t layer;")
    h.append("  Vec3 position;")
    h.append("  float radius;")
    h.append("  uint16_t custom_bits;")
    h.append("  uint16_t custom_written;")
    h.append("};")
    h.append("")
    h.append("extern const char* const k_dogwalk_audio_clips[];")
    h.append("extern const uint32_t k_dogwalk_audio_clip_count;")
    h.append("extern const DogWalkAudioSource k_dogwalk_audio_sources[];")
    h.append("extern const uint32_t k_dogwalk_audio_source_count;")
    h.append("extern const DogWalkMusicZone k_dogwalk_music_zones[];")
    h.append("extern const uint32_t k_dogwalk_music_zone_count;")
    h.append("extern const char* const k_dogwalk_music_layers[];")
    h.append("extern const uint32_t k_dogwalk_music_layer_count;")
    h.append("extern const char* k_dogwalk_intro_clip;")
    h.append("extern const char* k_dogwalk_outro_clip;")
    h.append("extern const uint16_t k_dogwalk_music_move_bits[8];")
    h.append("extern const uint16_t k_dogwalk_music_move_written[8];")
    h.append("extern const uint16_t k_dogwalk_music_zone_bits[8];")
    h.append("extern const uint16_t k_dogwalk_music_zone_written[8];")
    h.append("")
    h.append("}  // namespace Blunder")
    h.append("")
    OUT_H.write_text("\n".join(h), encoding="utf-8")

    cc = []
    cc.append('#include "runtime/function/audio/dogwalk_audio_data.h"')
    cc.append("")
    cc.append("namespace Blunder {")
    cc.append("")

    source_rows = []
    for s in sources:
        off, n = intern_clips(s["clips"])
        source_rows.append((s, off, n))

    cc.append("const char* const k_dogwalk_audio_clips[] = {")
    for c in clip_blobs:
        cc.append(f"    {cpp_str(c)},")
    if not clip_blobs:
        cc.append('    "",')
    cc.append("};")
    cc.append(
        f"const uint32_t k_dogwalk_audio_clip_count = {max(len(clip_blobs), 1)};"
    )
    cc.append("")
    cc.append("const DogWalkAudioSource k_dogwalk_audio_sources[] = {")
    for s, off, n in source_rows:
        p = s["pos"]
        cc.append(
            "    {"
            f"{cpp_str(s['name'])}, static_cast<DogWalkAudioFollow>({s['follow']}), "
            f"{cpp_str(s['follow_name'])}, "
            f"{{{cpp_f(p[0])}, {cpp_f(p[1])}, {cpp_f(p[2])}}}, "
            f"{cpp_f(s['volume_db'])}, {cpp_f(s['pitch'])}, {cpp_f(s['unit_size'])}, "
            f"{cpp_f(s['max_db'])}, {cpp_f(s['max_distance'])}, {cpp_f(s['panning'])}, "
            f"{s['bus']}, {s['autoplay']}, {s['looping']}, {s['footstep']}, "
            f"{cpp_f(s['random_pitch'])}, {off}, {n}"
            "},"
        )
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_audio_source_count = {len(source_rows)};")
    cc.append("")
    cc.append("const DogWalkMusicZone k_dogwalk_music_zones[] = {")
    for z in zones:
        p = z["pos"]
        cc.append(
            "    {"
            f"{cpp_str(z['name'])}, {z['layer']}, "
            f"{{{cpp_f(p[0])}, {cpp_f(p[1])}, {cpp_f(p[2])}}}, "
            f"{cpp_f(z['radius'])}, {z['custom']}, {z['custom_written']}"
            "},"
        )
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_music_zone_count = {len(zones)};")
    cc.append("")
    cc.append("const char* const k_dogwalk_music_layers[] = {")
    for layer in layers:
        cc.append(f"    {cpp_str(layer)},")
    cc.append("};")
    cc.append(f"const uint32_t k_dogwalk_music_layer_count = {len(layers)};")
    cc.append('const char* k_dogwalk_intro_clip = "music/INTRO.ogg";')
    cc.append('const char* k_dogwalk_outro_clip = "music/OUTRO.ogg";')
    cc.append("")
    move_order = ["IDLE", "WALK", "RUN", "SPRINT", "PULL", "REST", "MEDITATE", "HEAL"]
    cc.append("const uint16_t k_dogwalk_music_move_bits[8] = {" +
              ", ".join(str(movement_masks[n][0]) for n in move_order) + "};")
    cc.append("const uint16_t k_dogwalk_music_move_written[8] = {" +
              ", ".join(str(movement_masks[n][1]) for n in move_order) + "};")
    zone_order = ["NONE", "SNOWMAN", "FOREST", "FOREST_HEART", "FENCE", "FENCE_HINT", "POND", "POND_HINT"]
    cc.append("const uint16_t k_dogwalk_music_zone_bits[8] = {" +
              ", ".join(str(zone_masks[n][0]) for n in zone_order) + "};")
    cc.append("const uint16_t k_dogwalk_music_zone_written[8] = {" +
              ", ".join(str(zone_masks[n][1]) for n in zone_order) + "};")
    cc.append("")
    cc.append("}  // namespace Blunder")
    cc.append("")
    OUT_CC.write_text("\n".join(cc), encoding="utf-8")
    print(f"sources={len(source_rows)} zones={len(zones)} clips={len(clip_blobs)}")
    auto = sum(1 for s, _, _ in source_rows if s["autoplay"])
    feet = sum(1 for s, _, _ in source_rows if s["footstep"])
    print(f"autoplay={auto} footsteps={feet}")


if __name__ == "__main__":
    main()
