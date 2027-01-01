# 技術資料・開発履歴（v0.1〜v0.11）

[トップに戻る](../README.md) · [現行API](api.md) · [入門](quickstart.md)

各版の設計と制限を記録した旧READMEです。古いバージョン固有の記述については現行APIリファレンスを優先してください。

Python 3 の一部を RA4M1 上で直接解釈する、小型の独立インタプリタの試作版です。MicroPythonそのものではありません。ESP32-S3 の純正ファームウェアは維持し、Arduino Core と WiFiS3 を使用します。Arduino公式の Servo ライブラリ（Renesas対応版）が必要です。Python側は追加ライブラリ不要です。

**検証状況:** v0.11はPC上で通常・軽量数学版とも765件（500回のREPL反復を含む）のASan/UBSanテストに成功。Arduino UNO R4 WiFiの実ビルド結果はGitHub Actionsを参照。電波通信・実機での長時間運転・スタック使用量は未検証です。

## 1. ファームウェアの書き込み

### 推奨：軽量ファームウェア（純正無線ドライバ）

Arduino CLIとPython 3をインストールし、リポジトリ直下で実行します。初回は専用のArduino Core 1.6.0・Servo 1.3.0・ArduinoBLE 2.1.1を `build/arduino-toolchain` にインストールします。普段使うArduino IDEのコアは変更しません。

```sh
python3 tools/build.py
```

既定はWi-Fi＋BLE版です。書き込みまで行う例（ポートは実機に合わせる）:

```sh
python3 tools/build.py --port COM5
```

- `--profile wifi` / `--profile ble` / `--profile combined`（既定）
- `--full-math`: 標準の倍精度数学関数・10進変換を使用。
- `--native-backtrace`: ArduinoのネイティブHardFault診断を保持。
- `--no-lto`: 通常のリンク方式（サイズ増加）。ビルド環境による問題の切り分け用。

CIの成功したcompactジョブからビルド済みファームウェアも取得できます。Wi-FiとBLEは両方収録して切替可能ですが、同時通信および実機での切替は未検証です。

### 専用無線ドライバ（標準）

標準の無線はWiFiS3の高レベルソケット実装とArduinoBLEを経由せず、UNO R4 WiFiのESP32-S3純正接続用ファームウェアを公式の低レベルModem経由で操作する。ArduinoBLEのインストールは不要。`--official-radio` を付けると、WiFiS3とArduinoBLEを使う大きい版になる。どちらもPython APIは同じ。Arduino IDEで直接ビルドした場合は公式ライブラリを使う。

- Wi-Fi: TCP・UDP・TLS（純正のルートCAバンドルで検証）・アクセスポイント・サーバーを維持。ソケットごとの重複受信リングを除去する。コンマや制御文字を含む資格情報、およびモデムのコマンド長上限を超える入力は拒否する。
- BLE: Nordic UART互換の固定GATTサービス、接続先1台、ATT MTU 23、送受信データ最大20バイト。ペアリング・暗号化・任意のGATT定義・セントラル・長いデータの転送には非対応。Wi-Fiとの同時使用は不可。
- PC上で、ESP32-S3純正ファームウェア（arduino/uno-r4-wifi-usb-bridge `ee9783e`）の命令処理コードと公式のModem部品に両方のドライバをつなぎ、本物のソケットで同じ操作をして比べた。Wi-Fiは162項目の結果がすべて一致し、BLEは模擬の電話から見たサービス・読み書き・通知・再接続が一致した（広告の書式、エラー番号、MTUの違いを除く）。ESP32の無線自体とTLSの暗号は模擬。
- 公式ライブラリ版では、BLEを切って入れ直すとUARTサービスが空になる不具合をこの比較で見つけ、直した。
- **実機の無線、スループット、実行時ヒープ・スタック使用量は未確認**。

### 通常版（Arduino IDE）

1. このリポジトリをクローン、またはZIPをダウンロードして展開する。
2. Arduino IDE 2 のボードマネージャから **Arduino UNO R4 Boards** をインストールする。
3. ライブラリマネージャから Arduino公式 **Servo**（Renesas対応版）をインストールする。`UnoPython/UnoPython.ino` を開く。同じフォルダ内の全ソース・ヘッダも必要。BLEを利用する場合はArduinoBLEもインストールする（下記参照）。
4. ボードを **Arduino UNO R4 WiFi**、ポートを実機に設定し、検証・アップロードする。
5. Wi-Fi機能が使えない場合は、Arduino IDEのFirmware Updaterから純正の接続用ファームウェアのバージョンを確認する。独自ESP32-S3ファームウェアの書き込みは不要。
6. シリアルモニタを115200 baud、改行あり（LF、またはCRLF）に設定する。起動時に `>>> ` が表示される。

Arduino CLIでの例（環境に応じてポートを変更）:

```sh
arduino-cli core update-index
arduino-cli core install arduino:renesas_uno
arduino-cli lib install Servo
arduino-cli compile --fqbn arduino:renesas_uno:unor4wifi UnoPython
arduino-cli upload -p COM5 --fqbn arduino:renesas_uno:unor4wifi UnoPython
```

実機ビルドではIDEのメモリ使用量表示を確認してください。RAM使用量が多すぎる場合には `UnoVM.h` 内の制限を調整する必要があります。再帰と深い式の組み合わせも実機では要検証です。

## 2. REPL（USBシリアル）

```python
>>> from machine import Pin
>>> led = Pin(13, Pin.OUT)
>>> led.on()
>>> led.off()
>>> 2**10
1024
```

1行ずつ送信すれば逐次実行します。変数やimportは次の入力に引き継がれます。インタプリタは入力文字をエコーしないので、一般のターミナルでは必要ならローカルエコーを有効にしてください。

複数行のスクリプトは `:paste` を送った後に、インデントを維持して入力し、最後に `:end` を送ります。`Ctrl+D` でも終了できます。

```
:paste
from machine import Pin
import time
led = Pin(13, Pin.OUT)
for i in range(10):
    led.toggle()
    time.sleep(0.5)
led.off()
:end
```

`:end` でその場で実行され、終了時に `[OK]` または `[ERROR]` が表示されます。無限ループの停止には生のCtrl+C（ASCII 0x03）を送信できるターミナルを使用します。Arduino IDEのシリアルモニタはCtrl+Cを送れない場合があるため、pyserial minitermなどを使ってください。停止できない場合はリセットします。WiFiS3呼出しの途中には停止できず、戻ってから反映されます。

