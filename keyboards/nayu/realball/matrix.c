// SPDX-License-Identifier: GPL-2.0-or-later
//
// Realball の EC（静電容量）スイッチ用カスタムマトリクス走査。
//
// rules.mk の CUSTOM_MATRIX = lite により、QMK 標準の「行を駆動して列の GPIO を読む」走査の
// 代わりに、このファイルの matrix_init_custom() / matrix_scan_custom() を使う。
// デバウンス・左右の行データ転送・キーマップ処理は QMK 側がそのまま行う。
//
// ■ 検出回路の概要（左右の PCB で共通）
//   - 行駆動線 GP8〜GP11 を LOW から HIGH にすると、その立ち上がりがキーの静電容量を通じて
//     列の電極へ電荷を送る。キーを押すと結合容量が増え、送られる電荷も増える。
//   - 6本の列のうち1本だけを、アナログ MUX U2 (74HC4051) で共通ノード SENSE_SUM (C7) へつなぐ。
//   - GP15 はセンサーの NRESET なので、この走査処理では操作しない。
//     U2 の Y6 は基板上で GND に接続されているので、Y6 を選ぶと SENSE_SUM を GND へ放電できる。
//   - SENSE_SUM の電圧をアンプ U3 で増幅し、GP26 (ADC0) で 12 bit 値として読む。
//   ADC 値は「未押下時の基準値＋押し込みに応じた増分」になるので、押下は基準値との差分で
//   判定する（ec_core.c）。
//
// ■ 1キーの読み取り（read_key()）
//   1. 全行 LOW・MUX は Y6 (GND) のまま discharge_us 待ち、SENSE_SUM の電荷を抜く。
//   2. MUX を対象の列へ切り替え（＝放電を止める）、settle_us 待つ。
//   3. 対象の行を HIGH にし、アンプの出力が立ち上がるまで charge_us 待つ。
//   4. ADC を1回だけ変換して読む。
//   5. 行を LOW に戻してから MUX を Y6 へ戻す（次のキーの放電を兼ねる）。
//   2〜5 は µs 単位の時刻で値が変わるため、割り込みを禁止して実行する。
//
// ■ 21キーの配置
//   キー番号 k（0〜20 = PCB の SW1〜SW21）を row = k / 6、col = k % 6 として、
//   この手の4行×6列に並べる。col はそのまま MUX のチャネル番号 Y0〜Y5 になる。
#include "quantum.h"
// ADC とタイマは QMK/ChibiOS のドライバではなく、Pico SDK を直接使う。
// ChibiOS の ADC / TIMER マクロが Pico SDK 内の識別子と衝突するため、include の前に外す。
#undef ADC
#undef TIMER
#include "hardware/adc.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "ec_core.h"
#include "ec_matrix.h"
#include <string.h>

// SENSE_SUM の放電方式。値は診断プロトコルの定数（応答の byte 30）なので変えないこと。
#define EC_MODE_MUX_GND_ROW_FIRST 4
#define EC_MUX_GND_CHANNEL 6 // U2 の Y6（2番ピン）は左右の PCB とも GND に接続されている。
#define EC_CRITICAL_US 10    // settle が長い場合、割り込みを禁止するのは最後のこの時間だけにする。

static const pin_t row_pins[] = EC_ROW_PINS;
static const pin_t mux_pins[] = EC_MUX_PINS;
static ec_config_t config;          // 使用中の閾値・タイミング。EEPROM への保存は ec_save_task() で行う。
static ec_key_t keys[EC_KEYS];      // キーごとの判定状態（基準値など）。RAM のみ。
static uint32_t calibration_start;  // 再校正を始めた時刻。EC_CALIBRATION_DELAY_MS 後に基準値の測定を始める。
#if REALBALL_EC_DIAGNOSTICS
static uint32_t adc_errors;         // ADC のタイムアウト・変換エラーの累積（診断用）。
static bool save_pending;           // EEPROM 保存の予約（EC_CMD_SAVE）。
#endif
static bool config_loaded;          // ec_load_config() が終わるまでキーを判定しない。

