#!/usr/bin/env python3
"""MRV-735: exercise the no-pack UI and seed synthetic fixtures for later stages."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PACK = Path('modern-ui/language-packs/ru')


def fixtures(out):
    """Use a new empty directory only; never inspect a game or donor installation."""
    out.mkdir()

    def write(path, text, encoding):
        path = out / path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode(encoding))

    for locale, marker in [('en', 'Level'), ('fr', 'Niveau'), ('unknown', 'Probe')]:
        write(Path(locale) / 'mes/intgame.mes', f'{{7}}{{decoy}}\n{{0}}{{{marker}}}\n', 'ascii')
    # Deliberately use the same path/key in both trees but different CP1251 values.
    for scope, value in [('global', 'Глобус-Ё'), ('module', 'Модуль-ё')]:
        write(PACK / scope / 'mes/probe.mes', f'{{401}}{{{value}}}\n', 'cp1251')
    write(PACK / 'module/dlg/00401probe.dlg',
          '{401}{Probe NPC}{Probe alternate}{}{condA}{402}{actA}\n'
          '{402}{Probe PC}{1}{5}{condB}{401}{actB}\n', 'ascii')
    write(PACK / 'interface.tsv', '# synthetic\r\nProbe %d\tПроба ё %d\r\n', 'utf-8')


def definition(file, name):
    """Use the production bodies, as in test_mes_bounds.py and test_ui_localization.py."""
    src = (ROOT / 'source/src' / file).read_text()
    match = re.search(r'^(?:bool |const char\* )' + name + r'\([^\n]*\)\n(?:\{[^\n]*\}$|\{\n.*?^\})',
                      src, re.M | re.S)
    if not match:
        raise ValueError(f'Cannot extract {name} from {file}')
    return match.group()


def check(tmp):
    tree = tmp / 'inputs'
    fixtures(tree)
    functions = [('game/mes.c', 'parse_field'), ('game/mes.c', 'parse_entry'),
                 ('game/dialog.c', 'dialog_parse_field'), ('game/dialog.c', 'dialog_parse_entry'),
                 ('ui/intgame.c', 'modern_intgame_text'), ('ui/modern_ui.c', 'modern_ui_translate')]
    dialog = (ROOT / 'source/src/game/dialog.c').read_text()
    entry_type = re.search(r'^typedef struct DialogFileEntry \{.*?^\} DialogFileEntry;',
                           dialog, re.M | re.S).group()
    (tmp / 'engine.inc').write_text(entry_type + '\n' + '\n'.join(definition(*f) for f in functions))
    exe = tmp / 'probe'
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c17', '-Wall', '-Wextra', '-Werror',
                    '-I', str(tmp), '-I', str(ROOT / 'source/src'),
                    str(ROOT / 'tests/localization_baseline_probe.c'), '-o', str(exe)], check=True)
    for locale, chosen in [('en', 'EN'), ('fr', 'FR'), ('unknown', 'EN')]:
        subprocess.run([exe, 'ui', tree / locale / 'mes/intgame.mes', chosen], check=True)
    for scope, value in [('global', 'Глобус-Ё'), ('module', 'Модуль-ё')]:
        subprocess.run([exe, 'mes', tree / PACK / scope / 'mes/probe.mes', value.encode('cp1251')], check=True)
    subprocess.run([exe, 'dlg', tree / PACK / 'module/dlg/00401probe.dlg'], check=True)
    lines = (tree / PACK / 'interface.tsv').read_bytes().splitlines(keepends=True)
    assert lines and all(line.endswith(b'\r\n') for line in lines), 'synthetic TSV must use CRLF on every line'
    rows = [line[:-2].decode('utf-8') for line in lines]
    assert [r.split('\t') for r in rows if r and not r.startswith('#')] == [['Probe %d', 'Проба ё %d']]
    print('PASS: no-pack EN/FR/other; two scoped legacy MES files, NPC/PC DLG and UTF-8 TSV fixtures')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emit-fixtures', type=Path, metavar='NEW_DIRECTORY')
    args = parser.parse_args()
    if args.emit_fixtures:
        fixtures(args.emit_fixtures)
    else:
        with tempfile.TemporaryDirectory(prefix='arcanum-lang-baseline-') as directory:
            check(Path(directory))
