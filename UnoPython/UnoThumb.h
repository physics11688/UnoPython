#pragma once
#include <stdint.h>

#if defined(__ARM_ARCH_7EM__) && defined(__thumb2__)
// Only for the three checked integer operators. Bind the operands directly
// to the caller's registers. Early-clobber outputs cannot alias live inputs.
static inline __attribute__((always_inline))
bool unoThumbChecked(int32_t x,int32_t y,char op,int32_t* out){
  int32_t z,overflow;
  asm(
    "cmp %[op], #43\n\t"          // '+'
    "beq 1f\n\t"
    "cmp %[op], #45\n\t"          // '-'
    "beq 2f\n\t"
    "smull %[z], %[ov], %[x], %[y]\n\t"
    "eor %[ov], %[ov], %[z], asr #31\n\t" // high half must sign extend low
    "b 4f\n"
    "1: adds %[z], %[x], %[y]\n\t"
    "b 3f\n"
    "2: subs %[z], %[x], %[y]\n"
    "3: ite vs\n\t"
    "movvs %[ov], #1\n\t"
    "movvc %[ov], #0\n"
    "4:"
    : [z] "=&l"(z), [ov] "=&l"(overflow)
    : [x] "l"(x), [y] "l"(y), [op] "l"(op)
    : "cc");
  if(overflow)return false;
  *out=z;
  return true;
}
#endif
