#!/usr/bin/env python3
# Created by ktiays on 2026/9/25.
# Copyright (c) 2026 ktiays. All rights reserved.

"""Compile a resource manifest into a UiUi resource archive.

A manifest `<Name>.json` lists images (name, path, scale) and symbols (names). Image paths
resolve inside the sibling directory `<Name>/`; symbol files `<name>.json` resolve in the
directory `--symbols` names, or `<Name>/Symbols` without it. System symbol outlines are never
part of the source tree: the build collects them with script/resources/import_system_symbols.sh
or takes them from a directory the deployment provides. The archive format is read by
Source/Resources/Internal/ResourceArchive.cpp.

Usage:
    build_resources.py <manifest> [--symbols <directory>] [--weights <list>] [--referenced-by <path> ...] --output <archive>
    build_resources.py <manifest> [--symbols <directory>] [--weights <list>] [--referenced-by <path> ...] [--symbol <name>] --embed <source.cpp>
    build_resources.py <manifest> [--symbols <directory>] --list-inputs [--images-only]
"""

import argparse
import json
import math
import pathlib
import re
import struct
import sys

MAGIC = b"UIRS"
VERSION = 1
HEADER = struct.Struct("<4sHHIIII")
ENTRY = struct.Struct("<IIBBBBfII")
KIND_IMAGE = 1
KIND_VECTOR_GLYPH = 2
WEIGHTS = ["ultraLight", "thin", "light", "regular", "medium", "semibold", "bold", "heavy", "black"]
SCALES = ["small", "medium", "large"]
VERB_MOVE, VERB_LINE, VERB_QUAD, VERB_CUBIC, VERB_CLOSE = range(5)
TOKEN = re.compile(r"[MmLlHhVvCcSsQqTtZz]|[-+]?(?:\d*\.\d+|\d+\.?)(?:[eE][-+]?\d+)?|[\s,]+|.")


def fail(message):
    raise SystemExit(f"build_resources.py: {message}")


def finite(value, what):
    if not isinstance(value, (int, float)) or not math.isfinite(value):
        fail(f"{what} is not a finite number")
    return float(value)


def parse_path(data):
    """Parse SVG path data into absolute move/line/quad/cubic/close commands."""
    tokens = []
    for token in TOKEN.findall(data):
        if token.strip(" \t\r\n,") == "":
            continue
        if re.fullmatch(r"[MmLlHhVvCcSsQqTtZz]", token):
            tokens.append(token)
        else:
            try:
                tokens.append(float(token))
            except ValueError:
                fail(f"unsupported path data token {token!r}")
    verbs, points = [], []
    index, command = 0, None
    current, start = (0.0, 0.0), (0.0, 0.0)
    last_cubic, last_quad = None, None

    def numbers(count):
        nonlocal index
        values = tokens[index:index + count]
        if len(values) != count or any(isinstance(value, str) for value in values):
            fail("truncated path data")
        index += count
        return values

    while index < len(tokens):
        if isinstance(tokens[index], str):
            command = tokens[index]
            index += 1
        elif command is None or command in "Zz":
            fail("path data must start with a command")
        relative = command.islower()
        upper = command.upper()
        ox, oy = current if relative else (0.0, 0.0)
        if upper == "Z":
            verbs.append(VERB_CLOSE)
            current = start
            last_cubic = last_quad = None
            continue
        if upper == "M":
            x, y = numbers(2)
            current = start = (ox + x, oy + y)
            verbs.append(VERB_MOVE)
            points.append(current)
            command = "l" if relative else "L"
            last_cubic = last_quad = None
        elif upper in "LHV":
            if upper == "L":
                x, y = numbers(2)
                current = (ox + x, oy + y)
            elif upper == "H":
                (x,) = numbers(1)
                current = ((current[0] if relative else 0.0) + x, current[1])
            else:
                (y,) = numbers(1)
                current = (current[0], (current[1] if relative else 0.0) + y)
            verbs.append(VERB_LINE)
            points.append(current)
            last_cubic = last_quad = None
        elif upper in "CS":
            if upper == "C":
                x1, y1, x2, y2, x, y = numbers(6)
                first = (ox + x1, oy + y1)
            else:
                x2, y2, x, y = numbers(4)
                first = (2 * current[0] - last_cubic[0], 2 * current[1] - last_cubic[1]) if last_cubic else current
            second, current = (ox + x2, oy + y2), (ox + x, oy + y)
            verbs.append(VERB_CUBIC)
            points.extend([first, second, current])
            last_cubic, last_quad = second, None
        elif upper in "QT":
            if upper == "Q":
                x1, y1, x, y = numbers(4)
                control = (ox + x1, oy + y1)
            else:
                x, y = numbers(2)
                control = (2 * current[0] - last_quad[0], 2 * current[1] - last_quad[1]) if last_quad else current
            current = (ox + x, oy + y)
            verbs.append(VERB_QUAD)
            points.extend([control, current])
            last_quad, last_cubic = control, None
        else:
            fail(f"unsupported path command {command!r}")
    if not verbs or verbs[0] != VERB_MOVE:
        fail("path data must begin with a move")
    for x, y in points:
        if not (math.isfinite(x) and math.isfinite(y)):
            fail("path data contains a non-finite coordinate")
    return verbs, points


