# UnoPython v0.12 APIリファレンス

[トップ](../README.md) · [入門](quickstart.md) · [実習](lessons.md) · [Python構文・上限](python.md)

**このページは実装済みのAPIだけを掲載しています。** `[引数]` は省略可能という説明上の記号で、そのまま入力するものではありません。位置引数を使用し、キーワード引数は使えません。戻り値が「None」の操作は主にハードウェアの状態を変えます。通信失敗・範囲外の入力などはエラーになります。

- [machine：ピン・センサー・モーター・バス](#machine)
- [time：待つ・時間を測る](#time)
- [matrix：基板のLEDに文字や絵](#matrix)
- [music：音・メロディー](#music)
- [neopixel：カラーLEDテープ](#neopixel)
- [sensor：温度・湿度・距離](#sensor)
- [math：数学](#math)
- [network：Wi-Fi](#network)
- [socket：TCP/UDP](#socket)
- [requests：HTTP/HTTPS](#requests)
- [webserver：内蔵Webサーバー](#webserver)
- [bluetooth：BLE](#bluetooth)
- [組込み関数・リスト・辞書・bytes](#組込み関数)

## machine

`from machine import Pin, ADC, PWM, DAC, Servo, I2C, SPI, UART` のうち、必要な名前だけをimportします。

### ピン番号表

| ボード上の表示 | UnoPythonの番号 | 用途 |
|---|---|---|
| D0, D1 | 0, 1 | GPIO / UART RX, TX |
| D2, D3 | 2, 3 | GPIO / 割り込み（D3はPWMも） |
| D4〜D13 | 4〜13 | GPIO（D13は内蔵L LED・SPI SCK） |
| A0 | 14 | GPIO、ADC、DAC |
| A1〜A3 | 15〜17 | GPIO、ADC |
| A4, A5 | 18, 19 | GPIO、ADC、I2C SDA/SCL |
| PWM対応 | 3, 5, 6, 9, 10, 11 | PWM出力 |
| サーボ信号 | 2〜13 | Servo |

UNO R4 WiFiのGPIOは5Vロジック。3.3V専用機器には適切なレベル変換を使い、GPIOからモーターや大電流負荷を直接駆動しないでください。ピンを複数の用途に同時使用しないでください。

### Pin（デジタル入出力）

| API | 機能・戻り値 |
|---|---|
| `Pin(n)` | ピンを参照。モードは変更しない |
| `Pin(n, Pin.OUT)` | 出力ピンを作る |
| `Pin(n, Pin.IN)` | 入力ピンを作る |
| `Pin(n, Pin.IN, Pin.PULL_UP)` | 内部プルアップで入力 |
| `p.value()` | 0または1 |
| `p.value(0)` / `p.value(1)` | LOW/HIGH、None |
| `p.on()` / `p.off()` / `p.toggle()` | HIGH/LOW/反転、None |
| `p.irq(handler, trigger)` | D2/D3で引数1つの関数を登録、None |
| `p.irq(None)` | 割り込み解除 |

トリガー: `Pin.IRQ_RISING`、`Pin.IRQ_FALLING`、両方なら3。コールバックは次のPython文の境界で処理。連続エッジはまとまることがあり、厳密なパルス計測には不向き。実行終了で登録解除。

<!-- doc-test: {"name":"pin","output":"1\n0\n"} -->
```python
from machine import Pin
p = Pin(13, Pin.OUT)
p.on()
print(p.value())
p.toggle()
print(p.value())
```

### ADC / PWM / DAC

| API | 機能・戻り値 |
|---|---|
| `ADC(n)` / `ADC(Pin(n))` | A0〜A5 |
| `adc.read_u16()` | ADCの14bit測定値を0〜65535へ換算 |
| `PWM(n)` / `PWM(Pin(n))` | 対応ピンをPWM出力にする |
| `pwm.duty_u16(duty)` | 0〜65535を8bit出力に換算、None |
| `DAC(14)` / `DAC(Pin(14))` | A0のみ。本物のアナログ電圧出力 |
| `dac.write(value)` | 0〜4095（12bit）、None |
| `dac.write_u16(value)` | 0〜65535を12bitへ換算、None |

PWMはパルスの比率を変える機能。DACはアナログ電圧を出す機能です。PWM周波数の設定は未対応です。DACの出力で負荷を直接駆動しないでください。

<!-- doc-test: {"name":"analog","output":"32768\n"} -->
```python
from machine import ADC, DAC, PWM
sensor = ADC(15)
print(sensor.read_u16())
out = DAC(14)
out.write(2048)
p = PWM(5)
p.duty_u16(32768)
p.duty_u16(0)
out.write(0)
```

※ A1の表示は実機の入力電圧で変わります（模擬ADCでは32768）。

### Servo（角度を指定する）

| API | 機能・戻り値 |
|---|---|
| `Servo(pin)` / `Servo(Pin(pin))` | D2〜D13、初期1500µs、既定1000〜2000µs |
| `Servo(pin, min_us, max_us)` | 校正範囲500〜2500µs内、1500µsを含む |
| `s.write(angle)` | 整数0〜180度、None |
| `s.write_us(pulse)` | 設定範囲内のパルス幅、None |
| `s.read()` / `s.read_us()` | 最後に指示した角度／パルス幅（実測位置ではない） |
| `s.detach()` / `s.deinit()` | 信号停止、ピンLOW、枠解放 |

最大4台。信号はPythonの実行と独立して続きます。v0.12ではCtrl+Cを受け付けるとサーボ信号を停止し、ハンドルを解除します。v0.11以前はCtrl+Cだけでは停止しません。通常終了時も忘れず `detach()` または `:reset` を使います。適切な外部電源を使用し、GNDを共通にし、負荷を外して狭い角度から試すこと。電源遮断の代わりにはなりません。

<!-- doc-test: {"name":"servo","output":"90\n1500\n"} -->
```python
from machine import Servo
from time import sleep_ms
s = Servo(9)
s.write(90)
sleep_ms(300)
print(s.read())
print(s.read_us())
s.detach()
```

### I2C / SPI / UART（外部機器との通信）

各バスは固定の番号0。位置引数で速度やSPIモードを指定。再初期化は同じバスの全ハンドルに影響します。

| API | 機能・戻り値 |
|---|---|
| `I2C(0[, rate])` | 既定100000bps、1〜400000。SDA A4/SCL A5 |
| `i.scan()` | 7bitアドレス8〜119を探索、list |
| `i.writeto(addr, data)` | 最大32B、送信バイト数 |
| `i.readfrom(addr, n)` | 1〜32B、bytes |
| `i.writeto_mem(addr, reg, data)` | レジスタ0〜255、データ最大31B、None |
| `i.readfrom_mem(addr, reg, n)` | repeated start、1〜32B、bytes |
| `SPI(0[, rate[, polarity[, phase]]])` | 既定1Mbps、0/0。1〜8000000bps、D11 MOSI/D12 MISO/D13 SCK、MSB first |
| `spi.write(data)` | 最大512B、None |
| `spi.read(n[, fill])` | 1〜512B、fill既定0、bytes |
| `spi.transfer(data)` | 同時送受信、最大512B、bytes |
| `UART(0[, baud])` | 既定9600、1〜1000000bps、D0 RX/D1 TX、8N1固定 |
| `u.write(data)` | 最大512B、送信バイト数 |
| `u.any()` | 受信済みバイト数 |
| `u.read(n)` | 受信済みの最大nバイト（1〜512）、なければNone |

dataにはbytesかstrを指定します。レジスタやアドレスは10進数で書きます。I2C scanの結果は共用リストの容量に制約されます。SPIのCSは別のPinで制御します。

<!-- doc-test: {"name":"i2c-scan","output":"[60, 104]\n"} -->
```python
from machine import I2C
i = I2C(0, 100000)
print(i.scan())
```

※ 実際のI2Cアドレスは接続機器によって異なります。配線例は[実習ガイド](lessons.md)と[examples](../examples/)へ。

## time

| API | 内容 |
|---|---|
| `time.sleep(seconds)` | 秒単位で待機、None（小数可） |
| `time.sleep_ms(ms)` | ミリ秒単位で待機、None |
| `time.ticks_ms()` | 起動後のミリ秒（2^30周期） |
| `time.ticks_diff(a, b)` | 周期を考慮した差（半周期未満で使用） |
| `time.ticks_add(t, delta)` | 周期を考慮した時刻の加算 |

<!-- doc-test: {"name":"elapsed","output":"250\n"} -->
```python
import time
start = time.ticks_ms()
time.sleep_ms(250)
print(time.ticks_diff(time.ticks_ms(), start))
```

実機では処理時間が加わるため、計測値は少し大きくなることがあります。複数の仕事を同時に進めたい場合は短いsleepとticks_diffを使います。

### 時計（インターネットで合わせる）

| API | 内容 |
|---|---|
| `time.sync([時差])` | 時刻サーバー（pool.ntp.org、UDP 123番）で時計を合わせる。時差は時間単位で、省略すると日本（9） |
| `time.localtime()` | `[年, 月, 日, 時, 分, 秒, 曜日, 何日目]` のlist。曜日は月曜が0 |
| `time.time()` | 1970年1月1日（世界標準時）からの秒数 |

先にWi-Fi（STA）へつなぎます。合わせた時計は `:reset` でも残り、電源を切ると消えます。基板の発振器には誤差があるため、長く動かすときはときどき `time.sync()` を呼びます。

## matrix

基板の12×8個のLEDを使います。配線は要りません。表示はプログラムが終わっても残ります。

| API | 内容 |
|---|---|
| `matrix.show(値[, 速さ])` | 文字列か数。12ドットに収まれば止めて表示し、長ければ1回流す。速さは1ドットのミリ秒（10〜2000、既定80） |
| `matrix.pixel(x, y, 値)` | 1個つける・消す。xは0〜11、yは0〜7、左上が0, 0 |
| `matrix.pixel(x, y)` | そのLEDの状態（0か1） |
| `matrix.image(絵)` | 上の行から、1行3桁の16進数を8行。空白は無視 |
| `matrix.fill(値)` / `matrix.clear()` | 全部つける・消す |

出せる文字は半角の英数字と記号です。絵の文字列は、同梱版エディタの「🎨 絵を描く」で作れます。

<!-- doc-test: {"name":"matrix","output":"1 0\n"} -->
```python
import matrix
matrix.show("HELLO")
matrix.image("000 330 7f8 7f8 3f0 1e0 0c0 000")
print(matrix.pixel(2, 1), matrix.pixel(0, 0))
```

## music

圧電ブザーをピン（0〜19）とGNDの間につなぎます。同時に鳴る音は1つです。

| API | 内容 |
|---|---|
| `music.tone(pin, 高さ, ミリ秒)` | 高さは31〜20000 Hz。鳴り終わるまで待つ |
| `music.tone(pin, 高さ)` | `music.stop()` まで鳴らし続ける |
| `music.play(pin, 音符[, 速さ])` | 音符を順に鳴らす。速さは1分間の拍数（20〜600、既定120） |
| `music.stop()` | 音を止める |

音符は `C`〜`B`（ド〜シ）、半音の `#` か `b`、高さ0〜9（省略時4）、`:拍数`（省略時1）の順に書き、空白で区切ります。`R` は休みです。例: `C4 F#5 Bb3:2 R:0.5`。Ctrl+Cでも音は止まります。

<!-- doc-test: {"name":"music","output":"done\n"} -->
```python
import music
music.play(8, "C4 E4 G4:2 R C5", 160)
print("done")
```

## neopixel

| API | 内容 |
|---|---|
| `NeoPixel(pin, 個数)` | 1〜150個。1個につき共用の1152Bのうち3Bを使う |
| `n[i] = (赤, 緑, 青)` | 0〜255の整数。listでもよい |
| `n[i]` / `len(n)` | 色のlist／個数 |
| `n.fill(赤, 緑, 青)` | 全部を同じ色にする。`n.fill((赤, 緑, 青))` も可 |
| `n.write()` | LEDへ送る。ここで色が変わる |

WS2812B（800 kHz、GRB順）用です。送る間（1個約0.03ミリ秒）は割り込みを止めるため、同時に受信中のUARTのデータを落とすことがあります。LEDが多いときは外部の5V電源を使い、GNDを共通にします。

<!-- doc-test: {"name":"neopixel","output":"[50, 0, 0] 8\n"} -->
```python
from neopixel import NeoPixel
strip = NeoPixel(6, 8)
strip[0] = (50, 0, 0)
strip.write()
print(strip[0], len(strip))
```

## sensor

| API | 内容 |
|---|---|
| `sensor.dht11(pin)` / `sensor.dht22(pin)` | `[温度, 湿度]` のlist。続けて読むときは2秒以上あける |
| `sensor.distance(trig, echo)` | HC-SR04で測った距離（cm）。約4 m以内に何もなければNone |

正しい返事がないときはOSErrorになります。

<!-- doc-test: {"name":"distance","output":"None\n"} -->
```python
import sensor
print(sensor.distance(7, 8))
```

※ 実機では測った距離が表示されます。

## math

| API | 内容 |
|---|---|
| `math.pi` / `math.e` | 円周率 / 自然対数の底 |
| `sqrt(x)` | 平方根（x >= 0） |
| `sin(x)` / `cos(x)` / `tan(x)` | ラジアンで指定 |
| `floor(x)` / `ceil(x)` | 切り下げ / 切り上げ（整数） |

<!-- doc-test: {"name":"math","output":"3.0 2 3\n"} -->
```python
import math
print(math.sqrt(9), math.floor(2.7), math.ceil(2.7))
```

## network

Wi-Fi版または併用版が必要です。STAは既存のルーターへ接続、APはArduinoがアクセスポイントになります。

| API | 内容 |
|---|---|
| `network.WLAN(network.STA_IF)` | STAハンドル |
| `network.WLAN(network.AP_IF)` | APハンドル |
| `w.active()` | 論理的な有効状態（bool） |
| `w.active(True/False)` | 有効化/切断・無効化 |
| `w.connect(ssid[, password])` | STA同期接続、失敗はエラー |
| `w.connect()` | UnoOS統合版のみ。ボードに登録したWi-Fiへ接続。未登録は `no saved Wi-Fi settings` |
| `w.start_ap(ssid, password)` | AP開始（ASCII、SSID最大32B、パスワード8〜63B） |
| `w.disconnect()` | STA切断またはAP停止 |
| `w.isconnected()` | STAの接続状態、APでは接続中の端末がいるか |
| `w.ifconfig()` | (IP, ネットマスク, ゲートウェイ, DNS)。添字で取得 |

<!-- doc-test: {"name":"wifi","output":"True\n192.168.1.50\n"} -->
```python
import network
w = network.WLAN(network.STA_IF)
w.active(True)
w.connect("TEST", "password")
print(w.isconnected())
print(w.ifconfig()[0])
w.disconnect()
```

実際のSSIDとパスワードに変更します。専用ドライバ版ではコンマ・制御文字を含む入力や長すぎるモデムコマンドは拒否します。APでは引用符とバックスラッシュも不可。Wi-FiとBLEの同時利用は不可。無線失敗時は切断してから再接続してください。

## socket

`import socket`（`usocket` も可）。

| API | 内容・戻り値 |
|---|---|
| `socket.socket()` | IPv4 TCPソケット |
| `socket.socket(socket.AF_INET, socket.SOCK_STREAM)` | 明示的なTCP |
| `socket.socket(socket.AF_INET, socket.SOCK_DGRAM)` | UDP |
| `s.connect((host, port))` | TCP接続。ポート1〜65535 |
| `s.bind(("", port))` | ローカル待受、TCPは非ゼロポート |
| `s.listen(backlog)` | TCP待ち受け（backlogは受理、設定には不使用） |
| `s.accept()` | (接続ソケット, (peer_ip, peer_port)) |
| `s.send(data)` | 送信バイト数（短い送信あり） |
| `s.sendall(data)` | 全量送信、None |
| `s.recv(n)` | 最大512Bのbytes、TCP終端はb'' |
| `u.sendto(data, (host, port))` | UDP送信長 |
| `u.recvfrom(n)` | (bytes, (peer_ip, peer_port))、1〜512B |
| `s.settimeout(seconds)` | 無進捗期限0〜60秒、既定5秒 |
| `s.close()` | ソケットを閉じる |

TCPでは一度のreadで全部読めるとは限らないので、必要に応じて繰り返します。UDPは長いパケットを切り捨てます。ソケットはHTTPも含め最大4個、待ち受け・UDPは各1個。タプル風の戻り値はアンパックせず、`pair[0]`、`pair[1]` を使います。詳細は[技術資料](technical-notes.md)と [TCPクライアントの例](../examples/tcp_client.py) へ。

## requests

`import requests`（`urequests` も可）。Wi-Fi接続後に使用。

| API | 内容・戻り値 |
|---|---|
| `requests.get(url)` | GET、HTTP応答ハンドル |
| `requests.post(url, data)` | POST（text/plain）、HTTP応答ハンドル |
| `r.status_code` | HTTPステータス（整数） |
| `r.read(n)` | 最大512Bのbytes。本文終端はb'' |
| `r.close()` | 応答ソケットを閉じる |

<!-- doc-test: {"name":"http-stream","output":"200\nb'hello'\n"} -->
```python
import network
import requests
w = network.WLAN(network.STA_IF)
w.active(True)
w.connect("TEST", "password")
r = requests.get("http://192.168.1.10:8000/")
print(r.status_code)
while True:
    part = r.read(128)
    if not part:
        break
    print(part)
r.close()
w.disconnect()
```

実機では接続先URLとWi-Fiの情報を変更します。HTTPはローカルの学習用途のみ。HTTPSは純正CAバンドルを使う実装ですが、物理機でのTLS証明書検証は未確認。秘密情報を送らないでください。JSON・.text・.content、任意ヘッダ、圧縮、自動リダイレクト、独自CAは非対応。本文は小分けに読み込みます。

## webserver

`from webserver import Server`。UnoPython独自の標準搭載モジュール。Wi-Fi接続またはAP起動後に使います。

| API | 内容 |
|---|---|
| `Server([port])` | サーバー1個、既定80 |
| `app.route(path, handler)` | GETルート、引数なしの関数を登録 |
| `app.route(path, handler, "POST")` | 空ボディのPOSTルート |
| `app.run()` | Ctrl+Cまで待ち受け |
| `app.serve_once()` | 1接続処理して終了（接続待ちは無期限） |

ハンドラの戻り値はstr（HTML）、bytes、int/bool（数値テキスト）、None（空）。ルート最大6、パス最大95バイト。戻り値を構築するための文字列領域は限られます。クエリは無視し、リクエストの本文やフォーム入力値は読み取れません。公開Web用途ではなく信頼できる実習LAN上でのみ使用。認証・TLSサーバーなし。

<!-- doc-test: {"name":"web-once","output":"192.168.1.50\n","web":true} -->
```python
import network
from webserver import Server
ap = network.WLAN(network.AP_IF)
ap.active(True)
ap.start_ap("UnoPython-01", "lesson1234")
print(ap.ifconfig()[0])
app = Server(80)
def home():
    return "<h1>Hello!</h1>"
app.route("/", home)
app.serve_once()
```

教室ではSSIDとパスワードを各板ごとに変更。スマホをそのAPへ接続し、表示されたIPをブラウザで開く。連続利用する場合は最後を `app.run()` に変更。停止後APを止めるには `ap.active(False)` を送ります。

## bluetooth

BLE有効版が必要。Bluetooth Classicではなく、固定UART風GATTサービスです。`import bluetooth`（`ubluetooth` も可）。

| API | 内容・戻り値 |
|---|---|
| `bluetooth.BLE()` | BLEハンドル |
| `ble.active()` / `ble.active(True/False)` | 状態取得 / 初期化・停止 |
| `ble.advertise(name)` | 1〜12文字のASCII名で広告 |
| `ble.stop_advertising()` | 広告停止 |
| `ble.connected()` | 接続状態bool |
| `ble.poll()` | 通信処理 |
| `ble.read()` | 最大20B、未受信はNone |
| `ble.write(data)` | 1〜20B、送信バイト数。接続必須 |

Service UUID: `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`。RXは0002、TXは0003（notify/read）。ペアリング・暗号化、任意GATT、セントラル、長いデータの転送には未対応。Wi-Fi利用中にはBLEを開始できません。

<!-- doc-test: {"name":"ble-start","output":"True\nFalse\n"} -->
```python
import bluetooth
b = bluetooth.BLE()
b.active(True)
b.advertise("UnoPython")
print(b.active())
b.active(False)
print(b.active())
```

接続と送受信は [BLE UARTの例](../examples/ble_uart.py) へ。

## 組込み関数

| 関数 | 内容 |
|---|---|
| `print(a, ...)` | 最大6引数を表示 |
| `int(x)` / `float(x)` | 数値や10進文字列を変換 |
| `bool(x)` | 真偽値に変換 |
| `str(x)` | スカラー（数値、bool、None、str）を文字列へ |
| `len(x)` | list/dict/str/bytes/一部の固定タプル風値の長さ |
| `abs(x)` | 絶対値 |
| `sum(values)` | 数値リストの和 |
| `min(values)` / `max(values)` | 数値リストまたは2〜6個の数値 |
| `list()` / `list(x)` | 空リストまたは対応シーケンスから作成（dictはキー） |
| `dict()` / `dict(d)` | 空辞書または辞書の浅いコピー |

### リスト・辞書・文字列・bytes

| API | 内容 |
|---|---|
| `a.append(value)` | リスト末尾へ追加 |
| `a.pop([index])` | 末尾または指定要素を取り出す（削除） |
| `a.clear()` | 内容消去 |
| `d.get(key[, default])` | キーがなければdefault（既定None） |
| `d.pop(key[, default])` | 値を返して削除、ない場合defaultまたはエラー |
| `d.keys()` / `d.values()` | キー/値のリスト（スナップショット） |
| `d.clear()` | 内容消去 |
| `"text".encode()` | bytesにする |
| `b"text".decode()` | strにする（NULを含まないこと） |

共有64セル、12コンテナ、bytesは6個かつ合計1152Bなどの[容量制限](python.md#v012の上限)があります。内容を増やし続けず、短いリストや使い終えたソケット等の解放を心がけてください。