### REPLコマンド

| コマンド | 意味 |
|---|---|
| `:paste` | 新しいスクリプトを入力（以前のRAM上プログラムを置換） |
| `:end` | 入力を終了し実行 |
| `:store` | 入力を終了しRAMに保持（実行しない） |
| `:run` | 現在のスクリプトを再実行 |
| `:list` | 現在のスクリプトを表示 |
| `:save` | RAM上のスクリプトをEEPROMに保存（起動時自動実行） |
| `:load` | 保存済みスクリプトを読み込み（実行はしない） |
| `:erase` | 保存済みスクリプトの自動実行を無効化 |
| `:reset` | VMの変数、文字列を初期化しソケットを閉じる（サーボ信号・BLEも停止する。その他のGPIO・Wi-Fi接続は変更しない） |
| `:help` | ヘルプ |

保存スクリプトは起動から2秒間にシリアル入力を検出すると自動実行をスキップします。保存プログラムが無限ループでもCtrl+Cで停止可能な設計です（実機未検証）。最初は有限ループのサンプルで確認してください。EEPROMは先頭領域を使用します。既存データと競合する可能性があり、保存の途中で電源が切れると以前のプログラムも失うことがあります。書き込み寿命があるため頻繁な保存は避けてください。`:erase` は無効化だけで、内容を安全消去しません。Wi-Fiパスワードを含むスクリプトを保存すると平文で残るため、共有機では保存しないでください。

## 3. PCからファイルを転送

Python + pyserial:

```sh
python -m pip install pyserial
python tools/upload.py COM5 examples/blink.py
```

Mac/Linuxの例:

```sh
python3 tools/upload.py /dev/ttyACM0 examples/blink.py
```

正常終了したスクリプトを保存する場合は `--save` を付けます。`--timeout 120` で実行待ちの上限を変更可能です。既定では有限実行のプログラム向けです。`--store` を指定すれば実行せず転送でき、さらに `--save` を付けるとそのままEEPROMに保存できます。接続中の他のシリアルモニタを閉じてから使ってください。長時間実行するコードは対話型ターミナルで送信してください。

```sh
python -m serial.tools.miniterm COM5 115200 --raw --eol LF
```

## 4. Pythonサブセット

- int（符号付き32bitの範囲）、float、bool、None、str（バイト列としての文字列）
- `+ - * / // % **`、比較演算、`and or not`（短絡評価）、文字列連結・添字
- 変数、単純代入、`+= -= *= /= %=`、`if/elif/else`、`while`、`for ... in range(...)`、`break`、`continue`、`pass`
- トップレベルの `def`、位置引数、`return`、簡易ローカルスコープ
- `print`（最大6引数）、`int`、`float`、`bool`、`abs`、`len`、`list`、`dict`、`sum`（数値リスト）、`min`、`max`、`str`。
- 内蔵モジュールのみ `import module`、`from module import name, name`、`as` による別名。
- コメント `#`、スペースによるインデント

構文解析は実行する行を順次評価する方式です。未実行ブロックの構文エラーを事前には検出しない場合があります。またエラーになる行の一部が先に実行される場合もあります。Pythonの完全な構文・例外・スコープ互換ではありません。

| API | 動作 |
|---|---|
| `Pin(n, Pin.OUT)` / `Pin(n, Pin.IN)` / `Pin(n, Pin.IN, Pin.PULL_UP)` | デジタルGPIO（0～19） |
| `pin.value()` / `pin.value(0/1)` / `pin.on()` / `pin.off()` / `pin.toggle()` | 読取、出力、反転 |
| `ADC(14)` または `ADC(Pin(14))` | A0（14）～A5（19） |
| `adc.read_u16()` | 14bit ADCを0～65535へ換算 |
| `PWM(Pin(9))` / `pwm.duty_u16(32768)` | PWM対応ピン3,5,6,9,10,11、16bit指定を8bit出力へ換算 |
| `time.sleep(s)` / `time.sleep_ms(ms)` / `time.ticks_ms()` | 待機、起動後時刻（2^30 ms周期） |
| `network.WLAN(network.STA_IF)` | Wi-Fi STAインターフェース |
| `wlan.active()` / `wlan.active(True/False)` | ソフトウェア有効状態（Falseで切断、無線電源OFFは保証しない） |
| `wlan.connect(ssid, password)` | WiFiS3による同期接続。失敗時に実行停止。開放ネットワークはSSIDのみ |
| `wlan.disconnect()` / `wlan.isconnected()` | 切断、接続状態 |
| `wlan.ifconfig()` | IP、ネットマスク、ゲートウェイ、DNSを4要素のタプル風の値として返す（添字、len、表示のみ） |

GPIO番号14～19はA0～A5。外部回路はUNO R4の電圧・電流定格内で利用してください。最初は内蔵LED（13番）で検証してください。

### 仕様上の主な制約

- 1プログラム最大2047バイト（改行込み）、最大96有効行（UnoOSでは16,383バイト、500行）、1行191バイト、最大40グローバル変数、1関数8ローカル変数（引数を含む）、16関数、呼び出し深さ3、式の深さ10、ブロック深さ12。
- 関数は同じスクリプトの実行中のみ有効。REPLから永続的に呼び出すことはできません。
- 文字列・識別子共通プール2048バイト。重複を再利用し、REPL入力の間・トップレベル文やループの安全な境界で未使用文字列を回収する。関数・ネストしたループ・Webサーバの処理中など、回収できない区間もある。ライブ文字列または1区間の割り当て量が上限を超えるとエラーになる。
- 一般のtuple、完全なclass/例外仕様、標準ライブラリ、キーワード引数、複数行の式、Unicode文字単位の処理は未対応。
- PWM周波数設定、汎用TLSソケット、Wi-Fi経由転送、Thonny raw REPL互換は未実装。
- `wlan.connect()` はMicroPythonとは異なり同期処理、`Pin`の数値などもPicoとは異なる。floatの表示は実機側で小数点以下6桁。整数最小値の直接リテラル `-2147483648` は字句制限により未対応。
- 言語処理系本体はPC上でsizeof 6416バイト（64bitホスト、v0.9 Wi-Fi版から1832バイト削減）。v0.7で廃止した2048バイトの作業用バッファを含む比較ではv0.6より小さい。実機のフラッシュ・SRAM・スタック余裕を保証する値ではありません。

