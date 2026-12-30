from machine import Pin
import time

led = Pin(13, Pin.OUT)
button = Pin(2, Pin.IN, Pin.PULL_UP)
while True:
    led.value(not button.value())
    time.sleep_ms(20)
