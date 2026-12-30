# Example: an I2C device at 0x48 with 8-bit register 0.
# Verify the device address, register and voltage before wiring.
from machine import I2C
i2c = I2C(0, 100000)
print(i2c.readfrom_mem(0x48, 0, 2))