## 5. v0.2 ネットワーク機能

Arduino純正WiFiS3の `WiFiClient`、`WiFiServer`、`WiFiUDP` を使用します。ESP32-S3を書き換える必要はありません。最初に `network.WLAN` でWi-Fi接続してください。

```python
import socket
s = socket.socket()
s.connect(('192.168.11.100', 9000))
s.sendall(b'Hello\n')
print(s.recv(512))
s.close()
```

| API | 動作・制限 |
|---|---|
| `socket.socket()` / `socket.socket(socket.AF_INET, socket.SOCK_STREAM)` | IPv4 TCP |
| `socket.socket(socket.AF_INET, socket.SOCK_DGRAM)` | IPv4 UDP |
| `s.connect((host, port))` | TCP接続。IPv4文字列・DNS名 |
| `s.bind(('', port))` / `s.listen(1)` | TCP待ち受け。ワイルドカード・非ゼロポートのみ。backlog値は受理するが設定には使用しない |
| `s.accept()` | `(接続済みsocket, (peer_ip, peer_port))` を返す。`pair[0]` / `pair[1]` で取得 |
| `s.send(data)` / `s.sendall(data)` | bytesまたはstr。sendは送信長、sendallは全量送信 |
| `s.recv(n)` | 最大512バイト。TCPのEOFは `b''`。短い読取りあり |
| `u.bind(('', port))` | UDPのローカルポート |
| `u.sendto(data, (host,port))` | UDP送信。未bindの場合はポート0で自動bindを試行。失敗する環境では明示的にbind |
| `u.recvfrom(n)` | `(bytes, (peer_ip, peer_port))`。1～512バイト。長いパケットは切り捨て。空UDPパケット受信は未対応 |
| `s.settimeout(seconds)` | 読取り・accept・UDP受信・sendallの無進捗タイムアウト0～60秒（既定5秒）。接続は別途5秒を指定。WiFiS3内部のブロッキング処理中は割込み・期限を厳密には保証できない |
| `s.close()` | ソケットを閉じる。閉じたハンドルは再利用不可。`:reset` またはWi-Fi切断でも全ソケットを閉じる |

ソケットは合計4個（HTTPも含む）、同時TCP待ち受け1個・UDP1個。`usocket` は `socket` の別名。捕捉されなかったエラーはスクリプトを停止します。停止後の残存ソケットは `:reset` で解放できます。

### HTTPクライアント

```python
import requests
r = requests.get('http://192.168.11.100:8000/')
print(r.status_code)
while True:
    data = r.read(512)
    if not data:
        break
    print(data)
r.close()
```

`requests.post(url, data)` も利用できます。`urequests` は別名。HTTP/1.0リクエストを送り、HTTP/1.0・1.1応答を処理します。Content-Length、接続切断、chunkedの各フレーミングに対応。ヘッダ上限8192バイト・1行511バイト、チャンクサイズ行/トレーラ127バイト。POSTのContent-Typeはtext/plain固定。応答を全量保持する `.text`・`.content`・`.json()` は未実装です。リダイレクト自動追跡、圧縮、任意ヘッダ、認証、持続接続、IPv6は未対応。HTTPは暗号化されないため、資格情報や秘密データを送らず、信頼できるLAN内で試してください。

`bytes` は長さ付きバイナリ型（NULを含む）。`b'...'`、`\xNN`、添字、len、比較、真偽判定、`str.encode()`、`bytes.decode()`（NULなし、UTF-8妥当性検証なし）をサポート。全プロファイル共通で1152バイトの共有アリーナ、最大6個の参照カウント付きbytesを用います。各bytesは最大512バイト。それぞれの実データ長に応じて領域を割り当て、空き領域が不足したら生存データを詰めて再利用します。文字列は識別子と共用する1792バイトプールで、回収可能な区間には制約があるため、長時間のストリーミングでは `.decode()` の多用を避け、bytesのまま扱ってください。一般のタプル・アンパック・bytes連結は未対応。

### 動作確認の例

- PCで `python -m http.server 8000 --bind 0.0.0.0` を実行し、Arduinoの `examples/http_get.py` のSSID・パスワード・PCのIPアドレスを編集して実行。PCのファイアウォールでLANからの8000/TCPを許可する。終了したらサーバーを停止する。
- `examples/http_server.py` を実行し、PCから `curl http://<ArduinoのIP>:8080/` を実行。簡易デモはリクエストヘッダを読み、固定テキストを返します。認証・完全なHTTPサーバー処理はなく、外部公開不可。タイムアウトで停止したら `:reset` して再実行。
- `examples/tcp_client.py`、`examples/udp_echo.py`、`examples/http_post.py` も同梱。POSTにはPOSTを受け付ける別のサーバーが必要（標準の `http.server` はPOST非対応）。

## 6. v0.3 周辺機器とHTTPS（試作）

### HTTPS

`requests.get("https://example.org/")` / `requests.post(url, data)` は `WiFiSSLClient` を使用します。ポート省略時443。純正ESP32側の標準CAバンドルを使い、検証無効化や平文へのフォールバックは行いません。証明書の妥当性・ホスト名検証は実機の純正ファームウェアに依存し、実機での成功・期限切れ・ホスト名不一致・自己署名証明書の拒否をまだ検証していません。検証が完了するまで機密データを送信しないでください。同時HTTPS接続は1本、総ソケット数4本の枠内です。独自CA・mTLS・一般の `ssl` モジュールは未実装。

### I2C / SPI / UART

固定のハードウェアバス0を使用し、ピン再配置は不可。MicroPython風APIですが、キーワード引数は未対応のため位置引数を使います。同一バスの再初期化は既存のハンドルにも影響します。

