import network

wlan = network.WLAN(network.STA_IF)
wlan.active(True)
wlan.connect("YOUR_SSID", "YOUR_PASSWORD")
if wlan.isconnected():
    print(wlan.ifconfig())
    print("IP: " + wlan.ifconfig()[0])
