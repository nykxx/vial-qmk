// SPDX-License-Identifier: GPL-2.0-or-later
#include QMK_KEYBOARD_H

// Realball RGB ではレイヤー3（MO(1)＋MO(2)）の左手にバックライトの操作を追加した。
// 上段: ON/OFF・次のエフェクト・色相+・彩度+・明るさ+・速さ+、中段: 前のエフェクトと各 −。

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT(
        KC_TAB,  KC_Q, KC_W, KC_E, KC_R, KC_T,       KC_Y, KC_U, KC_I, KC_O, KC_P, KC_BSPC,
        KC_ESC,  KC_A, KC_S, KC_D, KC_F, KC_G,       KC_H, KC_J, KC_K, KC_L, KC_SCLN, KC_QUOT,
        KC_LSFT, KC_Z, KC_X, KC_C, KC_V, KC_B,       KC_N, KC_M, KC_COMM, KC_DOT, KC_SLSH, KC_RSFT,
        KC_LCTL,                  MO(1), KC_SPC,     KC_ENT, MO(2),                       KC_RALT
    ),
    [1] = LAYOUT(
        KC_GRV,  KC_1,    KC_2,  KC_3,    KC_4,      KC_5,      KC_6, KC_7, KC_8, KC_9, KC_0, KC_DEL,
        _______, KC_EXLM, KC_AT, KC_HASH, KC_DLR,    KC_PERC,   KC_CIRC, KC_AMPR, KC_ASTR, KC_LPRN, KC_RPRN, KC_BSLS,
        _______, _______, _______, _______, _______, _______,   KC_MINS, KC_EQL, KC_LBRC, KC_RBRC, _______, _______,
        _______,                            _______, _______,   _______, MO(3),                   _______
    ),
    [2] = LAYOUT(
        _______, KC_F1, KC_F2, KC_F3, KC_F4, KC_F5,   KC_F6, KC_F7, KC_F8, KC_F9, KC_F10, KC_DEL,
        _______, KC_LGUI, KC_LALT, KC_LCTL, KC_LSFT, _______, KC_LEFT, KC_DOWN, KC_UP, KC_RGHT, KC_F11, KC_F12,
        _______, _______, _______, _______, _______, _______, KC_HOME, KC_PGDN, KC_PGUP, KC_END, _______, _______,
        _______, MO(3), _______,                    _______, _______, _______
    ),
    [3] = LAYOUT(
        RM_TOGG, RM_NEXT, RM_HUEU, RM_SATU, RM_VALU, RM_SPDU,   _______, _______, _______, _______, _______, _______,
        _______, RM_PREV, RM_HUED, RM_SATD, RM_VALD, RM_SPDD,   MS_LEFT, MS_DOWN, MS_UP, MS_RGHT, MS_WHLD, MS_WHLU,
        _______, _______, _______, _______, _______, _______,   MS_BTN1, MS_BTN3, MS_BTN2, KC_MUTE, KC_VOLD, KC_VOLU,
        _______,                            _______, _______,   _______, _______, _______
    ),
    [4] = LAYOUT(
        _______, _______, _______, _______, _______, _______,     _______, _______, _______, _______, MS_BTN4, MS_BTN5,
        _______, _______, _______, _______, _______, _______,     _______, _______, _______, MS_BTN1, MS_BTN3, MS_BTN2,
        _______, _______, _______, _______, _______, _______,     _______, _______, _______, MS_BTN1, MS_BTN3, MS_BTN2,
        _______,                            _______, _______,     _______, _______, _______
    ),
    [5 ... 7] = LAYOUT(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______,                  _______, _______, _______
    )
};
