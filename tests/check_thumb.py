"""Run the compiled Thumb-2 probe on an emulated Cortex-M4."""
import random
import sys
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS
from unicorn.arm_const import (UC_CPU_ARM_CORTEX_M4, UC_ARM_REG_R0, UC_ARM_REG_R1,
    UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_LR, UC_ARM_REG_SP, UC_ARM_REG_PC)

entry = int(sys.argv[1], 16)
cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
base, dest, stop = 0x10000, 0x12000, 0x13f00
cpu.mem_map(base, 0x4000)
cpu.mem_write(base, Path("arithmetic.bin").read_bytes())
edges = [-2**31, -2**31+1, -65536, -46341, -46340, -1, 0, 1, 46340, 46341, 65536, 2**31-1]
rng = random.Random(11688)
pairs = [(a,b) for a in edges for b in edges]
for bits in (16, 32):
    pairs.extend((rng.randrange(-2**(bits-1), 2**(bits-1)),
                  rng.randrange(-2**(bits-1), 2**(bits-1))) for _ in range(2000))
for a,b in pairs:
    for op,z in [('+',a+b),('-',a-b),('*',a*b)]:
        for reg,value in [(UC_ARM_REG_R0,a),(UC_ARM_REG_R1,b),(UC_ARM_REG_R2,ord(op)),
                          (UC_ARM_REG_R3,dest),(UC_ARM_REG_LR,stop|1),(UC_ARM_REG_SP,stop)]:
            cpu.reg_write(reg,value & 0xffffffff)
        cpu.mem_write(dest,b'keep')
        cpu.emu_start(entry|1,stop,count=100)
        ok = -2**31 <= z < 2**31
        assert cpu.reg_read(UC_ARM_REG_PC) == stop
        assert cpu.reg_read(UC_ARM_REG_SP) == stop
        assert cpu.reg_read(UC_ARM_REG_R0) == int(ok), (a,op,b)
        expected = z.to_bytes(4,'little',signed=True) if ok else b'keep'
        assert cpu.mem_read(dest,4) == expected, (a,op,b)
print(3*len(pairs), "Cortex-M4 arithmetic checks passed")
