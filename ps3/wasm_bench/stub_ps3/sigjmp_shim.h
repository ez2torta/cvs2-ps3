/* PSL1GHT: sin siglongjmp; las trampas de wasm2c usan setjmp/longjmp normales. */
#include <setjmp.h>
#undef sigsetjmp
#undef siglongjmp
#define sigsetjmp(b, s) setjmp(b)
#define siglongjmp(b, v) longjmp(b, v)
