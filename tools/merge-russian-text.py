#!/usr/bin/env python3
"""Build a local text overlay from the player's matching EN and RU archives.

The original game, scripts, and mod archives are never modified.
"""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re

from map_archive import Archive

FIELDS = re.compile(rb"\{([^{}\r\n]*)\}")
FORMAT_TOKENS = re.compile(rb"%(?:[%]|[-+#0-9.*hlz]*[cdisufxXp])|@\w+")
MESSAGES = {
    "charedit", "description", "fate_ui", "follower_ui", "gameback", "gamelevelname",
    "intgame", "inven_ui", "logbk_ui", "mainmenu", "options_ui", "optionscombatmode",
    "optionsdifficulty", "optionsfloats", "optionsoffon", "optionswalk", "quotes",
    "reaction", "schematic_text", "skill", "skill_ui", "sleepui", "spell", "stat",
    "tech", "userlevelname", "worldmap",
}


def rows(data, count):
    for line in data.splitlines(keepends=True):
        content = line.split(b"//", 1)[0] if line.lstrip().startswith(b"//") else line
        fields = list(FIELDS.finditer(content))
        if (len(fields) != count or not fields[0].group(1).strip().isdigit()
                or line[:fields[0].start()].strip()
                or not re.fullmatch(rb"\s*(?://[^\r\n]*)?\s*", line[fields[-1].end():])):
            yield line, None
            continue
        if any(line[a.end():b.start()].strip() for a, b in zip(fields, fields[1:])):
            yield line, None
            continue
        yield line, fields


def index(data, count):
    records = {}
    duplicates = set()
    for _, fields in rows(data, count):
        if fields is None:
            continue
        values = [field.group(1).strip() for field in fields]
        key = int(values[0])
        if key in records:
            duplicates.add(key)
        records[key] = values
    return {key: values for key, values in records.items() if key not in duplicates}


def normalized(value):
    return b" ".join(value.split())


def human_columns(values, count):
    return (1, 2) if count == 7 and not values[3] else (1,)


def approved_translation(original, translated):
    return (original and translated and original != translated
            and not original.startswith(b"#") and not translated.startswith(b"#")
            and len(translated) < 999
            and FORMAT_TOKENS.findall(original) == FORMAT_TOKENS.findall(translated)
            and any("А" <= ch <= "я" or ch in "Ёё" for ch in translated.decode("cp1251", "replace")))


def replace_text(base, english, russian, count, totals):
    en, ru = index(english, count), index(russian, count)
    trusted = {}
    alternatives = defaultdict(set)
    for key in en.keys() & ru.keys():
        old, translated = en[key], ru[key]
        human = human_columns(old, count)
        control = set(range(1, count)) - set(human)
        if any(normalized(old[i]) != normalized(translated[i]) for i in control):
            continue
        for i in human:
            if approved_translation(old[i], translated[i]):
                role = (not old[3], i) if count == 7 else (False, i)
                normalized_source = normalized(old[i])
                trusted[(key, role, normalized_source)] = translated[i]
                alternatives[(role, normalized_source)].add(translated[i])

    output = []
    changes = 0
    for line, fields in rows(base, count):
        if fields is not None:
            current = [field.group(1).strip() for field in fields]
            key = int(current[0])
            for i in reversed(human_columns(current, count)):
                role = (not current[3], i) if count == 7 else (False, i)
                original = current[i]
                normalized_source = normalized(original)
                candidate = trusted.get((key, role, normalized_source))
                if candidate is None:
                    # An updated script can move an unchanged line to a new
                    # node. Reuse it only within this file, in the same role,
                    # when every paired occurrence agrees on its translation.
                    matches = alternatives.get((role, normalized_source), ())
                    if len(matches) == 1:
                        candidate = next(iter(matches))
                        totals["matched_by_text"] += 1
                if candidate is None or not approved_translation(original, candidate):
                    continue
                start, end = fields[i].span(1)
                line = line[:start] + candidate + line[end:]
                changes += 1
        output.append(line)
    totals["fields"] += changes
    return b"".join(output) if changes else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("english", type=Path)
    parser.add_argument("russian", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    game = args.game
    uap = game / "modern-ui/uap-en/active"
    # Order mirrors the base and optional repositories added by the engine.
    global_files = [
        game / name for name in ("arcanum1.dat", "arcanum2.dat", "arcanum3.dat", "Arcanum4.dat")
    ] + [uap / "global/arcanum5.dat", uap / "global/arcanumxraces.dat", uap / "hotfix/Arcanum8.dat"]
    module_files = [
        game / "modules/Arcanum.dat", game / "modules/Arcanum.PATCH0",
        uap / "modules/arcanum.patch1", uap / "modules/arcanum.patch9",
        uap / "hotfix/Arcanum.PATCH8",
    ]
    global_archives = [Archive(path) for path in global_files]
    module_archives = [Archive(path) for path in module_files]
    en, ru = Archive(args.english), Archive(args.russian)
    totals = Counter()
    for name in sorted(en.entries.keys() & ru.entries.keys()):
        path = Path(name)
        if path.parent == Path("dlg") and path.suffix == ".dlg":
            archives = global_archives + module_archives
            count, folder = 7, "module"
        elif path.parent == Path("mes") and path.suffix == ".mes" and path.stem in MESSAGES:
            archives = global_archives
            count, folder = 2, "global"
        else:
            continue
        current = next((archive for archive in reversed(archives) if name in archive.entries), None)
        if current is None:
            continue
        result = replace_text(current.read(name), en.read(name), ru.read(name), count, totals)
        if result is not None:
            target = args.output / folder / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(result)
            totals[folder] += 1
    print(dict(totals))


if __name__ == "__main__":
    main()
