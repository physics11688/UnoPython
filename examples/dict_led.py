from machine import Pin
import time
leds = {"built_in": Pin(13, Pin.OUT)}
for name in leds:
    print(name)
    leds[name].on()
    time.sleep(1)
    leds[name].off()