def glyph_payload(variant, where):
    content = [finite(value, f"{where} contentSize") for value in variant["contentSize"]]
    alignment = [finite(value, f"{where} alignmentRect") for value in variant["alignmentRect"]]
    if len(content) != 2 or len(alignment) != 4 or min(content) <= 0 or alignment[2] < 0 or alignment[3] < 0:
        fail(f"{where} has invalid metrics")
    baseline = finite(variant["baselineOffset"], f"{where} baselineOffset")
    layers = variant["layers"]
    if not layers:
        fail(f"{where} has no layers")
    payload = struct.pack("<7fI", *content, *alignment, baseline, len(layers))
    for layer in layers:
        operation = {"fill": 0, "clear": 1}.get(layer.get("operation"))
        fill_rule = {"nonZero": 0, "evenOdd": 1}.get(layer.get("fillRule"))
        if operation is None or fill_rule is None:
            fail(f"{where} has an invalid layer operation or fill rule")
        verbs, points = parse_path(layer["path"])
        payload += struct.pack("<BBHII", operation, fill_rule, 0, len(verbs), len(points))
        payload += bytes(verbs) + b"\0" * (-len(verbs) % 4)
        payload += struct.pack(f"<{2 * len(points)}f", *(value for point in points for value in point))
    return payload


def read_manifest(manifest_path, symbols_directory):
    manifest_path = manifest_path.resolve()
    manifest = json.loads(manifest_path.read_text())
    root = manifest_path.parent / manifest_path.stem
    symbols_root = symbols_directory.resolve() if symbols_directory else root / "Symbols"
    return manifest, root, symbols_root


def image_path(root, image):
    path = (root / image["path"]).resolve()
    if not image["name"] or not path.is_relative_to(root):
        fail(f"invalid image entry {image['name']!r}")
    return path


def symbol_path(symbols_root, name):
    path = (symbols_root / f"{name}.json").resolve()
    if not name or not path.is_relative_to(symbols_root):
        fail(f"invalid symbol name {name!r}")
    return path


def list_inputs(manifest_path, symbols_directory, images_only, allow_missing_images=False):
    """The files the archive is compiled from, without reading them."""
    manifest, root, symbols_root = read_manifest(manifest_path, symbols_directory)
    inputs = [image_path(root, image) for image in manifest.get("images", [])]
    if allow_missing_images:
        inputs = [path for path in inputs if path.is_file()]
    if not images_only:
        inputs += [symbol_path(symbols_root, name) for name in manifest.get("symbols", [])]
    return inputs


SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hpp", ".m", ".mm"}


