#pragma once
#include <lvgl.h>
#include "DeskBotState.h"

void deskbotUiInit();
void deskbotUiLoop();
void deskbotUiSwitchScreen(DeskScreen screen);
DeskScreen deskbotUiGetScreen();
