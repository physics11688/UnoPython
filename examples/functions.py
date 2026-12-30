from machine import Pin
import time

led = Pin(13, Pin.OUT)

def blink(count, ms):
    for i in range(count):
        led.on()
        time.sleep_ms(ms)
        led.off()
        time.sleep_ms(ms)

blink(3, 150)
print("Done")