// 全キーを校正前に戻して再校正を始める。実際の基準値測定は matrix_scan_custom() が
// EC_CALIBRATION_DELAY_MS 待ってから、各キー EC_CALIBRATION_SAMPLES 回の平均で行う。
// 閾値やタイミングを変えると基準値も変わりうるので、それらを変更したときにも呼ぶ。
static void calibrate(void) {
    for (unsigned k = 0; k < EC_KEYS; ++k) ec_key_reset(&keys[k]);
    calibration_start = timer_read32();
}

// 保存済みの EC 設定を読み込み、再校正を始める。keyboard_post_init_kb() から呼ばれる。
// 保存データがない・壊れている・形式が古い場合は既定値を使う。
void ec_load_config(void) {
    ec_config_defaults(&config);
    ec_config_t stored = {0};
    if (eeconfig_is_kb_datablock_valid()) {
        eeconfig_read_kb_datablock(&stored, 0, sizeof(stored));
        if (ec_config_valid(&stored)) config = stored;
    }
    config_loaded = true;
    calibrate();
}

#if REALBALL_EC_DIAGNOSTICS
// housekeeping_task_kb() から毎ループ呼ばれ、予約された保存を実行する。
// RP2040 の EEPROM はフラッシュのエミュレーションで、書き込みに時間がかかる。そのため
// 書き込みはこのメインループで行い、split RPC のコールバック内では行わない。
void ec_save_task(void) {
    if (save_pending) {
        config.checksum = ec_config_checksum(&config);
        eeconfig_update_kb_datablock(&config, 0, sizeof(config));
        save_pending = false;
    }
}
#endif

// U2 の選択線 S0〜S2 を channel（0〜7）に設定する。0〜5 が列、6 が GND。
// 3本を1回の書き込みで同時に変え、途中で別の列がつながらないようにする。
static void mux_select(uint8_t channel) {
    uint32_t mask = 0, value = 0;
    for (unsigned b = 0; b < 3; ++b) {
        mask |= 1u << mux_pins[b];
        if (channel & (1u << b)) value |= 1u << mux_pins[b];
    }
    gpio_put_masked(mask, value); // Pico SDK: SIO の GPIO_OUT_XOR への1回の書き込みになる。
}


// QMK の matrix_init() から起動時に1回呼ばれる。全行 LOW・放電中の状態にし、ADC を準備する。
// この時点では既定の設定で動かし、保存済みの設定は keyboard_post_init_kb() で読み込む。
void matrix_init_custom(void) {
    for (unsigned r = 0; r < 4; ++r) {
        gpio_write_pin_low(row_pins[r]);
        gpio_set_pin_output(row_pins[r]);
    }
    for (unsigned b = 0; b < 3; ++b) {
        gpio_write_pin_low(mux_pins[b]);
        gpio_set_pin_output(mux_pins[b]);
    }
    mux_select(EC_MUX_GND_CHANNEL);
    adc_init();
    adc_gpio_init(EC_ADC_PIN);
    adc_select_input(0); // ADC0 = GP26
    adc_set_clkdiv(0);
    ec_config_defaults(&config);
    calibrate();
}

