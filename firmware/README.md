# Realball / Realball RGB 用ファームウェア

RP2040-Tiny 搭載の有線モデル用FWです。

| LED の実装 | 使用するファイル | Vial での表示 |
| --- | --- | --- |
| なし（RGB 基板で LED 未実装の場合を含む） | `nayu_realball_standard_vial.uf2` | Realball |
| あり | `nayu_realball_rgb_vial.uf2` | Realball RGB |

## 書き込み

1. GitHub の Releases で対象の `realball-v` から始まるタグを開き、Assets から上の表にある UF2 を1つダウンロードします。
2. 片側の RP2040-Tiny を BOOTSEL モードで USB 接続し、表示された `RPI-RP2` ドライブに UF2 をコピーします。
3. もう片側にも同じ UF2 を書き込みます。起動時は静電容量の基準値を測るため、キーから手を離してください。

Vial のアンロックには、左手の SW6（最上段の外側）と SW19（親指の内側）を同時に押しつづけます。
