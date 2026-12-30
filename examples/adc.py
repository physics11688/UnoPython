from machine import ADC
import time

sensor = ADC(14)  # A0
for i in range(10):
    print(sensor.read_u16())
    time.sleep_ms(200)
