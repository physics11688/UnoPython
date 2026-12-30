# Change the SSID and password for each classroom board.
import network
from webserver import Server

ap = network.WLAN(network.AP_IF)
ap.active(True)
ap.start_ap('UnoPython-01', 'lesson1234')
print(ap.ifconfig()[0])

app = Server(80)
def home():
    return '<h1>Hello, UnoPython!</h1>'
app.route('/', home)
app.run()
