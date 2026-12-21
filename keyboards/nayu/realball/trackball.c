// SPDX-License-Identifier: GPL-2.0-or-later
#include "trackball.h"
#include "pointing_device.h"
#include "eeconfig.h"
#include "transactions.h"
#include "atomic_util.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// 円を描くとカーソルが流れる現象の補正（trackball_config.h）。未定義なら補正しない。
#ifndef REALBALL_TRACKBALL_CIRCLE_DRIFT_X
#    define REALBALL_TRACKBALL_CIRCLE_DRIFT_X 0
#endif
#ifndef REALBALL_TRACKBALL_CIRCLE_DRIFT_Y
#    define REALBALL_TRACKBALL_CIRCLE_DRIFT_Y 0
#endif
#ifndef REALBALL_TRACKBALL_CIRCLE_DRIFT_REACH_MM
#    define REALBALL_TRACKBALL_CIRCLE_DRIFT_REACH_MM 10
#endif
#define CIRCLE_DRIFT_ENABLED (REALBALL_TRACKBALL_CIRCLE_DRIFT_X != 0 || REALBALL_TRACKBALL_CIRCLE_DRIFT_Y != 0)

// 既存の USER 用 32 bit 領域を使う。EC の KB データや Vial のキーマップの配置は変更しない。
#if EECONFIG_USER_DATA_SIZE != 0
#    error "Realball trackball settings require the 32-bit user EEPROM slot"
#endif

typedef struct {
    uint16_t cpi;
    uint8_t  rotation; // 0..3: 90度単位
    bool     invert_x;
    bool     invert_y;
    uint8_t  scroll_divisor;
    bool     scroll_invert_x;
    bool     scroll_invert_y;
    bool     aml_enabled;
} trackball_settings_t;

static const trackball_settings_t defaults = {
    .cpi             = REALBALL_TRACKBALL_CPI,
    .rotation        = REALBALL_TRACKBALL_ROTATION / 90,
    .invert_x        = REALBALL_TRACKBALL_INVERT_X,
    .invert_y        = REALBALL_TRACKBALL_INVERT_Y,
    .scroll_divisor  = REALBALL_TRACKBALL_SCROLL_DIVISOR,
    .scroll_invert_x = REALBALL_TRACKBALL_SCROLL_INVERT_X,
    .scroll_invert_y = REALBALL_TRACKBALL_SCROLL_INVERT_Y,
    .aml_enabled     = true,
};
static trackball_settings_t settings;
static uint8_t              scroll_holds;
static bool                 scroll_toggled;
static int32_t              scroll_x, scroll_y;
static volatile uint32_t    pending_store; // RPC → メインループ。0 は要求なし。
static uint32_t             remote_store;
static uint32_t             last_save_attempt;

enum {
    SCROLL_SAMPLE_MS = 16,
    SCROLL_COAST_DELAY_MS = 24,
    SCROLL_COAST_SCALE = 256, // 1目盛りを256として、1目盛り未満の慣性も蓄積する。
    SCROLL_COAST_MAX_SPEED = 4 * SCROLL_COAST_SCALE,
    SCROLL_COAST_MAX_TICKS = 4,
    SCROLL_RELEASE_GRACE_MS = 32,
    SCROLL_RELEASE_COUNTS = 6,
};

typedef struct {
    int32_t recent_counts;
    int32_t velocity, remainder;
} scroll_inertia_axis_t;

typedef struct {
    bool tracking, coasting;
    uint32_t sample_start, last_motion, last_step;
    uint32_t released_at;
    uint8_t release_counts_left;
    scroll_inertia_axis_t x, y;
} scroll_inertia_t;

static scroll_inertia_t scroll_inertia;
#ifdef POINTING_DEVICE_COMBINED
static scroll_inertia_t left_scroll_inertia;
static int32_t          left_scroll_x, left_scroll_y;
#endif

static void stop_scroll_inertia(scroll_inertia_t *inertia) {
    if (inertia->tracking) memset(inertia, 0, sizeof(*inertia));
}

static void set_trackball_cpi(void) {
#ifdef POINTING_DEVICE_COMBINED
    pointing_device_set_cpi_on_side(true, settings.cpi);
    pointing_device_set_cpi_on_side(false, settings.cpi);
#else
    pointing_device_set_cpi(settings.cpi);
#endif
}