| API | 動作・制限 |
|---|---|
| `I2C(0, 100000)` | Wire、SDA=A4、SCL=A5、7ビットアドレス8〜119 |
| `i2c.scan()` | 8〜119を探索し応答したアドレスをリストで返す（共有セル上限64、通信異常はエラー） |
| `i2c.writeto(addr, data)` / `readfrom(addr, n)` | 最大32バイト |
| `i2c.writeto_mem(addr, reg, data)` / `readfrom_mem(addr, reg, n)` | 8bitレジスタ、書き込みデータ最大31バイト、読み込み最大32バイト、repeated start |
| `SPI(0, 1000000, 0, 0)` | SPI、D11 MOSI、D12 MISO、D13 SCK、MSB first、CSは別のPinで制御 |
| `spi.write(data)` / `spi.read(n, fill)` | 最大512バイト |
| `spi.transfer(data)` | UnoPython独自API、送受信を同時に行いbytesを返す（MicroPythonのwrite_readintoとは異なる） |
| `UART(0, 9600)` | Serial1、D0 RX、D1 TX、8N1固定 |
| `uart.write(data)` / `uart.any()` / `uart.read(n)` | 最大512バイト、受信済みのデータのみ読み取る、データなしはNone |

SPIのwrite_readinto、UARTのreadline・timeout設定は未対応。物理配線やバスのタイムアウト、エラーからの復帰は実機未検証。UNO R4は5V GPIOなので、3.3V専用部品への直結は避け、適切なレベル変換を使用してください。

### GPIO割り込み

```python
from machine import Pin
import time

def pressed(pin):
    print("Pressed!")

button = Pin(2, Pin.IN, Pin.PULL_UP)
button.irq(pressed, Pin.IRQ_FALLING)
while True:
    time.sleep_ms(20)
```

D2/D3のみ。`Pin.IRQ_RISING` (1)、`Pin.IRQ_FALLING` (2)、両エッジ (3)。`button.irq(None)` で解除。Pythonコールバックは割り込みハンドラ内ではなく、次の文の実行境界で遅延実行する。複数エッジは1イベントにまとまる場合がある。sleepや通信などのブロッキング処理中はコールバックが遅れる。スクリプトが終了・停止すると割り込み登録は解除される。関数定義と登録は同じスクリプトで行う。チャタリング対策は別途必要。厳密なパルス計測には不向き。

学習サンプル: `examples/https_get.py`、`i2c_register.py`、`spi_loopback.py`、`uart_loopback.py`、`button_irq.py`。SPI/UARTループバックはボードの電源を切ってから指定の端子を接続してください。

## 7. v0.4 標準WebサーバーとWi-Fi AP

`webserver` はUnoPython独自の内蔵モジュールです。追加ライブラリは不要。`network.AP_IF` と `start_ap` を使うと、ルーターなしでスマートフォンやPCをArduinoに直接接続できます。Arduinoの公式WiFiS3の `beginAP` を利用します。

```python
import network
from webserver import Server

ap = network.WLAN(network.AP_IF)
ap.active(True)
ap.start_ap('UnoPython-01', 'lesson1234')
print(ap.ifconfig()[0])

app = Server(80)
def home():
    return '<h1>Hello, UnoPython!</h1>'
app.route('/', home)
app.run()
```

1. SSIDとパスワードを各ボード固有のものに変更する（ASCII、SSID最大32文字、パスワード8～63文字、引用符とバックスラッシュ不可）。例のパスワードは実習時に変更してください。
2. `examples/web_ap.py` を実行し、スマートフォンのWi-Fi設定で作成したSSIDへ接続する。「インターネットなし」と表示されても接続を維持する。
3. ブラウザに `http://` とシリアルに表示されたIPアドレスを入力する。ポート80以外を指定した場合は `:8080` のように追記。
4. 終了時はUSBシリアルでCtrl+Cを送る。APを停止するには `ap.active(False)`（実行中と同じ変数が残っている場合）。

既存ルーターにSTA接続した状態でも `Server` を利用できます。APとSTAの同時利用は対象外です。APの `isconnected()` は端末が関連付けられているかを返すもので、AP開始成功は `start_ap` がエラーなしで戻ることにより確認します。`:reset` は物理Wi-Fiを停止しません。必要なら `ap.active(False)` を実行してください。

| API | 動作 |
|---|---|
| `Server()` / `Server(port)` | 1サーバーを生成（既定80、1～65535） |
| `app.route(path, handler)` | GETルート登録 |
| `app.route(path, handler, 'POST')` | 空ボディのPOSTルート登録 |
| `app.run()` | 連続待ち受け。接続がない時間は無期限に待機。Ctrl+Cで停止しソケット解放 |
| `app.serve_once()` | 1接続を処理して待ち受け終了（動作確認向け） |

ルートは最大6個、パス最大95バイト、ハンドラは同じスクリプト内で定義した引数なし関数。戻り値は `str`（HTML）、`bytes`（バイナリ）、`int`/`bool`（数値テキスト）、`None`（空）。GET/POST・HTTP/1.0/1.1、200/400/404/405/408/413/431/500、Content-Length付き応答に対応。クエリ部分は無視。HTTPリクエストのヘッダ全体4096バイト・1行255バイト、ヘッダ受信期限5秒。1接続ずつ処理し、通信切断や不正リクエストでは待ち受けを継続します。Pythonハンドラのエラーは500を返したうえで停止し、シリアルにエラーを出します。WiFiS3内部のブロッキング中の期限・中断は実機要検証です。

**用途の制限:** 教育用の簡易HTTPサーバーであり、TLSサーバー・認証・フォームデータの読み取り・ファイル配信・WebSocketは未実装。POSTはボディが空の場合のみ（例の名前なしボタンで操作）。公開インターネットへは公開しないでください。APに接続できる人が操作可能なので、LED等の低リスクな教材だけに使ってください。GPIO割り込みは待ち受け中にも処理されますが、ハンドラ処理中はサーバーが待たされます。Webサーバ実行中は文字列プールの回収を行わないため、長時間変化する測定値は `return sensor.read_u16()` のように数値を直接返すと文字列プールを消費しません。

サンプル: `web_ap.py`（直接接続）、`web_led.py`（ブラウザからLED点灯・消灯）、`web_adc.py`（LAN内からA0測定値を表示）。

長時間稼働するサーバーをUSBから転送する場合:

```sh
python tools/upload.py COM5 examples/web_ap.py --store
```

転送ツール終了後、シリアルターミナルを開き `:run` で起動。電源投入時に自動実行したい場合は、試験機で確認後 `--store --save` で保存します（Wi-FiパスワードはEEPROMに平文保存されるので共有機では注意）。

