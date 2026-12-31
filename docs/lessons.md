# 実習ガイド

[トップ](../README.md) · [入門](quickstart.md) · [API](api.md)

まず有限回のプログラムを試し、正常に動作することを確認してから連続動作へ進みます。電源を切ってから配線を変更してください。

## レベル1：道具なしで始める

| 課題 | サンプル | できること |
|---|---|---|
| LEDを点滅する | [blink.py](../examples/blink.py) | 繰り返し・待機 |
| 関数を使う | [functions.py](../examples/functions.py) | 関数 |
| LEDの状態を辞書に入れる | [dict_led.py](../examples/dict_led.py) | 辞書、条件分岐 |
| カウンタークラス | [class_counter.py](../examples/class_counter.py) | クラス、例外 |

内蔵D13 LEDは追加配線不要。点滅から始めます。

## レベル2：センサーとアクチュエータ

| 課題 | サンプル | 接続 |
|---|---|---|
| ボタンを押すとLED点灯 | [button.py](../examples/button.py) | D2-GNDのスイッチ |
| 変化で処理する | [button_irq.py](../examples/button_irq.py) | D2-GNDのスイッチ |
| アナログ測定 | [adc.py](../examples/adc.py) | A0に定格内のセンサー出力 |
| 10回測って平均・最小値・最大値 | [sensor_summary.py](../examples/sensor_summary.py) | A0 |
| アナログ電圧を出す | [dac.py](../examples/dac.py) | A0、測定用 |
| サーボを動かす | [servo.py](../examples/servo.py) | D9信号、対応外部電源、共通GND |
| I2C機器を探す | [i2c_scan.py](../examples/i2c_scan.py) | A4 SDA、A5 SCL |
| SPI・UART通信 | [spi_loopback.py](../examples/spi_loopback.py) / [uart_loopback.py](../examples/uart_loopback.py) | サンプル先頭の配線コメントを確認 |

UNO R4の5Vロジックに非対応の3.3V部品はレベル変換が必要。モーター、スピーカー等を直接ピンで駆動しないでください。サーボを初めて使うときはAPIリファレンスの[注意事項](api.md#servo角度を指定する)を確認し、負荷を外して狭い角度から試しましょう。

### オリジナル課題：ボタンとLED

D2-GNDにボタンを接続。内蔵プルアップにより押していない状態が1、押した状態が0です。まず5秒だけ動かします。

<!-- doc-test: {"name":"button-led","output":"done\n"} -->
```python
from machine import Pin
from time import sleep_ms
button = Pin(2, Pin.IN, Pin.PULL_UP)
led = Pin(13, Pin.OUT)
for i in range(100):
    led.value(not button.value())
    sleep_ms(50)
led.off()
print("done")
```

### オリジナル課題：温度などの測定値の平均

接続するセンサーの仕様に合わせて、まず生のADC値を扱います。以下は電圧値を温度へ変換する例ではありません。

<!-- doc-test: {"name":"sensor-average","output":"5\n32768.0\n"} -->
```python
from machine import ADC
from time import sleep_ms
sensor = ADC(14)
values = []
for i in range(5):
    values.append(sensor.read_u16())
    sleep_ms(100)
print(len(values))
print(sum(values) / len(values))
```

実機の平均値は入力により変わります。リストを無限に増やさず、必要な個数だけ測ります。

## レベル3：スマホからArduinoを操作

| 課題 | サンプル |
|---|---|
| 同じWi-Fiに接続 | [wifi.py](../examples/wifi.py) |
| ルーターなしでWebページを表示 | [web_ap.py](../examples/web_ap.py) |
| スマホからLEDをON/OFF | [web_led.py](../examples/web_led.py) |
| ADC値をブラウザから読む | [web_adc.py](../examples/web_adc.py) |
| TCP・UDP、HTTP・HTTPS | [tcp_client.py](../examples/tcp_client.py)、[udp_echo.py](../examples/udp_echo.py)、[http_get.py](../examples/http_get.py)、[https_get.py](../examples/https_get.py) |
| BLE UART | [ble_uart.py](../examples/ble_uart.py) |

### Web LED（おすすめの完成課題）

1. `examples/web_led.py` のSSIDとパスワードを自分のものに変更。
2. `python tools/upload.py COM5 examples/web_led.py --store` で転送（COM5は例）。
3. シリアルモニタを開き、`:run` を送る。
4. スマホのWi-Fi設定でArduinoのSSIDへ接続。インターネット接続なしと表示されてもそのままにする。
5. シリアルに表示されたIPをブラウザに入力。ON/OFFボタンで本体L LEDを操作。
6. Ctrl+Cで停止。APを止めるには `ap.active(False)` を送る（同じ変数が残っている場合）。

Wi-Fi/BLE版の実機通信はまだ未検証。まず純正ドライバ版で試すこと。認証を持たないので公開インターネットへ転送しないこと。LEDのような低リスク教材に限定します。
