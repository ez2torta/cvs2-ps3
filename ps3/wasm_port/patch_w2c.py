#!/usr/bin/env python3
"""Patches wasm2c's cvs2-impl.h for the game: x/0 gives 0 (what the native build's SIGFPE handler does), INT_MIN/-1
gives INT_MIN, and call_indirect does not check the signature (the game casts function pointers)."""
import sys, re
p = sys.argv[1]
s = open(p).read()
def sub(a, b):
    global s
    assert a in s, a
    s = s.replace(a, b, 1)
sub('''  ((UNLIKELY((y) == 0))                  ? TRAP(DIV_BY_ZERO)  \\
   : (UNLIKELY((x) == min && (y) == -1)) ? TRAP(INT_OVERFLOW) \\
                                         : (ut)((x) / (y)))''',
    '''  ((UNLIKELY((y) == 0))                  ? 0  \\
   : (UNLIKELY((x) == min && (y) == -1)) ? (ut)min \\
                                         : (ut)((x) / (y)))''')
sub('''  ((UNLIKELY((y) == 0))                  ? TRAP(DIV_BY_ZERO) \\
   : (UNLIKELY((x) == min && (y) == -1)) ? 0                 \\''',
    '''  ((UNLIKELY((y) == 0))                  ? 0 \\
   : (UNLIKELY((x) == min && (y) == -1)) ? 0                 \\''')
sub('((UNLIKELY((y) == 0)) ? TRAP(DIV_BY_ZERO) : ((x)op(y)))', '((UNLIKELY((y) == 0)) ? 0 : ((x)op(y)))')
sub('''#define CALL_INDIRECT(table, t, ft, x, ...) \\
  (CHECK_CALL_INDIRECT(table, ft, x),       \\''', '''#define CALL_INDIRECT(table, t, ft, x, ...) \\
  ((void)((x) < table.size ? 0 : (TRAP(CALL_INDIRECT), 0)),       \\''')
# ppu-gcc 7: `const char* const` ids are not constant initializers; the array form is
sub('#if defined(__GNUC__) || defined(__clang__)\n#define FUNC_TYPE_DECL_EXTERN_T', '#if 0\n#define FUNC_TYPE_DECL_EXTERN_T')
# Big-endian host (the PPU): wasm2c keeps the memory byte-reversed (data_end - addr - n) and never sets data_end in this
# runtime. Here the memory image is the little-endian one, as on x86 (the host code reads it that way: ROM, sound, frame
# lists), and each load/store swaps bytes (one lwbrx/stwbrx on the PPU).
sub('#define MEM_ADDR(mem, addr, n) ((mem)->data_end - (addr) - (n))', '#define MEM_ADDR(mem, addr, n) &((mem)->data[addr])')
sub('''#if WABT_BIG_ENDIAN
  for (size_t i = 0; i < n; i++) {
    dest[i] = src[n - i - 1];
  }
#else
  wasm_rt_memcpy(dest, src, n);
#endif''', '  wasm_rt_memcpy(dest, src, n);')
sub('#define DEFINE_LOAD(name, t1, t2, t3, force_read)', '''#if WABT_BIG_ENDIAN
static inline void cvs2_swapn(void* p, size_t n) {
  if (n == 2) { uint16_t v; memcpy(&v, p, 2); v = __builtin_bswap16(v); memcpy(p, &v, 2); }
  else if (n == 4) { uint32_t v; memcpy(&v, p, 4); v = __builtin_bswap32(v); memcpy(p, &v, 4); }
  else if (n == 8) { uint64_t v; memcpy(&v, p, 8); v = __builtin_bswap64(v); memcpy(p, &v, 8); }
}
#define CVS2_SWAP(x) cvs2_swapn(&(x), sizeof(x))
#else
#define CVS2_SWAP(x)
#endif
#define DEFINE_LOAD(name, t1, t2, t3, force_read)''')
sub(r'''                   sizeof(t1));                                               \
    t3 ret = (t3)(t2)result;''', r'''                   sizeof(t1));                                               \
    CVS2_SWAP(result);                                                        \
    t3 ret = (t3)(t2)result;''')
sub(r'''    t1 wrapped = (t1)value;                                            \
''', r'''    t1 wrapped = (t1)value;                                            \
    CVS2_SWAP(wrapped);                                                \
''')
# CVS2_NOBOUNDS=1: the memory is a power of two (128 MB, fixed): an address is masked instead of compared, so a stray
# access lands inside the memory (and does not trap). One AND in place of a compare and a branch on every load/store.
import os
if os.environ.get('CVS2_NOBOUNDS'):
    sub('// MEMCHECK_GENERAL can be used for any memory', '''#undef MEMCHECK_DEFAULT32
#define MEMCHECK_DEFAULT32(mem, local_memory_size, a, t) a &= 0x07FFFFFFu;
// MEMCHECK_GENERAL can be used for any memory''')
open(p, 'w').write(s)
