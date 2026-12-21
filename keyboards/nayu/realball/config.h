// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// ---- マトリクス・左右分割 ----
// 論理マトリクスは 8行×6列。行0〜3が左手、行4〜7が右手（QMK split は各手 MATRIX_ROWS/2 行を持つ）。
// 各手のキーは PCB 上の SW1〜SW21 の21個で、SWn は (row, col) = ((n-1) / 6, (n-1) % 6) に置く。
// 行3/7 の列3〜5 は存在しない（matrix.c は21キーだけを走査する）。
#define MATRIX_ROWS 8
#define MATRIX_COLS 6
// GP27 の識別抵抗で左右を判定する（HIGH=左、LOW=右）。左右に同じ UF2 を書き込める。
#define SPLIT_HAND_PIN GP27
#define SPLIT_USB_DETECT
// PC 起動時に USB 判定が間に合わず両側が子機になった場合、左右の通信が始まらなければ再起動する。
#define SPLIT_USB_TIMEOUT 1000
#define SPLIT_WATCHDOG_ENABLE
#define SPLIT_WATCHDOG_TIMEOUT 1500

// 左右間は GP0 TX / GP1 RX の全二重 UART（rules.mk の SERIAL_DRIVER = vendor で RP2040 の PIO を使う）。
#define SERIAL_USART_FULL_DUPLEX
#define SERIAL_USART_TX_PIN GP0
#define SERIAL_USART_RX_PIN GP1
#define SERIAL_USART_SPEED 230400
// Raw HID 経由の EC 診断・設定変更。0 にすると診断用の処理をビルドから除外する。
#ifndef REALBALL_EC_DIAGNOSTICS
#    define REALBALL_EC_DIAGNOSTICS 1
#endif

// 診断を無効にしてもトラックボールの RPC 番号が変わらないよう、両方の ID を確保する。
#define SPLIT_TRANSACTION_IDS_KB REALBALL_EC_RPC, REALBALL_TRACKBALL_RPC
#define SPLIT_MAX_CONNECTION_ERRORS 5
#define SPLIT_CONNECTION_CHECK_TIMEOUT 500

// ---- 左右のトラックボール（PAW3395） ----
#define SPLIT_POINTING_ENABLE
// 左をスクロール、右をカーソル移動に使う。
#ifdef REALBALL_RIGHT_SENSOR_ONLY
#    define POINTING_DEVICE_RIGHT
#else
#    define POINTING_DEVICE_COMBINED
#endif
// USB 側で、トラックボールの操作中だけマウスレイヤー（4）を有効にする。
#define POINTING_DEVICE_AUTO_MOUSE_ENABLE
#define AUTO_MOUSE_DEFAULT_LAYER 4

// J2: 4=MOTION, 5=SCLK, 6=MOSI, 7=MISO, 8=NCS, 9=NRESET。
#define SPI_DRIVER SPID0
#define SPI_SCK_PIN GP6
#define SPI_MOSI_PIN GP7
#define SPI_MISO_PIN GP4
#define PAW3395_CS_PIN GP5
#define PAW3395_RESET_PIN GP15
#define PAW3395_MOTION_PIN GP28
// RP2040 の 125 MHz / 64 ≒ 1.95 MHz。PAW3395 は SPI mode 3 を使用する。
#define PAW3395_SPI_DIVISOR 64

// 感度・方向・スクロールの初期値はこのファイルでまとめて設定する。
#include "trackball_config.h"
// 12 bit の移動量を速い操作でも切り詰めず USB / split で送る。
#define MOUSE_EXTENDED_REPORT
// 方向補正は trackball.c が USB 側で一度だけ行う（Vial からも変更可能）。

// ---- EC（静電容量）検出回路のピン。使い方は matrix.c 冒頭の説明を参照 ----
// 行駆動線。HIGH にした瞬間の立ち上がりがキーの静電容量を通って列へ伝わる。
#define EC_ROW_PINS {GP8, GP9, GP10, GP11}
// アナログ MUX U2 (74HC4051) の選択線 S0 / S1 / S2（S0 が LSB）。列0〜5 → Y0〜Y5、Y6 は GND。
#define EC_MUX_PINS {GP12, GP13, GP14}
// SENSE_SUM をアンプで増幅した出力を読む ADC0。
#define EC_ADC_PIN GP26
// 起動時・再校正時に手が離れるのを待つ時間。この後で未押下時の基準値を測る。
#define EC_CALIBRATION_DELAY_MS 1000
// EC 設定（キーごとの閾値・走査タイミング）は QMK の KB データブロックに保存する。
// サイズは ec_config_t（ec_core.h）と一致させること。保存形式の判別は ec_config_t.magic で行う。
#define EECONFIG_KB_DATA_SIZE 96
#define EECONFIG_KB_DATA_VERSION 0x52420201
// 押下・解放ともに 5ms 安定してから確定する（sym_defer_pk）。
#define DEBOUNCE 5
#define DYNAMIC_KEYMAP_LAYER_COUNT 8
// Shift 付きキーコード（KC_HASH など）の weak Shift を、それらをすべて離すまで保つ（symbol_shift.c）。
// 0 にすると QMK 標準の動作（複数押したうち最初の1つを離した時点で Shift が外れる）に戻る。
#define REALBALL_SYMBOL_SHIFT_HOLD 1
