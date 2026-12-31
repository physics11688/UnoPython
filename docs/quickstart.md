# 入門ガイド：最初のLEDを光らせよう

[トップ](../README.md) · [API](api.md) · [実習](lessons.md) · [困ったとき](troubleshooting.md)

## 1. 準備するもの

- Arduino UNO R4 WiFi（UNO R3やUNO R4 Minimaとは異なります）
- データ通信できるUSB-Cケーブル
- PC（Windows、macOS、Linux）、Arduino IDE 2

最初はLEDやセンサーを別途買う必要はありません。本体の内蔵LEDを使います。

## 2. UnoPythonを書き込む（最初の1回）

一般的なArduinoのスケッチではなく、UnoPythonというインタプリタをArduinoに書き込みます。以降、Python風のプログラムをUSBシリアルで送るだけです。

### 方法A：Arduino IDEを使う

1. [リポジトリ](https://github.com/physics11688/UnoPython) の「Code → Download ZIP」からダウンロードし、展開します。
2. Arduino IDEのボードマネージャーから **Arduino UNO R4 Boards** をインストールします。検証済みバージョンは1.6.0です。
3. ライブラリマネージャーから **Servo**（検証済み1.3.0）をインストールします。
4. フォルダ内の `UnoPython/UnoPython.ino` を開きます。同じフォルダ内の.cpp/.hファイルも必要です。
5. ボードを **Arduino UNO R4 WiFi**、ポートを接続したボードに設定します。
6. 「書き込み」（右矢印）を押し、終了を待ちます。

この方法の初期設定はWi-Fi版です。BLEも使う場合は下記の軽量CLI版がおすすめです。IDEでBLE機能を有効にする設定は[技術資料](technical-notes.md)を参照してください。

### 方法B：軽量ファームウェアを使う（Wi-Fi＋BLE）

[Python 3](https://www.python.org/downloads/) と、Arduino IDE 2（またはArduino CLI）をインストールしたPCで、リポジトリのフォルダに移動します。ボードをUSBでつないでから、使っているOSの行を実行します。ボードを探し、ビルドして書き込みます。

| OS | 開くアプリ | コマンド |
|---|---|---|
| Windows | PowerShell | `py tools/build.py --port auto` |
| macOS | ターミナル | `python3 tools/build.py --port auto` |
| Linux | ターミナル | `python3 tools/build.py --port auto` |

ボードが見つからない、または複数つないでいるときは、`auto` の代わりにポート名を書きます。Windowsは `COM5`、macOSは `/dev/cu.usbmodem...`、Linuxは `/dev/ttyACM0` のような名前で、Arduino IDEの「ツール → ポート」で確認できます。最初は固定バージョンのコアとライブラリを取得するので時間がかかります。普段のArduino IDEの環境は変更しません。

- **置き場所**: ホームディレクトリの下ならどこでも構いません。Windowsで日本語のユーザー名や長いパスのときは、ビルド中だけ `U:` などの空いているドライブ文字を自動で割り当て、終わると外します。
- **macOS（M1以降）**: コンパイラがIntel版のため、Rosettaが必要です。まだなければ `softwareupdate --install-rosetta` を実行します。

| ビルドの選択 | 指定 |
|---|---|
| 標準軽量（おすすめ） | オプションなし |
| Wi-Fiのみ | `--profile wifi` |
| BLEのみ | `--profile ble` |
| 公式の無線ライブラリ版（大きい） | `--official-radio` |

`--port` がなければ書き込みをせずバイナリを作ります。どの版も実機での無線は未検証です。標準版でうまくつながらないときは、公式ライブラリ版も試してください。

## 3. 1行ずつ実行してみよう

Arduino IDEの「シリアルモニタ」を開き、速度を **115200 baud**、改行設定を **Newline（LF）** にします。起動後 `>>> ` が表示されます。見えなければボードのリセットボタンを押します。

入力欄から以下を1行ずつ送ります。見本の `>>>` は入力しません。

<!-- doc-test: {"name":"first-calculation","output":"5\n"} -->
```python
print(2 + 3)
```

`5` が表示されたら成功です。

<!-- doc-test: {"name":"first-led","output":"1\n0\n"} -->
```python
from machine import Pin
led = Pin(13, Pin.OUT)
led.on()
print(led.value())
led.off()
print(led.value())
```

点灯、1の表示、消灯、0の表示が順に起きます。

## 4. 複数行のプログラム：3回点滅

ループ、関数、クラスはまとめて送る必要があります。シリアルモニタに `:paste` を送信してから、次のコードをインデント（行頭の空白）を保って貼り付けます。最後に `:end` を送信します。

<!-- doc-test: {"name":"first-blink","output":"done\n"} -->
```python
from machine import Pin
from time import sleep_ms
led = Pin(13, Pin.OUT)
for i in range(3):
    led.on()
    sleep_ms(500)
    led.off()
    sleep_ms(500)
print("done")
```

`[OK]` が表示されたら正常終了です。行頭の空白は半角スペース4つを推奨します。

## 5. .pyファイルから実行する

PC上で作成したファイルは付属の転送ツールを使うと便利です。Arduino IDEのシリアルモニタを閉じ、リポジトリ直下で以下を実行します。

```sh
# Windows
py -m pip install pyserial
py tools/upload.py auto examples/blink.py

# macOS / Linux
python3 -m pip install pyserial
python3 tools/upload.py auto examples/blink.py
```

1行目は最初の1回だけ必要です。macOS/Linuxで `externally-managed-environment` と出たら、`python3 -m venv .venv` と `source .venv/bin/activate` を実行してからやり直します。`auto` の代わりにポート名も指定できます。v0.12では転送前に行数、文字数、制御文字、インデントなどをチェックし、ボードの起動に合わせて自動で同期します。長時間動くサーバーや無限ループは `--store` で転送だけ行い、シリアルモニタを開いて `:run` と入力すると起動できます。保存済みプログラムは電源投入時に自動実行されるため、まず有限回のコードを試してから保存してください。

## 6. REPL（対話画面）の操作

| 入力 | すること |
|---|---|
| `:paste` | 複数行入力を開始 |
| `:end` | 入力を終えて実行 |
| `:store` | 入力を終えてRAMに保持（実行しない） |
| `:run` | RAM上のプログラムを再実行 |
| `:list` | RAM上のプログラムを表示 |
| `:save` | RAM上のプログラムをEEPROMに保存。次回から自動起動 |
| `:load` | EEPROMから読み込む（実行しない） |
| `:erase` | 保存プログラムの自動起動を無効化 |
| `:reset` | 変数、ソケット、サーボ、BLEなどを初期化 |
| `:help` | コマンド一覧 |
| Ctrl+C | プログラムを停止、v0.12ではサーボも解除（対応端末が必要） |

`:reset` はWi-Fi接続や通常GPIO出力まで初期化するものではありません。v0.12ではCtrl+Cを受け付けたときサーボ信号を停止して枠を解放します。v0.11以前は `detach()` または `:reset` が必要です。無線などネイティブ処理中は停止の反映が遅れる場合があり、物理的な非常停止の代わりにはなりません。

Ctrl+Cを送る端末の例（IDEのモニタを閉じてから実行）:

```sh
python -m serial.tools.miniterm COM5 115200 --raw --eol LF
```

保存された自動起動をスキップしたい場合、起動後2秒の間にシリアル入力を送ります。保存をやめたい場合は `:erase` を実行。保存は2か所を交互に使うため、保存中に電源が切れても1つ前の保存内容が残ります（実機未検証）。同じ内容の再保存では書き換えません。書き換え寿命はあるので、動作を確認してから保存しましょう。Wi-Fiパスワードを含むコードを保存すると平文で残ります。

## 次にやってみる

- [実習ガイド](lessons.md)：ボタン、明るさ、センサー、サーボ、スマホでLED操作
- [APIリファレンス](api.md)：各モジュールの使い方
- [困ったとき](troubleshooting.md)：エラーと対処法