## 8. ソースとテスト

```
UnoPython/UnoPython.ino   起動処理とREPL
UnoPython/UnoBoardIO.h    ボードの入出力（UnoOS統合版と共用）
UnoPython/UnoStore.h      プログラムの保存（データFlash 2面）
UnoPython/UnoVM.h         インタプリタの宣言と固定長メモリ
UnoPython/UnoVM.cpp       字句・構文解析、式評価、制御構造、組込みAPI
UnoPython/UnoNet.cpp      ソケット・HTTP(S)・bytes処理
UnoPython/UnoPeripheral.cpp I2C・SPI・UART・割り込み
UnoPython/UnoWeb.cpp      内蔵HTTPサーバー
UnoPython/UnoParts.cpp    LEDマトリクス・音・NeoPixel・センサー・時計（VM側）
UnoPython/UnoBoardParts.h 同じ部品のボード側の信号（タイマー・パルス計測）
UnoPython/UnoCollection.cpp リスト・辞書・共有アリーナ・循環参照回収
UnoPython/UnoString.cpp   文字列回収・スカラー文字列変換
UnoPython/UnoSyntax.cpp   スライス・内包表記・例外処理
UnoPython/UnoNumber.cpp   数値変換・べき乗の軽量実装
UnoPython/UnoClass.cpp    クラスと単一継承
UnoPython/UnoBLE.cpp      BLE UART風API
UnoPython/UnoConfig.h     無線プロファイル
examples/                 GPIO・Wi-Fi・TCP・UDP・HTTPのサンプル
 tools/upload.py           USBシリアル転送
 tests/test_vm.cpp         模擬GPIO/Wi-Fi/BLEを用いた765テスト
 tests/bench_vm.cpp        PC上の実行速度ベンチマーク
 tests/stubs/              Arduinoスケッチ構文確認用の模擬ヘッダ（実機用ではない）
```

Linux/macOS/MinGW等で:

```sh
g++ -std=c++14 -Wall -Wextra -Wpedantic UnoPython/*.cpp tests/test_vm.cpp -o unopython-tests
./unopython-tests
```

LinuxのASan/UBSan対応g++なら以下も可能:

```sh
g++ -std=c++14 -g -fsanitize=address,undefined -fno-omit-frame-pointer UnoPython/*.cpp tests/test_vm.cpp -o unopython-tests
./unopython-tests
g++ -x c++ -std=c++11 -Itests/stubs -c UnoPython/UnoPython.ino -o mock_sketch.o
```

参考（Arduino公式）:
- https://docs.arduino.cc/hardware/uno-r4-wifi/
- https://docs.arduino.cc/tutorials/uno-r4-wifi/cheat-sheet/
- https://docs.arduino.cc/tutorials/uno-r4-wifi/wifi-examples/
- https://docs.arduino.cc/tutorials/uno-r4-wifi/eeprom/
- https://github.com/arduino/ArduinoCore-renesas/blob/main/libraries/WiFiS3/src/WiFi.h

- https://github.com/arduino/ArduinoCore-renesas/tree/main/libraries/WiFiS3/src （WiFiClient / WiFiServer / WiFiUDP）

- https://github.com/arduino/ArduinoCore-renesas/blob/main/libraries/WiFiS3/src/WiFiSSLClient.h
- https://docs.arduino.cc/language-reference/en/functions/external-interrupts/attachInterrupt/

## v0.5 サーボモーター（標準 machine.Servo）

```python
from machine import Servo
import time
s = Servo(9)
s.write(0)
time.sleep(1)
s.write(90)
time.sleep(1)
s.write(180)
time.sleep(1)
s.detach()
```

| API | 内容 |
|---|---|
| `Servo(9)` / `Servo(Pin(9))` | D2〜D13、最大4台。初期パルス幅1500 µs、標準1000〜2000 µs |
| `Servo(9, 600, 2400)` | 校正済みのパルス幅範囲を指定（500〜2500 µs内、1500 µsを含む） |
| `s.write(90)` | 0〜180度を指定。実際の角度は機種・校正に依存 |
| `s.write_us(1500)` | 設定範囲内のパルス幅をµs単位で指定 |
| `s.read()` / `s.read_us()` | 最後に指示した角度・パルス幅。実測位置ではない |
| `s.detach()` / `s.deinit()` | 信号を停止、ピンをLOWにし、枠を解放 |

`Servo` は Arduino公式Servoのタイマー駆動を利用します。50 Hz相当の信号はPythonが待機中でも継続します。`Ctrl+C` だけではサーボ信号は停止しません。`s.detach()` または `:reset` で停止してください。停止は電源遮断や機械的な非常停止ではありません。初期化時にサーボが動くことがあります。最初は負荷を外し、狭い範囲から確認してください。

外部の適切な5 V電源（サーボ定格・電流に合わせる）を使い、電源GNDとArduino GNDを共通にし、信号線をD9へ接続します。外部電源の正極をArduinoの5 Vピンにつなぐ必要はありません。サーボとPWM・SPI等で同じピンを共用しないでください。タイマー競合や4台同時実機動作は未検証です。一般PWMの周波数変更はまだ未実装です。

`examples/servo.py` は往復、`examples/web_servo.py` はAPとWebサーバーでブラウザから角度を操作する例です。APは教材用の例で、外部公開しないでください。

## v0.6 リスト・辞書と軽量化

```python
from machine import ADC
sensor = ADC(14)
data = []
for i in range(10):
    data.append(sensor.read_u16())
print(sum(data) / len(data))
info = {"count": len(data), "average": sum(data) / len(data)}
print(info["average"])
```

