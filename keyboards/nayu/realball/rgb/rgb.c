// SPDX-License-Identifier: GPL-2.0-or-later
//
// Realball RGB のキーごとのバックライト（SK6812MINI-E）用 RGB Matrix ドライバー。
//
// RP2040 の ws2812 vendor ドライバーは
// PIO ＋ DMA で非同期に送るので、そのままでは LED のデータ線が動いている間に次の EC 走査が
// 始まる。データ線は電極基板の SENSE 列と交差するため、送り終わるまでここで待ち、
// 走査と重ならないようにする（REALBALL_LED_SYNC_FLUSH、config.h）。
// 送信時の待ち時間は 21 個 × 24 bit × 1.25µs ＋ 10µs = 640µs。
#include "quantum.h"
#include "ws2812.h"

#if REALBALL_LED_SKIP_UNCHANGED
#    include <string.h>

// RP2040 の ws2812_vendor.c が DMA 用に変換する直前の描画バッファ。
extern ws2812_led_t ws2812_leds[WS2812_LED_COUNT];
static ws2812_led_t last_frame[WS2812_LED_COUNT];
static bool         frame_valid;

static void realball_led_init(void) {
    frame_valid = false; // 初回は全消灯でも送信する。
    ws2812_init();
}
#endif

#if REALBALL_LED_SYNC_FLUSH
// 1 bit の周期（ns）。WS2812_TIMING は ws2812.h で T1H + T1L として定義される。
#    define REALBALL_LED_FRAME_US ((WS2812_LED_COUNT * 24UL * WS2812_TIMING + 999) / 1000)
#endif

// split では rgb_matrix_set_color_all() などが両手分（0〜41）の番号で呼ぶ。右手の番号は
// rgb_matrix_led_index() が 0〜20 へ直すが、左手では 21〜41 がそのまま来るので、ここで捨てる
// （ws2812 のバッファは自分の手の 21 個分しかない）。
static void realball_led_set_color(int index, uint8_t red, uint8_t green, uint8_t blue) {
    if (index < 0 || index >= WS2812_LED_COUNT) return;
    ws2812_set_color(index, red, green, blue);
}

static void realball_led_flush(void) {
#if REALBALL_LED_SKIP_UNCHANGED
    // 送信直前に片手21灯分の RGB 値を前回送信した値と比較する。
    // 全灯がそれぞれ前回と同じなら、データ送信と転送待ちを省く。
    if (frame_valid && memcmp(ws2812_leds, last_frame, sizeof(last_frame)) == 0) return;
    memcpy(last_frame, ws2812_leds, sizeof(last_frame));
    frame_valid = true;
#endif
    ws2812_flush();
#if REALBALL_LED_SYNC_FLUSH
    // DMA が PIO の FIFO へ書き終えてから最後の 1 フレームが出るまでを含めて待つ。
    wait_us(REALBALL_LED_FRAME_US + 10);
#endif
}

const rgb_matrix_driver_t rgb_matrix_driver = {
#if REALBALL_LED_SKIP_UNCHANGED
    .init          = realball_led_init,
#else
    .init          = ws2812_init,
#endif
    .flush         = realball_led_flush,
    .set_color     = realball_led_set_color,
    .set_color_all = ws2812_set_color_all,
};
