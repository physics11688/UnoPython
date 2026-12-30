import network
import requests
w = network.WLAN(network.STA_IF)
w.active(True)
w.connect("YOUR_SSID", "YOUR_PASSWORD")
r = requests.get("https://example.org/")
print(r.status_code)
print(r.read(128))
r.close()
