# Connect a phone to this AP, then open the printed IP in a browser.
# Change the SSID and password for each classroom board.
import network
from machine import Pin
from webserver import Server

ap = network.WLAN(network.AP_IF)
ap.active(True)
ap.start_ap('UnoPython-01', 'lesson1234')
print(ap.ifconfig()[0])

led = Pin(13, Pin.OUT)
led.off()
app = Server(80)

def home():
    return '<h1>LED</h1><form action="/on" method="post"><button>ON</button></form><form action="/off" method="post"><button>OFF</button></form>'

def turn_on():
    led.on()
    return '<h1>LED ON</h1><a href="/">Back</a>'

def turn_off():
    led.off()
    return '<h1>LED OFF</h1><a href="/">Back</a>'

app.route('/', home)
app.route('/on', turn_on, 'POST')
app.route('/off', turn_off, 'POST')
app.run()
