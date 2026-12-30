# Minimal LAN demo: GET-like requests only, no authentication.
import network
import socket
w = network.WLAN(network.STA_IF)
w.active(True)
w.connect('SSID', 'PASSWORD')
print(w.ifconfig())
s = socket.socket()
s.bind(('', 8080))
s.listen(1)
s.settimeout(60)
while True:
    pair = s.accept()
    c = pair[0]
    # Read through CRLF CRLF, including split TCP packets.
    a = 0
    b = 0
    d = 0
    e = 0
    count = 0
    while count < 4096:
        x = c.recv(1)
        if not x:
            break
        a = b
        b = d
        d = e
        e = x[0]
        count += 1
        if a == 13 and b == 10 and d == 13 and e == 10:
            c.sendall(b'HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 10\r\nConnection: close\r\n\r\n')
            c.sendall(b'UnoPython!')
            break
    c.close()
