// SPDX-License-Identifier: GPL-2.0-or-later
//
// matrix.c（EC 走査）が realball.c に公開する診断プロトコルと関数。
#pragma once
#include <stdint.h>

// 保存済みの EC 設定を読み込み、再校正を始める。
void ec_load_config(void);

#if REALBALL_EC_DIAGNOSTICS
// Raw HID と split RPC で共有する番号。診断ツールとの互換性のため値を固定する。
enum ec_command_id {
    EC_CMD_GET_STATE      = 0,
    EC_CMD_SET_THRESHOLDS = 1,
    EC_CMD_CALIBRATE      = 2,
    EC_CMD_SAVE           = 3,
    EC_CMD_RESET_DEFAULTS = 4,
    EC_CMD_SET_TIMING     = 5,
#ifdef REALBALL_EC_SCANTEST
    EC_CMD_SET_SCAN_MODE  = 6,
#endif
    EC_CMD_COUNT
};

enum ec_status {
    EC_STATUS_OK              = 0,
    EC_STATUS_INVALID_REQUEST = 1,
    EC_STATUS_RPC_ERROR       = 2,
    EC_STATUS_LOCKED          = 3,
    EC_STATUS_SAVE_PENDING    = 4,
};

// EEPROM 保存の予約があれば実行する。メインループから呼ぶこと。
void ec_save_task(void);
// EC 診断コマンドを1つ処理して応答を作る（形式は matrix.c の ec_command() の説明を参照）。
void ec_command(const uint8_t request[32], uint8_t response[32]);
#endif // REALBALL_EC_DIAGNOSTICS
