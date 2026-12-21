# Realball / Vial

Realball は、左右に PAW3395 トラックボールを搭載可能な42キーの静電容量式分割キーボードです。LED の実装有無でファームウェアをわけていますが、LED処理の有無だけの差です。

| 機種 | 電極基板 | ビルドコマンド | USB VID:PID |
| --- | --- | --- | --- |
| [Realball](standard/keyboard.json) | LED なし | `make nayu/realball:vial` | `FEED:5243` |
| [Realball RGB](rgb/README.md) | キーごとの RGB バックライト付き | `make nayu/realball/rgb:vial` | `FEED:5244` |

## ビルドと書き込み

1. [配布用 UF2](../../../firmware/README.md)を確認し、対応する UF2 を用意します。自分でビルドする場合は、リポジトリのルートで上記の表のコマンドを実行します。
2. 片側の RP2040-Tiny を BOOTSEL モードで USB 接続し、表示された `RPI-RP2` ドライブに選んだ UF2 をコピーします。
3. もう片側にも同じ UF2 を書き込みます。左右はファームウェアが自動で判別します。
4. キーボードの電源投入時は、キースイッチを押さないようにしてください。起動直後の状態で静電容量の基準値を測るため、押下状態でキャリブレーションされるとキー入力に支障が出ます。

## Vial での設定

アンロックするには、左手の SW6（最上段の外側）と SW19（親指の内側）を同時に押します。キーマップは8レイヤーです。

左のボールはスクロール、右のボールはカーソル移動に使います。Vial の **User** タブから `TB_*` キーを割り当てると、感度や方向を変更できます。`TB_SAVE` で設定を保存します。[初期値](trackball_config.h)に戻して保存するには、`TB_RESET`、`TB_SAVE` の順に押してください。

## EC 診断の切り替え

両機種とも標準で EC 診断が有効です。専用の Raw HID コマンドで各キーの測定値を読み取れます。閾値の変更や再校正、設定の保存には Vial のアンロックが必要です。

診断機能を無効にする場合は、機種に合わせて次のコマンドでビルドし、左右に同じ UF2 を書き込んでください。

```sh
make nayu/realball:vial EXTRAFLAGS=-DREALBALL_EC_DIAGNOSTICS=0
make nayu/realball/rgb:vial EXTRAFLAGS=-DREALBALL_EC_DIAGNOSTICS=0
```

無効にしても、起動時の保存済み EC 設定の読み込みと自動校正、通常のキー走査、Vial のキーマップ編集は引き続き使えます。
