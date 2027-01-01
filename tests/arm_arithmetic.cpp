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
#include "../UnoPython/UnoThumb.h"
#if defined(__ARM_ARCH_7EM__) && defined(__thumb2__)
extern "C" bool thumb_checked(int32_t x,int32_t y,char op,int32_t* out) {
  return unoThumbChecked(x,y,op,out);
}
#endif
