/**
 * @file lv_conf.h
 * @brief LVGL v9.6.0 Configuration for GT86 Display Live Preview
 */

#if 1 /* Set it to "1" to enable content */

#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/* Color settings (v9.6 uses LV_COLOR_FORMAT_DEFAULT; v9.5 preview uses LV_COLOR_DEPTH) */
#ifndef LV_COLOR_FORMAT_DEFAULT
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
#endif
#ifndef LV_COLOR_DEPTH
#define LV_COLOR_DEPTH 16
#endif

/* Stdlib & Memory settings */
#ifndef LV_USE_STDLIB_MALLOC
#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#endif
#ifndef LV_USE_STDLIB_STRING
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#endif
#ifndef LV_USE_STDLIB_SPRINTF
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN
#endif

#ifndef LV_MEM_SIZE
#define LV_MEM_SIZE (128U * 1024U)
#endif
#ifndef LV_MEM_ADR
#define LV_MEM_ADR 0
#endif

/* HAL settings */
#ifndef LV_DEF_REFR_PERIOD
#define LV_DEF_REFR_PERIOD 16
#endif
#ifndef LV_DPI_DEF
#define LV_DPI_DEF 130
#endif

/* Feature configuration */
#ifndef LV_USE_FLOAT
#define LV_USE_FLOAT 0
#endif
#ifndef LV_USE_LOG
#define LV_USE_LOG 0
#endif

/* Montserrat fonts */
#ifndef LV_FONT_MONTSERRAT_12
#define LV_FONT_MONTSERRAT_12 1
#endif
#ifndef LV_FONT_MONTSERRAT_14
#define LV_FONT_MONTSERRAT_14 1
#endif
#ifndef LV_FONT_MONTSERRAT_16
#define LV_FONT_MONTSERRAT_16 1
#endif
#ifndef LV_FONT_MONTSERRAT_18
#define LV_FONT_MONTSERRAT_18 1
#endif
#ifndef LV_FONT_MONTSERRAT_20
#define LV_FONT_MONTSERRAT_20 1
#endif
#ifndef LV_FONT_MONTSERRAT_24
#define LV_FONT_MONTSERRAT_24 1
#endif
#ifndef LV_FONT_MONTSERRAT_28
#define LV_FONT_MONTSERRAT_28 1
#endif
#ifndef LV_FONT_MONTSERRAT_32
#define LV_FONT_MONTSERRAT_32 1
#endif
#ifndef LV_FONT_MONTSERRAT_48
#define LV_FONT_MONTSERRAT_48 1
#endif

#ifndef LV_FONT_DEFAULT
#define LV_FONT_DEFAULT &lv_font_montserrat_14
#endif

/* Core & Extra widgets */
#ifndef LV_USE_ARC
#define LV_USE_ARC 1
#endif
#ifndef LV_USE_BAR
#define LV_USE_BAR 1
#endif
#ifndef LV_USE_BUTTON
#define LV_USE_BUTTON 1
#endif
#ifndef LV_USE_BUTTONMATRIX
#define LV_USE_BUTTONMATRIX 1
#endif
#ifndef LV_USE_CANVAS
#define LV_USE_CANVAS 1
#endif
#ifndef LV_USE_CHECKBOX
#define LV_USE_CHECKBOX 1
#endif
#ifndef LV_USE_DROPDOWN
#define LV_USE_DROPDOWN 1
#endif
#ifndef LV_USE_IMAGE
#define LV_USE_IMAGE 1
#endif
#ifndef LV_USE_LABEL
#define LV_USE_LABEL 1
#endif
#ifndef LV_USE_LINE
#define LV_USE_LINE 1
#endif
#ifndef LV_USE_ROLLER
#define LV_USE_ROLLER 1
#endif
#ifndef LV_USE_SLIDER
#define LV_USE_SLIDER 1
#endif
#ifndef LV_USE_SWITCH
#define LV_USE_SWITCH 1
#endif
#ifndef LV_USE_TEXTAREA
#define LV_USE_TEXTAREA 1
#endif
#ifndef LV_USE_TABLE
#define LV_USE_TABLE 1
#endif
#ifndef LV_USE_ANIMIMG
#define LV_USE_ANIMIMG 1
#endif
#ifndef LV_USE_CHART
#define LV_USE_CHART 1
#endif
#ifndef LV_USE_SCALE
#define LV_USE_SCALE 1
#endif
#ifndef LV_USE_TILEVIEW
#define LV_USE_TILEVIEW 1
#endif

/* Layouts & Themes */
#ifndef LV_USE_FLEX
#define LV_USE_FLEX 1
#endif
#ifndef LV_USE_GRID
#define LV_USE_GRID 1
#endif
#ifndef LV_USE_THEME_DEFAULT
#define LV_USE_THEME_DEFAULT 1
#endif
#ifndef LV_THEME_DEFAULT_DARK
#define LV_THEME_DEFAULT_DARK 1
#endif
#ifndef LV_THEME_DEFAULT_GROW
#define LV_THEME_DEFAULT_GROW 1
#endif
#ifndef LV_THEME_DEFAULT_TRANSITION_TIME
#define LV_THEME_DEFAULT_TRANSITION_TIME 80
#endif
#ifndef LV_USE_THEME_SIMPLE
#define LV_USE_THEME_SIMPLE 1
#endif

#endif /* LV_CONF_H */

#endif /* End of "Content enable" */
