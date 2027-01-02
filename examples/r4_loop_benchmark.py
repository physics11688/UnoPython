# UNO R4 WiFi. Run as a file after reset, once per firmware.
# First row warms up. Compare the median of rows 1..5 in milliseconds.
# Columns: trial, count, sum, calls, control (for), all_results_correct
from time import ticks_ms, ticks_diff

def bump(n):
    return n + 1

for trial in range(6):
    i = 0
    t = ticks_ms()
    while i < 10000:
        i += 1
    count_ms = ticks_diff(ticks_ms(), t)
    ok = i == 10000

    i = 0
    total = 0
    t = ticks_ms()
    while i < 5000:
        total += i
        i = i + 1
    sum_ms = ticks_diff(ticks_ms(), t)
    ok = ok and i == 5000 and total == 12497500

    i = 0
    t = ticks_ms()
    while i < 5000:
        bump(i)
        i += 1
    call_ms = ticks_diff(ticks_ms(), t)
    ok = ok and i == 5000

    total = 0
    t = ticks_ms()
    for k in range(5000):
        total += k
    ctrl_ms = ticks_diff(ticks_ms(), t)
    ok = ok and total == 12497500
    print(trial, count_ms, sum_ms, call_ms, ctrl_ms, ok)
