from machine import ADC
import time
sensor = ADC(14)
data = []
for i in range(10):
    data.append(sensor.read_u16())
    time.sleep_ms(100)
print(data)
print("Average:", sum(data) / len(data))
