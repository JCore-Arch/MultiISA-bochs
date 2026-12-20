#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
set -e
here="$(cd "$(dirname "$0")" && pwd)"
if [ -d "$here/bochs-3.1/bx_debug" ]; then
  cd "$here/bochs-3.1/bx_debug"
else
  cd "$here/../bochs-3.1/bx_debug"
fi
bison -d --defines=bx_parser.h -p bx -o bx_parser.cc bx_parser.y
flex -P bx -o bx_lexer.c bx_lexer.l
printf '\n#endif  /* if BX_DEBUGGER */\n/* The #endif is appended by the makefile after running yacc. */\n' >> bx_parser.cc
python3 - <<'PY'
p = 'bx_parser.h'
s = open(p).read()
s = s.replace('extern YYSTYPE bxlval;',
              '#ifdef __cplusplus\nextern "C" YYSTYPE bxlval;\n#else\nextern YYSTYPE bxlval;\n#endif')
open(p, 'w').write(s)
PY
grep -n 'SYMBOLNAME' bx_parser.y | tail -3
tail -4 bx_parser.cc
grep -n 'extern' bx_parser.h | tail -4
