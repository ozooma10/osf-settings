"""Prepare local Starfield libraries and schema defaults for the Ruffle host."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import struct
import subprocess
import xml.etree.ElementTree as ET
import zlib

from preview_abc import adapt_callbacks
from keyboard_table import extract_keyboard_table


def export_rows(exporter, executable, output, schema_paths):
    output.mkdir(parents=True, exist_ok=True)
    table = output / "keyboard-table.utf16"
    extract_keyboard_table(executable, table)
    result = subprocess.run([str(exporter), str(table), *map(str, schema_paths)],
                            capture_output=True, encoding="utf-8", check=False)
    if result.returncode:
        raise ValueError(result.stderr.strip() or "Native preview row export failed")
    return json.loads(result.stdout)


def swf_tags(source):
    if source[:3] == b"CWS":
        body = zlib.decompress(source[8:])
    elif source[:3] == b"FWS":
        body = source[8:]
    else:
        raise ValueError("Expected a CWS or FWS movie")
    if len(body) + 8 != struct.unpack_from("<I", source, 4)[0]:
        raise ValueError("Invalid SWF length")
    offset = (5 + 4 * (body[0] >> 3) + 7) // 8 + 4
    prefix = body[:offset]
    tags = []
    while offset < len(body):
        record = struct.unpack_from("<H", body, offset)[0]
        offset += 2
        size, code = record & 63, record >> 6
        if size == 63:
            size = struct.unpack_from("<I", body, offset)[0]
            offset += 4
        data = body[offset:offset + size]
        if len(data) != size:
            raise ValueError("Truncated SWF tag")
        tags.append((code, data))
        offset += size
    return prefix, tags


def pack_swf(source, prefix, tags):
    body = bytearray(prefix)
    for code, data in tags:
        size = len(data)
        body += struct.pack("<H", code << 6 | min(size, 63))
        if size >= 63:
            body += struct.pack("<I", size)
        body += data
    return b"FWS" + source[3:4] + struct.pack("<I", len(body) + 8) + body


class InterfaceArchive:
    def __init__(self, path):
        self.path = path
        with path.open("rb") as stream:
            magic, version, kind, count, names = struct.unpack("<4sI4sIQ", stream.read(24))
            if magic != b"BTDX" or kind != b"GNRL" or version not in (1, 2):
                raise ValueError("Expected a version 1 or 2 GNRL BA2 archive")
            if version == 2:
                stream.read(8)
            records = [struct.unpack("<I4sIIQIII", stream.read(36)) for _ in range(count)]
            stream.seek(names)
            self.files = {}
            for record in records:
                length = struct.unpack("<H", stream.read(2))[0]
                name = stream.read(length).decode("utf-8").replace("\\", "/").lower()
                self.files[name] = record

    def read(self, name):
        record = self.files["interface/" + name.lower()]
        offset, packed, unpacked = record[4:7]
        with self.path.open("rb") as stream:
            stream.seek(offset)
            data = stream.read(packed or unpacked)
        if packed:
            data = zlib.decompress(data)
        if len(data) != unpacked:
            raise ValueError(f"Invalid asset length: {name}")
        return data


def _png_chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def _encode_png_rgb(width, height, rows):
    raw = bytearray()
    for row in rows:
        raw.append(0)
        raw.extend(row)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n"
            + _png_chunk(b"IHDR", ihdr)
            + _png_chunk(b"IDAT", zlib.compress(bytes(raw), 6))
            + _png_chunk(b"IEND", b""))


def _render_preview_scene(variant):
    # Generate crisp 16:9 lighting-comparison mockups for Ruffle preview/verification.
    width, height = 320, 180
    presets = {
        "rt-off":          ((14, 22, 30), (24, 34, 44), (18, 24, 32), (82, 110, 134), 0.15, (60, 88, 112)),
        "rt-on":           ((18, 28, 38), (44, 54, 60), (34, 38, 42), (255, 226, 168), 0.92, (226, 164, 96)),
        "rt-off-neon":     ((14, 14, 28), (22, 20, 42), (16, 16, 30), (96, 86, 150), 0.22, (74, 64, 128)),
        "rt-on-neon":      ((18, 16, 36), (38, 24, 62), (24, 20, 44), (92, 236, 255), 0.96, (214, 88, 228)),
        "gi-low":          ((12, 18, 24), (20, 28, 36), (16, 22, 28), (112, 146, 174), 0.22, (74, 108, 136)),
        "gi-medium":       ((20, 32, 42), (42, 56, 64), (30, 40, 48), (218, 198, 152), 0.58, (176, 142, 96)),
        "gi-maximum":      ((26, 40, 52), (68, 78, 76), (48, 52, 50), (255, 236, 186), 1.00, (242, 182, 108)),
        "gi-low-neon":     ((10, 14, 24), (18, 20, 38), (14, 16, 28), (88, 112, 168), 0.20, (62, 74, 128)),
        "gi-medium-neon":  ((16, 22, 38), (34, 30, 58), (22, 24, 44), (110, 206, 236), 0.60, (164, 92, 198)),
        "gi-maximum-neon": ((24, 26, 48), (54, 36, 78), (34, 30, 56), (132, 248, 255), 1.00, (240, 104, 238)),
        "static":          ((14, 28, 36), (34, 58, 70), (22, 36, 46), (222, 157, 101), 0.65, (113, 158, 181)),
    }
    if variant in presets:
        ceil_rgb, wall_rgb, floor_rgb, light_rgb, strength, bounce_rgb = presets[variant]
    else:
        digest = hashlib.sha256(variant.encode("utf-8")).digest()
        ceil_rgb = (14 + digest[0] % 18, 22 + digest[1] % 20, 30 + digest[2] % 24)
        wall_rgb = (28 + digest[3] % 36, 36 + digest[4] % 36, 44 + digest[5] % 36)
        floor_rgb = (20 + digest[6] % 24, 26 + digest[7] % 24, 34 + digest[8] % 24)
        light_rgb = (180 + digest[9] % 75, 160 + digest[10] % 85, 120 + digest[11] % 110)
        strength = 0.4 + (digest[12] / 255.0) * 0.55
        bounce_rgb = (120 + digest[13] % 120, 120 + digest[14] % 100, 100 + digest[15] % 120)

    def mix(a, b, t):
        t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
        return (
            int(a[0] + (b[0] - a[0]) * t),
            int(a[1] + (b[1] - a[1]) * t),
            int(a[2] + (b[2] - a[2]) * t),
        )

    rows = []
    horizon = 112
    for y in range(height):
        row = bytearray(width * 3)
        if y < 34:
            # Ceiling plane with subtle bounce from central skylight/window.
            t = (y / 34.0) * strength * 0.55
            base = mix(ceil_rgb, bounce_rgb, t)
            row[:] = bytes(base) * width
            # Recessed light fixture strip.
            if 10 <= y <= 18:
                strip = bytes(mix(base, light_rgb, 0.5 + 0.5 * strength))
                row[110 * 3:210 * 3] = strip * 100
        elif y < horizon:
            # Back wall + side walls + illuminated viewport window + bounced light falloff.
            vy = (y - 34) / float(horizon - 34)
            side = mix(wall_rgb, bounce_rgb, (0.15 + 0.45 * (1.0 - abs(vy - 0.45))) * strength)
            back = mix(wall_rgb, bounce_rgb, (0.25 + 0.55 * (1.0 - abs(vy - 0.4))) * strength)
            row[0:66 * 3] = bytes(side) * 66
            row[66 * 3:254 * 3] = bytes(back) * 188
            row[254 * 3:width * 3] = bytes(side) * (width - 254)
            # Wall framing pillars.
            pillar = bytes(mix(ceil_rgb, bounce_rgb, 0.2 * strength))
            row[64 * 3:70 * 3] = pillar * 6
            row[250 * 3:256 * 3] = pillar * 6
            # Central window / light emitter panel.
            if 48 <= y <= 94:
                glow_t = 0.35 + 0.65 * strength
                win_c = mix(wall_rgb, light_rgb, glow_t)
                row[104 * 3:216 * 3] = bytes(win_c) * 112
                # Mullion bars across the window.
                bar = bytes(mix(ceil_rgb, wall_rgb, 0.5))
                row[158 * 3:162 * 3] = bar * 4
                if 70 <= y <= 72:
                    row[104 * 3:216 * 3] = bar * 112
            # Left accent console / sphere silhouette casting bounce.
            if 64 <= y <= 108:
                console = bytes(mix((28, 42, 54), bounce_rgb, 0.5 * strength))
                row[26 * 3:54 * 3] = console * 28
                if 72 <= y <= 84:
                    row[32 * 3:48 * 3] = bytes(mix((48, 120, 148), light_rgb, 0.35 * strength)) * 16
        else:
            # Floor with ray-traced reflection corridor & specular band under window.
            fy = (y - horizon) / float(height - horizon)
            base = mix(floor_rgb, bounce_rgb, (1.0 - fy) * 0.45 * strength)
            row[:] = bytes(base) * width
            # Reflection cone widening toward viewer.
            half_w = int(52 + fy * 34)
            x0 = max(0, 160 - half_w)
            x1 = min(width, 160 + half_w)
            refl_t = (1.0 - fy * 0.55) * strength * 0.85
            refl = bytes(mix(base, light_rgb, refl_t))
            row[x0 * 3:x1 * 3] = refl * (x1 - x0)
            # Subtle floor tile grid seams.
            if (y - horizon) % 16 == 0:
                seam = bytes(mix(base, ceil_rgb, 0.6))
                row[:] = seam * width
        rows.append(row)
    return _encode_png_rgb(width, height, rows)


def _write_preview_fixtures(output, config, exported_rows):
    previews_dir = output / "previews"
    previews_dir.mkdir(parents=True, exist_ok=True)
    # Always prepare the standard Ruffle verification fixtures plus any schema-declared preview paths.
    paths = [
        ("textures/preview/rt-off.dds", "rt-off"),
        ("textures/preview/rt-on.dds", "rt-on"),
        ("textures/preview/rt-off-neon.dds", "rt-off-neon"),
        ("textures/preview/rt-on-neon.dds", "rt-on-neon"),
        ("textures/preview/gi-low.dds", "gi-low"),
        ("textures/preview/gi-medium.dds", "gi-medium"),
        ("textures/preview/gi-maximum.dds", "gi-maximum"),
        ("textures/preview/gi-low-neon.dds", "gi-low-neon"),
        ("textures/preview/gi-medium-neon.dds", "gi-medium-neon"),
        ("textures/preview/gi-maximum-neon.dds", "gi-maximum-neon"),
        ("interface/preview/static.dds", "static"),
    ]
    seen = {path.lower() for path, _ in paths}

    def collect(raw):
        if isinstance(raw, str) and raw:
            if raw.lower() not in seen:
                seen.add(raw.lower())
                paths.append((raw, PurePosixPath(raw.replace("\\", "/")).stem.lower()))
        elif isinstance(raw, dict):
            collect(raw.get("path"))
        elif isinstance(raw, list):
            for entry in raw:
                collect(entry)

    for fields in exported_rows:
        for key in ("preview", "previewFalse", "previewTrue"):
            collect(fields.get(key))
        for option in fields.get("options", []):
            collect(option.get("preview"))
    previews = ET.SubElement(config, "previews")
    used_files = set()
    for path, variant in paths:
        slug = "".join(c if c.isalnum() or c in "-_" else "_" for c in variant) or "preview"
        digest = hashlib.sha256(path.lower().encode("utf-8")).hexdigest()[:8]
        filename = f"{slug}-{digest}.png"
        used_files.add(filename)
        (previews_dir / filename).write_bytes(_render_preview_scene(variant))
        ET.SubElement(previews, "preview", path=path, url="previews/" + filename)
    for stale in previews_dir.glob("*.png"):
        if stale.name not in used_files:
            stale.unlink()


def prepare(archive_path, output, schema_paths, large, menu_path, exporter, executable, issues_path=None, themes_path=None):
    exported = export_rows(exporter, executable, output, schema_paths)
    archive = InterfaceArchive(archive_path)
    assets = output / "assets"
    assets.mkdir(parents=True, exist_ok=True)
    config = ET.Element("preview")
    libraries = ET.SubElement(config, "libraries")
    loaded = set()
    font_families = {}

    def text_font(data):
        offset = 2 + (5 + 4 * (data[2] >> 3) + 7) // 8
        flags = int.from_bytes(data[offset:offset + 2], "big")
        offset += 2 + (2 if flags & 0x0100 else 0)
        if flags & 0x0080:
            # Ruffle treats DefineEditText.FontClass as a family name.
            # Adapt authored fields without renaming the shared fonts.
            end = data.index(0, offset)
            family = font_families.get(data[offset:end])
            if family:
                data = data[:offset] + family + data[end:]
        return data

    def library(name):
        name = name.lower()
        if name in loaded:
            return
        if PurePosixPath(name).name != name or not name.endswith(".swf"):
            raise ValueError(f"Unexpected library path: {name}")
        loaded.add(name)
        source = archive.read(name)
        prefix, tags = swf_tags(source)
        font_names = {}
        if name == "fonts_en.swf":
            families = {struct.unpack_from("<H", data)[0]: data[5:5 + data[4]].rstrip(b"\0")
                        for code, data in tags if code == 75}
            for code, data in tags:
                if code == 76:
                    offset = 2
                    for _ in range(struct.unpack_from("<H", data)[0]):
                        symbol = struct.unpack_from("<H", data, offset)[0]
                        end = data.index(0, offset + 2)
                        font_names[symbol] = data[offset + 2:end]
                        font_families[font_names[symbol]] = families[symbol]
                        offset = end + 1
            fonts = ET.SubElement(config, "fonts")
            for alias in font_names.values():
                ET.SubElement(fonts, "font", name=alias.decode("ascii"))
        retained = []
        for code, data in tags:
            if code == 82:
                start = data.index(0, 4) + 1
                data = data[:start] + adapt_callbacks(data[start:])
            # Keep the real font names. Renaming them to exported class names
            # hides invalid TextFormat.font assignments in the production menu.
            if code == 37:
                data = text_font(data)
            if code in (57, 71):
                url, symbols = data.split(b"\0", 1)
                if code == 71:
                    symbols = symbols[2:]
                if symbols != b"\0\0":
                    raise ValueError(f"Symbol imports need explicit support: {name}")
                library(url.decode("ascii"))
                # Scaleform's zero-symbol imports are replaced by explicit Loader
                # calls, in dependency order, only in these generated preview copies.
            else:
                retained.append((code, data))
        (assets / name).write_bytes(pack_swf(source, prefix, retained))
        ET.SubElement(libraries, "library", url="assets/" + name)
        print("Prepared", name)

    library("SettingsPanel_LRG.swf" if large else "SettingsPanel.swf")
    source = menu_path.read_bytes()
    prefix, tags = swf_tags(source)
    tags = [(code, text_font(data) if code == 37 else data) for code, data in tags]
    (output / "menu.swf").write_bytes(pack_swf(source, prefix, tags))
    rows = ET.SubElement(config, "rows")
    def attribute(value):
        return str(value).lower() if isinstance(value, bool) else str(value)

    rules = ("visibleWhen", "enabledWhen", "groupVisibleWhen")
    for fields in exported["rows"]:
        row = ET.SubElement(rows, "row", **{key: attribute(value) for key, value in fields.items()
                                            if key != "options" and key not in rules})
        for option in fields.get("options", []):
            ET.SubElement(row, "option", **option)
        for rule in rules:
            for cond in fields.get(rule, []):
                when = ET.SubElement(row, rule, **{key: attribute(value) for key, value in cond.items() if key != "values"})
                for val in cond["values"]:
                    kind = "bool" if isinstance(val, bool) else "number" if isinstance(val, (int, float)) else "string"
                    ET.SubElement(when, "value", type=kind).text = attribute(val)
    _write_preview_fixtures(output, config, exported["rows"])
    issues = ET.SubElement(config, "issues")
    if issues_path:
        titles = exported["titles"]
        reports = json.loads(issues_path.read_text(encoding="utf-8"))
        for report in sorted(reports, key=lambda report: report["severity"] != "ERROR"):
            issue = ET.SubElement(issues, "issue", mod=report["modId"], id=report["id"],
                                  modTitle=titles.get(report["modId"], report["modId"]), severity=report["severity"],
                                  nexusModId=str(report.get("nexusModId", 0)),
                                  installedVersion=report.get("installedVersion", ""),
                                  requiredVersion=report.get("requiredVersion", ""))
            for field in ("title", "reason", "impact", "nextSteps", "note"):
                ET.SubElement(issue, field).text = report.get(field, "")
            for name in report.get("affectedMods", []):
                ET.SubElement(issue, "affected").text = name
    if themes_path:
        catalog = subprocess.check_output([exporter, "--themes", themes_path, output / "preview-player"], encoding="utf-8")
        themes = ET.SubElement(config, "themes")
        for pack in json.loads(catalog):
            theme = ET.SubElement(themes, "theme", id=pack["id"], name=pack["name"])
            for role, rgb in pack["colors"].items():
                if role == "badges":
                    for slot in rgb:
                        ET.SubElement(theme, "badge", rgb=str(slot))
                else:
                    ET.SubElement(theme, "color", role=role, rgb=str(rgb))
    ET.indent(config)
    ET.ElementTree(config).write(output / "preview.xml", encoding="utf-8", xml_declaration=True)



if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--large", action="store_true")
    parser.add_argument("--menu", type=Path, required=True)
    parser.add_argument("--issues", type=Path)
    parser.add_argument("--themes", type=Path)
    parser.add_argument("--exporter", type=Path, required=True)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("schemas", type=Path, nargs="+")
    args = parser.parse_args()
    prepare(args.archive, args.output, args.schemas, args.large, args.menu, args.exporter, args.executable, args.issues, args.themes)
