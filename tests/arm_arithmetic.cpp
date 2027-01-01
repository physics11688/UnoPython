// Code-size probe only. Not linked into the sketch.
// All variants store a signed 32-bit result on success and leave *out
// untouched on overflow. op is one of '+', '-' or '*'.
#include <stdint.h>
extern "C" bool wide(int32_t x, int32_t y, char op, int32_t* out) {
  int64_t z = op == '+' ? int64_t(x)+y : op == '-' ? int64_t(x)-y : int64_t(x)*y;
  if (z < INT32_MIN || z > INT32_MAX) return false;
  *out = int32_t(z);
  return true;
}
extern "C" bool checked(int32_t x, int32_t y, char op, int32_t* out) {
  int32_t z;
  if (op == '+' ? __builtin_add_overflow(x,y,&z) :
      op == '-' ? __builtin_sub_overflow(x,y,&z) :
                  __builtin_mul_overflow(x,y,&z)) return false;
  *out = z;
  return true;
}
#if defined(__ARM_ARCH_7EM__)
// AAPCS: x, y, op, out arrive in r0..r3. Only caller-saved registers used.
asm(R"(
.syntax unified
.thumb
.text
.balign 2
.global thumb_checked
.type thumb_checked,%function
.thumb_func
thumb_checked:
  cmp r2, #43
  beq 1f
  cmp r2, #45
  beq 2f
  smull r0, r2, r0, r1
  cmp r2, r0, asr #31
  bne 4f
  b 3f
1:
  adds r0, r0, r1
  bvs 4f
  b 3f
2:
  subs r0, r0, r1
  bvs 4f
3:
  str r0, [r3]
  movs r0, #1
  bx lr
4:
  movs r0, #0
  bx lr
.size thumb_checked, .-thumb_checked
)");
#endif