// 親指でボールを円を描くように転がすと、親指の当たる位置が円周上を動くぶん、ボールは
// 「描いた面積 / 半径²」に比例して親指の軸まわりにも回る。センサーが親指の真反対にないと、
// この回転の一部がセンサーに移動として読まれ、円を描き続けるとカーソルが一方向に流れる。
// センサーの生の座標で軌跡の符号付き面積を求め、その分を差し引く。
// 面積の基準点は、カーソル位置を REACH_MM 遅れて追う点（親指がボール上で行き来する範囲の中心の推定）。
// 基準点は「移動距離に対して指数関数的に」追いつかせ、1 レポートの直線区間について面積と追従を厳密に積分する。
// そのため、同じ軌跡ならレポートの分け方（回す速さ）に関係なく同じ補正になる。
enum { CIRCLE_DRIFT_IDLE_MS = 100 };
// 1 レポートの補正量の上限（そのレポートの移動量に対する割合）。半径 5 mm の円で既定値の補正は約 12 %。
#define CIRCLE_DRIFT_MAX_RATIO 0.25f
static struct {
    float    rx, ry;           // 基準点から見た現在位置（カウント）
    float    carry_x, carry_y; // 1 カウント未満の補正の持ち越し
    uint32_t last_motion;
    bool     active;
} circle_drift;

static void reset_circle_drift(void) {
    // 履歴はカウント単位なので、CPI を変えたら捨てる。次の移動で基準点と端数を初期化する。
    circle_drift.active = false;
}

static void correct_circle_drift(int32_t *x, int32_t *y) {
    if (!CIRCLE_DRIFT_ENABLED || (!*x && !*y)) return;
    const uint32_t now = timer_read32();
    // 指を離して置き直したら（しばらく動きがなければ）、そこを新しい基準点にする。
    if (!circle_drift.active || now - circle_drift.last_motion >= CIRCLE_DRIFT_IDLE_MS) {
        memset(&circle_drift, 0, sizeof(circle_drift));
        circle_drift.active = true;
    }
    circle_drift.last_motion = now;

    const float counts_per_mm = settings.cpi / 25.4f;
    const float reach         = REALBALL_TRACKBALL_CIRCLE_DRIFT_REACH_MM * counts_per_mm;
    const float dx = *x, dy = *y;
    const float step = sqrtf(dx * dx + dy * dy);
    const float ux = dx / step, uy = dy / step;
    // 直線区間 s ∈ [0, step] で、基準点から見た位置 r は dr/ds = u − r / reach に従う。
    // 面積 ∫ ½ (r × u) ds = ½ (r0 × u) · reach · (1 − e^(−step/reach))、終点 r = r0 · e + u · reach · (1 − e)。
    const float decay = expf(-step / reach);
    const float gain  = reach * (1.0f - decay);
    const float area  = 0.5f * (circle_drift.rx * uy - circle_drift.ry * ux) * gain; // カウント²
    circle_drift.rx   = circle_drift.rx * decay + ux * gain;
    circle_drift.ry   = circle_drift.ry * decay + uy * gain;

    // 補正量[mm] = 係数[µm/mm²] / 1000 × 面積[mm²]。カウントでは 面積[カウント²] / counts_per_mm を掛ける。
    const float scale = area / counts_per_mm / 1000.0f;
    float       cx    = -REALBALL_TRACKBALL_CIRCLE_DRIFT_X * scale;
    float       cy    = -REALBALL_TRACKBALL_CIRCLE_DRIFT_Y * scale;
    // 曲がり角などで補正が移動量に対して大きくなりすぎないよう、レポートごとに割合で抑える。
    const float limit = CIRCLE_DRIFT_MAX_RATIO * step;
    const float size  = sqrtf(cx * cx + cy * cy);
    if (size > limit) {
        cx *= limit / size;
        cy *= limit / size;
    }
    circle_drift.carry_x += cx;
    circle_drift.carry_y += cy;
    // 端数は 1 カウント未満だけ持ち越す。1 レポートの補正は移動量の 25 % ＋ 1 カウント未満に収まり、
    // 移動の向きが逆になることはない。
    const int32_t ix = (int32_t)circle_drift.carry_x, iy = (int32_t)circle_drift.carry_y;
    circle_drift.carry_x -= ix;
    circle_drift.carry_y -= iy;
    *x += ix;
    *y += iy;
}