- `[]`、`{key: value}`、入れ子、末尾カンマ、負のリスト添字、単純な添字代入（`d['a'][0] = 1` を含む）、`len`、真偽値、等値比較、`in` / `not in`、`for` に対応。代入は参照共有（浅いコピーは `list(a)` / `dict(d)`）。
- リスト: `append`、`pop([index])`、`clear`、`list()`、`list(a)`、数値リストの `sum(a)`。辞書: `get(key[,default])`、`pop(key[,default])`、`clear`、`keys()`、`values()`、`dict()`、`dict(d)`。`keys()` と `values()` はCPythonの動的viewではなくリストのスナップショット。辞書は挿入順。辞書のキーは数値、str、bytes、None。
- 共有メモリ上の最大12コンテナ、64セル（リスト要素1セル、辞書1組2セル）。他にコレクションがなければリスト64要素または辞書32組。ネスト・コピー・keys()等も同じ上限を消費。容量超過はエラー。循環参照も回収し、使用されないbytesの参照も解放する。v0.6当時は文字列・識別子プールの回収は未実装（v0.7で一部対応）。
- スライス代入、複数for節の内包表記、`del`、`extend`、`insert`、`sort`、`items()`、添字の複合代入、一般tuple、完全なPython互換は未対応。辞書の反復中に構造を変更しないこと。文字列はバイト単位。
- 識別子を文字列プールに共通化、ソース位置を16 bitオフセット化、変数名と値を別配列にしてアラインメントの無駄を削減。従来のGPIO・Servo・通信機能、ソース長・行数・変数数・ソケット数・bytesバッファ数の上限は維持。

| VM本体（sizeof） | v0.5 | v0.6 |
|---|---:|---:|
| x86-64 Linux g++ | 9160 B | 7728 B |
| Cortex-M4 ABI (Clang, freestanding, ヘッダ単体) | 8376 B | 7704 B |

上記は静的VMオブジェクトのみ。プログラムバッファ、Arduino Core、WiFiS3、実行スタック、実際のFlash消費量は含まない。機能追加でコード量は増加しており、ファームウェア全体の軽量化は未検証。

`examples/list_adc.py`、`examples/dict_led.py` を追加。

## v0.7 学習用APIと安定性

- `str(x)`: int/float/bool/None/str。浮動小数点は約7桁の有効数字（CPythonの正確なreprとは異なる）。組込み関数やリスト等の文字列変換は未対応。
- `int("123")`、`float("1.25e2")`: 10進数形式の文字列から変換（前後の空白・符号あり、intに小数や指数は不可、アンダースコア・基数指定・NaN/infは未対応）。
- `min(values)` / `max(values)`、数値を2〜6個直接指定する形式。空リストや非数値はエラー。
- `math.pi`、`math.e`、`sqrt`、`sin`、`cos`、`tan`（ラジアン）、`floor`、`ceil`。
- `time.ticks_diff(a,b)` と `time.ticks_add(t,delta)`: 2^30周期の時刻の差・加算。差が半周期未満の場合に利用する。
- `for` でstr・bytes・アドレス等の固定タプル風の値を直接反復。strはバイト単位、bytesは0〜255の整数。bytesの `in` も対応。
- `import math as m`、`from math import sqrt as root` 等の別名 import。
- `I2C(0).scan()`、古いスクリプト内の関数ハンドルの誤再利用を防止。
- 文字列回収は既存の1792バイト領域内で行い、文字列回収と世代管理追加時点でVM本体はホスト環境で+8バイト。回収時に224バイトのビットマップと少量のローカル変数をスタックに使用。任意箇所で動くGCではないため、関数、ネストした長時間ループ、Webサーバ内で多数の異なる文字列を生成し続ける用途は依然制限される。
- ソースを一時的に編集して実行後に復元する方式に変更し、2048バイトの複製バッファを廃止。行情報は192バイト増加するため、差し引き1856バイトの静的領域を削減（世代管理等は別）。成功・失敗・CRLF・コメント付きソースでも復元するテストを追加。
- GitHub ActionsのhostテストとArduino UNO R4 WiFi向けコンパイル（実機テストではない）。

```python
from machine import ADC
import math as m
sensor = ADC(14)
values = []
for i in range(10):
    values.append(sensor.read_u16())
print("min: " + str(min(values)))
print("max: " + str(max(values)))
print(m.sqrt(9))
```

サンプル: `examples/sensor_summary.py`、`examples/i2c_scan.py`。

## v0.8 高速化

- トークン・演算子判定の分岐を効率化し、繰り返し文字列照合を削減。整数リテラルは浮動小数点の汎用変換を介さず解析し、整数演算はオーバーフローを検査した上で整数演算経路を利用。
- コレクション/bytesの割り当ては空きがある間は全体GCをスキップし、空き枯渇時に回収。リスト/辞書の末尾追加とsum/min/maxの走査を改善。文字列照合に16エントリのキャッシュを使用。
- HTTP/HTTPS応答は64バイト単位でヘッダを先読み。先読みで取得したボディもソケット別に保持し、同時応答・分割パケット・chunkedのフレーミングを維持。読み取れるデータが少ない場合、read(n)はnバイト未満を返すことがあるため、EOFまで反復する。
- 模擬HTTP応答236バイト（全データ着信済み）を取得するハードウェア抽象レイヤーのread呼び出しはv0.7の232回（ヘッダ231バイト+ボディ1回、同じモックで実測）からv0.8の4回へ。実際のWi-Fi転送時間はネットワークとモジュールに依存。
- 4ソケット×64バイトの先読みバッファなどで、ホストVMの静的サイズは7928→8216 B（+288 B）。プログラムサイズ、変数・ソケット・コンテナ・bytesの上限は維持。

### PCベンチマーク（同じ環境・g++ -O2、5回の中央値）

| 処理 | v0.7 | v0.8 | 速度比 |
|---|---:|---:|---:|
| 整数ループ10万回 | 87.97 ms | 23.59 ms | 3.73x |
| リスト生成＋追加（3000×48） | 124.12 ms | 38.32 ms | 3.24x |
| bytes生成10万回 | 101.51 ms | 33.54 ms | 3.03x |
| 文字列変換1万回 | 21.61 ms | 12.89 ms | 1.68x |
| 辞書参照10万回 | 69.78 ms | 24.19 ms | 2.88x |

上記はホスト上の比較であり、RA4M1上の速度ではない。ベンチマークの結果値も検査している。

```sh
g++ -O2 -std=c++11 UnoPython/*.cpp tests/bench_vm.cpp -o unopython-bench
./unopython-bench
```

実機側では `examples/benchmark.py` を転送して `ticks_ms()` で計測できる。通信速度・実機スタックの余裕は別途測定する必要がある。

## v0.9 クラス・例外・スライス・DAC・Bluetooth LE

### Python構文