def parse_weights(spec):
    if spec is None:
        return set(WEIGHTS)
    selected = {item.strip() for item in spec.split(",") if item.strip()}
    if not selected:
        fail("--weights lists no weights")
    unknown = sorted(selected - set(WEIGHTS))
    if unknown:
        fail(f"unknown weight {', '.join(repr(item) for item in unknown)}")
    return selected


def string_literals_in_source(text):
    """Extracts C/C++ double-quoted string literal contents while ignoring // and /* */ comments."""
    literals = set()
    index = 0
    length = len(text)
    while index < length:
        pair = text[index:index + 2]
        if pair == "//":
            index += 2
            while index < length and text[index] != "\n":
                index += 1
            continue
        if pair == "/*":
            end = text.find("*/", index + 2)
            index = length if end < 0 else end + 2
            continue
        ch = text[index]
        if ch == "'":
            index += 1
            while index < length and text[index] != "'":
                index += 2 if text[index] == "\\" else 1
            index += 1
            continue
        if ch == '"':
            index += 1
            chars = []
            while index < length and text[index] != '"':
                if text[index] == "\\" and index + 1 < length:
                    chars.append(text[index + 1])
                    index += 2
                else:
                    chars.append(text[index])
                    index += 1
            literals.add("".join(chars))
            index += 1
            continue
        index += 1
    return literals


def collect_referenced_literals(paths):
    if not paths:
        return None
    referenced = set()
    for raw in paths:
        root = pathlib.Path(raw)
        if not root.exists():
            fail(f"--referenced-by path does not exist: {root}")
        files = [root] if root.is_file() else [
            candidate for candidate in sorted(root.rglob("*"))
            if candidate.is_file() and candidate.suffix in SOURCE_SUFFIXES
        ]
        for source_file in files:
            referenced.update(string_literals_in_source(source_file.read_text(encoding="utf-8", errors="ignore")))
    return referenced


def load(
    manifest_path,
    symbols_directory,
    allowed_weights=None,
    referenced_symbols=None,
    allow_missing_images=False,
):
    if allowed_weights is None:
        allowed_weights = set(WEIGHTS)
    manifest, root, symbols_root = read_manifest(manifest_path, symbols_directory)
    entries, seen = [], set()
    for image in manifest.get("images", []):
        name, scale = image["name"], finite(image["scale"], f"image {image.get('name')!r} scale")
        path = image_path(root, image)
        if allow_missing_images and not path.is_file():
            continue
        if scale <= 0:
            fail(f"invalid image entry {name!r}")
        key = (name, KIND_IMAGE, 0, 0, scale)
        if key in seen:
            fail(f"duplicate image {name!r} at scale {scale}")
        seen.add(key)
        data = path.read_bytes()
        if not data:
            fail(f"empty image {path}")
        entries.append((key, data))
    for name in manifest.get("symbols", []):
        if referenced_symbols is not None and name not in referenced_symbols:
            continue
        path = symbol_path(symbols_root, name)
        if not path.is_file():
            fail(f"{path} is missing; collect the system symbols with "
                 "script/resources/import_system_symbols.sh")
        symbol = json.loads(path.read_text())
        if symbol.get("name") != name:
            fail(f"{path} does not describe {name!r}")
        for variant in symbol["variants"]:
            if variant.get("weight") not in WEIGHTS or variant.get("scale") not in SCALES:
                fail(f"{name} has an invalid weight or scale")
            if variant["weight"] not in allowed_weights:
                continue
            key = (name, KIND_VECTOR_GLYPH, WEIGHTS.index(variant["weight"]) + 1,
                   SCALES.index(variant["scale"]) + 1, 0.0)
            if key in seen:
                fail(f"duplicate variant {variant['weight']}/{variant['scale']} of {name!r}")
            seen.add(key)
            entries.append((key, glyph_payload(variant, f"{name} {variant['weight']}/{variant['scale']}")))
    if not entries and not allow_missing_images:
        fail("the manifest lists no resources")
    entries.sort(key=lambda entry: (entry[0][0].encode(), *entry[0][1:]))
    return entries


