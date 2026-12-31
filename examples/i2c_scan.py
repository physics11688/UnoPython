from machine import I2C
bus = I2C(0, 100000)
print(bus.scan())