```python
class Counter:
    def __init__(self,n):
        self.n=n
    def add(self,v):
        self.n+=v
        return self.n
class Twice(Counter):
    def add(self,v):
        return Counter.add(self,2*v)
c=Twice(1)
print(c.add(3))
print([i*i for i in range(6) if i%2==0])
print({i:i*i for i in range(3)})
print([1,2,3,4][::-1])
try:
    print(1/0)
except ZeroDivisionError as e:
    print(e)
finally:
    print("done")
```

- クラス: トップレベル定義、インスタンス属性、初期化、メソッド、単一継承、オーバーライド。クラス最大3、関数とメソッドは合計6個、位置引数はメソッドのself以外最大3個。クラス・メソッドハンドルは同じスクリプト実行内でのみ有効。多重継承、super、クラス変数、デコレータ等は未対応。属性も共有コンテナ領域を使用。
- 例外: try/except（複数節可）、else、finally、raiseと主要な組込み例外名に部分対応。except as の値は例外オブジェクトではなくメッセージ文字列。例外分類は部分的で、独自例外クラス・引数なしraiseは未対応。Ctrl+Cは安全に停止できるよう通常のexceptでは捕捉しない。
- スライス: list、str、bytesの読み取り（負の添字・stepにも対応、strはバイト単位）。内包表記: listとdictの1つのfor節と任意のif節。rangeまたは対応する反復可能オブジェクトを利用。スライス代入、generators、集合内包表記は未対応。従来の容量上限を共有。

### DAC

```python
from machine import DAC
out=DAC(14) # A0
out.write(2048) # 12 bit: 0..4095
out.write_u16(32768) # 0..65535 を12 bitに変換
```

A0のみ。PWMではないアナログ電圧出力。対応する機器へ接続し、負荷を直接駆動しないこと。

### Bluetooth Low Energy（BLE）

UNO R4 WiFiのESP32-S3接続用ファームウェアとArduinoBLEを使用。Bluetooth Classic/SPPではなく、スマホ等から接続可能なBLEペリフェラル（UART風GATT通信）を試作した。MicroPythonの全BLE APIとは互換ではない。

ビルド時に `UnoPython/UnoConfig.h` の `UNOPYTHON_RADIO` を指定する。

| 値 | 無線機能 |
| --- | --- |
| 0（既定） | Wi-Fi、HTTP、ソケット、Webサーバー |
| 1 | BLE（Wi-Fi無効） |
| 2（実験用） | 両方のライブラリをリンクする。RAM制限や無線切替の動作は要検証。同時利用は対象外 |

Arduino IDEでArduinoBLEライブラリ（CIでは2.1.1）をインストールし、接続用ファームウェアを更新してから使用。CLIの例:

```sh
arduino-cli lib install ArduinoBLE
arduino-cli compile --fqbn arduino:renesas_uno:unor4wifi --build-property compiler.cpp.extra_flags=-DUNOPYTHON_RADIO=1 UnoPython
```

```python
import bluetooth
from time import sleep_ms
ble=bluetooth.BLE()
ble.active(True)
ble.advertise('UnoPython')
while True:
    if ble.connected():
        data=ble.read()
        if data:
            ble.write(data)
    sleep_ms(20)
```

- `active()` / `active(True/False)`: 初期化・終了、`advertise(name)`: 1〜12文字のASCII名、`stop_advertising()`、`connected()`、`poll()`。
- `read()`: 受信した最大20バイト（未受信ならNone）、`write(data)`: 接続先へ1〜20バイト送信。
- GATT service UUID: 6E400001-B5A3-F393-E0A9-E50E24DCCA9E。RXは同UUIDの0002（write）、TXは0003（notify/read）。スマホのBLE UART対応アプリから接続可。連続パケットは取りこぼし得る。認証・暗号化・ペアリング、セントラル動作、任意GATT定義は未対応。重要な機器の制御用途には使わない。
- v0.10では全プロファイルで1152バイトの共有bytesアリーナに変更（最大6個、1個512バイトまで）。v0.9の併用版より柔軟な領域利用が可能。
- BLEとWi-Fiの同時利用は不可。無線を切り替えるには先に既存の接続を停止する。物理通信・再接続・電波相互運用は実機で確認が必要。

構文の先頭文字を使ってキーワードの不要な照合を省略し、通常のループなどの速度低下を抑えた。併用プロファイルは大小バッファを使い分けてホストVMを6408 Bに削減し、大小バッファの境界テストを含む753件に成功。

## v0.10 大幅な軽量化

測定環境: Renesas Core 1.6.0・Servo 1.3.0・ArduinoBLE 2.1.1、UNO R4 WiFi向けコンパイル・リンク。下記は最適化実験ブランチの実測値（コンパイル時パス等により最終値は僅かに異なる場合あり）。

| Wi-Fi＋BLE版 | Flash | 静的RAM |
|---|---:|---:|
| v0.9 | 196588 B | 23172 B |
| v0.10 LTO＋コアバッファ縮小、通常数学・診断付き | 178588 B | 19488 B |
| v0.10 軽量数学・診断付き | 168324 B | 19488 B |
| v0.10 サイズ優先（推奨） | 161928 B | 19240 B |

- 通常のArduino IDEでも新しい1152バイト共有bytesアリーナを利用する。最大512バイトの通信I/O、6個のbytesハンドル、4ソケット（Wi-Fi版）を維持。大きなbytesを多数保持する場合は従来のWi-Fi専用版より早く容量上限に達する。
- 軽量ビルドは隔離された固定バージョンのコアだけを修正する。UARTの未使用TXリングを512→2、I2Cのマスター向けバッファを255→32、TCP/UDPのリングを512バイトの有効容量に縮小（UART RX/モデム通信、I2C 32B、TCP/UDP 512BのAPI上限は維持）。大きなTCPストリームの実機スループットやBLE再接続は要検証。
- LTOでライブラリとVMをまとめて最適化。サイズ優先版ではArduinoのネイティブ障害バックトレースとデバッグ情報を省くが、UnoPythonのエラー行番号・メッセージ・try/exceptは保持。
- 軽量数学は10進変換を約16有効桁で処理し、非整数べき乗を単精度で評価する。三角関数は小さな倍精度の計算で求める（10億を超える角度の値は意味を持たない）。32bit整数の演算は従来どおり正確、通常の浮動小数点加減乗除は倍精度、整数指数のべき乗も倍精度で計算。数学関数の精度と範囲を完全に維持したい場合は `--full-math` を指定。
- 765件のPCテストに成功。実機への書き込み・ネットワーク通信・長時間運転は未検証。静的RAMの数値には通常のスタックとヒープの消費は含まれない。CIでFlash 170000 B、静的RAM 20000 B以下のサイズ優先版ビルドを継続検証する。

