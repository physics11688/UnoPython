# Run on the actual board; time is measured in milliseconds.
from time import ticks_ms, ticks_diff
start = ticks_ms()
total = 0
for i in range(10000):
    total += (i % 10)*3 + 1
print("integer ms", ticks_diff(ticks_ms(), start), total)
start = ticks_ms()
total = 0
for i in range(300):
    a = []
    for j in range(48):
        a.append(j)
    total += sum(a)
print("list ms", ticks_diff(ticks_ms(), start), total)
start = ticks_ms()
total = 0
for i in range(10000):
    b = b'abcdef'
    total += len(b)
print("bytes ms", ticks_diff(ticks_ms(), start), total)
start = ticks_ms()
total = 0
for i in range(1000):
    s = str(i)
    total += len(s)
print("string ms", ticks_diff(ticks_ms(), start), total)
d = {'one':1,'two':2,'three':3,'four':4}
start = ticks_ms()
total = 0
for i in range(10000):
    total += d['four']
print("dict ms", ticks_diff(ticks_ms(), start), total)
