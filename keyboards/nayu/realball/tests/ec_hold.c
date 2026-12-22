// SPDX-License-Identifier: GPL-2.0-or-later
// realball/ で実行: cc ec_core.c tests/ec_hold.c -o /tmp/ec_hold && /tmp/ec_hold
#include "../ec_core.h"
#include <assert.h>

static ec_key_t key;

static void sample(int delta, unsigned count) {
    while (count--) ec_key_sample(&key, 1000 + delta, 300, 150, !key.pressed);
}

int main(void) {
    // RGB 版の閾値。弱い誤押下中に 1〜2 回だけ強い信号があっても復帰する。
    for (unsigned burst = 1; burst <= 2; ++burst) {
        ec_key_reset(&key);
        sample(0, EC_CALIBRATION_SAMPLES);
        sample(350, 2000);
        sample(600, burst);
        assert(key.hold_peak == 0 && key.weak == 1999 - burst);
        sample(350, EC_WEAK_PRESS_SAMPLES - key.weak);
        assert(!key.pressed && key.baseline == 1350);
    }

    // 実際に押し込んだときは、3 回目でそれまでのカウントを消す。
    ec_key_reset(&key);
    sample(0, EC_CALIBRATION_SAMPLES);
    sample(550, 4001);
    sample(1200, 2);
    assert(key.weak == 3998);
    sample(1200, 1);
    assert(key.weak == 0 && key.hold_peak == 1200);
    sample(550, 196);
    assert(key.pressed && key.baseline == 1000);
    sample(0, 1);
    assert(!key.pressed);

    // 再押下の初回も含めて 3 回。確定後の突出でも長押しの基準を引き上げない。
    sample(740, 3);
    assert(key.hold_peak == 740);
    sample(1200, 2);
    sample(550, EC_WEAK_PRESS_SAMPLES * 2);
    assert(key.pressed && key.hold_peak == 740 && key.weak == 0);
    sample(365, EC_WEAK_PRESS_SAMPLES);
    assert(!key.pressed && key.baseline == 1365);
}
