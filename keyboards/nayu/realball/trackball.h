// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "quantum.h"

// Vial の customKeycodes と順番を一致させる。保存済みキーマップのため順番を変えないこと。
enum realball_trackball_keycodes {
    TB_CPI_UP = QK_KB_0,
    TB_CPI_DN,
    TB_INV_X,
    TB_INV_Y,
    TB_ROTATE,
    TB_SCROLL,
    TB_SCR_TOG,
    TB_SCR_FAST,
    TB_SCR_SLOW,
    TB_SCR_INV_X,
    TB_SCR_INV_Y,
    TB_SAVE,
    TB_RESET,
    TB_AML_ON,
    TB_AML_OFF,
};

void realball_trackball_init(void);
void realball_trackball_housekeeping(void);
bool realball_trackball_process_record(uint16_t keycode, keyrecord_t *record);
