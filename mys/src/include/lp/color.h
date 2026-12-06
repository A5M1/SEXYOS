/**
 * @file src/include/lp/color.h
 * @brief color module for SexyOS.
 */
#ifndef LP_COLOR_H
#define LP_COLOR_H

#include "lp/types.h"

typedef struct {
    UINT8 r;
    UINT8 g;
    UINT8 b;
} RGB;

#define RGB_BLACK     ((RGB){  0,   0,   0 })
#define RGB_WHITE     ((RGB){255, 255, 255 })
#define RGB_RED       ((RGB){255,   0,   0 })
#define RGB_GREEN     ((RGB){  0, 255,   0 })
#define RGB_BLUE      ((RGB){  0,   0, 255 })

#define RGB_DARK      ((RGB){  8,  12,  24 })
#define RGB_BG        ((RGB){ 15,  23,  42 })
#define RGB_ACCENT    ((RGB){ 34, 211, 238 })
#define RGB_TEXT      ((RGB){236, 245, 255 })
#define RGB_TEXT_DIM  ((RGB){148, 163, 184 })
#define RGB_VERSION   ((RGB){ 71,  85, 105 })

#define RGB_UI_BG         ((RGB){ 10,  24,  38 })
#define RGB_UI_BG2        ((RGB){ 14,  33,  52 })
#define RGB_UI_PANEL      ((RGB){226, 232, 240 })
#define RGB_UI_PANEL2     ((RGB){ 15,  23,  42 })
#define RGB_UI_TITLE      ((RGB){ 71,  85, 105 })
#define RGB_UI_TITLEACT   ((RGB){ 14, 116, 144 })
#define RGB_UI_TEXT       ((RGB){248, 250, 252 })
#define RGB_UI_TEXTDIM    ((RGB){ 30,  41,  59 })
#define RGB_UI_ACCENT     ((RGB){ 34, 211, 238 })
#define RGB_UI_RED        ((RGB){190,  24,  60 })
#define RGB_UI_SHADOW     ((RGB){  2,   6,  14 })
#define RGB_UI_BORDER     ((RGB){100, 116, 139 })

#define RGB_DESK_APPBG    ((RGB){ 58,  68,  94 })
#define RGB_DESK_APPBG2   ((RGB){ 22,  25,  33 })
#define RGB_DESK_APPHEAD  ((RGB){ 46,  54,  76 })
#define RGB_DESK_LABEL    ((RGB){225, 235, 255 })
#define RGB_DESK_CLOSE    ((RGB){190,  90,  90 })

#define RGB_TERM_BG   ((RGB){ 10,  12,  18 })
#define RGB_TERM_FG   ((RGB){200, 220, 200 })
#define RGB_TERM_PROMPT ((RGB){110, 180, 255 })

#endif
