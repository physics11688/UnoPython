from machine import DAC
from time import sleep_ms
out=DAC(14) # A0
for value in range(0,4096,512):
    out.write(value)
    sleep_ms(500)
out.write(0)
