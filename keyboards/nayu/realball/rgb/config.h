// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// ---- キーごとのバックライト（SK6812MINI-E、片手 21 個） ----
// GP29 → R6 330Ω → J8-3 →（電極基板）U1 74AHCT1G125 で 5V に変換 → SW21 の LED から数珠つなぎ。
// LED の番号と順番は keyboard.json の rgb_matrix.layout（左右とも同じ順）を参照。
// ws2812 の DMA 転送は各手が自分の 21 個だけを送る。split の RGB 同期は QMK が行う。
#define WS2812_LED_COUNT 21
// PIO0 は左右通信（SERIAL_DRIVER = vendor）が使うので、LED は PIO1 に分ける。
#define WS2812_PIO_USE_PIO1
// SK6812 の推奨リセット時間は 80µs 以上。QMK の既定値 280µs のままにする。

// 1 にすると、片手分の表示が前回と同じ場合に送信と転送待ちを省く。
#ifndef REALBALL_LED_SKIP_UNCHANGED
#    define REALBALL_LED_SKIP_UNCHANGED 1
#endif

// LED のデータ転送中に EC を走査しないよう、送り終わるまで待つ（rgb.c）。
// 0 にすると、転送を DMA に任せてすぐ走査へ戻る（雑音の比較用）。
#ifndef REALBALL_LED_SYNC_FLUSH
#    define REALBALL_LED_SYNC_FLUSH 1
#endif

// 輝度の上限は keyboard.json の rgb_matrix.max_brightness で設定する。
// 白色の常時点灯には CIE 1931 補正がかかる。消費電流は実測で確認すること。

// キー押下に反応するエフェクトを、USB につながっていない側でも光らせる。
#define SPLIT_TRANSPORT_MIRROR
// レイヤーやロックキーの状態で色を変えるユーザーコード向けに、状態を相手の手へ送る。
#define SPLIT_LAYER_STATE_ENABLE
#define SPLIT_LED_STATE_ENABLE

// LED 付き電極基板は片面電極で、標準版の両面電極と容量が変わる。保存済み EC 閾値を引き継がない。
#undef EECONFIG_KB_DATA_VERSION
#define EECONFIG_KB_DATA_VERSION 0x52420302

// 実測した押下時の差分（約740〜1200）に合わせ、標準版の 180/90 より誤判定への余裕を広げる。
#define EC_DEFAULT_PRESS 300
#define EC_DEFAULT_RELEASE 150
