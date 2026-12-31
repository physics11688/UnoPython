# UnoPython v0.12 — Arduino UNO R4 WiFi

**Arduinoで、Pythonのように電子工作を学ぼう。**

UnoPythonは、UNO R4 WiFiのRA4M1上で動く小さなPython 3サブセットのインタプリタです。MicroPythonそのものではありませんが、GPIO、センサー、サーボ、Wi-Fi、HTTP、Webサーバー、BLEをPython風のコードで操作できます。ESP32-S3の純正接続用ファームウェアはそのまま使用します。

> [!TIP]
> 🐣 **初めての人には [UnoOS](https://github.com/physics11688/UnoOS) をおすすめします。** エディタとUnoPythonがひとつになっていて、アプリからそのまま書き込めます。Arduino IDEは要りません。このページは、UnoPythonだけを使う人と開発する人のためのものです。

| 💡 光らせる | 🎛️ 測る | 🦾 動かす | 📶 つなぐ |
|:-:|:-:|:-:|:-:|
| LED・PWM | センサー・ボタン | サーボ | Wi-Fi・Web・BLE |

## 🚀 まずは使ってみる

ファームウェアを書き込んだUNO R4 WiFiをUSBで接続し、115200 baudのシリアルモニタを開きます。

```python
from machine import Pin
led = Pin(13, Pin.OUT)
led.on()
```

3行で内蔵LEDが点灯します。続けて `led.off()` と入力すると消灯します。

**初めての人は [入門ガイド](docs/quickstart.md) へ。** 書き込み方法から、LEDを光らせるまで説明しています。

## 📚 マニュアル

| 読みたい内容 | ページ |
|---|---|
| 初めて使う・インストール・プログラムを送る | [入門ガイド](docs/quickstart.md) |
| 何ができるか、各関数の使い方・引数・戻り値 | [APIリファレンス](docs/api.md) |
| LED、ボタン、センサー、Web、サーボなどの実習 | [実習ガイド](docs/lessons.md) |
| Pythonとの違い、メモリ上限 | [対応するPython構文](docs/python.md) |
| エラーが出た、接続できない、止まらない | [困ったとき](docs/troubleshooting.md) |
| 今後の機能候補 | [開発ロードマップ](docs/roadmap.md) |
| ソース構成、技術仕様、歴代バージョン・テスト | [技術資料・開発履歴](docs/technical-notes.md) |

## ✨ 搭載機能

- Python風の変数、繰り返し、条件分岐、関数、リスト、辞書、クラス、単一継承、スライス、内包表記、例外処理
- GPIO・PWM・ADC・DAC・サーボ（最大4台）・GPIO割り込み・I2C・SPI・UART
- 基板の12×8 LEDへの文字・絵、メロディー、カラーLEDテープ（NeoPixel）、温湿度（DHT11/22）、超音波の距離、インターネットで合わせる時計
- Wi-Fi（STA / AP）、TCP・UDP、HTTP/HTTPSクライアント、内蔵Webサーバー
- BLE UART風のペリフェラル通信
- USBシリアルからの対話実行、プログラム転送、EEPROM保存と自動実行

## v0.12：高速化と安定化

- forループで変数の保存場所を再利用。変数探索順を改善し、VMの静的サイズ（当時、ホストsizeof 6416 B）を増やさず繰り返し処理を効率化。
- USB転送は固定2.8秒待機をなくし、完了IDでプログラム出力と実際の完了を区別。長い出力も小さなバッファで表示。転送前にコードの容量や制御文字等を検査。
- Ctrl+Cを受け付けたときにサーボの信号を解除（従来正常終了時のdetachは引き続き推奨）。安全機器の非常停止を代替するものではありません。
- APIリファレンス、入門、実習ガイド、困ったときのマニュアルを整備。記載した有限実行コード例は模擬ハードウェアで実行するCIを追加。

- VMの値を16バイトから12バイトへ圧縮。インデントの終端を事前計算し、整数演算とコレクションのコピーを効率化。ホストのVM単体は6448 Bから5984 Bへ縮小。スクリプトや変数などの上限は維持。
- REPLの `:mem` で文字列・bytes・コレクションの使用量とピーク、取得可能な場合はスタックとヒープの最小観測間隔を表示。

まだ実機でのUSB応答、サーボ停止のタイミングや処理速度は未確認です。

## ファームウェア

Python 3と、Arduino IDE 2またはArduino CLIを準備して、リポジトリ直下で実行してください。

```sh
py tools/build.py --port auto        # Windows
python3 tools/build.py --port auto   # macOS / Linux
```

標準は軽量なWi-Fi＋BLE併用版（小型の専用無線ドライバ）。`auto` は接続中のボードを探します。`COM5` や `/dev/cu.usbmodem...` のように直接指定もできます。Arduinoの公式ライブラリを使う大きい版は `--official-radio` を追加してください。書き込みを行わずビルドだけ行う場合は `--port auto` を外します。Arduino IDEでの手順も[入門ガイド](docs/quickstart.md)にあります。

### サイズ（UNO R4 WiFi向けクロスコンパイル実測）

| プロファイル | Flash | 静的RAM |
|---|---:|---:|
| Wi-Fi＋BLE・公式無線ライブラリ版（`--official-radio`） | 163,760 B | 19,288 B |
| Wi-Fi＋BLE・標準 | 137,232 B | 16,816 B |
| Wi-Fiのみ・標準 | 131,848 B | 16,600 B |
| BLEのみ・標準 | 131,344 B | 16,512 B |

UNO R4 WiFiはFlash 256 KiB、SRAM 32 KiB。静的RAMの数値に実行時スタック・ヒープは含みません。

[全10ジョブのCI成功（v0.11）](https://github.com/physics11688/UnoPython/actions/runs/52921561141)。VMの回帰試験765件、専用無線ドライバの模擬試験、UNO R4向けビルドに成功。**物理ボードの無線通信・タイマー競合・長時間運転は未検証**です。無線の同時利用は対象外。実験版で問題があれば標準版に戻せます。

## お願い

小さなメモリで動作させるため、すべてのPython/MicroPythonライブラリを使えるわけではありません。実習では先に有限回のサンプルで確認し、ネットワーク教材をインターネットに公開しないでください。
