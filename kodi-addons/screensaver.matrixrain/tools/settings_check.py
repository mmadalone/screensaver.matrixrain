#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compares resources/settings.xml with the settings table in src/KodiConfigSource.cpp.

Every setting must exist on both sides with the same type, default and (integers) range, every label must have a
string in strings.po, and every string must be used. The Christmas themes' setting values (the Look/LookS/Full/FullS
rows of matrixrain_core/src/Theme.cpp) must name settings of settings.xml with a value of the right type, inside an
integer's range or among a list's options, and never a theme setting itself. Exit status 1 on any difference.
Standard library only.

    tools/settings_check.py [addon_dir]
"""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def table_rows(cpp: str):
    body = cpp[cpp.index("SettingTable::kSettings[] = {"):]
    body = body[: body.index("\n};")]
    rows = {}
    for m in re.finditer(r'\bI\("(\w+)",\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)', body):
        rows[m.group(1)] = ("integer", m.group(2), (int(m.group(3)), int(m.group(4))))
    for m in re.finditer(r'\bB\("(\w+)",\s*(true|false)', body):
        rows[m.group(1)] = ("boolean", m.group(2), None)
    for m in re.finditer(r'\bDir\("(\w+)",', body):
        rows[m.group(1)] = ("boolean", "true", None)
    for m in re.finditer(r'\bS\("(\w+)",\s*"([^"]*)"', body):
        rows[m.group(1)] = ("string", m.group(2), None)
    return rows


def xml_rows(root):
    rows = {}
    for s in root.iter("setting"):
        sid, kind = s.get("id"), s.get("type")
        default = (s.findtext("default") or "").strip()
        rng = None
        c = s.find("constraints")
        if kind == "integer" and c is not None and c.find("minimum") is not None:
            rng = (int(c.findtext("minimum")), int(c.findtext("maximum")))
        elif kind == "integer" and c is not None and c.find("options") is not None:
            values = [int(o.text) for o in c.iter("option")]
            rng = (min(values), max(values))
        rows[sid] = (kind, default, rng)
    return rows


def xml_options(root):
    """id -> the values a list setting offers (string or integer lists)."""
    out = {}
    for s in root.iter("setting"):
        opts = [(o.text or "").strip() for o in s.iter("option")]
        if opts:
            out[s.get("id")] = opts
    return out


def theme_rows(cpp: str):
    """(id, kind, value) of every override row of Theme.cpp; kind 'text' or 'number'."""
    rows = []
    for m in re.finditer(r'\b(?:Look|Full)(S?)\("(\w+)",\s*("[^"]*"|true|false|-?\d+)\)', cpp):
        text, sid, value = m.group(1) == "S", m.group(2), m.group(3)
        rows.append((sid, "text" if text else "number", value.strip('"') if text else value))
    return rows


def check_themes(theme_cpp: str, xml, options, table_cpp: str):
    errors = []
    theme_ids = set(re.findall(r'\b[IBS]\("(\w+)",[^\n]*\bT\)', table_cpp))
    rows = theme_rows(theme_cpp)
    if not rows:
        return ["Theme.cpp: no override rows found"]
    for sid, kind, value in rows:
        if sid not in xml:
            errors.append(f"theme value for {sid}: no such setting")
            continue
        if sid in theme_ids:
            errors.append(f"theme value for {sid}: a theme setting itself")
        xkind, _, rng = xml[sid]
        if xkind == "string":
            if kind != "text":
                errors.append(f"theme value for {sid}: text setting given {value}")
            elif sid in options and value not in options[sid]:
                errors.append(f"theme value for {sid}: {value} is not one of {options[sid]}")
        elif xkind == "boolean":
            if value not in ("true", "false"):
                errors.append(f"theme value for {sid}: switch given {value}")
        elif xkind == "integer":
            if kind != "number" or value in ("true", "false"):
                errors.append(f"theme value for {sid}: number setting given {value}")
            elif rng and not rng[0] <= int(value) <= rng[1]:
                errors.append(f"theme value for {sid}: {value} outside {rng}")
    return errors


def main() -> int:
    addon = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
    cpp = (addon / "src/KodiConfigSource.cpp").read_text(encoding="utf-8")
    root = ET.parse(addon / "resources/settings.xml").getroot()
    po = (addon / "resources/language/resource.language.en_gb/strings.po").read_text(encoding="utf-8")

    table, xml = table_rows(cpp), xml_rows(root)
    errors = []
    theme_cpp = addon.parent.parent / "matrixrain_core/src/Theme.cpp"
    errors += check_themes(theme_cpp.read_text(encoding="utf-8"), xml, xml_options(root), cpp)
    for sid in sorted(set(table) | set(xml)):
        if sid not in xml:
            errors.append(f"{sid}: in the code's table, not in settings.xml")
        elif sid not in table:
            errors.append(f"{sid}: in settings.xml, not in the code's table")
        elif table[sid] != xml[sid]:
            errors.append(f"{sid}: code {table[sid]} vs settings.xml {xml[sid]}")
    used = set(re.findall(r'(?:label|help)="(\d+)"', (addon / "resources/settings.xml").read_text(encoding="utf-8")))
    have = set(re.findall(r'msgctxt "#(\d+)"', po))
    errors += [f"label {n}: no string in strings.po" for n in sorted(used - have)]
    errors += [f"string {n}: not used by settings.xml" for n in sorted(have - used)]
    for e in errors:
        print("settings_check:", e)
    print(f"settings_check: {len(xml)} settings, {len(errors)} difference(s)")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
