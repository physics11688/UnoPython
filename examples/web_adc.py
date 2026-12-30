# Use the existing classroom Wi-Fi (2.4 GHz, WPA personal).
import network
from machine import ADC
from webserver import Server

wlan = network.WLAN(network.STA_IF)
wlan.active(True)
wlan.connect('SSID', 'PASSWORD')
print(wlan.ifconfig()[0])

sensor = ADC(14)
app = Server(80)
def home():
    return '<h1>Sensor</h1><a href="/value">Read A0</a>'
def value():
    return sensor.read_u16()
app.route('/', home)
app.route('/value', value)
app.run()