// 1キーを読み取り、12 bit の ADC 値を *result に入れる。ADC がタイムアウト・エラーなら false。
// 手順はファイル冒頭の「1キーの読み取り」を参照。呼び出し時は直前の読み取りによって
// 全行 LOW・放電中になっており、戻るときも同じ状態にする。
static bool read_key(uint8_t row, uint8_t col, uint16_t *result) {
    // 1. Y6 を選択したまま放電する。
    wait_us(config.discharge_us);
    // 2. 放電を止め、settle_us 待つ。settle_us が EC_CRITICAL_US を超える場合は、前半を
    //    割り込み許可のまま待ち、最後の EC_CRITICAL_US だけ割り込みを禁止する。
    //    USB などの処理を長く止めずに、取得直前の時刻だけは正確に保つため。
    uint16_t early = config.settle_us > EC_CRITICAL_US ? config.settle_us - EC_CRITICAL_US : 0;
    if (early) {
        mux_select(col);
        wait_us(early);
    }
    // ここから放電に戻るまで割り込み禁止。割り込みで待ち時間が延びると ADC 値がずれる。
    uint32_t irq_state = save_and_disable_interrupts();
    if (!early) mux_select(col);
    wait_us(config.settle_us - early);
    // 3. 行を HIGH にして、キーの静電容量を通じて列へ電荷を送る。
    gpio_write_pin_high(row_pins[row]);
    // アンプ出力は駆動エッジから 4〜6 us かかって 0 V 付近から立ち上がる。
    // これより早く読むと信号の大半を取り逃がす。
    wait_us(config.charge_us);
    // 4. ADC の単発変換。Pico SDK の adc_read() は完了を無期限に待つので、レジスタを直接操作し、
    //    タイムアウトとエラーの確認を加えている。変換は通常約 2 us で終わる（20 us で打ち切り）。
    adc_hw->cs |= ADC_CS_START_ONCE_BITS;
    uint32_t start = time_us_32();
    while (!(adc_hw->cs & ADC_CS_READY_BITS) && (uint32_t)(time_us_32() - start) < 20) {}
    bool ok = (adc_hw->cs & ADC_CS_READY_BITS) && !(adc_hw->cs & ADC_CS_ERR_BITS);
    *result = adc_hw->result & EC_ADC_MAX;
    // 5. 列をつないだまま行を下げ、立ち下がりエッジを C7 に吸収させる。先に列を切り離すと、
    // その列が GND より低い電圧に引かれ、次のキーへ MUX を切り替える瞬間に漏れ込む。
    gpio_write_pin_low(row_pins[row]);
    wait_us(1);
    mux_select(EC_MUX_GND_CHANNEL);
    restore_interrupts(irq_state);
#if REALBALL_EC_DIAGNOSTICS
    if (!ok) ++adc_errors;
#endif
    return ok;
}

// QMK のメインループから毎回呼ばれる。この手の21キーを読み、押下中のキーのビットを立てた
// マトリクスを current_matrix に書く。戻り値は前回の内容から変化があったか。
// current_matrix はこの手の4行分（split では MATRIX_ROWS / 2 行）。QMK はこの値を
// デバウンスしてから、左右を合わせた8行のマトリクスに入れる。
bool matrix_scan_custom(matrix_row_t current_matrix[]) {
    matrix_row_t next[4] = {0};
    // 起動・再校正の直後 EC_CALIBRATION_DELAY_MS の間は、手が離れるのを待つ期間。
    // raw（診断用）だけ更新し、基準値の測定と押下判定はしない。
    bool ready_to_sample = config_loaded && timer_elapsed32(calibration_start) >= EC_CALIBRATION_DELAY_MS;
    // 同じ行のキーを押すと、押していないキーの raw が下がる。その値へ基準値が追従すると、
    // 離したときに押下と誤判定するため、この手のどれかを押している間は追従を止める。
    bool track = true;
    for (uint8_t k = 0; k < EC_KEYS; ++k) track &= !keys[k].pressed;
    for (uint8_t k = 0; k < EC_KEYS; ++k) {
        uint8_t row = k / MATRIX_COLS, col = k % MATRIX_COLS;
        uint16_t raw;
        if (read_key(row, col, &raw)) {
            if (ready_to_sample) ec_key_sample(&keys[k], raw, config.press[k], config.release[k], track);
#if REALBALL_EC_DIAGNOSTICS
            else keys[k].raw = raw;
#endif
        } else {
            // ADC が失敗したキーが押されたまま残らないよう、解放扱いにする。
            keys[k].pressed = false;
        }
#if !REALBALL_EC_DIAGNOSTICS || !defined(REALBALL_EC_SERVICE)
        // REALBALL_EC_SERVICE が有効な場合は誤入力を防ぐため、押下状態を QMK に渡さない。
        if (keys[k].pressed) next[row] |= (matrix_row_t)1 << col;
#endif
    }
    bool changed = memcmp(next, current_matrix, sizeof(next)) != 0;
    memcpy(current_matrix, next, sizeof(next));
    return changed;
}

#if REALBALL_EC_DIAGNOSTICS
static uint16_t get16(const uint8_t *p) { return p[0] | (uint16_t)p[1] << 8; }
static void put16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }

