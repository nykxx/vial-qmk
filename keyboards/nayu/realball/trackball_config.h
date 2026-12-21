// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef REALBALL_TRACKBALL_CONFIG_H
#define REALBALL_TRACKBALL_CONFIG_H

// トラックボールの初期値。ここを編集して再ビルドし、左右両方に書き込む。
// Vial の User タブにある TB_* キーでも変更できる。詳しくは README.md を参照。
// TB_SAVE で保存済みなら、その値が優先される。ファイルの値に戻すには TB_RESET → TB_SAVE。

// 感度: 200〜3200、200 刻み。大きいほど同じボールの動きで遠くまで移動する。
#define REALBALL_TRACKBALL_CPI 800

// 回転: 0 / 90 / 180 / 270 度。90 度では (X, Y) → (Y, -X)。
#define REALBALL_TRACKBALL_ROTATION 0
// 回転後の画面上の左右・上下を反転する。0=通常、1=反転。
// 左右だけを逆にしたい場合は INVERT_X を 1 にする。
#define REALBALL_TRACKBALL_INVERT_X 1
#define REALBALL_TRACKBALL_INVERT_Y 0

// スクロール: 何カウントでホイール1目盛りにするか（1〜64）。小さいほど速い。
// 左は常時スクロール。右は TB_SCROLL を押している間、または TB_SCR_TOG を ON にした間だけスクロールになる。
#define REALBALL_TRACKBALL_SCROLL_DIVISOR 16
// 速く回したあとの慣性スクロール。0にするとボールを止めた時点でスクロールも止まる。
#define REALBALL_TRACKBALL_SCROLL_INERTIA 1
// カーソルの方向補正後、スクロールだけに追加する反転。0=通常、1=反転。
// Y=1 は下向きのカーソル移動を、ホイールの下スクロールに対応させる。
#define REALBALL_TRACKBALL_SCROLL_INVERT_X 0
#define REALBALL_TRACKBALL_SCROLL_INVERT_Y 1

// 円を描くように回し続けるとカーソルが上下に流れていく現象の補正。
// センサーが親指のちょうど反対側にないため、ボール上で描いた軌跡の面積に比例して
// センサーの読み取りがずれる（ケースでは親指の向きとセンサーの向きが約 24° ずれている）。
// 値は「描いた面積 1 mm² あたり、何 µm ずれるか」（= 0.001 mm⁻¹ 単位）。センサーの生の X / Y 方向で指定する。
// 理論値は 2 × sin(24°) / ボール半径 17 mm ≈ 0.047 mm⁻¹ → 47。0 で補正なし。範囲は −300〜300。
// 1 レポートの補正は、そのレポートの移動量の 25 % までに抑える（曲がり角で効きすぎないように）。
// 調整: カーソルで時計回りの円を何周か描き、まだ上がっていくなら Y を大きく、下がっていくなら小さくする。
// 左右にも流れる場合は X を少しずつ（±10 程度から）試す。
#define REALBALL_TRACKBALL_CIRCLE_DRIFT_X 0
#define REALBALL_TRACKBALL_CIRCLE_DRIFT_Y 47
// 面積を測る基準点が、カーソルの位置を何 mm 遅れて追いかけるか（ボール表面上の距離、1〜50）。
// 親指がボール上を行き来できる範囲を想定。大きいほど大きな円まで正確に拾うが、
// まっすぐ動かしたあとに曲がったときの余計な補正も増える。
#define REALBALL_TRACKBALL_CIRCLE_DRIFT_REACH_MM 10

#if REALBALL_TRACKBALL_CIRCLE_DRIFT_X < -300 || REALBALL_TRACKBALL_CIRCLE_DRIFT_X > 300 || REALBALL_TRACKBALL_CIRCLE_DRIFT_Y < -300 || REALBALL_TRACKBALL_CIRCLE_DRIFT_Y > 300
#    error "REALBALL_TRACKBALL_CIRCLE_DRIFT_X/Y must be -300..300"
#endif
#if REALBALL_TRACKBALL_CIRCLE_DRIFT_REACH_MM < 1 || REALBALL_TRACKBALL_CIRCLE_DRIFT_REACH_MM > 50
#    error "REALBALL_TRACKBALL_CIRCLE_DRIFT_REACH_MM must be 1..50"
#endif
#if REALBALL_TRACKBALL_CPI < 200 || REALBALL_TRACKBALL_CPI > 3200 || REALBALL_TRACKBALL_CPI % 200 != 0
#    error "REALBALL_TRACKBALL_CPI must be 200..3200 in steps of 200"
#endif
#if REALBALL_TRACKBALL_ROTATION != 0 && REALBALL_TRACKBALL_ROTATION != 90 && REALBALL_TRACKBALL_ROTATION != 180 && REALBALL_TRACKBALL_ROTATION != 270
#    error "REALBALL_TRACKBALL_ROTATION must be 0, 90, 180 or 270"
#endif
#if REALBALL_TRACKBALL_SCROLL_DIVISOR < 1 || REALBALL_TRACKBALL_SCROLL_DIVISOR > 64
#    error "REALBALL_TRACKBALL_SCROLL_DIVISOR must be 1..64"
#endif
#if REALBALL_TRACKBALL_SCROLL_INERTIA != 0 && REALBALL_TRACKBALL_SCROLL_INERTIA != 1
#    error "REALBALL_TRACKBALL_SCROLL_INERTIA must be 0 or 1"
#endif
#if (REALBALL_TRACKBALL_INVERT_X != 0 && REALBALL_TRACKBALL_INVERT_X != 1) || (REALBALL_TRACKBALL_INVERT_Y != 0 && REALBALL_TRACKBALL_INVERT_Y != 1) || (REALBALL_TRACKBALL_SCROLL_INVERT_X != 0 && REALBALL_TRACKBALL_SCROLL_INVERT_X != 1) || (REALBALL_TRACKBALL_SCROLL_INVERT_Y != 0 && REALBALL_TRACKBALL_SCROLL_INVERT_Y != 1)
#    error "Trackball inversion settings must be 0 or 1"
#endif

#endif // REALBALL_TRACKBALL_CONFIG_H
