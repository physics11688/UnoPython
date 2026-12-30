import network
from machine import Servo
from webserver import Server

ap = network.WLAN(network.AP_IF)
ap.active(True)
ap.start_ap("UnoPython-servo", "lesson1234")
print(ap.ifconfig()[0])
servo = Servo(9)
app = Server(80)

def home():
    a = '<h1>Servo</h1><form method="post" action="/left"><button>0</button></form>'
    b = '<form method="post" action="/mid"><button>90</button></form>'
    c = '<form method="post" action="/right"><button>180</button></form>'
    return a+b+c

def left():
    servo.write(0)
    return home()

def mid():
    servo.write(90)
    return home()

def right():
    servo.write(180)
    return home()

app.route("/", home)
app.route("/left", left, "POST")
app.route("/mid", mid, "POST")
app.route("/right", right, "POST")
app.run()
