# Connect a push button between D2 and GND.
from machine import Pin
import time
def pressed(pin):
    print("Pressed!")
button = Pin(2, Pin.IN, Pin.PULL_UP)
button.irq(pressed, Pin.IRQ_FALLING)
while True:
    time.sleep_ms(20)
