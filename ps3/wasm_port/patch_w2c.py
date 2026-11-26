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
open(p, 'w').write(s)