def archive(entries):
    strings = bytearray()
    names = {}
    for (name, *_), _ in entries:
        if name not in names:
            names[name] = len(strings)
            strings += name.encode()
    table_offset = HEADER.size
    strings_offset = table_offset + ENTRY.size * len(entries)
    data_offset = strings_offset + len(strings)
    data_offset += -data_offset % 8
    table, data = bytearray(), bytearray()
    for (name, kind, weight, size, scale), payload in entries:
        offset = data_offset + len(data)
        table += ENTRY.pack(names[name], len(name.encode()), kind, weight, size, 0, scale, offset, len(payload))
        data += payload + b"\0" * (-len(payload) % 8)
    header = HEADER.pack(MAGIC, VERSION, 0, len(entries), table_offset, strings_offset, len(strings))
    result = header + table + strings
    result += b"\0" * (data_offset - len(result))
    result += data
    if len(result) >= 1 << 32:
        fail("archive exceeds 4 GiB")
    return bytes(result)


def embedded_source(data, symbol="builtInResourceArchive"):
    if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", symbol):
        fail(f"invalid C++ identifier {symbol!r}")
    headers = (
        ['#include "Source/Resources/Internal/BuiltInResources.h"']
        if symbol == "builtInResourceArchive"
        else ["#include <cstdint>", "#include <span>"]
    )
    lines = [
        "//",
        "//  Generated by script/resources/build_resources.py. Do not edit.",
        "//",
        "",
        *headers,
        "",
        "namespace uiui::detail {",
        "namespace {",
        "alignas(8) const uint8_t archive[] = {",
    ]
    for start in range(0, len(data), 24):
        lines.append(",".join(str(value) for value in data[start:start + 24]) + ",")
    lines += [
        "};",
        "} // namespace",
        "",
        *([] if symbol == "builtInResourceArchive" else [f"std::span<const uint8_t> {symbol}();", ""]),
        f"std::span<const uint8_t> {symbol}() {{",
        "    return archive;",
        "}",
        "} // namespace uiui::detail",
        "",
    ]
    return "\n".join(lines)


def write_if_changed(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("manifest", type=pathlib.Path)
    parser.add_argument("--symbols", type=pathlib.Path, help="directory of the symbol files")
    parser.add_argument("--weights", help="comma-separated symbol weights to keep (default: all)")
    parser.add_argument(
        "--referenced-by",
        nargs="+",
        type=pathlib.Path,
        help="keep only symbols whose name appears as a string literal in these files or directories",
    )
    parser.add_argument(
        "--symbol",
        default="builtInResourceArchive",
        help="C++ accessor name in uiui::detail for --embed (default: builtInResourceArchive)",
    )
    parser.add_argument("--images-only", action="store_true", help="with --list-inputs, omit symbol files")
    parser.add_argument(
        "--allow-missing-images",
        action="store_true",
        help="omit manifest image files that are absent on disk instead of failing",
    )
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--output", type=pathlib.Path)
    group.add_argument("--embed", type=pathlib.Path)
    group.add_argument("--list-inputs", action="store_true")
    arguments = parser.parse_args()
    if arguments.list_inputs:
        inputs = list_inputs(
            arguments.manifest, arguments.symbols, arguments.images_only, arguments.allow_missing_images
        )
        sys.stdout.write(";".join(str(path) for path in inputs))
        return
    referenced = collect_referenced_literals(arguments.referenced_by)
    data = archive(
        load(
            arguments.manifest,
            arguments.symbols,
            parse_weights(arguments.weights),
            referenced,
            arguments.allow_missing_images,
        )
    )
    if arguments.output:
        write_if_changed(arguments.output, data)
    else:
        write_if_changed(arguments.embed, embedded_source(data, arguments.symbol).encode())


if __name__ == "__main__":
    main()
