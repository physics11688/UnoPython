# 困ったとき

[トップ](../README.md) · [入門](quickstart.md) · [API](api.md)

## まずこの3つ

1. 内蔵LEDの短いプログラムで確認。
2. エラーに表示された行番号とメッセージを読む。
3. 途中まで変更されたピンや通信の状態を必要に応じて戻してから、もう一度実行。

## よくある症状

| 症状 | 確認すること |
|---|---|
| PCがArduinoを認識しない | データ通信対応USBケーブル、別USBポート、正しいボード（UNO R4 WiFi） |
| `>>>` が出ない | 115200 baud、LF、ボードを再起動。誤ったシリアルポートや他アプリによる占有も確認 |
| 入力が表示されない | UnoPythonは入力をエコーしない。シリアルモニタの入力欄を使う |
| `expected indented block` / `unexpected indentation` | `:paste` でまとめて転送、半角スペース4つでインデント |
| `unknown name` / `unknown attribute` | 綴り、import、[対応API](api.md)。関数・クラス定義は同じスクリプトに置く |
| `unknown module` | 内蔵モジュールのみ。PC用Pythonパッケージはそのままでは使えない |
| `variable table full` / `string pool full` | [容量制約](python.md)を確認、短いコードに分ける。必要なら `:reset` |
| `collection pool full` 等 | リスト・辞書・インスタンス共用容量を確認。値を増やし続けず、測定ごとに整理 |
| `Line too long` / `Program too large` | 1行191B、全体2047B、有効行96以下（UnoOSでは16,383B、500行）。Pythonの複数行式は未対応 |
| `not enough memory for this nesting` | 関数・ブロック・かっこの入れ子に対してSRAMの残りが不足。式を分けて変数に入れる、呼び出しを浅くする |
| `Save failed` | 保存領域への書き込みに失敗。1つ前の保存内容は残る。もう一度 `:save` |
| `KeyboardInterrupt` | Ctrl+Cによる停止。データは一部残る場合あり |
| `Wi-Fi connection failed` | SSID、パスワード、無線プロファイル、ESP32-S3純正接続用ファームウェアを確認 |
| BLEが初期化できない | BLE対応のビルドか、Wi-Fi接続/APを停止済みかを確認 |
| HTTPで読めない | URL、ポート、同じLAN、相手のサーバー、証明書を確認。秘密情報を送らない |
| Webがスマホから見えない | ArduinoのAP/LANに接続し、表示IPへhttp://でアクセス。ルートとポートを確認 |
| サーボが動き続ける | `detach()` または `:reset`。必要に応じて安全に電源停止。v0.12のCtrl+Cはサーボ解除を行う（実機未検証）、v0.11以前は行わない |
| `sensor did not answer` | 電源、GND、信号線、ピン番号。DHTは2秒以上あけて読む。dht11とdht22の取り違え |
| `sound unavailable` | タイマーの空きがない。使い終わったサーボを `detach()` する |
| `time server did not answer` | Wi-Fiがインターネットにつながっているか、UDP 123番が止められていないか |
| 無線が不安定 | `--official-radio` を付けてビルドし、公式ライブラリ版と比べる |

実行時エラーはプログラムの先頭から全部を取り消しません。問題が残っていれば `:reset` でVMの状態・ソケット・サーボ・BLEをクリアできます（通常GPIOやWi-Fiはそのまま）。関数呼び出しやループでのエラーも表示された行を確認しましょう。

## 止める・保存を取り消す

無限ループはCtrl+Cを送れるシリアル端末で中断。Arduino IDEのシリアルモニタから生のCtrl+Cを送れない場合は、IDEのモニタを閉じて付属のPython端末を使います。

```sh
python -m serial.tools.miniterm COM5 115200 --raw --eol LF
```

止まらない場合はボードのリセットボタンを使用。保存済みのコードが起動する場合、起動後2秒の間に入力を送ってスキップし、`:erase` で自動起動を無効化できます。保存内容を安全に消去する機能ではありません。

## 問題を報告するとき

[GitHub Issues](https://github.com/physics11688/UnoPython/issues) に以下を添えると直しやすくなります。

- ファームウェア版とプロファイル（標準/専用ドライバ、Wi-Fi/BLE/併用）
- OS、Arduino Core/接続用ファームウェアの版
- できるだけ短い再現コード、エラー全文、配線と期待した結果
- 何回試して何回起きたか、リセット後も起きるか

Wi-Fiパスワードや個人情報は掲載しないでください。
