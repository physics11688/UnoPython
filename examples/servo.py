from machine import Servo
import time

servo = Servo(9)
for angle in range(0, 181, 10):
    servo.write(angle)
    time.sleep_ms(100)
for angle in range(180, -1, -10):
    servo.write(angle)
    time.sleep_ms(100)
servo.detach()