// EC 診断コマンドを1つ処理し、32 バイトの応答を作る。Master側ではraw_hid_receive_kb() から、
// Slave側では split RPC（realball.c の ec_rpc()）から呼ばれる。
//
// 要求: [0..2] 52 42 01（識別子 'R' 'B' とバージョン）、[3] 対象の手（0=左, 1=右, 2=USB 側）、
//       [4] コマンド（enum ec_command_id）、[5] キー番号 0〜20、[6..] 引数
// 応答: [4] ステータス（enum ec_status）、[5] コマンド。続いて、どのコマンドでも
//       この手の状態と、[5] で指定したキーの測定値を入れる（下の put16 の並びを参照）。
// 変更はすべて RAM 上で行い、EEPROM へは EC_CMD_SAVE で保存するまで書き込まない。
void ec_command(const uint8_t request[32], uint8_t response[32]) {
    uint8_t cmd = request[4], index = request[5];
    uint8_t status = EC_STATUS_OK;
    memset(response, 0, 32);
    response[0] = 0x52; response[1] = 0x42; response[2] = 1;
    response[3] = request[3]; response[5] = cmd;
    if (request[0] != 0x52 || request[1] != 0x42 || request[2] != 1 || index >= EC_KEYS) {
        response[4] = EC_STATUS_INVALID_REQUEST;
        return;
    }
    // 保存の実行待ちの間は、保存される内容が変わらないよう状態取得以外を断る。
    if (save_pending && cmd != EC_CMD_GET_STATE) status = EC_STATUS_SAVE_PENDING;
    else switch (cmd) {
        case EC_CMD_GET_STATE: break; // 状態と指定キーの測定値を読むだけ。
        case EC_CMD_SET_THRESHOLDS: { // キー index の閾値を変更する。
            uint16_t press = get16(request + 6), release = get16(request + 8);
            if (!ec_thresholds_valid(press, release)) status = EC_STATUS_INVALID_REQUEST;
            else { config.press[index] = press; config.release[index] = release; }
            break;
        }
        case EC_CMD_CALIBRATE:
            calibrate(); // 全キーから手を離して実行する。
            break;
        case EC_CMD_SAVE:
            save_pending = true; // 書き込みは ec_save_task() が行う。
            break;
        case EC_CMD_RESET_DEFAULTS:
            ec_config_defaults(&config); // RAM のみ変更する。
            calibrate();
            break;
        case EC_CMD_SET_TIMING: { // 走査タイミングを変更する。値が変わるので再校正する。
            ec_config_t candidate = config;
            candidate.discharge_us = get16(request + 6);
            candidate.settle_us = get16(request + 8);
            candidate.charge_us = get16(request + 10);
            candidate.checksum = ec_config_checksum(&candidate);
            if (!ec_config_valid(&candidate)) status = EC_STATUS_INVALID_REQUEST;
            else { config = candidate; calibrate(); }
            break;
        }
#ifdef REALBALL_EC_SCANTEST
        case EC_CMD_SET_SCAN_MODE: // 放電方式は行 LOW → MUX Y6 のみサポートする。
            if (request[6] != EC_MODE_MUX_GND_ROW_FIRST) status = EC_STATUS_INVALID_REQUEST;
            else calibrate();
            break;
#endif
        default: status = EC_STATUS_INVALID_REQUEST;
    }
    // ready: 全キーの校正が終わっているか。
    bool ready = true;
    for (unsigned k = 0; k < EC_KEYS; ++k) ready &= keys[k].samples == EC_CALIBRATION_SAMPLES;
    response[4] = status;
    response[6] = is_keyboard_left() ? 0 : 1; // 実際に応答した手。
    response[7] = ready;
    response[8] = index;
    response[9] = keys[index].pressed;
    put16(response + 10, keys[index].raw);
    put16(response + 12, keys[index].baseline);
    put16(response + 14, config.press[index]);
    put16(response + 16, config.release[index]);
    put16(response + 18, config.discharge_us);
    put16(response + 20, config.settle_us);
    put16(response + 22, config.charge_us);
    for (unsigned i = 0; i < 4; ++i) response[24 + i] = adc_errors >> (8 * i);
    response[28] = save_pending;
#ifdef REALBALL_EC_SERVICE
    response[29] = 1; // キー入力の送信が無効であることを示す。
#endif
    response[30] = EC_MODE_MUX_GND_ROW_FIRST;
}
#endif // REALBALL_EC_DIAGNOSTICS
