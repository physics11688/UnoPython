import network
import socket
w = network.WLAN(network.STA_IF)
w.active(True)
w.connect('SSID', 'PASSWORD')
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(('', 9000))
s.settimeout(60)
print(w.ifconfig())
while True:
    packet = s.recvfrom(512)
    s.sendto(packet[0], packet[1])
