#!/usr/bin/env python3
"""Check English/French UI selection and translated format arguments."""
from pathlib import Path
import json, os, re, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
ui=root/'source/src/ui'
source=(ui/'modern_ui.c').read_text()
start=source.index('typedef struct UiTranslation')
end=source.index('static void ui_translation_load(',start)
catalogue=source[start:end].replace('static char* ui_translation_data;\n','')
start=source.index('const char* modern_ui_translate(')
function=source[start:source.index('\n}',start)+2]
literal=r'"(?:[^"\\]|\\.)*"'
pair=re.compile(r'\b(?:tr|modern_ui_translate)\(\s*('+literal+r')\s*,\s*('+literal+r')\s*\)',re.S)
formats=re.compile(r'%(?:[-+ #0]*\d*(?:\.\d+)?(?:hh|ll|[hljztL])?[diuoxXfFeEgGaAcsp]|%)')
pairs=[]
for path in sorted(ui.glob('modern*')):
    if path.suffix not in ('.c','.inc'):continue
    for match in pair.finditer(path.read_text()):
        fr,en=map(json.loads,match.groups())
        assert en.strip(),(path,fr)
        assert formats.findall(fr)==formats.findall(en),(path,fr,en)
        pairs.append(match.groups())
assert pairs
code='''#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#define SDL_strcmp strcmp
#define SDL_strchr strchr
#define SDL_strncmp strncmp
#define SDL_bsearch bsearch
static const char* level;
static const char* modern_intgame_text(int id){(void)id;return level;}
'''+catalogue+'''
static void ui_translation_load(void) { ui_translation_loaded=true; }
'''+function+'\nint main(void){\n'
for fr,en in pairs:
    code+=f'level="Level";assert(!strcmp(modern_ui_translate({fr},{en}),{en}));\n'
    code+=f'level="Niveau";assert(!strcmp(modern_ui_translate({fr},{en}),{fr}));\n'
code+='level="Stufe";assert(!strcmp(modern_ui_translate("fr","en"),"en"));\n'
code+=r'''
assert(ui_translation_format_matches("Value: %d / %s", "Значение: %d / %s"));
assert(!ui_translation_format_matches("Value: %d", "Значение: %s"));
assert(!ui_translation_format_matches("Value: %d", "Значение: %n"));
assert(!ui_translation_format_matches("Value: %", "Значение: %n"));
assert(ui_translation_format_matches("Chance of targeting you: 30%", "Шанс стать его целью: 30%"));
ui_translations[0]=(UiTranslation){"Load game","Загрузить игру"};
ui_translation_count=1;
level="Level";assert(!strcmp(modern_ui_translate("Charger","Load game"),"Загрузить игру"));
level="Niveau";assert(!strcmp(modern_ui_translate("Annuler","Cancel"),"Annuler"));
'''
code+=f'puts("PASS: {len(pairs)} bilingual UI strings, format arguments and English fallback");\n}}\n'
with tempfile.TemporaryDirectory(prefix='arcanum-localization-') as directory:
    p=Path(directory);(p/'test.c').write_text(code)
    subprocess.run([os.environ.get('CC','cc'),'-std=c17','-Wall','-Wextra',str(p/'test.c'),'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)
