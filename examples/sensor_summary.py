from machine import ADC
from time import sleep_ms
import math

sensor = ADC(14)
values = []
for i in range(10):
    values.append(sensor.read_u16())
    sleep_ms(50)

average = sum(values) / len(values)
print("min: " + str(min(values)))
print("max: " + str(max(values)))
print("average: " + str(average))
variance = 0
for value in values:
    variance += (value - average)**2
print("stddev: " + str(math.sqrt(variance / len(values))))
