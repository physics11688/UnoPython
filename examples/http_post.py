import network
import requests
w = network.WLAN(network.STA_IF)
w.active(True)
w.connect('SSID', 'PASSWORD')
# Example text/plain payload; customize the receiving endpoint.
r = requests.post('http://192.168.11.100:8000/data', b'hello=uno')
print(r.status_code)
while True:
    data = r.read(256)
    if not data:
        break
    print(data)
r.close()
