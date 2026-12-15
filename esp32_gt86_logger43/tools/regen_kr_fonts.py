import re, subprocess, pathlib

TOOLS_DIR = pathlib.Path(__file__).resolve().parent
PROJ_DIR = TOOLS_DIR.parent

font = str(TOOLS_DIR / 'NotoSansKR-Regular.otf')
src_files = [
    PROJ_DIR / 'components' / 'gt86_display' / 'gt86_defi_ui_43.c',
    PROJ_DIR / 'main' / 'main.c',
    PROJ_DIR / 'components' / 'gt86_can' / 'gt86_dtc_db.c',
]

chars = {0xB0, 0xB7, 0x2022}
for fp in src_files:
    txt = pathlib.Path(fp).read_text(encoding='utf-8')
    for s in re.findall(r'"((?:\\.|[^"\\])*)"', txt):
        for ch in s:
            cp = ord(ch)
            if cp > 0x7E:
                chars.add(cp)

rng = '0x20-0x7E,' + ','.join(f'0x{cp:X}' for cp in sorted(chars))
print('TOTAL_EXTRA_GLYPHS=', len(chars))

inc_old = (
    '#ifdef LV_LVGL_H_INCLUDE_SIMPLE\n'
    '#include "lvgl.h"\n'
    '#else\n'
    '#include "lvgl/lvgl.h"\n'
    '#endif'
)
inc_new = (
    '#if defined(LV_LVGL_H_INCLUDE_SIMPLE) || defined(LV_CONF_INCLUDE_SIMPLE)\n'
    '#include "lvgl.h"\n'
    '#elif defined(__has_include)\n'
    '  #if __has_include("lvgl/lvgl.h")\n'
    '    #include "lvgl/lvgl.h"\n'
    '  #elif __has_include("lvgl.h")\n'
    '    #include "lvgl.h"\n'
    '  #else\n'
    '    #include <lvgl.h>\n'
    '  #endif\n'
    '#else\n'
    '#include "lvgl/lvgl.h"\n'
    '#endif'
)

for sz in (12, 14, 18, 20):
    out = str(PROJ_DIR / 'components' / 'gt86_display' / 'fonts' / f'lv_font_noto_kr_{sz}.c')
    cmd = f'npx --yes lv_font_conv --font "{font}" -r {rng} --size {sz} --bpp 4 --format lvgl --no-compress --lv-font-name lv_font_noto_kr_{sz} -o "{out}"'
    rc = subprocess.call(cmd, shell=True)
    if rc != 0:
        raise SystemExit(rc)
    p = pathlib.Path(out)
    txt = p.read_text(encoding='utf-8')
    txt = txt.replace(inc_old, inc_new, 1)
    txt = txt.replace('glyph_bitmap[]', f'glyph_bitmap_{sz}[]').replace('glyph_bitmap,', f'glyph_bitmap_{sz},')
    txt = txt.replace('glyph_dsc[]', f'glyph_dsc_{sz}[]').replace('glyph_dsc,', f'glyph_dsc_{sz},')
    txt = txt.replace('cmaps[]', f'cmaps_{sz}[]').replace('cmaps,', f'cmaps_{sz},')
    txt = txt.replace('font_dsc =', f'font_dsc_{sz} =').replace('&font_dsc', f'&font_dsc_{sz}')
    txt = txt.replace('unicode_list_0', f'unicode_list_{sz}_0')
    p.write_text(txt, encoding='utf-8')
    print(f'FONT_{sz}_OK')