// 既存の16 bit設定はそのまま使う。旧形式の0xB1はAML有効、0xB2はAML無効。
enum { TRACKBALL_AML_ON = 0xB1, TRACKBALL_AML_OFF = 0xB2 };

static uint8_t settings_check(uint16_t bits, uint8_t format) {
    return (uint8_t)bits ^ (uint8_t)(bits >> 8) ^ 0xA5 ^ (format ^ TRACKBALL_AML_ON);
}

static uint32_t encode_settings(void) {
    uint16_t bits  = (settings.cpi / 200 - 1) | (settings.rotation << 4) | (settings.invert_x << 6) | (settings.invert_y << 7) | ((settings.scroll_divisor - 1) << 8) | (settings.scroll_invert_x << 14) | (settings.scroll_invert_y << 15);
    uint8_t format = settings.aml_enabled ? TRACKBALL_AML_ON : TRACKBALL_AML_OFF;
    return ((uint32_t)format << 24) | ((uint32_t)settings_check(bits, format) << 16) | bits;
}

static bool decode_settings(uint32_t word, trackball_settings_t *out) {
    uint16_t bits   = word;
    uint8_t  format = word >> 24;
    if (format != TRACKBALL_AML_ON && format != TRACKBALL_AML_OFF) return false;
    if ((uint8_t)(word >> 16) != settings_check(bits, format)) return false;
    *out = (trackball_settings_t){
        .cpi             = ((bits & 0x0F) + 1) * 200,
        .rotation        = (bits >> 4) & 3,
        .invert_x        = (bits >> 6) & 1,
        .invert_y        = (bits >> 7) & 1,
        .scroll_divisor  = ((bits >> 8) & 0x3F) + 1,
        .scroll_invert_x = (bits >> 14) & 1,
        .scroll_invert_y = (bits >> 15) & 1,
        .aml_enabled     = format == TRACKBALL_AML_ON,
    };
    return true;
}

static void save_rpc(uint8_t in_size, const void *in, uint8_t out_size, void *out) {
    if (out_size != sizeof(uint32_t)) return;
    uint32_t reply = 0;
    if (in_size == sizeof(uint32_t)) {
        uint32_t word;
        memcpy(&word, in, sizeof(word));
        trackball_settings_t decoded;
        if (decode_settings(word, &decoded)) {
            // RPC 中にフラッシュを書かず、メインループへ渡す。
            pending_store = word;
            reply         = word;
        }
    }
    memcpy(out, &reply, sizeof(reply));
}

static void apply_auto_mouse(void) {
    // 自動で有効になったレイヤーを解除してから、QMKのAML処理を止める。
    if (!settings.aml_enabled && get_auto_mouse_enable()) auto_mouse_layer_off();
    set_auto_mouse_enable(settings.aml_enabled);
}

void realball_trackball_init(void) {
    settings = defaults;
    decode_settings(eeconfig_read_user(), &settings);
    scroll_holds   = 0;
    scroll_toggled = false;
    scroll_x = scroll_y = 0;
    stop_scroll_inertia(&scroll_inertia);
#ifdef POINTING_DEVICE_COMBINED
    left_scroll_x = left_scroll_y = 0;
    stop_scroll_inertia(&left_scroll_inertia);
#endif
    pending_store = remote_store = 0;
    last_save_attempt            = timer_read32();
    transaction_register_rpc(REALBALL_TRACKBALL_RPC, save_rpc);
    // センサー初期化後の keyboard_post_init_kb から呼ぶ。QMK が反対側のセンサーへ CPI を転送する。
    if (is_keyboard_master()) {
        set_trackball_cpi();
        apply_auto_mouse();
    }
}

void realball_trackball_housekeeping(void) {
    uint32_t word;
    ATOMIC_BLOCK_RESTORESTATE {
        word          = pending_store;
        pending_store = 0;
    }
    if (word && eeconfig_read_user() != word) eeconfig_update_user(word);

    // 保存を要求した瞬間の値を送る。その後の未保存の調整値は混ぜない。
    // 通信が一時的に失敗したら再試行する（同じ保存要求を受けても EEPROM は書き直さない）。
    if (is_keyboard_master() && remote_store && timer_elapsed32(last_save_attempt) >= 250) {
        last_save_attempt = timer_read32();
        uint32_t reply    = 0;
        if (transaction_rpc_exec(REALBALL_TRACKBALL_RPC, sizeof(remote_store), &remote_store, sizeof(reply), &reply) && reply == remote_store) remote_store = 0;
    }
}

