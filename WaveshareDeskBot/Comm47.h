#pragma once
#include <WebServer.h>
#include <esp_gap_ble_api.h>
void commGap(esp_gap_ble_cb_event_t event);
void commStart(WebServer&,bool (*gate)());
void commInit();
void commPoll(bool online);
bool radioStart();