## 次版（未リリース）保存・スタック・速度の改善

### 部品（`UnoParts.cpp`・`UnoBoardParts.h`）

- **LEDマトリクス**: AGT1の割り込みが1個ずつ順に点灯する。絵は96ビット（16バイト）だけを持ち、文字は公有のX11 5×7フォントをFlashから読む。
- **音**: 空いている汎用タイマーを1つ借り、止めると返す。サーボと取り合いになって空きがなければ `sound unavailable`。
- **NeoPixel**: CPUのサイクルカウンタで波形を作る。送信中は割り込みを止める（最大150個で約4.5ミリ秒）。色は共用のbytesアリーナに置き、専用のRAMは増やさない。
- **DHT / HC-SR04**: パルス幅を測る。応答がなければ決まった時間で打ち切る。
- **時計**: UDPのNTPを1往復し、起動後のミリ秒との差を持つ。
- 停止、エラー、Ctrl+Cでは音を止める。マトリクスの表示は残す。

PCのテストでは波形の長さ、読み取り、Ctrl+Cの全タイミングを模擬ハードウェアで確認している。実際の部品では未確認。

### 保存（`UnoStore.h`）

v0.12までは `EEPROM.update()` を1バイトずつ呼んでいた。Renesas Core 1.6.0のEEPROMは1バイトの変更ごとに1 KiBブロック全体を消去・書き込みするため、1000バイトのプログラムの上書き保存1回で同じブロックを1,012回消去していた（Core 1.6.0のソースを模擬Flashにつないで計測）。

- データFlashの0番地と4096番地の2か所に交互に、ブロック単位で保存する。1回の保存の消去は最大3回（各ブロック1回）、内容が同じなら0回。
- 有効な最新版には触れず、ヘッダーを含むブロックを最後に書く。途中の電源断や書き込み失敗では1つ前の保存内容を読み込む。
- v0.12以前の保存内容は読み込める。新しい版で保存した内容は古いファームウェアでは読めない。
- 使用範囲は0〜3071番地と4096〜7167番地。EEPROMライブラリで独自データを置いている場合は競合に注意。

### スタック

- 512バイト等の大きな一時バッファを再帰する関数から分離し、LTOで再び統合されないよう `-fno-inline-functions-called-once` を指定。
- 式・ブロック・関数に入るたびに、ヒープ末尾までの残りが3072バイト未満なら `not enough memory for this nesting` で止める。このボードのコアにはスタックあふれの検出がないため。ネイティブ処理が3072バイトを超えて使う場合までは保証しない。

ARMエミュレータ（QEMU Cortex-M4F、GCC 13.2.1、LTO）での最大使用量。割り込みと無線ライブラリの分は含まない。

| プログラム | v0.12 | 次版 |
|---|---:|---:|
| 関数1段 | 5,820 B | 3,296 B |
| クラスの例 | 8,600 B | 4,896 B |
| 関数3段 | 11,372 B | 5,824 B |
| 関数3段＋各段にfor/if | 14,204 B | 8,512 B |

### 速度

値のコピーと解放、数値演算、変数検索の余分な型・文字列比較を削減。同じエミュレータでの実行命令数は、残量チェックを含めてv0.12比で5〜17%減（整数ループ16%減、関数呼び出し17%減、文字列変換5%減）。実機の時間は未計測。

## 長いプログラム

- ソースを一切書き換えずに読む。行の終わりは改行・`#`・NULで判断し、行ごとの情報は4バイト（位置15ビット、字下げ8ビット、ブロックの次の行9ビット）だけ。物理行番号はエラーのときに数える。
- `executeLong(source, table, entries)` は、Flashなど読むだけの場所にある16,383バイト・500有効行までのプログラムを、コピーせずに実行する。行の表に使う領域は呼び出し側が貸す。UnoOSは、使っていない作業領域を渡す。単体の `execute` は実行中だけスタックに384バイトを取る。
- 単体のUnoPythonの上限は2047バイト・96有効行のまま。
- `executeText` は、行単位の部品（Flashの本文の一部と、RAMに置いた違う行）をつないだプログラムを、つなげた文章を作らずに実行する。行番号は部品を順に数えて求める。
- 関数6→16、グローバル変数24→40、文字列の領域1792→2048バイト。

## v0.11 専用無線ドライバ（実験版）

同じUNO R4 WiFi、Renesas Core 1.6.0、LTO＋軽量数学でのコンパイル・リンク実測値。v0.10はmainの計測値、専用版は検証ブランチの値。

| プロファイル | v0.10 Flash | v0.11 専用 Flash | v0.10 静的RAM | v0.11 専用 静的RAM |
|---|---:|---:|---:|---:|
| Wi-Fi | 136264 B | 129984 B | 17312 B | 16552 B |
| BLE | 149752 B | 129440 B | 18176 B | 16464 B |
| Wi-Fi＋BLE | 161952 B | 135528 B | 19240 B | 16768 B |

Wi-Fi＋BLEの両方を収録してもFlash 51%、静的RAM 51%（262144 B / 32768 B）。v0.9の併用版からFlash約31%、静的RAM約28%を削減。専用Wi-Fiのみ置換した併用版（ArduinoBLE併用）は155848 B / 18480 B。

- [専用Wi-Fi（62コマンド模擬テストと実ビルド）](https://github.com/physics11688/UnoPython/actions/runs/52920196181)
- [専用BLE（4160件の検査、うち4096件はランダムなATT入力、765件のVM回帰試験、実ビルド）](https://github.com/physics11688/UnoPython/actions/runs/52921281226)
- CIは専用無線版のFlash 142000 B、静的RAM 18000 B以下を継続検証。「実ビルド」はUNO R4 WiFi用バイナリの生成成功を指し、物理ボードでの通信成功は意味しない。

当時は純正無線ドライバを既定にしていた。現在は専用無線ドライバが既定で、`--official-radio` で純正に切り替える。
