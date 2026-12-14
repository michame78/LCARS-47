#pragma once

#define LV_CONF_H

#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0

#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_32 1
#define LV_FONT_MONTSERRAT_36 1
#define LV_FONT_MONTSERRAT_48 1
#define LV_FONT_DEFAULT &lv_font_montserrat_16

#define LV_USE_QRCODE 0
#define LV_USE_GIF 0

#define LV_MEM_CUSTOM 1
#define LV_MEM_CUSTOM_INCLUDE "DeskBotMemory.h"
#define LV_MEM_CUSTOM_ALLOC deskbotLvglAlloc
#define LV_MEM_CUSTOM_REALLOC deskbotLvglRealloc
#define LV_MEM_CUSTOM_FREE deskbotLvglFree
