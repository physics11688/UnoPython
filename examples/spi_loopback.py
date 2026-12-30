# Power off; connect D11 (MOSI) to D12 (MISO), then power on.
from machine import SPI
spi = SPI(0, 1000000, 0, 0)
print(spi.transfer(b"Hello"))
