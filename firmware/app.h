/* NexChord FM1: the app's half of the contract with fm1-base.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "NEXCHORD"
#define APP_SPLASH_RGB RGB(255, 176, 102)
#define APP_BLOCK 256u
#define APP_BATTERY_RAW                  /* the battery's volts, for the settings page */
#define APP_TOUCH                        /* velocity from the keys (lib/touch.h) */
#define APP_CANVAS_PX (240u * 64u)

/* Saved things, each a pair of flash sectors: the settings, the panel's calibration (the platform's), Bluetooth's
 * (unused here, but its place is kept), the song in hand, and sixteen song slots. */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_NOW, OBJ_SONG, OBJ_NOBJ = OBJ_SONG + 16 };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u, \
    0xBA000u, 0xBC000u, 0xBE000u, 0xC0000u, 0xC2000u, 0xC4000u, 0xC6000u, 0xC8000u, \
    0xCA000u, 0xCC000u, 0xCE000u, 0xD0000u, 0xD2000u, 0xD4000u, 0xD6000u, 0xD8000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_OVERLOAD
void app_overload(void);
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
