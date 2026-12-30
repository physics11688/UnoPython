# Power off; connect D1 (TX) to D0 (RX), then power on.
from machine import UART
import time
uart = UART(0, 9600)
uart.write(b"Hello")
time.sleep_ms(100)
print(uart.read(5))