static bool scrolling(void) {
    return scroll_toggled || scroll_holds != 0;
}

static int32_t coast_speed(int32_t counts) {
    // 1目盛り分だけの微調整はその場で止める。慣性自体は1目盛り未満から始められる。
    if (abs(counts) * 4 < 5 * settings.scroll_divisor) return 0;
    return counts * SCROLL_COAST_SCALE / (3 * settings.scroll_divisor);
}

static void start_scroll_coast(scroll_inertia_t *inertia, uint32_t start) {
    inertia->x.velocity = coast_speed(inertia->x.recent_counts);
    inertia->y.velocity = coast_speed(inertia->y.recent_counts);
    if (!inertia->x.velocity && !inertia->y.velocity) {
        stop_scroll_inertia(inertia);
        return;
    }
    inertia->coasting = true;
    inertia->last_step = start - SCROLL_SAMPLE_MS;
}

static void release_scroll_inertia(void) {
    if (!scroll_inertia.tracking) return;
    const uint32_t now = timer_read32();
    if (!scroll_inertia.coasting) {
        if (now - scroll_inertia.last_motion >= SCROLL_COAST_DELAY_MS + SCROLL_RELEASE_GRACE_MS) {
            stop_scroll_inertia(&scroll_inertia);
            return;
        }
        start_scroll_coast(&scroll_inertia, now);
    }
    if (scroll_inertia.coasting) {
        scroll_inertia.released_at = now;
        scroll_inertia.release_counts_left = SCROLL_RELEASE_COUNTS;
    }
}

bool realball_trackball_process_record(uint16_t keycode, keyrecord_t *record) {
    if (keycode < TB_CPI_UP || keycode > TB_AML_OFF) {
        if (record->event.pressed) {
            stop_scroll_inertia(&scroll_inertia);
#ifdef POINTING_DEVICE_COMBINED
            stop_scroll_inertia(&left_scroll_inertia);
#endif
        }
        return true;
    }
    if (keycode == TB_SCROLL) {
        bool was_scrolling = scrolling();
        if (record->event.pressed) {
            if (scroll_holds < UINT8_MAX) ++scroll_holds;
        } else if (scroll_holds) {
            --scroll_holds;
        }
        if (was_scrolling != scrolling()) {
            scroll_x = scroll_y = 0;
            if (!was_scrolling) stop_scroll_inertia(&scroll_inertia);
            else release_scroll_inertia();
        }
        return false;
    }
    if (!record->event.pressed) return false;

    uint16_t old_cpi = settings.cpi;
    switch (keycode) {
        case TB_CPI_UP:
            if (settings.cpi < 3200) settings.cpi += 200;
            break;
        case TB_CPI_DN:
            if (settings.cpi > 200) settings.cpi -= 200;
            break;
        case TB_INV_X:
            settings.invert_x = !settings.invert_x;
            break;
        case TB_INV_Y:
            settings.invert_y = !settings.invert_y;
            break;
        case TB_ROTATE:
            settings.rotation = (settings.rotation + 1) % 4;
            break;
        case TB_SCR_TOG:
            scroll_toggled = !scroll_toggled;
            break;
        case TB_SCR_FAST:
            if (settings.scroll_divisor > 1) --settings.scroll_divisor;
            break;
        case TB_SCR_SLOW:
            if (settings.scroll_divisor < 64) ++settings.scroll_divisor;
            break;
        case TB_SCR_INV_X:
            settings.scroll_invert_x = !settings.scroll_invert_x;
            break;
        case TB_SCR_INV_Y:
            settings.scroll_invert_y = !settings.scroll_invert_y;
            break;
        case TB_SAVE:
            remote_store  = encode_settings();
            pending_store = remote_store;
            return false;
        case TB_RESET:
            settings       = defaults;
            scroll_toggled = false;
            apply_auto_mouse();
            reset_circle_drift();
            break;
        case TB_AML_ON:
        case TB_AML_OFF:
            settings.aml_enabled = keycode == TB_AML_ON;
            apply_auto_mouse();
            stop_scroll_inertia(&scroll_inertia);
#ifdef POINTING_DEVICE_COMBINED
            stop_scroll_inertia(&left_scroll_inertia);
#endif
            return false;
    }
    scroll_x = scroll_y = 0;
    stop_scroll_inertia(&scroll_inertia);
#ifdef POINTING_DEVICE_COMBINED
    if (keycode != TB_SCR_TOG) {
        left_scroll_x = left_scroll_y = 0;
        stop_scroll_inertia(&left_scroll_inertia);
    }
#endif
    if (settings.cpi != old_cpi) {
        set_trackball_cpi();
        reset_circle_drift(); // 円の流れ補正の履歴は変更前の CPI のカウント単位なので捨てる。
    }
    return false;
}

