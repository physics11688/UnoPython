import network
import requests
w = network.WLAN(network.STA_IF)
w.active(True)
w.connect('SSID', 'PASSWORD')
r = requests.get('http://192.168.11.100:8000/')
print(r.status_code)
total = 0
while True:
    data = r.read(512)
    if not data:
        break
    print(data)
    total += len(data)
print(total)
r.close()
