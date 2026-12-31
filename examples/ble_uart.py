import bluetooth
from time import sleep_ms
ble=bluetooth.BLE()
ble.active(True)
ble.advertise('UnoPython')
while True:
    if ble.connected():
        data=ble.read()
        if data:
            ble.write(data)
    sleep_ms(20)