static mouse_hv_report_t scroll_axis(int32_t delta, int32_t *remainder, mouse_hv_report_t previous) {
    int32_t total = *remainder + delta;
    int32_t steps = total / settings.scroll_divisor + previous;
    // 小さな動きの端数は次回に持ち越す。ホイール範囲を超えた整数部分は切り詰める。
    *remainder = total % settings.scroll_divisor;
    if (steps < MOUSE_REPORT_HV_MIN) steps = MOUSE_REPORT_HV_MIN;
    if (steps > MOUSE_REPORT_HV_MAX) steps = MOUSE_REPORT_HV_MAX;
    return steps;
}

static void accumulate_scroll_motion(scroll_inertia_axis_t *axis, int32_t delta) {
    int32_t recent = axis->recent_counts;
    // 方向をはっきり変えたら、反転前の勢いを消す。1カウント程度の揺れは差し引くだけ。
    if (((recent > 0 && delta < 0) || (recent < 0 && delta > 0)) && abs(delta) * 4 >= settings.scroll_divisor) recent = 0;
    recent += delta;
    const int32_t limit = SCROLL_COAST_MAX_SPEED / SCROLL_COAST_SCALE * 3 * settings.scroll_divisor;
    if (recent > limit) recent = limit;
    if (recent < -limit) recent = -limit;
    axis->recent_counts = recent;
}

static void track_scroll_motion(scroll_inertia_t *inertia, int32_t x, int32_t y, uint32_t now) {
    if (inertia->coasting || now - inertia->last_motion >= SCROLL_COAST_DELAY_MS) stop_scroll_inertia(inertia);
    if (!inertia->tracking) {
        inertia->tracking = true;
        inertia->sample_start = now;
    }
    // 固定間隔で以前の移動を薄める。最後の小さな入力だけで勢いを上書きしない。
    while (now - inertia->sample_start >= SCROLL_SAMPLE_MS) {
        inertia->x.recent_counts = inertia->x.recent_counts * 7 / 8;
        inertia->y.recent_counts = inertia->y.recent_counts * 7 / 8;
        inertia->sample_start += SCROLL_SAMPLE_MS;
    }
    accumulate_scroll_motion(&inertia->x, x);
    accumulate_scroll_motion(&inertia->y, y);
    inertia->last_motion = now;
}

static bool is_release_motion(int32_t x, int32_t y, uint32_t now) {
    const int32_t counts = abs(x) + abs(y);
    // モードを離した直後だけ、ボールに残ったわずかな移動を許容する。上限は報告ごとではなく合計。
    if (counts > scroll_inertia.release_counts_left || now - scroll_inertia.released_at >= SCROLL_RELEASE_GRACE_MS) return false;
    scroll_inertia.release_counts_left -= counts;
    return true;
}

static int32_t coast_step(scroll_inertia_axis_t *axis) {
    axis->remainder += axis->velocity;
    int32_t steps = axis->remainder / SCROLL_COAST_SCALE;
    axis->remainder %= SCROLL_COAST_SCALE;
    axis->velocity = axis->velocity * 7 / 8;
    if (axis->velocity > -SCROLL_COAST_SCALE / 16 && axis->velocity < SCROLL_COAST_SCALE / 16) axis->velocity = 0;
    return steps;
}

