import network
import socket
w = network.WLAN(network.STA_IF)
w.active(True)
w.connect('SSID', 'PASSWORD')
s = socket.socket()
s.connect(('192.168.11.100', 9000))
s.sendall(b'Hello from UnoPython\n')
print(s.recv(512))
s.close()
