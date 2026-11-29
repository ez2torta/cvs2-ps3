#!/usr/bin/env python3
"""Patches wasm2c's cvs2-impl.h for the game: x/0 gives 0 (what the native build's SIGFPE handler does), INT_MIN/-1
gives INT_MIN, and call_indirect does not check the signature (the game casts function pointers)."""
import sys, re
def sub(a, b):
    global s
    assert a in s, a
    s = s.replace(a, b, 1)
def sub1(a, b):   # the text must be there exactly once
    global s
    assert s.count(a) == 1, a
    s = s.replace(a, b, 1)

# --mem wasm-rt-mem-impl.c wasm-rt-mem-impl-helper.inc: patches copies of wasm2c's memory runtime (in the build
# directory, never wabt's own) for -DCVS2_FIXEDMEM=<bytes, a power of two>: the module's memory is one static array that
# never moves (MEM_ADDR is a constant address), grown in place up to its size. Without the define they build as before.
if sys.argv[1] == '--mem':
    s = open(sys.argv[2]).read()
    sub1('#include "wasm-rt-impl.h"\n', '''#include "wasm-rt-impl.h"

#ifdef CVS2_FIXEDMEM
#include <string.h>
/* the module's memory: fixed, so its address is a constant in the generated code; 16 bytes past the mask's reach */
uint8_t cvs2_wasm_mem[CVS2_FIXEDMEM + 16] __attribute__((aligned(128)));
#endif
''')
    open(sys.argv[2], 'w').write(s)
    s = open(sys.argv[3]).read()
    sub1('''  memory->data = (MEMORY_CELL_TYPE)calloc(byte_length, 1);
''', '''#if defined(CVS2_FIXEDMEM) && defined(WASM_RT_MEM_OPS)
  if (byte_length > CVS2_FIXEDMEM) {
    abort();
  }
  memset(cvs2_wasm_mem, 0, (size_t)byte_length);
  memory->data = cvs2_wasm_mem;
#else
  memory->data = (MEMORY_CELL_TYPE)calloc(byte_length, 1);
#endif
''')
    # the big-endian branch below moves the whole memory (it is for wasm2c's byte-reversed layout, which patch_w2c.py
    # replaces with the little-endian one): with the fixed memory nothing moves
    sub1('''  uint8_t* new_data = realloc((void*)memory->data, new_size);
''', '''#if defined(CVS2_FIXEDMEM) && defined(WASM_RT_MEM_OPS)
  if (new_size > CVS2_FIXEDMEM) {
    return -1;
  }
  memset((void*)(memory->data + old_size), 0, delta_size);
  memory->data_end = memory->data + new_size;
  return 0;
#endif
  uint8_t* new_data = realloc((void*)memory->data, new_size);
''')
    sub1('''  free((void*)memory->data);
''', '''#if defined(CVS2_FIXEDMEM) && defined(WASM_RT_MEM_OPS)
  if ((void*)memory->data == (void*)cvs2_wasm_mem) {
    return;
  }
#endif
  free((void*)memory->data);
''')
    open(sys.argv[3], 'w').write(s)
    sys.exit(0)

p = sys.argv[1]
s = open(p).read()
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
# -DCVS2_FIXEDMEM=<bytes>: the memory is cvs2_wasm_mem (see --mem above). Every load and store uses its constant address
# instead of instance->w2c_memory.data, and the address is masked to the size instead of compared with mem->size: one
# AND in place of two loads, a compare and a branch. A stray access lands inside the memory (and does not trap).
sub1('#define LOAD_DATA(m, o, i, s)', '''#ifdef CVS2_FIXEDMEM
extern uint8_t cvs2_wasm_mem[];
typedef char cvs2_fixedmem_is_a_power_of_two[((CVS2_FIXEDMEM) & ((CVS2_FIXEDMEM) - 1)) == 0 ? 1 : -1];
#undef MEM_ADDR
#define MEM_ADDR(mem, addr, n) (&cvs2_wasm_mem[addr])
#undef MEM_ADDR_MEMOP
#define MEM_ADDR_MEMOP(mem, addr, n) (&cvs2_wasm_mem[addr])
#endif
#define LOAD_DATA(m, o, i, s)''')
sub1('// MEMCHECK_GENERAL can be used for any memory', '''#ifdef CVS2_FIXEDMEM
#undef MEMCHECK_DEFAULT32
#define MEMCHECK_DEFAULT32(mem, local_memory_size, a, t) a &= (u64)((CVS2_FIXEDMEM) - 1);
#endif
// MEMCHECK_GENERAL can be used for any memory''')
# CVS2_NOBOUNDS=1: the memory is a power of two (128 MB, fixed): an address is masked instead of compared, so a stray
# access lands inside the memory (and does not trap). One AND in place of a compare and a branch on every load/store.
import os
if os.environ.get('CVS2_NOBOUNDS'):
    sub('// MEMCHECK_GENERAL can be used for any memory', '''#undef MEMCHECK_DEFAULT32
#define MEMCHECK_DEFAULT32(mem, local_memory_size, a, t) a &= 0x07FFFFFFu;
// MEMCHECK_GENERAL can be used for any memory''')
open(p, 'w').write(s)