static void scroll_coast(scroll_inertia_t *inertia, report_mouse_t *report, uint32_t now) {
    if (!inertia->tracking) return;
    if (!inertia->coasting) {
        const uint32_t idle = now - inertia->last_motion;
        if (idle < SCROLL_COAST_DELAY_MS) return;
        if (idle >= SCROLL_COAST_DELAY_MS + SCROLL_SAMPLE_MS * SCROLL_COAST_MAX_TICKS) {
            stop_scroll_inertia(inertia); // 長い処理待ちのあとで遅れてスクロールさせない。
            return;
        }
        start_scroll_coast(inertia, inertia->last_motion + SCROLL_COAST_DELAY_MS);
        if (!inertia->coasting) return;
    }
    const uint32_t ticks = (now - inertia->last_step) / SCROLL_SAMPLE_MS;
    if (ticks > SCROLL_COAST_MAX_TICKS) {
        stop_scroll_inertia(inertia);
        return;
    }
    for (uint32_t i = 0; i < ticks; ++i) {
        report->h += coast_step(&inertia->x);
        report->v += coast_step(&inertia->y);
    }
    inertia->last_step += ticks * SCROLL_SAMPLE_MS;
    if (!inertia->x.velocity && !inertia->y.velocity) stop_scroll_inertia(inertia);
}

static void transform_motion(int32_t *x, int32_t *y, bool scroll_mode) {
    const int32_t raw_x = *x, raw_y = *y;
    switch (settings.rotation) {
        case 1:
            *x = raw_y;
            *y = -raw_x;
            break;
        case 2:
            *x = -raw_x;
            *y = -raw_y;
            break;
        case 3:
            *x = -raw_y;
            *y = raw_x;
            break;
    }
    if (settings.invert_x) *x = -*x;
    if (settings.invert_y) *y = -*y;
    if (scroll_mode) {
        if (settings.scroll_invert_x) *x = -*x;
        if (settings.scroll_invert_y) *y = -*y;
    }
}

static report_mouse_t trackball_right_report(report_mouse_t report) {
    // split 転送後、USB 側で一度だけ変換する。反転時の -INT16_MIN も 32 bit で扱う。
    int32_t x = report.x, y = report.y;
    const bool scroll_mode = scrolling();
    // 円を描いたときの流れの補正は、回転・反転の設定に左右されないようセンサーの生の座標で行う。
    if (scroll_mode) reset_circle_drift();
    else correct_circle_drift(&x, &y);
    transform_motion(&x, &y, scroll_mode);
    if (REALBALL_TRACKBALL_SCROLL_INERTIA && ((scroll_mode && (x || y)) || scroll_inertia.tracking)) {
        if (report.buttons || report.h || report.v) {
            stop_scroll_inertia(&scroll_inertia);
        } else {
            const uint32_t now = timer_read32();
            if (!scroll_mode && (x || y) && is_release_motion(x, y, now)) x = y = 0;
            if (x || y) {
                if (scroll_mode) track_scroll_motion(&scroll_inertia, x, y, now);
                else stop_scroll_inertia(&scroll_inertia);
            } else {
                scroll_coast(&scroll_inertia, &report, now);
            }
        }
    }
    if (scroll_mode) {
        report.h = scroll_axis(x, &scroll_x, report.h);
        report.v = scroll_axis(y, &scroll_y, report.v);
        report.x = report.y = 0;
    } else {
        report.x = CONSTRAIN_HID_XY(x);
        report.y = CONSTRAIN_HID_XY(y);
    }
    return report;
}

#ifdef POINTING_DEVICE_COMBINED
report_mouse_t pointing_device_task_combined_kb(report_mouse_t left, report_mouse_t right) {
    int32_t x = left.x, y = left.y;
    transform_motion(&x, &y, true);
    if (REALBALL_TRACKBALL_SCROLL_INERTIA && ((x || y) || left_scroll_inertia.tracking)) {
        if (left.buttons || right.buttons || left.h || left.v) {
            stop_scroll_inertia(&left_scroll_inertia);
        } else {
            const uint32_t now = timer_read32();
            if (x || y) track_scroll_motion(&left_scroll_inertia, x, y, now);
            else scroll_coast(&left_scroll_inertia, &left, now);
        }
    }
    left.h = scroll_axis(x, &left_scroll_x, left.h);
    left.v = scroll_axis(y, &left_scroll_y, left.v);
    left.x = left.y = 0;
    return pointing_device_task_combined_user(left, trackball_right_report(right));
}
#else
report_mouse_t pointing_device_task_kb(report_mouse_t report) {
    return pointing_device_task_user(trackball_right_report(report));
}
#endif
