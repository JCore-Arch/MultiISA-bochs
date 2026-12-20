/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison implementation for Yacc-like parsers in C

   Copyright (C) 1984, 1989-1990, 2000-2015, 2018-2021 Free Software Foundation,
   Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.  */

/* As a special exception, you may create a larger work that contains
   part or all of the Bison parser skeleton and distribute that work
   under terms of your choice, so long as that work isn't itself a
   parser generator using the skeleton or a modified version thereof
   as a parser skeleton.  Alternatively, if you modify or redistribute
   the parser skeleton itself, you may (at your option) remove this
   special exception, which will cause the skeleton and the resulting
   Bison output files to be licensed under the GNU General Public
   License without this special exception.

   This special exception was added by the Free Software Foundation in
   version 2.2 of Bison.  */

/* C LALR(1) parser skeleton written by Richard Stallman, by
   simplifying the original so-called "semantic" parser.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

/* All symbols defined below should begin with yy or YY, to avoid
   infringing on user name space.  This should be done even for local
   variables, as they might otherwise be expanded by user macros.
   There are some unavoidable exceptions within include files to
   define necessary library symbols; they are noted "INFRINGES ON
   USER NAME SPACE" below.  */

/* Identify Bison output, and Bison version.  */
#define YYBISON 30802

/* Bison version string.  */
#define YYBISON_VERSION "3.8.2"

/* Skeleton name.  */
#define YYSKELETON_NAME "yacc.c"

/* Pure parsers.  */
#define YYPURE 0

/* Push parsers.  */
#define YYPUSH 0

/* Pull parsers.  */
#define YYPULL 1


/* Substitute the variable and function names.  */
#define yyparse         bxparse
#define yylex           bxlex
#define yyerror         bxerror
#define yydebug         bxdebug
#define yynerrs         bxnerrs
#define yylval          bxlval
#define yychar          bxchar

/* First part of user prologue.  */
#line 5 "bx_parser.y"

#include <stdio.h>
#include <stdlib.h>
#include "debug.h"

#if BX_DEBUGGER
Bit64u eval_value;

#line 87 "bx_parser.cc"

# ifndef YY_CAST
#  ifdef __cplusplus
#   define YY_CAST(Type, Val) static_cast<Type> (Val)
#   define YY_REINTERPRET_CAST(Type, Val) reinterpret_cast<Type> (Val)
#  else
#   define YY_CAST(Type, Val) ((Type) (Val))
#   define YY_REINTERPRET_CAST(Type, Val) ((Type) (Val))
#  endif
# endif
# ifndef YY_NULLPTR
#  if defined __cplusplus
#   if 201103L <= __cplusplus
#    define YY_NULLPTR nullptr
#   else
#    define YY_NULLPTR 0
#   endif
#  else
#   define YY_NULLPTR ((void*)0)
#  endif
# endif

#include "bx_parser.h"
/* Symbol kind.  */
enum yysymbol_kind_t
{
  YYSYMBOL_YYEMPTY = -2,
  YYSYMBOL_YYEOF = 0,                      /* "end of file"  */
  YYSYMBOL_YYerror = 1,                    /* error  */
  YYSYMBOL_YYUNDEF = 2,                    /* "invalid token"  */
  YYSYMBOL_BX_TOKEN_8BH_REG = 3,           /* BX_TOKEN_8BH_REG  */
  YYSYMBOL_BX_TOKEN_8BL_REG = 4,           /* BX_TOKEN_8BL_REG  */
  YYSYMBOL_BX_TOKEN_16B_REG = 5,           /* BX_TOKEN_16B_REG  */
  YYSYMBOL_BX_TOKEN_32B_REG = 6,           /* BX_TOKEN_32B_REG  */
  YYSYMBOL_BX_TOKEN_64B_REG = 7,           /* BX_TOKEN_64B_REG  */
  YYSYMBOL_BX_TOKEN_CS = 8,                /* BX_TOKEN_CS  */
  YYSYMBOL_BX_TOKEN_ES = 9,                /* BX_TOKEN_ES  */
  YYSYMBOL_BX_TOKEN_SS = 10,               /* BX_TOKEN_SS  */
  YYSYMBOL_BX_TOKEN_DS = 11,               /* BX_TOKEN_DS  */
  YYSYMBOL_BX_TOKEN_FS = 12,               /* BX_TOKEN_FS  */
  YYSYMBOL_BX_TOKEN_GS = 13,               /* BX_TOKEN_GS  */
  YYSYMBOL_BX_TOKEN_OPMASK_REG = 14,       /* BX_TOKEN_OPMASK_REG  */
  YYSYMBOL_BX_TOKEN_FLAGS = 15,            /* BX_TOKEN_FLAGS  */
  YYSYMBOL_BX_TOKEN_ON = 16,               /* BX_TOKEN_ON  */
  YYSYMBOL_BX_TOKEN_OFF = 17,              /* BX_TOKEN_OFF  */
  YYSYMBOL_BX_TOKEN_CONTINUE = 18,         /* BX_TOKEN_CONTINUE  */
  YYSYMBOL_BX_TOKEN_IF = 19,               /* BX_TOKEN_IF  */
  YYSYMBOL_BX_TOKEN_STEPN = 20,            /* BX_TOKEN_STEPN  */
  YYSYMBOL_BX_TOKEN_STEP_OVER = 21,        /* BX_TOKEN_STEP_OVER  */
  YYSYMBOL_BX_TOKEN_SET = 22,              /* BX_TOKEN_SET  */
  YYSYMBOL_BX_TOKEN_DEBUGGER = 23,         /* BX_TOKEN_DEBUGGER  */
  YYSYMBOL_BX_TOKEN_LIST_BREAK = 24,       /* BX_TOKEN_LIST_BREAK  */
  YYSYMBOL_BX_TOKEN_VBREAKPOINT = 25,      /* BX_TOKEN_VBREAKPOINT  */
  YYSYMBOL_BX_TOKEN_LBREAKPOINT = 26,      /* BX_TOKEN_LBREAKPOINT  */
  YYSYMBOL_BX_TOKEN_PBREAKPOINT = 27,      /* BX_TOKEN_PBREAKPOINT  */
  YYSYMBOL_BX_TOKEN_DEL_BREAKPOINT = 28,   /* BX_TOKEN_DEL_BREAKPOINT  */
  YYSYMBOL_BX_TOKEN_ENABLE_BREAKPOINT = 29, /* BX_TOKEN_ENABLE_BREAKPOINT  */
  YYSYMBOL_BX_TOKEN_DISABLE_BREAKPOINT = 30, /* BX_TOKEN_DISABLE_BREAKPOINT  */
  YYSYMBOL_BX_TOKEN_INFO = 31,             /* BX_TOKEN_INFO  */
  YYSYMBOL_BX_TOKEN_PIPELINE = 32,         /* BX_TOKEN_PIPELINE  */
  YYSYMBOL_BX_TOKEN_QUIT = 33,             /* BX_TOKEN_QUIT  */
  YYSYMBOL_BX_TOKEN_R = 34,                /* BX_TOKEN_R  */
  YYSYMBOL_BX_TOKEN_REGS = 35,             /* BX_TOKEN_REGS  */
  YYSYMBOL_BX_TOKEN_CPU = 36,              /* BX_TOKEN_CPU  */
  YYSYMBOL_BX_TOKEN_FPU = 37,              /* BX_TOKEN_FPU  */
  YYSYMBOL_BX_TOKEN_MMX = 38,              /* BX_TOKEN_MMX  */
  YYSYMBOL_BX_TOKEN_XMM = 39,              /* BX_TOKEN_XMM  */
  YYSYMBOL_BX_TOKEN_YMM = 40,              /* BX_TOKEN_YMM  */
  YYSYMBOL_BX_TOKEN_ZMM = 41,              /* BX_TOKEN_ZMM  */
  YYSYMBOL_BX_TOKEN_AVX = 42,              /* BX_TOKEN_AVX  */
  YYSYMBOL_BX_TOKEN_AMX = 43,              /* BX_TOKEN_AMX  */
  YYSYMBOL_BX_TOKEN_TILE = 44,             /* BX_TOKEN_TILE  */
  YYSYMBOL_BX_TOKEN_IDT = 45,              /* BX_TOKEN_IDT  */
  YYSYMBOL_BX_TOKEN_IVT = 46,              /* BX_TOKEN_IVT  */
  YYSYMBOL_BX_TOKEN_GDT = 47,              /* BX_TOKEN_GDT  */
  YYSYMBOL_BX_TOKEN_LDT = 48,              /* BX_TOKEN_LDT  */
  YYSYMBOL_BX_TOKEN_TSS = 49,              /* BX_TOKEN_TSS  */
  YYSYMBOL_BX_TOKEN_TAB = 50,              /* BX_TOKEN_TAB  */
  YYSYMBOL_BX_TOKEN_ALL = 51,              /* BX_TOKEN_ALL  */
  YYSYMBOL_BX_TOKEN_LINUX = 52,            /* BX_TOKEN_LINUX  */
  YYSYMBOL_BX_TOKEN_DEBUG_REGS = 53,       /* BX_TOKEN_DEBUG_REGS  */
  YYSYMBOL_BX_TOKEN_CONTROL_REGS = 54,     /* BX_TOKEN_CONTROL_REGS  */
  YYSYMBOL_BX_TOKEN_SEGMENT_REGS = 55,     /* BX_TOKEN_SEGMENT_REGS  */
  YYSYMBOL_BX_TOKEN_EXAMINE = 56,          /* BX_TOKEN_EXAMINE  */
  YYSYMBOL_BX_TOKEN_XFORMAT = 57,          /* BX_TOKEN_XFORMAT  */
  YYSYMBOL_BX_TOKEN_DISFORMAT = 58,        /* BX_TOKEN_DISFORMAT  */
  YYSYMBOL_BX_TOKEN_RESTORE = 59,          /* BX_TOKEN_RESTORE  */
  YYSYMBOL_BX_TOKEN_SNAPSHOT = 60,         /* BX_TOKEN_SNAPSHOT  */
  YYSYMBOL_BX_TOKEN_WRITEMEM = 61,         /* BX_TOKEN_WRITEMEM  */
  YYSYMBOL_BX_TOKEN_LOADMEM = 62,          /* BX_TOKEN_LOADMEM  */
  YYSYMBOL_BX_TOKEN_SETPMEM = 63,          /* BX_TOKEN_SETPMEM  */
  YYSYMBOL_BX_TOKEN_DEREF = 64,            /* BX_TOKEN_DEREF  */
  YYSYMBOL_BX_TOKEN_SYMBOLNAME = 65,       /* BX_TOKEN_SYMBOLNAME  */
  YYSYMBOL_BX_TOKEN_QUERY = 66,            /* BX_TOKEN_QUERY  */
  YYSYMBOL_BX_TOKEN_PENDING = 67,          /* BX_TOKEN_PENDING  */
  YYSYMBOL_BX_TOKEN_TAKE = 68,             /* BX_TOKEN_TAKE  */
  YYSYMBOL_BX_TOKEN_DMA = 69,              /* BX_TOKEN_DMA  */
  YYSYMBOL_BX_TOKEN_IRQ = 70,              /* BX_TOKEN_IRQ  */
  YYSYMBOL_BX_TOKEN_SMI = 71,              /* BX_TOKEN_SMI  */
  YYSYMBOL_BX_TOKEN_NMI = 72,              /* BX_TOKEN_NMI  */
  YYSYMBOL_BX_TOKEN_TLB = 73,              /* BX_TOKEN_TLB  */
  YYSYMBOL_BX_TOKEN_DISASM = 74,           /* BX_TOKEN_DISASM  */
  YYSYMBOL_BX_TOKEN_INSTRUMENT = 75,       /* BX_TOKEN_INSTRUMENT  */
  YYSYMBOL_BX_TOKEN_STRING = 76,           /* BX_TOKEN_STRING  */
  YYSYMBOL_BX_TOKEN_STOP = 77,             /* BX_TOKEN_STOP  */
  YYSYMBOL_BX_TOKEN_DOIT = 78,             /* BX_TOKEN_DOIT  */
  YYSYMBOL_BX_TOKEN_CRC = 79,              /* BX_TOKEN_CRC  */
  YYSYMBOL_BX_TOKEN_TRACE = 80,            /* BX_TOKEN_TRACE  */
  YYSYMBOL_BX_TOKEN_TRACEREG = 81,         /* BX_TOKEN_TRACEREG  */
  YYSYMBOL_BX_TOKEN_TRACEMEM = 82,         /* BX_TOKEN_TRACEMEM  */
  YYSYMBOL_BX_TOKEN_SWITCH_MODE = 83,      /* BX_TOKEN_SWITCH_MODE  */
  YYSYMBOL_BX_TOKEN_SIZE = 84,             /* BX_TOKEN_SIZE  */
  YYSYMBOL_BX_TOKEN_PTIME = 85,            /* BX_TOKEN_PTIME  */
  YYSYMBOL_BX_TOKEN_TIMEBP_ABSOLUTE = 86,  /* BX_TOKEN_TIMEBP_ABSOLUTE  */
  YYSYMBOL_BX_TOKEN_TIMEBP = 87,           /* BX_TOKEN_TIMEBP  */
  YYSYMBOL_BX_TOKEN_MODEBP = 88,           /* BX_TOKEN_MODEBP  */
  YYSYMBOL_BX_TOKEN_VMEXITBP = 89,         /* BX_TOKEN_VMEXITBP  */
  YYSYMBOL_BX_TOKEN_PRINT_STACK = 90,      /* BX_TOKEN_PRINT_STACK  */
  YYSYMBOL_BX_TOKEN_BT = 91,               /* BX_TOKEN_BT  */
  YYSYMBOL_BX_TOKEN_WATCH = 92,            /* BX_TOKEN_WATCH  */
  YYSYMBOL_BX_TOKEN_UNWATCH = 93,          /* BX_TOKEN_UNWATCH  */
  YYSYMBOL_BX_TOKEN_VWATCH = 94,           /* BX_TOKEN_VWATCH  */
  YYSYMBOL_BX_TOKEN_VUNWATCH = 95,         /* BX_TOKEN_VUNWATCH  */
  YYSYMBOL_BX_TOKEN_READ = 96,             /* BX_TOKEN_READ  */
  YYSYMBOL_BX_TOKEN_WRITE = 97,            /* BX_TOKEN_WRITE  */
  YYSYMBOL_BX_TOKEN_RUN_TO_LADDR = 98,     /* BX_TOKEN_RUN_TO_LADDR  */
  YYSYMBOL_BX_TOKEN_SHOW = 99,             /* BX_TOKEN_SHOW  */
  YYSYMBOL_BX_TOKEN_LOAD_SYMBOLS = 100,    /* BX_TOKEN_LOAD_SYMBOLS  */
  YYSYMBOL_BX_TOKEN_SET_MAGIC_BREAK_POINTS = 101, /* BX_TOKEN_SET_MAGIC_BREAK_POINTS  */
  YYSYMBOL_BX_TOKEN_CLEAR_MAGIC_BREAK_POINTS = 102, /* BX_TOKEN_CLEAR_MAGIC_BREAK_POINTS  */
  YYSYMBOL_BX_TOKEN_SYMBOLS = 103,         /* BX_TOKEN_SYMBOLS  */
  YYSYMBOL_BX_TOKEN_LIST_SYMBOLS = 104,    /* BX_TOKEN_LIST_SYMBOLS  */
  YYSYMBOL_BX_TOKEN_GLOBAL = 105,          /* BX_TOKEN_GLOBAL  */
  YYSYMBOL_BX_TOKEN_WHERE = 106,           /* BX_TOKEN_WHERE  */
  YYSYMBOL_BX_TOKEN_PRINT_STRING = 107,    /* BX_TOKEN_PRINT_STRING  */
  YYSYMBOL_BX_TOKEN_NUMERIC = 108,         /* BX_TOKEN_NUMERIC  */
  YYSYMBOL_BX_TOKEN_PAGE = 109,            /* BX_TOKEN_PAGE  */
  YYSYMBOL_BX_TOKEN_HELP = 110,            /* BX_TOKEN_HELP  */
  YYSYMBOL_BX_TOKEN_XML = 111,             /* BX_TOKEN_XML  */
  YYSYMBOL_BX_TOKEN_CALC = 112,            /* BX_TOKEN_CALC  */
  YYSYMBOL_BX_TOKEN_ADDLYT = 113,          /* BX_TOKEN_ADDLYT  */
  YYSYMBOL_BX_TOKEN_REMLYT = 114,          /* BX_TOKEN_REMLYT  */
  YYSYMBOL_BX_TOKEN_LYT = 115,             /* BX_TOKEN_LYT  */
  YYSYMBOL_BX_TOKEN_SOURCE = 116,          /* BX_TOKEN_SOURCE  */
  YYSYMBOL_BX_TOKEN_DEVICE = 117,          /* BX_TOKEN_DEVICE  */
  YYSYMBOL_BX_TOKEN_GENERIC = 118,         /* BX_TOKEN_GENERIC  */
  YYSYMBOL_BX_TOKEN_DEREF_CHR = 119,       /* BX_TOKEN_DEREF_CHR  */
  YYSYMBOL_BX_TOKEN_RSHIFT = 120,          /* BX_TOKEN_RSHIFT  */
  YYSYMBOL_BX_TOKEN_LSHIFT = 121,          /* BX_TOKEN_LSHIFT  */
  YYSYMBOL_BX_TOKEN_EQ = 122,              /* BX_TOKEN_EQ  */
  YYSYMBOL_BX_TOKEN_NE = 123,              /* BX_TOKEN_NE  */
  YYSYMBOL_BX_TOKEN_LE = 124,              /* BX_TOKEN_LE  */
  YYSYMBOL_BX_TOKEN_GE = 125,              /* BX_TOKEN_GE  */
  YYSYMBOL_BX_TOKEN_REG_IP = 126,          /* BX_TOKEN_REG_IP  */
  YYSYMBOL_BX_TOKEN_REG_EIP = 127,         /* BX_TOKEN_REG_EIP  */
  YYSYMBOL_BX_TOKEN_REG_RIP = 128,         /* BX_TOKEN_REG_RIP  */
  YYSYMBOL_BX_TOKEN_REG_SSP = 129,         /* BX_TOKEN_REG_SSP  */
  YYSYMBOL_130_ = 130,                     /* '+'  */
  YYSYMBOL_131_ = 131,                     /* '-'  */
  YYSYMBOL_132_ = 132,                     /* '|'  */
  YYSYMBOL_133_ = 133,                     /* '^'  */
  YYSYMBOL_134_ = 134,                     /* '<'  */
  YYSYMBOL_135_ = 135,                     /* '>'  */
  YYSYMBOL_136_ = 136,                     /* '*'  */
  YYSYMBOL_137_ = 137,                     /* '/'  */
  YYSYMBOL_138_ = 138,                     /* '&'  */
  YYSYMBOL_NOT = 139,                      /* NOT  */
  YYSYMBOL_NEG = 140,                      /* NEG  */
  YYSYMBOL_INDIRECT = 141,                 /* INDIRECT  */
  YYSYMBOL_142_n_ = 142,                   /* '\n'  */
  YYSYMBOL_143_ = 143,                     /* '='  */
  YYSYMBOL_144_ = 144,                     /* ':'  */
  YYSYMBOL_145_ = 145,                     /* '!'  */
  YYSYMBOL_146_ = 146,                     /* '('  */
  YYSYMBOL_147_ = 147,                     /* ')'  */
  YYSYMBOL_148_ = 148,                     /* '@'  */
  YYSYMBOL_YYACCEPT = 149,                 /* $accept  */
  YYSYMBOL_commands = 150,                 /* commands  */
  YYSYMBOL_command = 151,                  /* command  */
  YYSYMBOL_BX_TOKEN_TOGGLE_ON_OFF = 152,   /* BX_TOKEN_TOGGLE_ON_OFF  */
  YYSYMBOL_BX_TOKEN_REGISTERS = 153,       /* BX_TOKEN_REGISTERS  */
  YYSYMBOL_BX_TOKEN_SEGREG = 154,          /* BX_TOKEN_SEGREG  */
  YYSYMBOL_timebp_command = 155,           /* timebp_command  */
  YYSYMBOL_modebp_command = 156,           /* modebp_command  */
  YYSYMBOL_vmexitbp_command = 157,         /* vmexitbp_command  */
  YYSYMBOL_show_command = 158,             /* show_command  */
  YYSYMBOL_page_command = 159,             /* page_command  */
  YYSYMBOL_tlb_command = 160,              /* tlb_command  */
  YYSYMBOL_ptime_command = 161,            /* ptime_command  */
  YYSYMBOL_trace_command = 162,            /* trace_command  */
  YYSYMBOL_trace_reg_command = 163,        /* trace_reg_command  */
  YYSYMBOL_trace_mem_command = 164,        /* trace_mem_command  */
  YYSYMBOL_print_stack_command = 165,      /* print_stack_command  */
  YYSYMBOL_backtrace_command = 166,        /* backtrace_command  */
  YYSYMBOL_watch_point_command = 167,      /* watch_point_command  */
  YYSYMBOL_vwatch_point_command = 168,     /* vwatch_point_command  */
  YYSYMBOL_symbol_command = 169,           /* symbol_command  */
  YYSYMBOL_set_magic_break_points_command = 170, /* set_magic_break_points_command  */
  YYSYMBOL_clr_magic_break_points_command = 171, /* clr_magic_break_points_command  */
  YYSYMBOL_where_command = 172,            /* where_command  */
  YYSYMBOL_print_string_command = 173,     /* print_string_command  */
  YYSYMBOL_continue_command = 174,         /* continue_command  */
  YYSYMBOL_stepN_command = 175,            /* stepN_command  */
  YYSYMBOL_step_over_command = 176,        /* step_over_command  */
  YYSYMBOL_run_to_laddr_command = 177,     /* run_to_laddr_command  */
  YYSYMBOL_cpu_command = 178,              /* cpu_command  */
  YYSYMBOL_set_command = 179,              /* set_command  */
  YYSYMBOL_breakpoint_command = 180,       /* breakpoint_command  */
  YYSYMBOL_blist_command = 181,            /* blist_command  */
  YYSYMBOL_slist_command = 182,            /* slist_command  */
  YYSYMBOL_info_command = 183,             /* info_command  */
  YYSYMBOL_optional_numeric = 184,         /* optional_numeric  */
  YYSYMBOL_regs_command = 185,             /* regs_command  */
  YYSYMBOL_fpu_regs_command = 186,         /* fpu_regs_command  */
  YYSYMBOL_mmx_regs_command = 187,         /* mmx_regs_command  */
  YYSYMBOL_xmm_regs_command = 188,         /* xmm_regs_command  */
  YYSYMBOL_ymm_regs_command = 189,         /* ymm_regs_command  */
  YYSYMBOL_zmm_regs_command = 190,         /* zmm_regs_command  */
  YYSYMBOL_amx_regs_command = 191,         /* amx_regs_command  */
  YYSYMBOL_print_tile_command = 192,       /* print_tile_command  */
  YYSYMBOL_segment_regs_command = 193,     /* segment_regs_command  */
  YYSYMBOL_control_regs_command = 194,     /* control_regs_command  */
  YYSYMBOL_debug_regs_command = 195,       /* debug_regs_command  */
  YYSYMBOL_delete_command = 196,           /* delete_command  */
  YYSYMBOL_bpe_command = 197,              /* bpe_command  */
  YYSYMBOL_bpd_command = 198,              /* bpd_command  */
  YYSYMBOL_quit_command = 199,             /* quit_command  */
  YYSYMBOL_examine_command = 200,          /* examine_command  */
  YYSYMBOL_restore_command = 201,          /* restore_command  */
  YYSYMBOL_snapshot_command = 202,         /* snapshot_command  */
  YYSYMBOL_writemem_command = 203,         /* writemem_command  */
  YYSYMBOL_loadmem_command = 204,          /* loadmem_command  */
  YYSYMBOL_setpmem_command = 205,          /* setpmem_command  */
  YYSYMBOL_deref_command = 206,            /* deref_command  */
  YYSYMBOL_query_command = 207,            /* query_command  */
  YYSYMBOL_take_command = 208,             /* take_command  */
  YYSYMBOL_disassemble_command = 209,      /* disassemble_command  */
  YYSYMBOL_instrument_command = 210,       /* instrument_command  */
  YYSYMBOL_doit_command = 211,             /* doit_command  */
  YYSYMBOL_crc_command = 212,              /* crc_command  */
  YYSYMBOL_help_command = 213,             /* help_command  */
  YYSYMBOL_calc_command = 214,             /* calc_command  */
  YYSYMBOL_addlyt_command = 215,           /* addlyt_command  */
  YYSYMBOL_remlyt_command = 216,           /* remlyt_command  */
  YYSYMBOL_lyt_command = 217,              /* lyt_command  */
  YYSYMBOL_if_command = 218,               /* if_command  */
  YYSYMBOL_vexpression = 219,              /* vexpression  */
  YYSYMBOL_expression = 220                /* expression  */
};
typedef enum yysymbol_kind_t yysymbol_kind_t;




#ifdef short
# undef short
#endif

/* On compilers that do not define __PTRDIFF_MAX__ etc., make sure
   <limits.h> and (if available) <stdint.h> are included
   so that the code can choose integer types of a good width.  */

#ifndef __PTRDIFF_MAX__
# include <limits.h> /* INFRINGES ON USER NAME SPACE */
# if defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stdint.h> /* INFRINGES ON USER NAME SPACE */
#  define YY_STDINT_H
# endif
#endif

/* Narrow types that promote to a signed type and that can represent a
   signed or unsigned integer of at least N bits.  In tables they can
   save space and decrease cache pressure.  Promoting to a signed type
   helps avoid bugs in integer arithmetic.  */

#ifdef __INT_LEAST8_MAX__
typedef __INT_LEAST8_TYPE__ yytype_int8;
#elif defined YY_STDINT_H
typedef int_least8_t yytype_int8;
#else
typedef signed char yytype_int8;
#endif

#ifdef __INT_LEAST16_MAX__
typedef __INT_LEAST16_TYPE__ yytype_int16;
#elif defined YY_STDINT_H
typedef int_least16_t yytype_int16;
#else
typedef short yytype_int16;
#endif

/* Work around bug in HP-UX 11.23, which defines these macros
   incorrectly for preprocessor constants.  This workaround can likely
   be removed in 2023, as HPE has promised support for HP-UX 11.23
   (aka HP-UX 11i v2) only through the end of 2022; see Table 2 of
   <https://h20195.www2.hpe.com/V2/getpdf.aspx/4AA4-7673ENW.pdf>.  */
#ifdef __hpux
# undef UINT_LEAST8_MAX
# undef UINT_LEAST16_MAX
# define UINT_LEAST8_MAX 255
# define UINT_LEAST16_MAX 65535
#endif

#if defined __UINT_LEAST8_MAX__ && __UINT_LEAST8_MAX__ <= __INT_MAX__
typedef __UINT_LEAST8_TYPE__ yytype_uint8;
#elif (!defined __UINT_LEAST8_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST8_MAX <= INT_MAX)
typedef uint_least8_t yytype_uint8;
#elif !defined __UINT_LEAST8_MAX__ && UCHAR_MAX <= INT_MAX
typedef unsigned char yytype_uint8;
#else
typedef short yytype_uint8;
#endif

#if defined __UINT_LEAST16_MAX__ && __UINT_LEAST16_MAX__ <= __INT_MAX__
typedef __UINT_LEAST16_TYPE__ yytype_uint16;
#elif (!defined __UINT_LEAST16_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST16_MAX <= INT_MAX)
typedef uint_least16_t yytype_uint16;
#elif !defined __UINT_LEAST16_MAX__ && USHRT_MAX <= INT_MAX
typedef unsigned short yytype_uint16;
#else
typedef int yytype_uint16;
#endif

#ifndef YYPTRDIFF_T
# if defined __PTRDIFF_TYPE__ && defined __PTRDIFF_MAX__
#  define YYPTRDIFF_T __PTRDIFF_TYPE__
#  define YYPTRDIFF_MAXIMUM __PTRDIFF_MAX__
# elif defined PTRDIFF_MAX
#  ifndef ptrdiff_t
#   include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  endif
#  define YYPTRDIFF_T ptrdiff_t
#  define YYPTRDIFF_MAXIMUM PTRDIFF_MAX
# else
#  define YYPTRDIFF_T long
#  define YYPTRDIFF_MAXIMUM LONG_MAX
# endif
#endif

#ifndef YYSIZE_T
# ifdef __SIZE_TYPE__
#  define YYSIZE_T __SIZE_TYPE__
# elif defined size_t
#  define YYSIZE_T size_t
# elif defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  define YYSIZE_T size_t
# else
#  define YYSIZE_T unsigned
# endif
#endif

#define YYSIZE_MAXIMUM                                  \
  YY_CAST (YYPTRDIFF_T,                                 \
           (YYPTRDIFF_MAXIMUM < YY_CAST (YYSIZE_T, -1)  \
            ? YYPTRDIFF_MAXIMUM                         \
            : YY_CAST (YYSIZE_T, -1)))

#define YYSIZEOF(X) YY_CAST (YYPTRDIFF_T, sizeof (X))


/* Stored state numbers (used for stacks). */
typedef yytype_int16 yy_state_t;

/* State numbers in computations.  */
typedef int yy_state_fast_t;

#ifndef YY_
# if defined YYENABLE_NLS && YYENABLE_NLS
#  if ENABLE_NLS
#   include <libintl.h> /* INFRINGES ON USER NAME SPACE */
#   define YY_(Msgid) dgettext ("bison-runtime", Msgid)
#  endif
# endif
# ifndef YY_
#  define YY_(Msgid) Msgid
# endif
#endif


#ifndef YY_ATTRIBUTE_PURE
# if defined __GNUC__ && 2 < __GNUC__ + (96 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_PURE __attribute__ ((__pure__))
# else
#  define YY_ATTRIBUTE_PURE
# endif
#endif

#ifndef YY_ATTRIBUTE_UNUSED
# if defined __GNUC__ && 2 < __GNUC__ + (7 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_UNUSED __attribute__ ((__unused__))
# else
#  define YY_ATTRIBUTE_UNUSED
# endif
#endif

/* Suppress unused-variable warnings by "using" E.  */
#if ! defined lint || defined __GNUC__
# define YY_USE(E) ((void) (E))
#else
# define YY_USE(E) /* empty */
#endif

/* Suppress an incorrect diagnostic about yylval being uninitialized.  */
#if defined __GNUC__ && ! defined __ICC && 406 <= __GNUC__ * 100 + __GNUC_MINOR__
# if __GNUC__ * 100 + __GNUC_MINOR__ < 407
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")
# else
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")              \
    _Pragma ("GCC diagnostic ignored \"-Wmaybe-uninitialized\"")
# endif
# define YY_IGNORE_MAYBE_UNINITIALIZED_END      \
    _Pragma ("GCC diagnostic pop")
#else
# define YY_INITIAL_VALUE(Value) Value
#endif
#ifndef YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_END
#endif
#ifndef YY_INITIAL_VALUE
# define YY_INITIAL_VALUE(Value) /* Nothing. */
#endif

#if defined __cplusplus && defined __GNUC__ && ! defined __ICC && 6 <= __GNUC__
# define YY_IGNORE_USELESS_CAST_BEGIN                          \
    _Pragma ("GCC diagnostic push")                            \
    _Pragma ("GCC diagnostic ignored \"-Wuseless-cast\"")
# define YY_IGNORE_USELESS_CAST_END            \
    _Pragma ("GCC diagnostic pop")
#endif
#ifndef YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_END
#endif


#define YY_ASSERT(E) ((void) (0 && (E)))

#if !defined yyoverflow

/* The parser invokes alloca or malloc; define the necessary symbols.  */

# ifdef YYSTACK_USE_ALLOCA
#  if YYSTACK_USE_ALLOCA
#   ifdef __GNUC__
#    define YYSTACK_ALLOC __builtin_alloca
#   elif defined __BUILTIN_VA_ARG_INCR
#    include <alloca.h> /* INFRINGES ON USER NAME SPACE */
#   elif defined _AIX
#    define YYSTACK_ALLOC __alloca
#   elif defined _MSC_VER
#    include <malloc.h> /* INFRINGES ON USER NAME SPACE */
#    define alloca _alloca
#   else
#    define YYSTACK_ALLOC alloca
#    if ! defined _ALLOCA_H && ! defined EXIT_SUCCESS
#     include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
      /* Use EXIT_SUCCESS as a witness for stdlib.h.  */
#     ifndef EXIT_SUCCESS
#      define EXIT_SUCCESS 0
#     endif
#    endif
#   endif
#  endif
# endif

# ifdef YYSTACK_ALLOC
   /* Pacify GCC's 'empty if-body' warning.  */
#  define YYSTACK_FREE(Ptr) do { /* empty */; } while (0)
#  ifndef YYSTACK_ALLOC_MAXIMUM
    /* The OS might guarantee only one guard page at the bottom of the stack,
       and a page size can be as small as 4096 bytes.  So we cannot safely
       invoke alloca (N) if N exceeds 4096.  Use a slightly smaller number
       to allow for a few compiler-allocated temporary stack slots.  */
#   define YYSTACK_ALLOC_MAXIMUM 4032 /* reasonable circa 2006 */
#  endif
# else
#  define YYSTACK_ALLOC YYMALLOC
#  define YYSTACK_FREE YYFREE
#  ifndef YYSTACK_ALLOC_MAXIMUM
#   define YYSTACK_ALLOC_MAXIMUM YYSIZE_MAXIMUM
#  endif
#  if (defined __cplusplus && ! defined EXIT_SUCCESS \
       && ! ((defined YYMALLOC || defined malloc) \
             && (defined YYFREE || defined free)))
#   include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
#   ifndef EXIT_SUCCESS
#    define EXIT_SUCCESS 0
#   endif
#  endif
#  ifndef YYMALLOC
#   define YYMALLOC malloc
#   if ! defined malloc && ! defined EXIT_SUCCESS
void *malloc (YYSIZE_T); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
#  ifndef YYFREE
#   define YYFREE free
#   if ! defined free && ! defined EXIT_SUCCESS
void free (void *); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
# endif
#endif /* !defined yyoverflow */

#if (! defined yyoverflow \
     && (! defined __cplusplus \
         || (defined YYSTYPE_IS_TRIVIAL && YYSTYPE_IS_TRIVIAL)))

/* A type that is properly aligned for any stack member.  */
union yyalloc
{
  yy_state_t yyss_alloc;
  YYSTYPE yyvs_alloc;
};

/* The size of the maximum gap between one aligned stack and the next.  */
# define YYSTACK_GAP_MAXIMUM (YYSIZEOF (union yyalloc) - 1)

/* The size of an array large to enough to hold all stacks, each with
   N elements.  */
# define YYSTACK_BYTES(N) \
     ((N) * (YYSIZEOF (yy_state_t) + YYSIZEOF (YYSTYPE)) \
      + YYSTACK_GAP_MAXIMUM)

# define YYCOPY_NEEDED 1

/* Relocate STACK from its old location to the new one.  The
   local variables YYSIZE and YYSTACKSIZE give the old and new number of
   elements in the stack, and YYPTR gives the new location of the
   stack.  Advance YYPTR to a properly aligned location for the next
   stack.  */
# define YYSTACK_RELOCATE(Stack_alloc, Stack)                           \
    do                                                                  \
      {                                                                 \
        YYPTRDIFF_T yynewbytes;                                         \
        YYCOPY (&yyptr->Stack_alloc, Stack, yysize);                    \
        Stack = &yyptr->Stack_alloc;                                    \
        yynewbytes = yystacksize * YYSIZEOF (*Stack) + YYSTACK_GAP_MAXIMUM; \
        yyptr += yynewbytes / YYSIZEOF (*yyptr);                        \
      }                                                                 \
    while (0)

#endif

#if defined YYCOPY_NEEDED && YYCOPY_NEEDED
/* Copy COUNT objects from SRC to DST.  The source and destination do
   not overlap.  */
# ifndef YYCOPY
#  if defined __GNUC__ && 1 < __GNUC__
#   define YYCOPY(Dst, Src, Count) \
      __builtin_memcpy (Dst, Src, YY_CAST (YYSIZE_T, (Count)) * sizeof (*(Src)))
#  else
#   define YYCOPY(Dst, Src, Count)              \
      do                                        \
        {                                       \
          YYPTRDIFF_T yyi;                      \
          for (yyi = 0; yyi < (Count); yyi++)   \
            (Dst)[yyi] = (Src)[yyi];            \
        }                                       \
      while (0)
#  endif
# endif
#endif /* !YYCOPY_NEEDED */

/* YYFINAL -- State number of the termination state.  */
#define YYFINAL  374
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   2996

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  149
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  72
/* YYNRULES -- Number of rules.  */
#define YYNRULES  358
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  699

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   387


/* YYTRANSLATE(TOKEN-NUM) -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex, with out-of-bounds checking.  */
#define YYTRANSLATE(YYX)                                \
  (0 <= (YYX) && (YYX) <= YYMAXUTOK                     \
   ? YY_CAST (yysymbol_kind_t, yytranslate[YYX])        \
   : YYSYMBOL_YYUNDEF)

/* YYTRANSLATE[TOKEN-NUM] -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex.  */
static const yytype_uint8 yytranslate[] =
{
       0,     2,     2,     2,     2,     2,     2,     2,     2,     2,
     142,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,   145,     2,     2,     2,     2,   138,     2,
     146,   147,   136,   130,     2,   131,     2,   137,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,   144,     2,
     134,   143,   135,     2,   148,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,   133,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,   132,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    17,    18,    19,    20,    21,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    32,    33,    34,
      35,    36,    37,    38,    39,    40,    41,    42,    43,    44,
      45,    46,    47,    48,    49,    50,    51,    52,    53,    54,
      55,    56,    57,    58,    59,    60,    61,    62,    63,    64,
      65,    66,    67,    68,    69,    70,    71,    72,    73,    74,
      75,    76,    77,    78,    79,    80,    81,    82,    83,    84,
      85,    86,    87,    88,    89,    90,    91,    92,    93,    94,
      95,    96,    97,    98,    99,   100,   101,   102,   103,   104,
     105,   106,   107,   108,   109,   110,   111,   112,   113,   114,
     115,   116,   117,   118,   119,   120,   121,   122,   123,   124,
     125,   126,   127,   128,   129,   139,   140,   141
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,   165,   165,   166,   170,   171,   172,   173,   174,   175,
     176,   177,   178,   179,   180,   181,   182,   183,   184,   185,
     186,   187,   188,   189,   190,   191,   192,   193,   194,   195,
     196,   197,   198,   199,   200,   201,   202,   203,   204,   205,
     206,   207,   208,   209,   210,   211,   212,   213,   214,   215,
     216,   217,   218,   219,   220,   221,   222,   223,   224,   225,
     226,   227,   228,   229,   230,   231,   232,   233,   234,   235,
     241,   242,   247,   248,   253,   254,   255,   256,   257,   258,
     263,   268,   276,   284,   292,   297,   302,   307,   312,   317,
     325,   333,   341,   349,   357,   365,   373,   378,   386,   391,
     399,   404,   409,   414,   419,   424,   429,   434,   439,   444,
     449,   457,   462,   467,   472,   477,   482,   487,   492,   497,
     505,   510,   515,   520,   528,   533,   541,   546,   554,   562,
     570,   575,   583,   588,   593,   598,   606,   614,   622,   629,
     634,   639,   643,   647,   651,   655,   659,   663,   667,   674,
     679,   684,   689,   694,   699,   704,   709,   714,   719,   724,
     729,   734,   742,   750,   755,   763,   768,   773,   778,   783,
     788,   793,   798,   803,   808,   813,   818,   823,   828,   833,
     838,   843,   848,   853,   858,   866,   867,   870,   878,   886,
     894,   902,   910,   918,   926,   934,   942,   950,   958,   966,
     973,   981,   989,   994,   999,  1004,  1012,  1020,  1028,  1036,
    1044,  1052,  1060,  1068,  1073,  1078,  1083,  1088,  1096,  1101,
    1106,  1111,  1116,  1121,  1126,  1131,  1139,  1145,  1150,  1158,
    1166,  1174,  1179,  1185,  1192,  1197,  1202,  1208,  1214,  1220,
    1225,  1230,  1235,  1240,  1245,  1250,  1255,  1261,  1267,  1273,
    1281,  1286,  1291,  1296,  1301,  1306,  1311,  1316,  1321,  1326,
    1331,  1336,  1341,  1346,  1351,  1356,  1361,  1366,  1371,  1376,
    1381,  1386,  1391,  1396,  1401,  1411,  1422,  1428,  1441,  1446,
    1457,  1462,  1478,  1494,  1506,  1518,  1523,  1529,  1534,  1539,
    1544,  1552,  1561,  1570,  1578,  1586,  1596,  1597,  1598,  1599,
    1600,  1601,  1602,  1603,  1604,  1605,  1606,  1607,  1608,  1609,
    1610,  1611,  1612,  1613,  1614,  1615,  1616,  1617,  1618,  1619,
    1620,  1621,  1622,  1628,  1629,  1630,  1631,  1632,  1633,  1634,
    1635,  1636,  1637,  1638,  1639,  1640,  1641,  1642,  1643,  1644,
    1645,  1646,  1647,  1648,  1649,  1650,  1651,  1652,  1653,  1654,
    1655,  1656,  1657,  1658,  1659,  1660,  1661,  1662,  1663
};
#endif

/** Accessing symbol of state STATE.  */
#define YY_ACCESSING_SYMBOL(State) YY_CAST (yysymbol_kind_t, yystos[State])

#if YYDEBUG || 0
/* The user-facing name of the symbol whose (internal) number is
   YYSYMBOL.  No bounds checking.  */
static const char *yysymbol_name (yysymbol_kind_t yysymbol) YY_ATTRIBUTE_UNUSED;

/* YYTNAME[SYMBOL-NUM] -- String name of the symbol SYMBOL-NUM.
   First, the terminals, then, starting at YYNTOKENS, nonterminals.  */
static const char *const yytname[] =
{
  "\"end of file\"", "error", "\"invalid token\"", "BX_TOKEN_8BH_REG",
  "BX_TOKEN_8BL_REG", "BX_TOKEN_16B_REG", "BX_TOKEN_32B_REG",
  "BX_TOKEN_64B_REG", "BX_TOKEN_CS", "BX_TOKEN_ES", "BX_TOKEN_SS",
  "BX_TOKEN_DS", "BX_TOKEN_FS", "BX_TOKEN_GS", "BX_TOKEN_OPMASK_REG",
  "BX_TOKEN_FLAGS", "BX_TOKEN_ON", "BX_TOKEN_OFF", "BX_TOKEN_CONTINUE",
  "BX_TOKEN_IF", "BX_TOKEN_STEPN", "BX_TOKEN_STEP_OVER", "BX_TOKEN_SET",
  "BX_TOKEN_DEBUGGER", "BX_TOKEN_LIST_BREAK", "BX_TOKEN_VBREAKPOINT",
  "BX_TOKEN_LBREAKPOINT", "BX_TOKEN_PBREAKPOINT",
  "BX_TOKEN_DEL_BREAKPOINT", "BX_TOKEN_ENABLE_BREAKPOINT",
  "BX_TOKEN_DISABLE_BREAKPOINT", "BX_TOKEN_INFO", "BX_TOKEN_PIPELINE",
  "BX_TOKEN_QUIT", "BX_TOKEN_R", "BX_TOKEN_REGS", "BX_TOKEN_CPU",
  "BX_TOKEN_FPU", "BX_TOKEN_MMX", "BX_TOKEN_XMM", "BX_TOKEN_YMM",
  "BX_TOKEN_ZMM", "BX_TOKEN_AVX", "BX_TOKEN_AMX", "BX_TOKEN_TILE",
  "BX_TOKEN_IDT", "BX_TOKEN_IVT", "BX_TOKEN_GDT", "BX_TOKEN_LDT",
  "BX_TOKEN_TSS", "BX_TOKEN_TAB", "BX_TOKEN_ALL", "BX_TOKEN_LINUX",
  "BX_TOKEN_DEBUG_REGS", "BX_TOKEN_CONTROL_REGS", "BX_TOKEN_SEGMENT_REGS",
  "BX_TOKEN_EXAMINE", "BX_TOKEN_XFORMAT", "BX_TOKEN_DISFORMAT",
  "BX_TOKEN_RESTORE", "BX_TOKEN_SNAPSHOT", "BX_TOKEN_WRITEMEM",
  "BX_TOKEN_LOADMEM", "BX_TOKEN_SETPMEM", "BX_TOKEN_DEREF",
  "BX_TOKEN_SYMBOLNAME", "BX_TOKEN_QUERY", "BX_TOKEN_PENDING",
  "BX_TOKEN_TAKE", "BX_TOKEN_DMA", "BX_TOKEN_IRQ", "BX_TOKEN_SMI",
  "BX_TOKEN_NMI", "BX_TOKEN_TLB", "BX_TOKEN_DISASM", "BX_TOKEN_INSTRUMENT",
  "BX_TOKEN_STRING", "BX_TOKEN_STOP", "BX_TOKEN_DOIT", "BX_TOKEN_CRC",
  "BX_TOKEN_TRACE", "BX_TOKEN_TRACEREG", "BX_TOKEN_TRACEMEM",
  "BX_TOKEN_SWITCH_MODE", "BX_TOKEN_SIZE", "BX_TOKEN_PTIME",
  "BX_TOKEN_TIMEBP_ABSOLUTE", "BX_TOKEN_TIMEBP", "BX_TOKEN_MODEBP",
  "BX_TOKEN_VMEXITBP", "BX_TOKEN_PRINT_STACK", "BX_TOKEN_BT",
  "BX_TOKEN_WATCH", "BX_TOKEN_UNWATCH", "BX_TOKEN_VWATCH",
  "BX_TOKEN_VUNWATCH", "BX_TOKEN_READ", "BX_TOKEN_WRITE",
  "BX_TOKEN_RUN_TO_LADDR", "BX_TOKEN_SHOW", "BX_TOKEN_LOAD_SYMBOLS",
  "BX_TOKEN_SET_MAGIC_BREAK_POINTS", "BX_TOKEN_CLEAR_MAGIC_BREAK_POINTS",
  "BX_TOKEN_SYMBOLS", "BX_TOKEN_LIST_SYMBOLS", "BX_TOKEN_GLOBAL",
  "BX_TOKEN_WHERE", "BX_TOKEN_PRINT_STRING", "BX_TOKEN_NUMERIC",
  "BX_TOKEN_PAGE", "BX_TOKEN_HELP", "BX_TOKEN_XML", "BX_TOKEN_CALC",
  "BX_TOKEN_ADDLYT", "BX_TOKEN_REMLYT", "BX_TOKEN_LYT", "BX_TOKEN_SOURCE",
  "BX_TOKEN_DEVICE", "BX_TOKEN_GENERIC", "BX_TOKEN_DEREF_CHR",
  "BX_TOKEN_RSHIFT", "BX_TOKEN_LSHIFT", "BX_TOKEN_EQ", "BX_TOKEN_NE",
  "BX_TOKEN_LE", "BX_TOKEN_GE", "BX_TOKEN_REG_IP", "BX_TOKEN_REG_EIP",
  "BX_TOKEN_REG_RIP", "BX_TOKEN_REG_SSP", "'+'", "'-'", "'|'", "'^'",
  "'<'", "'>'", "'*'", "'/'", "'&'", "NOT", "NEG", "INDIRECT", "'\\n'",
  "'='", "':'", "'!'", "'('", "')'", "'@'", "$accept", "commands",
  "command", "BX_TOKEN_TOGGLE_ON_OFF", "BX_TOKEN_REGISTERS",
  "BX_TOKEN_SEGREG", "timebp_command", "modebp_command",
  "vmexitbp_command", "show_command", "page_command", "tlb_command",
  "ptime_command", "trace_command", "trace_reg_command",
  "trace_mem_command", "print_stack_command", "backtrace_command",
  "watch_point_command", "vwatch_point_command", "symbol_command",
  "set_magic_break_points_command", "clr_magic_break_points_command",
  "where_command", "print_string_command", "continue_command",
  "stepN_command", "step_over_command", "run_to_laddr_command",
  "cpu_command", "set_command", "breakpoint_command", "blist_command",
  "slist_command", "info_command", "optional_numeric", "regs_command",
  "fpu_regs_command", "mmx_regs_command", "xmm_regs_command",
  "ymm_regs_command", "zmm_regs_command", "amx_regs_command",
  "print_tile_command", "segment_regs_command", "control_regs_command",
  "debug_regs_command", "delete_command", "bpe_command", "bpd_command",
  "quit_command", "examine_command", "restore_command", "snapshot_command",
  "writemem_command", "loadmem_command", "setpmem_command",
  "deref_command", "query_command", "take_command", "disassemble_command",
  "instrument_command", "doit_command", "crc_command", "help_command",
  "calc_command", "addlyt_command", "remlyt_command", "lyt_command",
  "if_command", "vexpression", "expression", YY_NULLPTR
};

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  return yytname[yysymbol];
}
#endif

#define YYPACT_NINF (-208)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-357)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
     652,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,    -9,  1918,   -10,   -85,   988,   -84,  1518,
     359,  1506,   -49,   -46,   -45,  1366,   -76,  -208,  -208,   -24,
     -56,   -55,   -51,   -43,   -42,   -31,     4,   -19,   -18,   -16,
    1360,    54,    59,    60,    85,  1918,  1918,  -208,   100,     3,
    1918,   173,   -38,  -208,  1918,  1918,    36,    36,    36,    27,
    1918,  1918,    28,    29,   -95,   -66,   170,  1530,    63,  1554,
    1918,   121,   -40,   -71,   -64,   -41,    31,  1918,  -208,  1918,
    2047,  1918,    98,    33,    47,  -208,  -208,  -208,  -208,  1918,
    1918,  -208,  1918,  1918,  1918,   506,  -208,    48,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  2852,  1918,  -208,   912,    83,   -60,  -208,  -208,
      50,    53,    55,    56,    57,    58,    36,    75,    93,    94,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  1542,  -208,  1542,  1542,  -208,   948,
      -8,  -208,   -17,  1918,  -208,   765,   102,   103,   104,   106,
     109,   110,   111,  1918,  1918,  1918,  1918,   113,   116,   118,
     119,   -33,   -54,  -208,   120,  -208,  -208,  -208,  -208,  -208,
    -208,   122,  -208,  -208,  -208,  1700,  -208,  1088,   126,   189,
    1918,  1918,  1329,  1329,   131,   -59,   132,   134,   138,  1119,
    1724,   148,   146,  -208,    20,   150,   151,   153,  1454,  1329,
    -208,  -208,   154,   155,   156,  -208,  1648,  1814,  -208,  -208,
     161,  -208,   164,  -208,   166,  1918,   168,  1918,  1918,  -208,
    -208,  1842,  1918,  1918,  1918,  -208,  -208,  2046,  2072,   171,
     172,   -74,   174,  -208,  1748,   229,   175,  -208,   178,  -208,
     204,  -208,  -208,  2098,  2124,   208,   210,   211,   212,   213,
     214,   215,   216,   232,   233,   234,   252,   253,   254,   255,
     256,   263,   267,   279,   280,   281,   290,   291,   292,   303,
     304,   305,   307,   309,   310,   312,   313,   314,   315,   316,
     318,   326,   327,   328,   329,   330,   332,   337,   338,   342,
     347,   357,   358,   360,   361,   379,   380,   381,   387,   396,
     406,   409,   410,  -208,   411,  2150,   412,  -208,  -208,   413,
     413,   413,   306,   413,  -208,  -208,  -208,  1918,  1918,  1918,
    1918,  1918,  1918,  1918,  1918,  1918,  1918,  1918,  1918,  1918,
    1918,  1918,  1918,  1918,  2176,  -208,   414,   416,  -208,  1918,
    1918,  1918,  1918,  1918,  1918,   421,  1918,  1918,  1918,  -208,
    -208,   345,  1542,  1542,  1542,  1542,  1542,  1542,  1542,  1542,
    1542,  1542,  1542,   372,  -208,   479,  -208,   -13,   488,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  1918,  2852,  1918,
    1918,  1918,  -208,  -208,  -208,  -208,   431,  -208,   433,   -32,
     -20,  -208,  -208,  -208,  -208,  2202,  -208,   434,   435,  1329,
    2228,  1918,  1918,  1329,  2254,  -208,   436,  -208,  -208,  -208,
    -208,  -208,  -208,   203,  -208,   475,  -208,  2280,  -208,  -208,
    -208,  -208,  2306,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,   798,  -208,   829,   975,  -208,  1006,  1152,  1183,  -208,
    -208,  -208,  -208,   447,  -208,  -208,  -208,  2332,  1894,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,   147,   147,   147,   413,
     413,   413,   413,   503,   503,   503,   503,   503,   503,   147,
     147,   147,  2852,  -208,  -208,  -208,  2358,  2384,  2410,  2436,
    2462,  2488,  -208,  2514,  2540,  2566,  -208,  -208,  -208,  -208,
     223,   223,   223,   223,  -208,  -208,  -208,   729,   448,   460,
     527,  -208,   467,   469,   487,   489,   494,  -208,  -208,   496,
    -208,   501,  -208,  -208,  -208,  -208,  2592,  -208,   649,   163,
    2618,  -208,  -208,  -208,  2644,   502,  -208,  -208,  -208,  2670,
    -208,  2696,  -208,  2722,  -208,  2748,  -208,  2774,  -208,  2800,
    -208,  -208,  -208,  2826,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,   541,  -208,  -208,  -208,   504,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,   507,  -208,  -208
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_int16 yydefact[] =
{
      68,   327,   326,   328,   329,   330,    74,    75,    76,    77,
      78,    79,   331,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,    72,    73,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,   325,     0,     0,
       0,     0,     0,   324,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,   323,     0,
       0,     0,     0,     0,     0,   333,   334,   335,   336,     0,
       0,    69,     0,     0,     0,     0,     3,     0,   332,    46,
      47,    48,    57,    55,    56,    45,    42,    43,    44,    49,
      50,    53,    54,    58,    51,    52,    59,    60,     4,     5,
       6,     7,     9,     8,    10,    23,    24,    11,    12,    13,
      14,    15,    16,    17,    18,    19,    20,    22,    21,    25,
      26,    27,    28,    29,    30,    31,    32,    33,    34,    35,
      36,    37,    38,    39,    40,    41,    61,    62,    63,    64,
      65,    66,    67,     0,   130,     0,     0,     0,   132,   136,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
     162,   300,   299,   301,   302,   303,   304,   298,   297,   296,
     306,   307,   308,   309,     0,   149,     0,     0,   305,     0,
     324,   152,     0,     0,   157,     0,     0,     0,     0,     0,
       0,     0,     0,   185,   185,   185,   185,     0,     0,     0,
       0,     0,     0,   201,     0,   188,   189,   190,   191,   192,
     193,     0,   197,   196,   195,     0,   205,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,   218,     0,     0,     0,     0,     0,     0,
      70,    71,     0,     0,     0,    92,     0,     0,    82,    83,
       0,    96,     0,    98,     0,     0,     0,     0,     0,   102,
     109,     0,     0,     0,     0,   111,   118,     0,     0,     0,
       0,     0,     0,    89,     0,     0,     0,   124,     0,   126,
       0,   163,   128,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,   290,     0,     0,     0,   293,   294,   355,
     356,   354,     0,   357,     1,     2,   187,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,   295,     0,     0,   133,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,   321,
     320,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,   155,     0,   153,   356,     0,   158,
     198,   199,   200,   175,   166,   165,   167,   185,   186,   185,
     185,   185,   174,   172,   176,   173,     0,   177,     0,     0,
       0,   179,   138,   194,   203,     0,   204,     0,     0,     0,
       0,     0,     0,     0,     0,   212,     0,   213,   215,   216,
     217,    91,   221,     0,   224,     0,   219,     0,   227,   226,
     228,   229,     0,    93,    94,    95,    81,    80,    97,    99,
     101,     0,   100,     0,     0,   110,     0,     0,     0,   119,
     137,    86,    85,     0,    87,    84,   120,     0,     0,   125,
     127,   164,   129,    90,   232,   233,   234,   279,   242,   236,
     237,   238,   239,   240,   241,   281,   231,   261,   262,   263,
     264,   265,   266,   269,   268,   267,   277,   249,   250,   270,
     271,   272,   273,   274,   278,   245,   246,   247,   248,   251,
     253,   252,   243,   244,   254,   255,   275,   276,   235,   282,
     256,   257,   258,   259,   287,   280,   289,   283,   284,   285,
     286,   288,   260,   291,   292,   358,   342,   343,   344,   350,
     351,   352,   353,   338,   339,   345,   346,   349,   348,   340,
     341,   347,   337,   131,   134,   135,     0,     0,     0,     0,
       0,     0,   139,     0,     0,     0,   322,   314,   315,   316,
     310,   311,   317,   318,   312,   313,   319,     0,     0,     0,
       0,   160,     0,     0,     0,     0,     0,   178,   181,     0,
     183,     0,   180,   202,   206,   207,     0,   209,   339,   340,
       0,   211,   214,   222,     0,     0,   220,   230,   103,     0,
     104,     0,   105,     0,   112,     0,   113,     0,   114,     0,
      88,   121,   122,     0,   142,   141,   143,   144,   145,   140,
     146,   147,   148,     0,   150,   156,   154,     0,   159,   168,
     169,   170,   171,   184,   182,   208,   210,   223,   225,   106,
     107,   108,   115,   116,   117,   123,     0,   161,   151
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -208,  -208,   535,   -39,   565,    -2,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -207,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,  -208,
    -193,     0
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_int16 yydefgoto[] =
{
       0,    95,    96,   262,    97,    98,    99,   100,   101,   102,
     103,   104,   105,   106,   107,   108,   109,   110,   111,   112,
     113,   114,   115,   116,   117,   118,   119,   120,   121,   122,
     123,   124,   125,   126,   127,   437,   128,   129,   130,   131,
     132,   133,   134,   135,   136,   137,   138,   139,   140,   141,
     142,   143,   144,   145,   146,   147,   148,   149,   150,   151,
     152,   153,   154,   155,   156,   157,   158,   159,   160,   161,
     199,   438
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
     162,   409,   425,   410,   411,   296,   620,   439,   440,   441,
     163,   423,   298,   270,   165,   179,   448,   198,   263,   264,
     202,   205,   449,     1,     2,     3,     4,     5,     6,     7,
       8,     9,    10,    11,    12,   300,   294,   503,   255,   256,
     237,   166,   272,   446,   629,   242,   243,   271,   397,   466,
     249,   254,   260,   261,   258,   259,   631,   169,   180,   206,
     266,   267,   207,   208,   450,   295,   223,   281,   504,   287,
     288,   297,   245,   246,   247,   248,   273,   303,   299,   304,
     257,   365,   398,   467,   224,    47,   225,   226,   451,   369,
     370,   227,   371,   372,   373,   162,    53,   282,   167,   228,
     229,   301,   377,   378,   379,   380,   381,   382,   383,   447,
     630,   230,   231,   384,   385,   386,   387,   388,   389,   390,
     391,   392,   632,   232,   233,   426,   234,   393,    78,   621,
     238,   393,   168,   164,   424,   239,   240,   405,   289,   377,
     378,   379,   380,   381,   382,   383,    85,    86,    87,    88,
     384,   461,   386,   387,   388,   389,   462,   391,   392,   283,
     284,   241,   476,   394,   393,    92,    93,   244,    94,   265,
     268,   269,   290,   302,   366,   367,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,   274,   368,
     376,   396,   198,   399,   198,   198,   400,   291,   401,   402,
     403,   404,   457,   427,   275,   285,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,   406,   607,
     608,   609,   610,   611,   612,   613,   614,   615,   616,   617,
     623,   250,   624,   625,   626,   455,   407,   408,    47,   292,
     459,   460,   463,   464,   430,   431,   432,   276,   433,    53,
     473,   434,   435,   436,   477,   442,   251,   252,   443,   482,
     444,   445,   452,   293,   453,   458,   277,   278,    47,   380,
     381,   382,   383,   465,   468,   491,   469,   493,   494,    53,
     470,    78,   496,   497,   498,  -356,  -356,  -356,  -356,   475,
     474,   393,   478,   479,   507,   480,   483,   484,   485,    85,
      86,    87,    88,   488,    89,   508,   489,   393,   490,    90,
     492,    78,   279,   501,   502,   253,   505,   509,    92,    93,
     510,    94,   377,   378,   379,   380,   381,   382,   383,    85,
      86,    87,    88,   384,   461,   386,   387,   388,   389,   462,
     391,   392,   412,   413,   414,   643,   511,   393,    92,    93,
     514,    94,   515,   516,   517,   518,   519,   520,   521,   419,
     420,   421,     1,     2,     3,     4,     5,     6,     7,     8,
       9,    10,    11,    12,   522,   523,   524,   576,   577,   578,
     579,   580,   581,   582,   583,   584,   585,   586,   587,   588,
     589,   590,   591,   592,   525,   526,   527,   528,   529,   596,
     597,   598,   599,   600,   601,   530,   603,   604,   605,   531,
     198,   198,   198,   198,   198,   198,   198,   198,   198,   198,
     198,   532,   533,   534,    47,   377,   378,   379,   380,   381,
     382,   383,   535,   536,   537,   200,   384,   385,   386,   387,
     388,   389,   390,   391,   392,   538,   539,   540,   618,   541,
     393,   542,   543,   575,   544,   545,   546,   547,   548,   636,
     549,   638,   639,   640,   412,   413,   414,    78,   550,   551,
     552,   553,   554,   644,   555,   415,   416,   417,   418,   556,
     557,   419,   420,   421,   558,    85,    86,    87,    88,   559,
      89,   649,   606,   651,   653,    90,   655,   657,   659,   560,
     561,   201,   562,   563,    92,    93,   374,    94,   663,     1,
       2,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,   564,   565,   566,    13,    14,    15,    16,    17,   567,
      18,    19,    20,    21,    22,    23,    24,    25,   568,    26,
      27,    28,    29,    30,    31,    32,    33,    34,   569,    35,
      36,   570,   571,   572,   574,   619,   594,   393,   595,    37,
      38,    39,    40,   602,   622,    41,    42,    43,    44,    45,
      46,    47,    48,   627,    49,   628,   634,   635,   642,    50,
      51,    52,    53,   645,    54,    55,    56,    57,    58,   660,
     675,    59,    60,    61,    62,    63,    64,    65,    66,    67,
      68,    69,   676,   677,    70,    71,    72,    73,    74,   678,
      75,   679,    76,    77,    78,    79,    80,   696,    81,    82,
      83,    84,   377,   378,   379,   380,   381,   382,   383,   680,
     375,   681,    85,    86,    87,    88,   682,    89,   683,   390,
     391,   392,    90,   684,   688,   364,   697,   393,    91,   698,
       0,    92,    93,     0,    94,     1,     2,     3,     4,     5,
       6,     7,     8,     9,    10,    11,    12,     0,     0,     0,
      13,    14,    15,    16,    17,     0,    18,    19,    20,    21,
      22,    23,    24,    25,     0,    26,    27,    28,    29,    30,
      31,    32,    33,    34,     0,    35,    36,     0,     0,     0,
       0,     0,     0,     0,     0,    37,    38,    39,    40,     0,
       0,    41,    42,    43,    44,    45,    46,    47,    48,     0,
      49,     0,     0,     0,     0,    50,    51,    52,    53,     0,
      54,    55,    56,    57,    58,     0,     0,    59,    60,    61,
      62,    63,    64,    65,    66,    67,    68,    69,   673,     0,
      70,    71,    72,    73,    74,     0,    75,     0,    76,    77,
      78,    79,    80,     0,    81,    82,    83,    84,  -355,  -355,
    -355,  -355,  -355,  -355,  -355,     0,     0,     0,    85,    86,
      87,    88,     0,    89,   428,  -355,  -355,  -355,    90,     0,
       0,     0,     0,   393,    91,     0,     0,    92,    93,     0,
      94,     1,     2,     3,     4,     5,     6,     7,     8,     9,
      10,    11,    12,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     1,     2,     3,     4,     5,     6,     7,     8,
       9,    10,    11,    12,     0,     0,     0,     0,   412,   413,
     414,     0,     0,     0,     0,     0,     0,     0,     0,   415,
     416,   417,   418,    47,     0,   419,   420,   421,     0,     0,
       0,   674,     0,     0,    53,     0,     0,     0,     0,     0,
       0,     0,     0,     0,   377,   378,   379,   380,   381,   382,
     383,     0,     0,     0,    47,   384,   385,   386,   387,   388,
     389,   390,   391,   392,     0,    53,    78,   429,     0,   393,
       0,     0,     0,     0,     0,     0,     0,   377,   378,   379,
     380,   381,   382,   383,    85,    86,    87,    88,   384,   461,
     386,   387,   388,   389,   462,   391,   392,    78,     0,     0,
     648,     0,   393,    92,    93,     0,    94,     0,   377,   378,
     379,   380,   381,   382,   383,    85,    86,    87,    88,   384,
     461,   386,   387,   388,   389,   462,   391,   392,     0,     0,
       0,   650,     0,   393,    92,    93,     0,    94,     1,     2,
       3,     4,     5,     6,     7,     8,     9,    10,    11,    12,
       0,   170,   171,   172,   173,   174,     6,     7,     8,     9,
      10,    11,     0,     0,     0,     0,     0,     0,     0,     1,
       2,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,   377,   378,   379,   380,   381,   382,   383,     0,     0,
      47,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,    53,     0,   175,   395,     0,   393,     0,     0,     0,
       0,     0,   176,     0,     0,     0,     0,   412,   413,   414,
       0,    47,     0,     0,     0,     0,     0,     0,   415,   416,
     417,   418,    53,    78,   419,   420,   421,     0,     0,     0,
       0,     0,   422,     0,   377,   378,   379,   380,   381,   382,
     383,    85,    86,    87,    88,   384,   461,   386,   387,   388,
     389,   462,   391,   392,    78,   177,   178,   652,     0,   393,
      92,    93,     0,    94,     0,   377,   378,   379,   380,   381,
     382,   383,    85,    86,    87,    88,   384,   461,   386,   387,
     388,   389,   462,   391,   392,     0,     0,     0,   654,     0,
     393,    92,    93,     0,    94,     1,     2,     3,     4,     5,
       6,     7,     8,     9,    10,    11,    12,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,     0,     0,
       0,     0,     0,     0,     0,     0,     0,   377,   378,   379,
     380,   381,   382,   383,     0,     0,     0,    47,   384,   385,
     386,   387,   388,   389,   390,   391,   392,     0,    53,     0,
     456,     0,   393,     0,     0,     0,     0,     0,   377,   378,
     379,   380,   381,   382,   383,     0,     0,     0,    47,   384,
     385,   386,   387,   388,   389,   390,   391,   392,     0,    53,
      78,   471,     0,   393,     0,     0,     0,     0,     0,     0,
       0,   377,   378,   379,   380,   381,   382,   383,    85,    86,
      87,    88,   384,   461,   386,   387,   388,   389,   462,   391,
     392,    78,     0,     0,   656,     0,   393,    92,    93,     0,
      94,     0,   377,   378,   379,   380,   381,   382,   383,    85,
      86,    87,    88,   384,   461,   386,   387,   388,   389,   462,
     391,   392,     0,     0,     0,   658,     0,   393,    92,    93,
       0,    94,     1,     2,     3,     4,     5,     6,     7,     8,
       9,    10,    11,    12,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     1,     2,     3,     4,     5,     6,     7,
       8,     9,    10,    11,    12,     0,     0,     0,     0,     0,
       0,   209,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,   210,    47,     0,     0,     0,   211,     0,
       0,     0,   212,     0,     0,    53,     0,     0,     0,     0,
       0,   213,   214,   215,   216,   217,   218,   235,   219,     0,
       0,     0,     0,     0,     0,    47,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,    53,    78,     0,   220,
       0,     0,     0,     0,     0,     0,     0,     0,   377,   378,
     379,   380,   381,   382,   383,    85,    86,    87,    88,   384,
     461,   386,   387,   388,   389,   462,   391,   392,    78,   221,
       0,     0,     0,   393,    92,    93,     0,    94,     0,     0,
       0,     0,     0,   222,     0,     0,    85,    86,    87,    88,
       0,    89,     0,     0,     0,     0,    90,     0,     0,     0,
       0,     0,   236,     0,     0,    92,    93,     0,    94,     1,
       2,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,   181,   182,   183,   184,   185,     6,     7,     8,     9,
      10,    11,   186,     1,     2,     3,     4,     5,     6,     7,
       8,     9,    10,    11,    12,   181,   182,   183,   184,   185,
       6,     7,     8,     9,    10,    11,   186,     1,     2,     3,
       4,     5,     6,     7,     8,     9,    10,    11,    12,     0,
       0,    47,     0,   377,   378,   379,   380,   381,   382,   383,
       0,     0,    53,   187,   384,   385,   386,   387,   388,   389,
     390,   391,   392,     0,   188,    47,   481,     0,   393,     0,
       0,     0,     0,     0,     0,     0,    53,   187,     0,     0,
       0,     0,     0,     0,    78,     0,     0,     0,   188,    47,
       0,     0,     0,     0,     0,     0,   189,     0,     0,     0,
      53,     0,    85,    86,    87,    88,     0,    89,    78,     0,
       0,     0,   203,     0,   190,   191,   192,   193,   204,   194,
     189,    92,    93,     0,    94,     0,    85,    86,    87,    88,
     195,    89,    78,   196,   197,     0,    90,     0,   190,   191,
     192,   193,   280,   194,     0,    92,    93,     0,    94,     0,
      85,    86,    87,    88,     0,    89,     0,   196,   197,     0,
      90,     0,     0,     0,     0,     0,   286,     0,     0,    92,
      93,     0,    94,     1,     2,     3,     4,     5,     6,     7,
       8,     9,    10,    11,    12,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     1,     2,     3,
       4,     5,     6,     7,     8,     9,    10,    11,    12,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     1,     2,     3,     4,     5,     6,     7,     8,     9,
      10,    11,    12,     0,     0,    47,     0,   377,   378,   379,
     380,   381,   382,   383,     0,     0,    53,     0,   384,   385,
     386,   387,   388,   389,   390,   391,   392,     0,     0,    47,
     486,     0,   393,     0,     0,     0,     0,     0,     0,     0,
      53,     0,     0,     0,     0,     0,     0,     0,    78,     0,
       0,     0,     0,    47,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,    53,     0,    85,    86,    87,    88,
       0,    89,    78,     0,     0,     0,    90,     0,     0,     0,
       0,     0,   454,     0,     0,    92,    93,     0,    94,     0,
      85,    86,    87,    88,     0,    89,    78,     0,     0,     0,
      90,     0,     0,     0,     0,     0,   472,     0,     0,    92,
      93,     0,    94,     0,    85,    86,    87,    88,     0,    89,
       0,     0,     0,     0,    90,     0,     0,     0,     0,     0,
     506,     0,     0,    92,    93,     0,    94,     1,     2,     3,
       4,     5,     6,     7,     8,     9,    10,    11,    12,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     1,     2,     3,     4,     5,     6,     7,     8,     9,
      10,    11,    12,   377,   378,   379,   380,   381,   382,   383,
       0,     0,     0,     0,   384,   385,   386,   387,   388,   389,
     390,   391,   392,     0,     0,     0,   487,     0,   393,    47,
       0,   377,   378,   379,   380,   381,   382,   383,     0,     0,
      53,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,     0,     0,    47,   495,     0,   393,     0,     0,     0,
       0,     0,     0,     0,    53,     0,     0,     0,     0,     0,
       0,     0,    78,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
      85,    86,    87,    88,     0,    89,    78,     0,     0,     0,
      90,     0,     0,     0,     0,     0,   662,     0,     0,    92,
      93,     0,    94,     0,    85,    86,    87,    88,     0,    89,
       0,     0,     0,     0,    90,     0,     0,     0,     0,     0,
       0,     0,     0,    92,    93,   305,    94,   306,   307,   308,
       0,   309,   310,   311,   312,   313,   314,   315,   316,     0,
     317,    27,    28,     0,   318,   319,   320,   321,   322,     0,
     323,     0,     0,     0,     0,     0,     0,     0,     0,     0,
     324,   325,   326,   327,     0,     0,   328,   329,   330,   331,
     332,   333,     0,     0,     0,     0,     0,     0,     0,     0,
       0,   334,   335,     0,     0,     0,   336,   337,   338,   339,
       0,     0,   340,   341,   342,   343,   344,   345,   346,   347,
     348,     0,     0,     0,     0,   349,   350,   351,   352,   353,
       0,   354,     0,     0,   355,     0,   356,   357,     0,   358,
     359,   360,   361,   362,     0,   377,   378,   379,   380,   381,
     382,   383,     0,     0,     0,     0,   384,   385,   386,   387,
     388,   389,   390,   391,   392,     0,     0,     0,   499,   363,
     393,   377,   378,   379,   380,   381,   382,   383,     0,     0,
       0,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,     0,     0,     0,   500,     0,   393,   377,   378,   379,
     380,   381,   382,   383,     0,     0,     0,     0,   384,   385,
     386,   387,   388,   389,   390,   391,   392,     0,     0,     0,
     512,     0,   393,   377,   378,   379,   380,   381,   382,   383,
       0,     0,     0,     0,   384,   385,   386,   387,   388,   389,
     390,   391,   392,     0,     0,     0,   513,     0,   393,   377,
     378,   379,   380,   381,   382,   383,     0,     0,     0,     0,
     384,   385,   386,   387,   388,   389,   390,   391,   392,     0,
       0,     0,   573,     0,   393,   377,   378,   379,   380,   381,
     382,   383,     0,     0,     0,     0,   384,   385,   386,   387,
     388,   389,   390,   391,   392,     0,     0,     0,   593,     0,
     393,   377,   378,   379,   380,   381,   382,   383,     0,     0,
       0,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,     0,     0,     0,   633,     0,   393,   377,   378,   379,
     380,   381,   382,   383,     0,     0,     0,     0,   384,   385,
     386,   387,   388,   389,   390,   391,   392,     0,     0,     0,
     637,     0,   393,   377,   378,   379,   380,   381,   382,   383,
       0,     0,     0,     0,   384,   385,   386,   387,   388,   389,
     390,   391,   392,     0,     0,     0,   641,     0,   393,   377,
     378,   379,   380,   381,   382,   383,     0,     0,     0,     0,
     384,   385,   386,   387,   388,   389,   390,   391,   392,     0,
       0,     0,   646,     0,   393,   377,   378,   379,   380,   381,
     382,   383,     0,     0,     0,     0,   384,   385,   386,   387,
     388,   389,   390,   391,   392,     0,     0,     0,   647,     0,
     393,   377,   378,   379,   380,   381,   382,   383,     0,     0,
       0,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,     0,     0,     0,   661,     0,   393,   377,   378,   379,
     380,   381,   382,   383,     0,     0,     0,     0,   384,   385,
     386,   387,   388,   389,   390,   391,   392,     0,     0,     0,
     664,     0,   393,   377,   378,   379,   380,   381,   382,   383,
       0,     0,     0,     0,   384,   385,   386,   387,   388,   389,
     390,   391,   392,     0,     0,     0,   665,     0,   393,   377,
     378,   379,   380,   381,   382,   383,     0,     0,     0,     0,
     384,   385,   386,   387,   388,   389,   390,   391,   392,     0,
       0,     0,   666,     0,   393,   377,   378,   379,   380,   381,
     382,   383,     0,     0,     0,     0,   384,   385,   386,   387,
     388,   389,   390,   391,   392,     0,     0,     0,   667,     0,
     393,   377,   378,   379,   380,   381,   382,   383,     0,     0,
       0,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,     0,     0,     0,   668,     0,   393,   377,   378,   379,
     380,   381,   382,   383,     0,     0,     0,     0,   384,   385,
     386,   387,   388,   389,   390,   391,   392,     0,     0,     0,
     669,     0,   393,   377,   378,   379,   380,   381,   382,   383,
       0,     0,     0,     0,   384,   385,   386,   387,   388,   389,
     390,   391,   392,     0,     0,     0,   670,     0,   393,   377,
     378,   379,   380,   381,   382,   383,     0,     0,     0,     0,
     384,   385,   386,   387,   388,   389,   390,   391,   392,     0,
       0,     0,   671,     0,   393,   377,   378,   379,   380,   381,
     382,   383,     0,     0,     0,     0,   384,   385,   386,   387,
     388,   389,   390,   391,   392,     0,     0,     0,   672,     0,
     393,   377,   378,   379,   380,   381,   382,   383,     0,     0,
       0,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,     0,     0,     0,   685,     0,   393,   377,   378,   379,
     380,   381,   382,   383,     0,     0,     0,     0,   384,   385,
     386,   387,   388,   389,   390,   391,   392,     0,     0,     0,
     686,     0,   393,   377,   378,   379,   380,   381,   382,   383,
       0,     0,     0,     0,   384,   385,   386,   387,   388,   389,
     390,   391,   392,     0,     0,     0,   687,     0,   393,   377,
     378,   379,   380,   381,   382,   383,     0,     0,     0,     0,
     384,   385,   386,   387,   388,   389,   390,   391,   392,     0,
       0,     0,   689,     0,   393,   377,   378,   379,   380,   381,
     382,   383,     0,     0,     0,     0,   384,   385,   386,   387,
     388,   389,   390,   391,   392,     0,     0,     0,   690,     0,
     393,   377,   378,   379,   380,   381,   382,   383,     0,     0,
       0,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,     0,     0,     0,   691,     0,   393,   377,   378,   379,
     380,   381,   382,   383,     0,     0,     0,     0,   384,   385,
     386,   387,   388,   389,   390,   391,   392,     0,     0,     0,
     692,     0,   393,   377,   378,   379,   380,   381,   382,   383,
       0,     0,     0,     0,   384,   385,   386,   387,   388,   389,
     390,   391,   392,     0,     0,     0,   693,     0,   393,   377,
     378,   379,   380,   381,   382,   383,     0,     0,     0,     0,
     384,   385,   386,   387,   388,   389,   390,   391,   392,     0,
       0,     0,   694,     0,   393,   377,   378,   379,   380,   381,
     382,   383,     0,     0,     0,     0,   384,   385,   386,   387,
     388,   389,   390,   391,   392,     0,     0,     0,   695,     0,
     393,   377,   378,   379,   380,   381,   382,   383,     0,     0,
       0,     0,   384,   385,   386,   387,   388,   389,   390,   391,
     392,     0,     0,     0,     0,     0,   393
};

static const yytype_int16 yycheck[] =
{
       0,   194,    19,   196,   197,    76,    19,   214,   215,   216,
      19,    19,    76,   108,    14,    17,    70,    19,    57,    58,
      20,    21,    76,     3,     4,     5,     6,     7,     8,     9,
      10,    11,    12,    13,    14,    76,    76,   111,    76,    77,
      40,    51,   108,    76,    76,    45,    46,   142,   108,   108,
      50,    51,    16,    17,    54,    55,    76,   142,   142,   108,
      60,    61,   108,   108,   118,   105,   142,    67,   142,    69,
      70,   142,    69,    70,    71,    72,   142,    77,   142,    79,
     118,    81,   142,   142,   108,    65,   142,   142,   142,    89,
      90,   142,    92,    93,    94,    95,    76,    34,   108,   142,
     142,   142,   119,   120,   121,   122,   123,   124,   125,   142,
     142,   142,   108,   130,   131,   132,   133,   134,   135,   136,
     137,   138,   142,   142,   142,   142,   142,   144,   108,   142,
      76,   144,   142,   142,   142,    76,    76,   176,    17,   119,
     120,   121,   122,   123,   124,   125,   126,   127,   128,   129,
     130,   131,   132,   133,   134,   135,   136,   137,   138,    96,
      97,    76,   142,   163,   144,   145,   146,    67,   148,   142,
     142,   142,    51,   142,    76,   142,     3,     4,     5,     6,
       7,     8,     9,    10,    11,    12,    13,    14,    18,   142,
     142,   108,   194,   143,   196,   197,   143,    76,   143,   143,
     143,   143,    76,   203,    34,   142,     3,     4,     5,     6,
       7,     8,     9,    10,    11,    12,    13,    14,   143,   412,
     413,   414,   415,   416,   417,   418,   419,   420,   421,   422,
     437,    58,   439,   440,   441,   235,   143,   143,    65,   118,
     240,   241,   242,   243,   142,   142,   142,    77,   142,    76,
     250,   142,   142,   142,   254,   142,    83,    84,   142,   259,
     142,   142,   142,   142,   142,    76,    96,    97,    65,   122,
     123,   124,   125,   142,   142,   275,   142,   277,   278,    76,
     142,   108,   282,   283,   284,   122,   123,   124,   125,   143,
     142,   144,   142,   142,   294,   142,   142,   142,   142,   126,
     127,   128,   129,   142,   131,    76,   142,   144,   142,   136,
     142,   108,   142,   142,   142,   142,   142,   142,   145,   146,
     142,   148,   119,   120,   121,   122,   123,   124,   125,   126,
     127,   128,   129,   130,   131,   132,   133,   134,   135,   136,
     137,   138,   119,   120,   121,   142,   142,   144,   145,   146,
     142,   148,   142,   142,   142,   142,   142,   142,   142,   136,
     137,   138,     3,     4,     5,     6,     7,     8,     9,    10,
      11,    12,    13,    14,   142,   142,   142,   377,   378,   379,
     380,   381,   382,   383,   384,   385,   386,   387,   388,   389,
     390,   391,   392,   393,   142,   142,   142,   142,   142,   399,
     400,   401,   402,   403,   404,   142,   406,   407,   408,   142,
     412,   413,   414,   415,   416,   417,   418,   419,   420,   421,
     422,   142,   142,   142,    65,   119,   120,   121,   122,   123,
     124,   125,   142,   142,   142,    76,   130,   131,   132,   133,
     134,   135,   136,   137,   138,   142,   142,   142,    76,   142,
     144,   142,   142,   147,   142,   142,   142,   142,   142,   459,
     142,   461,   462,   463,   119,   120,   121,   108,   142,   142,
     142,   142,   142,   473,   142,   130,   131,   132,   133,   142,
     142,   136,   137,   138,   142,   126,   127,   128,   129,   142,
     131,   491,   147,   493,   494,   136,   496,   497,   498,   142,
     142,   142,   142,   142,   145,   146,     0,   148,   508,     3,
       4,     5,     6,     7,     8,     9,    10,    11,    12,    13,
      14,   142,   142,   142,    18,    19,    20,    21,    22,   142,
      24,    25,    26,    27,    28,    29,    30,    31,   142,    33,
      34,    35,    36,    37,    38,    39,    40,    41,   142,    43,
      44,   142,   142,   142,   142,    76,   142,   144,   142,    53,
      54,    55,    56,   142,    76,    59,    60,    61,    62,    63,
      64,    65,    66,   142,    68,   142,   142,   142,   142,    73,
      74,    75,    76,   108,    78,    79,    80,    81,    82,   142,
     142,    85,    86,    87,    88,    89,    90,    91,    92,    93,
      94,    95,   142,    76,    98,    99,   100,   101,   102,   142,
     104,   142,   106,   107,   108,   109,   110,    76,   112,   113,
     114,   115,   119,   120,   121,   122,   123,   124,   125,   142,
      95,   142,   126,   127,   128,   129,   142,   131,   142,   136,
     137,   138,   136,   142,   142,    80,   142,   144,   142,   142,
      -1,   145,   146,    -1,   148,     3,     4,     5,     6,     7,
       8,     9,    10,    11,    12,    13,    14,    -1,    -1,    -1,
      18,    19,    20,    21,    22,    -1,    24,    25,    26,    27,
      28,    29,    30,    31,    -1,    33,    34,    35,    36,    37,
      38,    39,    40,    41,    -1,    43,    44,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    53,    54,    55,    56,    -1,
      -1,    59,    60,    61,    62,    63,    64,    65,    66,    -1,
      68,    -1,    -1,    -1,    -1,    73,    74,    75,    76,    -1,
      78,    79,    80,    81,    82,    -1,    -1,    85,    86,    87,
      88,    89,    90,    91,    92,    93,    94,    95,    19,    -1,
      98,    99,   100,   101,   102,    -1,   104,    -1,   106,   107,
     108,   109,   110,    -1,   112,   113,   114,   115,   119,   120,
     121,   122,   123,   124,   125,    -1,    -1,    -1,   126,   127,
     128,   129,    -1,   131,    19,   136,   137,   138,   136,    -1,
      -1,    -1,    -1,   144,   142,    -1,    -1,   145,   146,    -1,
     148,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,    13,    14,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,     3,     4,     5,     6,     7,     8,     9,    10,
      11,    12,    13,    14,    -1,    -1,    -1,    -1,   119,   120,
     121,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,   130,
     131,   132,   133,    65,    -1,   136,   137,   138,    -1,    -1,
      -1,   142,    -1,    -1,    76,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,   119,   120,   121,   122,   123,   124,
     125,    -1,    -1,    -1,    65,   130,   131,   132,   133,   134,
     135,   136,   137,   138,    -1,    76,   108,   142,    -1,   144,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,   119,   120,   121,
     122,   123,   124,   125,   126,   127,   128,   129,   130,   131,
     132,   133,   134,   135,   136,   137,   138,   108,    -1,    -1,
     142,    -1,   144,   145,   146,    -1,   148,    -1,   119,   120,
     121,   122,   123,   124,   125,   126,   127,   128,   129,   130,
     131,   132,   133,   134,   135,   136,   137,   138,    -1,    -1,
      -1,   142,    -1,   144,   145,   146,    -1,   148,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      -1,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,    13,    -1,    -1,    -1,    -1,    -1,    -1,    -1,     3,
       4,     5,     6,     7,     8,     9,    10,    11,    12,    13,
      14,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      65,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    76,    -1,    65,   142,    -1,   144,    -1,    -1,    -1,
      -1,    -1,    74,    -1,    -1,    -1,    -1,   119,   120,   121,
      -1,    65,    -1,    -1,    -1,    -1,    -1,    -1,   130,   131,
     132,   133,    76,   108,   136,   137,   138,    -1,    -1,    -1,
      -1,    -1,   144,    -1,   119,   120,   121,   122,   123,   124,
     125,   126,   127,   128,   129,   130,   131,   132,   133,   134,
     135,   136,   137,   138,   108,   127,   128,   142,    -1,   144,
     145,   146,    -1,   148,    -1,   119,   120,   121,   122,   123,
     124,   125,   126,   127,   128,   129,   130,   131,   132,   133,
     134,   135,   136,   137,   138,    -1,    -1,    -1,   142,    -1,
     144,   145,   146,    -1,   148,     3,     4,     5,     6,     7,
       8,     9,    10,    11,    12,    13,    14,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,     3,     4,     5,     6,
       7,     8,     9,    10,    11,    12,    13,    14,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,   119,   120,   121,
     122,   123,   124,   125,    -1,    -1,    -1,    65,   130,   131,
     132,   133,   134,   135,   136,   137,   138,    -1,    76,    -1,
     142,    -1,   144,    -1,    -1,    -1,    -1,    -1,   119,   120,
     121,   122,   123,   124,   125,    -1,    -1,    -1,    65,   130,
     131,   132,   133,   134,   135,   136,   137,   138,    -1,    76,
     108,   142,    -1,   144,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,   119,   120,   121,   122,   123,   124,   125,   126,   127,
     128,   129,   130,   131,   132,   133,   134,   135,   136,   137,
     138,   108,    -1,    -1,   142,    -1,   144,   145,   146,    -1,
     148,    -1,   119,   120,   121,   122,   123,   124,   125,   126,
     127,   128,   129,   130,   131,   132,   133,   134,   135,   136,
     137,   138,    -1,    -1,    -1,   142,    -1,   144,   145,   146,
      -1,   148,     3,     4,     5,     6,     7,     8,     9,    10,
      11,    12,    13,    14,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,     3,     4,     5,     6,     7,     8,     9,
      10,    11,    12,    13,    14,    -1,    -1,    -1,    -1,    -1,
      -1,    15,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    27,    65,    -1,    -1,    -1,    32,    -1,
      -1,    -1,    36,    -1,    -1,    76,    -1,    -1,    -1,    -1,
      -1,    45,    46,    47,    48,    49,    50,    57,    52,    -1,
      -1,    -1,    -1,    -1,    -1,    65,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    76,   108,    -1,    73,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,   119,   120,
     121,   122,   123,   124,   125,   126,   127,   128,   129,   130,
     131,   132,   133,   134,   135,   136,   137,   138,   108,   103,
      -1,    -1,    -1,   144,   145,   146,    -1,   148,    -1,    -1,
      -1,    -1,    -1,   117,    -1,    -1,   126,   127,   128,   129,
      -1,   131,    -1,    -1,    -1,    -1,   136,    -1,    -1,    -1,
      -1,    -1,   142,    -1,    -1,   145,   146,    -1,   148,     3,
       4,     5,     6,     7,     8,     9,    10,    11,    12,    13,
      14,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,    13,    14,     3,     4,     5,     6,     7,     8,     9,
      10,    11,    12,    13,    14,     3,     4,     5,     6,     7,
       8,     9,    10,    11,    12,    13,    14,     3,     4,     5,
       6,     7,     8,     9,    10,    11,    12,    13,    14,    -1,
      -1,    65,    -1,   119,   120,   121,   122,   123,   124,   125,
      -1,    -1,    76,    65,   130,   131,   132,   133,   134,   135,
     136,   137,   138,    -1,    76,    65,   142,    -1,   144,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    76,    65,    -1,    -1,
      -1,    -1,    -1,    -1,   108,    -1,    -1,    -1,    76,    65,
      -1,    -1,    -1,    -1,    -1,    -1,   108,    -1,    -1,    -1,
      76,    -1,   126,   127,   128,   129,    -1,   131,   108,    -1,
      -1,    -1,   136,    -1,   126,   127,   128,   129,   142,   131,
     108,   145,   146,    -1,   148,    -1,   126,   127,   128,   129,
     142,   131,   108,   145,   146,    -1,   136,    -1,   126,   127,
     128,   129,   142,   131,    -1,   145,   146,    -1,   148,    -1,
     126,   127,   128,   129,    -1,   131,    -1,   145,   146,    -1,
     136,    -1,    -1,    -1,    -1,    -1,   142,    -1,    -1,   145,
     146,    -1,   148,     3,     4,     5,     6,     7,     8,     9,
      10,    11,    12,    13,    14,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,     3,     4,     5,
       6,     7,     8,     9,    10,    11,    12,    13,    14,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,    13,    14,    -1,    -1,    65,    -1,   119,   120,   121,
     122,   123,   124,   125,    -1,    -1,    76,    -1,   130,   131,
     132,   133,   134,   135,   136,   137,   138,    -1,    -1,    65,
     142,    -1,   144,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      76,    -1,    -1,    -1,    -1,    -1,    -1,    -1,   108,    -1,
      -1,    -1,    -1,    65,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    76,    -1,   126,   127,   128,   129,
      -1,   131,   108,    -1,    -1,    -1,   136,    -1,    -1,    -1,
      -1,    -1,   142,    -1,    -1,   145,   146,    -1,   148,    -1,
     126,   127,   128,   129,    -1,   131,   108,    -1,    -1,    -1,
     136,    -1,    -1,    -1,    -1,    -1,   142,    -1,    -1,   145,
     146,    -1,   148,    -1,   126,   127,   128,   129,    -1,   131,
      -1,    -1,    -1,    -1,   136,    -1,    -1,    -1,    -1,    -1,
     142,    -1,    -1,   145,   146,    -1,   148,     3,     4,     5,
       6,     7,     8,     9,    10,    11,    12,    13,    14,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,    13,    14,   119,   120,   121,   122,   123,   124,   125,
      -1,    -1,    -1,    -1,   130,   131,   132,   133,   134,   135,
     136,   137,   138,    -1,    -1,    -1,   142,    -1,   144,    65,
      -1,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      76,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    -1,    -1,    65,   142,    -1,   144,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    76,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,   108,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
     126,   127,   128,   129,    -1,   131,   108,    -1,    -1,    -1,
     136,    -1,    -1,    -1,    -1,    -1,   142,    -1,    -1,   145,
     146,    -1,   148,    -1,   126,   127,   128,   129,    -1,   131,
      -1,    -1,    -1,    -1,   136,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,   145,   146,    18,   148,    20,    21,    22,
      -1,    24,    25,    26,    27,    28,    29,    30,    31,    -1,
      33,    34,    35,    -1,    37,    38,    39,    40,    41,    -1,
      43,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      53,    54,    55,    56,    -1,    -1,    59,    60,    61,    62,
      63,    64,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    74,    75,    -1,    -1,    -1,    79,    80,    81,    82,
      -1,    -1,    85,    86,    87,    88,    89,    90,    91,    92,
      93,    -1,    -1,    -1,    -1,    98,    99,   100,   101,   102,
      -1,   104,    -1,    -1,   107,    -1,   109,   110,    -1,   112,
     113,   114,   115,   116,    -1,   119,   120,   121,   122,   123,
     124,   125,    -1,    -1,    -1,    -1,   130,   131,   132,   133,
     134,   135,   136,   137,   138,    -1,    -1,    -1,   142,   142,
     144,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      -1,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    -1,    -1,    -1,   142,    -1,   144,   119,   120,   121,
     122,   123,   124,   125,    -1,    -1,    -1,    -1,   130,   131,
     132,   133,   134,   135,   136,   137,   138,    -1,    -1,    -1,
     142,    -1,   144,   119,   120,   121,   122,   123,   124,   125,
      -1,    -1,    -1,    -1,   130,   131,   132,   133,   134,   135,
     136,   137,   138,    -1,    -1,    -1,   142,    -1,   144,   119,
     120,   121,   122,   123,   124,   125,    -1,    -1,    -1,    -1,
     130,   131,   132,   133,   134,   135,   136,   137,   138,    -1,
      -1,    -1,   142,    -1,   144,   119,   120,   121,   122,   123,
     124,   125,    -1,    -1,    -1,    -1,   130,   131,   132,   133,
     134,   135,   136,   137,   138,    -1,    -1,    -1,   142,    -1,
     144,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      -1,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    -1,    -1,    -1,   142,    -1,   144,   119,   120,   121,
     122,   123,   124,   125,    -1,    -1,    -1,    -1,   130,   131,
     132,   133,   134,   135,   136,   137,   138,    -1,    -1,    -1,
     142,    -1,   144,   119,   120,   121,   122,   123,   124,   125,
      -1,    -1,    -1,    -1,   130,   131,   132,   133,   134,   135,
     136,   137,   138,    -1,    -1,    -1,   142,    -1,   144,   119,
     120,   121,   122,   123,   124,   125,    -1,    -1,    -1,    -1,
     130,   131,   132,   133,   134,   135,   136,   137,   138,    -1,
      -1,    -1,   142,    -1,   144,   119,   120,   121,   122,   123,
     124,   125,    -1,    -1,    -1,    -1,   130,   131,   132,   133,
     134,   135,   136,   137,   138,    -1,    -1,    -1,   142,    -1,
     144,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      -1,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    -1,    -1,    -1,   142,    -1,   144,   119,   120,   121,
     122,   123,   124,   125,    -1,    -1,    -1,    -1,   130,   131,
     132,   133,   134,   135,   136,   137,   138,    -1,    -1,    -1,
     142,    -1,   144,   119,   120,   121,   122,   123,   124,   125,
      -1,    -1,    -1,    -1,   130,   131,   132,   133,   134,   135,
     136,   137,   138,    -1,    -1,    -1,   142,    -1,   144,   119,
     120,   121,   122,   123,   124,   125,    -1,    -1,    -1,    -1,
     130,   131,   132,   133,   134,   135,   136,   137,   138,    -1,
      -1,    -1,   142,    -1,   144,   119,   120,   121,   122,   123,
     124,   125,    -1,    -1,    -1,    -1,   130,   131,   132,   133,
     134,   135,   136,   137,   138,    -1,    -1,    -1,   142,    -1,
     144,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      -1,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    -1,    -1,    -1,   142,    -1,   144,   119,   120,   121,
     122,   123,   124,   125,    -1,    -1,    -1,    -1,   130,   131,
     132,   133,   134,   135,   136,   137,   138,    -1,    -1,    -1,
     142,    -1,   144,   119,   120,   121,   122,   123,   124,   125,
      -1,    -1,    -1,    -1,   130,   131,   132,   133,   134,   135,
     136,   137,   138,    -1,    -1,    -1,   142,    -1,   144,   119,
     120,   121,   122,   123,   124,   125,    -1,    -1,    -1,    -1,
     130,   131,   132,   133,   134,   135,   136,   137,   138,    -1,
      -1,    -1,   142,    -1,   144,   119,   120,   121,   122,   123,
     124,   125,    -1,    -1,    -1,    -1,   130,   131,   132,   133,
     134,   135,   136,   137,   138,    -1,    -1,    -1,   142,    -1,
     144,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      -1,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    -1,    -1,    -1,   142,    -1,   144,   119,   120,   121,
     122,   123,   124,   125,    -1,    -1,    -1,    -1,   130,   131,
     132,   133,   134,   135,   136,   137,   138,    -1,    -1,    -1,
     142,    -1,   144,   119,   120,   121,   122,   123,   124,   125,
      -1,    -1,    -1,    -1,   130,   131,   132,   133,   134,   135,
     136,   137,   138,    -1,    -1,    -1,   142,    -1,   144,   119,
     120,   121,   122,   123,   124,   125,    -1,    -1,    -1,    -1,
     130,   131,   132,   133,   134,   135,   136,   137,   138,    -1,
      -1,    -1,   142,    -1,   144,   119,   120,   121,   122,   123,
     124,   125,    -1,    -1,    -1,    -1,   130,   131,   132,   133,
     134,   135,   136,   137,   138,    -1,    -1,    -1,   142,    -1,
     144,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      -1,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    -1,    -1,    -1,   142,    -1,   144,   119,   120,   121,
     122,   123,   124,   125,    -1,    -1,    -1,    -1,   130,   131,
     132,   133,   134,   135,   136,   137,   138,    -1,    -1,    -1,
     142,    -1,   144,   119,   120,   121,   122,   123,   124,   125,
      -1,    -1,    -1,    -1,   130,   131,   132,   133,   134,   135,
     136,   137,   138,    -1,    -1,    -1,   142,    -1,   144,   119,
     120,   121,   122,   123,   124,   125,    -1,    -1,    -1,    -1,
     130,   131,   132,   133,   134,   135,   136,   137,   138,    -1,
      -1,    -1,   142,    -1,   144,   119,   120,   121,   122,   123,
     124,   125,    -1,    -1,    -1,    -1,   130,   131,   132,   133,
     134,   135,   136,   137,   138,    -1,    -1,    -1,   142,    -1,
     144,   119,   120,   121,   122,   123,   124,   125,    -1,    -1,
      -1,    -1,   130,   131,   132,   133,   134,   135,   136,   137,
     138,    -1,    -1,    -1,    -1,    -1,   144
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_uint8 yystos[] =
{
       0,     3,     4,     5,     6,     7,     8,     9,    10,    11,
      12,    13,    14,    18,    19,    20,    21,    22,    24,    25,
      26,    27,    28,    29,    30,    31,    33,    34,    35,    36,
      37,    38,    39,    40,    41,    43,    44,    53,    54,    55,
      56,    59,    60,    61,    62,    63,    64,    65,    66,    68,
      73,    74,    75,    76,    78,    79,    80,    81,    82,    85,
      86,    87,    88,    89,    90,    91,    92,    93,    94,    95,
      98,    99,   100,   101,   102,   104,   106,   107,   108,   109,
     110,   112,   113,   114,   115,   126,   127,   128,   129,   131,
     136,   142,   145,   146,   148,   150,   151,   153,   154,   155,
     156,   157,   158,   159,   160,   161,   162,   163,   164,   165,
     166,   167,   168,   169,   170,   171,   172,   173,   174,   175,
     176,   177,   178,   179,   180,   181,   182,   183,   185,   186,
     187,   188,   189,   190,   191,   192,   193,   194,   195,   196,
     197,   198,   199,   200,   201,   202,   203,   204,   205,   206,
     207,   208,   209,   210,   211,   212,   213,   214,   215,   216,
     217,   218,   220,    19,   142,   220,    51,   108,   142,   142,
       3,     4,     5,     6,     7,    65,    74,   127,   128,   154,
     142,     3,     4,     5,     6,     7,    14,    65,    76,   108,
     126,   127,   128,   129,   131,   142,   145,   146,   154,   219,
      76,   142,   220,   136,   142,   220,   108,   108,   108,    15,
      27,    32,    36,    45,    46,    47,    48,    49,    50,    52,
      73,   103,   117,   142,   108,   142,   142,   142,   142,   142,
     142,   108,   142,   142,   142,    57,   142,   220,    76,    76,
      76,    76,   220,   220,    67,    69,    70,    71,    72,   220,
      58,    83,    84,   142,   220,    76,    77,   118,   220,   220,
      16,    17,   152,   152,   152,   142,   220,   220,   142,   142,
     108,   142,   108,   142,    18,    34,    77,    96,    97,   142,
     142,   220,    34,    96,    97,   142,   142,   220,   220,    17,
      51,    76,   118,   142,    76,   105,    76,   142,    76,   142,
      76,   142,   142,   220,   220,    18,    20,    21,    22,    24,
      25,    26,    27,    28,    29,    30,    31,    33,    37,    38,
      39,    40,    41,    43,    53,    54,    55,    56,    59,    60,
      61,    62,    63,    64,    74,    75,    79,    80,    81,    82,
      85,    86,    87,    88,    89,    90,    91,    92,    93,    98,
      99,   100,   101,   102,   104,   107,   109,   110,   112,   113,
     114,   115,   116,   142,   153,   220,    76,   142,   142,   220,
     220,   220,   220,   220,     0,   151,   142,   119,   120,   121,
     122,   123,   124,   125,   130,   131,   132,   133,   134,   135,
     136,   137,   138,   144,   220,   142,   108,   108,   142,   143,
     143,   143,   143,   143,   143,   152,   143,   143,   143,   219,
     219,   219,   119,   120,   121,   130,   131,   132,   133,   136,
     137,   138,   144,    19,   142,    19,   142,   220,    19,   142,
     142,   142,   142,   142,   142,   142,   142,   184,   220,   184,
     184,   184,   142,   142,   142,   142,    76,   142,    70,    76,
     118,   142,   142,   142,   142,   220,   142,    76,    76,   220,
     220,   131,   136,   220,   220,   142,   108,   142,   142,   142,
     142,   142,   142,   220,   142,   143,   142,   220,   142,   142,
     142,   142,   220,   142,   142,   142,   142,   142,   142,   142,
     142,   220,   142,   220,   220,   142,   220,   220,   220,   142,
     142,   142,   142,   111,   142,   142,   142,   220,    76,   142,
     142,   142,   142,   142,   142,   142,   142,   142,   142,   142,
     142,   142,   142,   142,   142,   142,   142,   142,   142,   142,
     142,   142,   142,   142,   142,   142,   142,   142,   142,   142,
     142,   142,   142,   142,   142,   142,   142,   142,   142,   142,
     142,   142,   142,   142,   142,   142,   142,   142,   142,   142,
     142,   142,   142,   142,   142,   142,   142,   142,   142,   142,
     142,   142,   142,   142,   142,   147,   220,   220,   220,   220,
     220,   220,   220,   220,   220,   220,   220,   220,   220,   220,
     220,   220,   220,   142,   142,   142,   220,   220,   220,   220,
     220,   220,   142,   220,   220,   220,   147,   219,   219,   219,
     219,   219,   219,   219,   219,   219,   219,   219,    76,    76,
      19,   142,    76,   184,   184,   184,   184,   142,   142,    76,
     142,    76,   142,   142,   142,   142,   220,   142,   220,   220,
     220,   142,   142,   142,   220,   108,   142,   142,   142,   220,
     142,   220,   142,   220,   142,   220,   142,   220,   142,   220,
     142,   142,   142,   220,   142,   142,   142,   142,   142,   142,
     142,   142,   142,    19,   142,   142,   142,    76,   142,   142,
     142,   142,   142,   142,   142,   142,   142,   142,   142,   142,
     142,   142,   142,   142,   142,   142,    76,   142,   142
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_uint8 yyr1[] =
{
       0,   149,   150,   150,   151,   151,   151,   151,   151,   151,
     151,   151,   151,   151,   151,   151,   151,   151,   151,   151,
     151,   151,   151,   151,   151,   151,   151,   151,   151,   151,
     151,   151,   151,   151,   151,   151,   151,   151,   151,   151,
     151,   151,   151,   151,   151,   151,   151,   151,   151,   151,
     151,   151,   151,   151,   151,   151,   151,   151,   151,   151,
     151,   151,   151,   151,   151,   151,   151,   151,   151,   151,
     152,   152,   153,   153,   154,   154,   154,   154,   154,   154,
     155,   155,   156,   157,   158,   158,   158,   158,   158,   158,
     159,   160,   161,   162,   163,   164,   165,   165,   166,   166,
     167,   167,   167,   167,   167,   167,   167,   167,   167,   167,
     167,   168,   168,   168,   168,   168,   168,   168,   168,   168,
     169,   169,   169,   169,   170,   170,   171,   171,   172,   173,
     174,   174,   175,   175,   175,   175,   176,   177,   178,   179,
     179,   179,   179,   179,   179,   179,   179,   179,   179,   180,
     180,   180,   180,   180,   180,   180,   180,   180,   180,   180,
     180,   180,   181,   182,   182,   183,   183,   183,   183,   183,
     183,   183,   183,   183,   183,   183,   183,   183,   183,   183,
     183,   183,   183,   183,   183,   184,   184,   185,   186,   187,
     188,   189,   190,   191,   192,   193,   194,   195,   196,   197,
     198,   199,   200,   200,   200,   200,   201,   202,   203,   204,
     205,   206,   207,   208,   208,   208,   208,   208,   209,   209,
     209,   209,   209,   209,   209,   209,   210,   210,   210,   211,
     212,   213,   213,   213,   213,   213,   213,   213,   213,   213,
     213,   213,   213,   213,   213,   213,   213,   213,   213,   213,
     213,   213,   213,   213,   213,   213,   213,   213,   213,   213,
     213,   213,   213,   213,   213,   213,   213,   213,   213,   213,
     213,   213,   213,   213,   213,   213,   213,   213,   213,   213,
     213,   213,   213,   213,   213,   213,   213,   213,   213,   213,
     213,   214,   215,   216,   217,   218,   219,   219,   219,   219,
     219,   219,   219,   219,   219,   219,   219,   219,   219,   219,
     219,   219,   219,   219,   219,   219,   219,   219,   219,   219,
     219,   219,   219,   220,   220,   220,   220,   220,   220,   220,
     220,   220,   220,   220,   220,   220,   220,   220,   220,   220,
     220,   220,   220,   220,   220,   220,   220,   220,   220,   220,
     220,   220,   220,   220,   220,   220,   220,   220,   220
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     2,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     0,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       3,     3,     2,     2,     3,     3,     3,     3,     4,     2,
       3,     3,     2,     3,     3,     3,     2,     3,     2,     3,
       3,     3,     2,     4,     4,     4,     5,     5,     5,     2,
       3,     2,     4,     4,     4,     5,     5,     5,     2,     3,
       3,     4,     4,     5,     2,     3,     2,     3,     2,     3,
       2,     4,     2,     3,     4,     4,     2,     3,     3,     4,
       5,     5,     5,     5,     5,     5,     5,     5,     5,     2,
       5,     7,     2,     3,     5,     3,     5,     2,     3,     5,
       4,     6,     2,     2,     3,     3,     3,     3,     5,     5,
       5,     5,     3,     3,     3,     3,     3,     3,     4,     3,
       4,     4,     5,     4,     5,     0,     1,     2,     2,     2,
       2,     2,     2,     2,     3,     2,     2,     2,     3,     3,
       3,     2,     4,     3,     3,     2,     4,     4,     5,     4,
       5,     4,     3,     3,     4,     3,     3,     3,     2,     3,
       4,     3,     4,     5,     3,     5,     3,     3,     3,     3,
       4,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       2,     3,     3,     2,     2,     3,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       2,     2,     3,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       3,     3,     3,     3,     2,     2,     2,     2,     3
};


enum { YYENOMEM = -2 };

#define yyerrok         (yyerrstatus = 0)
#define yyclearin       (yychar = YYEMPTY)

#define YYACCEPT        goto yyacceptlab
#define YYABORT         goto yyabortlab
#define YYERROR         goto yyerrorlab
#define YYNOMEM         goto yyexhaustedlab


#define YYRECOVERING()  (!!yyerrstatus)

#define YYBACKUP(Token, Value)                                    \
  do                                                              \
    if (yychar == YYEMPTY)                                        \
      {                                                           \
        yychar = (Token);                                         \
        yylval = (Value);                                         \
        YYPOPSTACK (yylen);                                       \
        yystate = *yyssp;                                         \
        goto yybackup;                                            \
      }                                                           \
    else                                                          \
      {                                                           \
        yyerror (YY_("syntax error: cannot back up")); \
        YYERROR;                                                  \
      }                                                           \
  while (0)

/* Backward compatibility with an undocumented macro.
   Use YYerror or YYUNDEF. */
#define YYERRCODE YYUNDEF


/* Enable debugging if requested.  */
#if YYDEBUG

# ifndef YYFPRINTF
#  include <stdio.h> /* INFRINGES ON USER NAME SPACE */
#  define YYFPRINTF fprintf
# endif

# define YYDPRINTF(Args)                        \
do {                                            \
  if (yydebug)                                  \
    YYFPRINTF Args;                             \
} while (0)




# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)                    \
do {                                                                      \
  if (yydebug)                                                            \
    {                                                                     \
      YYFPRINTF (stderr, "%s ", Title);                                   \
      yy_symbol_print (stderr,                                            \
                  Kind, Value); \
      YYFPRINTF (stderr, "\n");                                           \
    }                                                                     \
} while (0)


/*-----------------------------------.
| Print this symbol's value on YYO.  |
`-----------------------------------*/

static void
yy_symbol_value_print (FILE *yyo,
                       yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep)
{
  FILE *yyoutput = yyo;
  YY_USE (yyoutput);
  if (!yyvaluep)
    return;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/*---------------------------.
| Print this symbol on YYO.  |
`---------------------------*/

static void
yy_symbol_print (FILE *yyo,
                 yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep)
{
  YYFPRINTF (yyo, "%s %s (",
             yykind < YYNTOKENS ? "token" : "nterm", yysymbol_name (yykind));

  yy_symbol_value_print (yyo, yykind, yyvaluep);
  YYFPRINTF (yyo, ")");
}

/*------------------------------------------------------------------.
| yy_stack_print -- Print the state stack from its BOTTOM up to its |
| TOP (included).                                                   |
`------------------------------------------------------------------*/

static void
yy_stack_print (yy_state_t *yybottom, yy_state_t *yytop)
{
  YYFPRINTF (stderr, "Stack now");
  for (; yybottom <= yytop; yybottom++)
    {
      int yybot = *yybottom;
      YYFPRINTF (stderr, " %d", yybot);
    }
  YYFPRINTF (stderr, "\n");
}

# define YY_STACK_PRINT(Bottom, Top)                            \
do {                                                            \
  if (yydebug)                                                  \
    yy_stack_print ((Bottom), (Top));                           \
} while (0)


/*------------------------------------------------.
| Report that the YYRULE is going to be reduced.  |
`------------------------------------------------*/

static void
yy_reduce_print (yy_state_t *yyssp, YYSTYPE *yyvsp,
                 int yyrule)
{
  int yylno = yyrline[yyrule];
  int yynrhs = yyr2[yyrule];
  int yyi;
  YYFPRINTF (stderr, "Reducing stack by rule %d (line %d):\n",
             yyrule - 1, yylno);
  /* The symbols being reduced.  */
  for (yyi = 0; yyi < yynrhs; yyi++)
    {
      YYFPRINTF (stderr, "   $%d = ", yyi + 1);
      yy_symbol_print (stderr,
                       YY_ACCESSING_SYMBOL (+yyssp[yyi + 1 - yynrhs]),
                       &yyvsp[(yyi + 1) - (yynrhs)]);
      YYFPRINTF (stderr, "\n");
    }
}

# define YY_REDUCE_PRINT(Rule)          \
do {                                    \
  if (yydebug)                          \
    yy_reduce_print (yyssp, yyvsp, Rule); \
} while (0)

/* Nonzero means print parse trace.  It is left uninitialized so that
   multiple parsers can coexist.  */
int yydebug;
#else /* !YYDEBUG */
# define YYDPRINTF(Args) ((void) 0)
# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)
# define YY_STACK_PRINT(Bottom, Top)
# define YY_REDUCE_PRINT(Rule)
#endif /* !YYDEBUG */


/* YYINITDEPTH -- initial size of the parser's stacks.  */
#ifndef YYINITDEPTH
# define YYINITDEPTH 200
#endif

/* YYMAXDEPTH -- maximum size the stacks can grow to (effective only
   if the built-in stack extension method is used).

   Do not make this value too large; the results are undefined if
   YYSTACK_ALLOC_MAXIMUM < YYSTACK_BYTES (YYMAXDEPTH)
   evaluated with infinite-precision integer arithmetic.  */

#ifndef YYMAXDEPTH
# define YYMAXDEPTH 10000
#endif






/*-----------------------------------------------.
| Release the memory associated to this symbol.  |
`-----------------------------------------------*/

static void
yydestruct (const char *yymsg,
            yysymbol_kind_t yykind, YYSTYPE *yyvaluep)
{
  YY_USE (yyvaluep);
  if (!yymsg)
    yymsg = "Deleting";
  YY_SYMBOL_PRINT (yymsg, yykind, yyvaluep, yylocationp);

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/* Lookahead token kind.  */
int yychar;

/* The semantic value of the lookahead symbol.  */
YYSTYPE yylval;
/* Number of syntax errors so far.  */
int yynerrs;




/*----------.
| yyparse.  |
`----------*/

int
yyparse (void)
{
    yy_state_fast_t yystate = 0;
    /* Number of tokens to shift before error messages enabled.  */
    int yyerrstatus = 0;

    /* Refer to the stacks through separate pointers, to allow yyoverflow
       to reallocate them elsewhere.  */

    /* Their size.  */
    YYPTRDIFF_T yystacksize = YYINITDEPTH;

    /* The state stack: array, bottom, top.  */
    yy_state_t yyssa[YYINITDEPTH];
    yy_state_t *yyss = yyssa;
    yy_state_t *yyssp = yyss;

    /* The semantic value stack: array, bottom, top.  */
    YYSTYPE yyvsa[YYINITDEPTH];
    YYSTYPE *yyvs = yyvsa;
    YYSTYPE *yyvsp = yyvs;

  int yyn;
  /* The return value of yyparse.  */
  int yyresult;
  /* Lookahead symbol kind.  */
  yysymbol_kind_t yytoken = YYSYMBOL_YYEMPTY;
  /* The variables used to return semantic value and location from the
     action routines.  */
  YYSTYPE yyval;



#define YYPOPSTACK(N)   (yyvsp -= (N), yyssp -= (N))

  /* The number of symbols on the RHS of the reduced rule.
     Keep to zero when no symbol should be popped.  */
  int yylen = 0;

  YYDPRINTF ((stderr, "Starting parse\n"));

  yychar = YYEMPTY; /* Cause a token to be read.  */

  goto yysetstate;


/*------------------------------------------------------------.
| yynewstate -- push a new state, which is found in yystate.  |
`------------------------------------------------------------*/
yynewstate:
  /* In all cases, when you get here, the value and location stacks
     have just been pushed.  So pushing a state here evens the stacks.  */
  yyssp++;


/*--------------------------------------------------------------------.
| yysetstate -- set current state (the top of the stack) to yystate.  |
`--------------------------------------------------------------------*/
yysetstate:
  YYDPRINTF ((stderr, "Entering state %d\n", yystate));
  YY_ASSERT (0 <= yystate && yystate < YYNSTATES);
  YY_IGNORE_USELESS_CAST_BEGIN
  *yyssp = YY_CAST (yy_state_t, yystate);
  YY_IGNORE_USELESS_CAST_END
  YY_STACK_PRINT (yyss, yyssp);

  if (yyss + yystacksize - 1 <= yyssp)
#if !defined yyoverflow && !defined YYSTACK_RELOCATE
    YYNOMEM;
#else
    {
      /* Get the current used size of the three stacks, in elements.  */
      YYPTRDIFF_T yysize = yyssp - yyss + 1;

# if defined yyoverflow
      {
        /* Give user a chance to reallocate the stack.  Use copies of
           these so that the &'s don't force the real ones into
           memory.  */
        yy_state_t *yyss1 = yyss;
        YYSTYPE *yyvs1 = yyvs;

        /* Each stack pointer address is followed by the size of the
           data in use in that stack, in bytes.  This used to be a
           conditional around just the two extra args, but that might
           be undefined if yyoverflow is a macro.  */
        yyoverflow (YY_("memory exhausted"),
                    &yyss1, yysize * YYSIZEOF (*yyssp),
                    &yyvs1, yysize * YYSIZEOF (*yyvsp),
                    &yystacksize);
        yyss = yyss1;
        yyvs = yyvs1;
      }
# else /* defined YYSTACK_RELOCATE */
      /* Extend the stack our own way.  */
      if (YYMAXDEPTH <= yystacksize)
        YYNOMEM;
      yystacksize *= 2;
      if (YYMAXDEPTH < yystacksize)
        yystacksize = YYMAXDEPTH;

      {
        yy_state_t *yyss1 = yyss;
        union yyalloc *yyptr =
          YY_CAST (union yyalloc *,
                   YYSTACK_ALLOC (YY_CAST (YYSIZE_T, YYSTACK_BYTES (yystacksize))));
        if (! yyptr)
          YYNOMEM;
        YYSTACK_RELOCATE (yyss_alloc, yyss);
        YYSTACK_RELOCATE (yyvs_alloc, yyvs);
#  undef YYSTACK_RELOCATE
        if (yyss1 != yyssa)
          YYSTACK_FREE (yyss1);
      }
# endif

      yyssp = yyss + yysize - 1;
      yyvsp = yyvs + yysize - 1;

      YY_IGNORE_USELESS_CAST_BEGIN
      YYDPRINTF ((stderr, "Stack size increased to %ld\n",
                  YY_CAST (long, yystacksize)));
      YY_IGNORE_USELESS_CAST_END

      if (yyss + yystacksize - 1 <= yyssp)
        YYABORT;
    }
#endif /* !defined yyoverflow && !defined YYSTACK_RELOCATE */


  if (yystate == YYFINAL)
    YYACCEPT;

  goto yybackup;


/*-----------.
| yybackup.  |
`-----------*/
yybackup:
  /* Do appropriate processing given the current state.  Read a
     lookahead token if we need one and don't already have one.  */

  /* First try to decide what to do without reference to lookahead token.  */
  yyn = yypact[yystate];
  if (yypact_value_is_default (yyn))
    goto yydefault;

  /* Not known => get a lookahead token if don't already have one.  */

  /* YYCHAR is either empty, or end-of-input, or a valid lookahead.  */
  if (yychar == YYEMPTY)
    {
      YYDPRINTF ((stderr, "Reading a token\n"));
      yychar = yylex ();
    }

  if (yychar <= YYEOF)
    {
      yychar = YYEOF;
      yytoken = YYSYMBOL_YYEOF;
      YYDPRINTF ((stderr, "Now at end of input.\n"));
    }
  else if (yychar == YYerror)
    {
      /* The scanner already issued an error message, process directly
         to error recovery.  But do not keep the error token as
         lookahead, it is too special and may lead us to an endless
         loop in error recovery. */
      yychar = YYUNDEF;
      yytoken = YYSYMBOL_YYerror;
      goto yyerrlab1;
    }
  else
    {
      yytoken = YYTRANSLATE (yychar);
      YY_SYMBOL_PRINT ("Next token is", yytoken, &yylval, &yylloc);
    }

  /* If the proper action on seeing token YYTOKEN is to reduce or to
     detect an error, take that action.  */
  yyn += yytoken;
  if (yyn < 0 || YYLAST < yyn || yycheck[yyn] != yytoken)
    goto yydefault;
  yyn = yytable[yyn];
  if (yyn <= 0)
    {
      if (yytable_value_is_error (yyn))
        goto yyerrlab;
      yyn = -yyn;
      goto yyreduce;
    }

  /* Count tokens shifted since error; after three, turn off error
     status.  */
  if (yyerrstatus)
    yyerrstatus--;

  /* Shift the lookahead token.  */
  YY_SYMBOL_PRINT ("Shifting", yytoken, &yylval, &yylloc);
  yystate = yyn;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END

  /* Discard the shifted token.  */
  yychar = YYEMPTY;
  goto yynewstate;


/*-----------------------------------------------------------.
| yydefault -- do the default action for the current state.  |
`-----------------------------------------------------------*/
yydefault:
  yyn = yydefact[yystate];
  if (yyn == 0)
    goto yyerrlab;
  goto yyreduce;


/*-----------------------------.
| yyreduce -- do a reduction.  |
`-----------------------------*/
yyreduce:
  /* yyn is the number of a rule to reduce with.  */
  yylen = yyr2[yyn];

  /* If YYLEN is nonzero, implement the default value of the action:
     '$$ = $1'.

     Otherwise, the following line sets YYVAL to garbage.
     This behavior is undocumented and Bison
     users should not rely upon it.  Assigning to YYVAL
     unconditionally makes the parser a bit smaller, and it avoids a
     GCC warning that YYVAL may be used uninitialized.  */
  yyval = yyvsp[1-yylen];


  YY_REDUCE_PRINT (yyn);
  switch (yyn)
    {
  case 67: /* command: expression  */
#line 233 "bx_parser.y"
                 { eval_value = (yyvsp[0].uval); }
#line 2277 "bx_parser.cc"
    break;

  case 69: /* command: '\n'  */
#line 236 "bx_parser.y"
      {
      }
#line 2284 "bx_parser.cc"
    break;

  case 71: /* BX_TOKEN_TOGGLE_ON_OFF: BX_TOKEN_OFF  */
#line 243 "bx_parser.y"
    { (yyval.bval)=(yyvsp[0].bval); }
#line 2290 "bx_parser.cc"
    break;

  case 73: /* BX_TOKEN_REGISTERS: BX_TOKEN_REGS  */
#line 249 "bx_parser.y"
    { (yyval.sval)=(yyvsp[0].sval); }
#line 2296 "bx_parser.cc"
    break;

  case 79: /* BX_TOKEN_SEGREG: BX_TOKEN_GS  */
#line 259 "bx_parser.y"
    { (yyval.uval)=(yyvsp[0].uval); }
#line 2302 "bx_parser.cc"
    break;

  case 80: /* timebp_command: BX_TOKEN_TIMEBP expression '\n'  */
#line 264 "bx_parser.y"
      {
          bx_dbg_timebp_command(0, (yyvsp[-1].uval));
          free((yyvsp[-2].sval));
      }
#line 2311 "bx_parser.cc"
    break;

  case 81: /* timebp_command: BX_TOKEN_TIMEBP_ABSOLUTE expression '\n'  */
#line 269 "bx_parser.y"
      {
          bx_dbg_timebp_command(1, (yyvsp[-1].uval));
          free((yyvsp[-2].sval));
      }
#line 2320 "bx_parser.cc"
    break;

  case 82: /* modebp_command: BX_TOKEN_MODEBP '\n'  */
#line 277 "bx_parser.y"
      {
          bx_dbg_modebp_command();
          free((yyvsp[-1].sval));
      }
#line 2329 "bx_parser.cc"
    break;

  case 83: /* vmexitbp_command: BX_TOKEN_VMEXITBP '\n'  */
#line 285 "bx_parser.y"
      {
          bx_dbg_vmexitbp_command();
          free((yyvsp[-1].sval));
      }
#line 2338 "bx_parser.cc"
    break;

  case 84: /* show_command: BX_TOKEN_SHOW BX_TOKEN_GENERIC '\n'  */
#line 293 "bx_parser.y"
      {
          bx_dbg_show_command((yyvsp[-1].sval));
          free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2347 "bx_parser.cc"
    break;

  case 85: /* show_command: BX_TOKEN_SHOW BX_TOKEN_ALL '\n'  */
#line 298 "bx_parser.y"
      {
          bx_dbg_show_command("all");
          free((yyvsp[-2].sval));
      }
#line 2356 "bx_parser.cc"
    break;

  case 86: /* show_command: BX_TOKEN_SHOW BX_TOKEN_OFF '\n'  */
#line 303 "bx_parser.y"
      {
          bx_dbg_show_command("off");
          free((yyvsp[-2].sval));
      }
#line 2365 "bx_parser.cc"
    break;

  case 87: /* show_command: BX_TOKEN_SHOW BX_TOKEN_STRING '\n'  */
#line 308 "bx_parser.y"
      {
          bx_dbg_show_param_command((yyvsp[-1].sval), 0);
          free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2374 "bx_parser.cc"
    break;

  case 88: /* show_command: BX_TOKEN_SHOW BX_TOKEN_STRING BX_TOKEN_XML '\n'  */
#line 313 "bx_parser.y"
      {
          bx_dbg_show_param_command((yyvsp[-2].sval), 1);
          free((yyvsp[-3].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2383 "bx_parser.cc"
    break;

  case 89: /* show_command: BX_TOKEN_SHOW '\n'  */
#line 318 "bx_parser.y"
      {
          bx_dbg_show_command(0);
          free((yyvsp[-1].sval));
      }
#line 2392 "bx_parser.cc"
    break;

  case 90: /* page_command: BX_TOKEN_PAGE expression '\n'  */
#line 326 "bx_parser.y"
      {
          bx_dbg_xlate_address((yyvsp[-1].uval));
          free((yyvsp[-2].sval));
      }
#line 2401 "bx_parser.cc"
    break;

  case 91: /* tlb_command: BX_TOKEN_TLB expression '\n'  */
#line 334 "bx_parser.y"
      {
          bx_dbg_tlb_lookup((yyvsp[-1].uval));
          free((yyvsp[-2].sval));
      }
#line 2410 "bx_parser.cc"
    break;

  case 92: /* ptime_command: BX_TOKEN_PTIME '\n'  */
#line 342 "bx_parser.y"
      {
          bx_dbg_ptime_command();
          free((yyvsp[-1].sval));
      }
#line 2419 "bx_parser.cc"
    break;

  case 93: /* trace_command: BX_TOKEN_TRACE BX_TOKEN_TOGGLE_ON_OFF '\n'  */
#line 350 "bx_parser.y"
      {
          bx_dbg_trace_command((yyvsp[-1].bval));
          free((yyvsp[-2].sval));
      }
#line 2428 "bx_parser.cc"
    break;

  case 94: /* trace_reg_command: BX_TOKEN_TRACEREG BX_TOKEN_TOGGLE_ON_OFF '\n'  */
#line 358 "bx_parser.y"
      {
          bx_dbg_trace_reg_command((yyvsp[-1].bval));
          free((yyvsp[-2].sval));
      }
#line 2437 "bx_parser.cc"
    break;

  case 95: /* trace_mem_command: BX_TOKEN_TRACEMEM BX_TOKEN_TOGGLE_ON_OFF '\n'  */
#line 366 "bx_parser.y"
      {
          bx_dbg_trace_mem_command((yyvsp[-1].bval));
          free((yyvsp[-2].sval));
      }
#line 2446 "bx_parser.cc"
    break;

  case 96: /* print_stack_command: BX_TOKEN_PRINT_STACK '\n'  */
#line 374 "bx_parser.y"
      {
          bx_dbg_print_stack_command(16);
          free((yyvsp[-1].sval));
      }
#line 2455 "bx_parser.cc"
    break;

  case 97: /* print_stack_command: BX_TOKEN_PRINT_STACK BX_TOKEN_NUMERIC '\n'  */
#line 379 "bx_parser.y"
      {
          bx_dbg_print_stack_command((yyvsp[-1].uval));
          free((yyvsp[-2].sval));
      }
#line 2464 "bx_parser.cc"
    break;

  case 98: /* backtrace_command: BX_TOKEN_BT '\n'  */
#line 387 "bx_parser.y"
      {
        bx_dbg_bt_command(16);
        free((yyvsp[-1].sval));
      }
#line 2473 "bx_parser.cc"
    break;

  case 99: /* backtrace_command: BX_TOKEN_BT BX_TOKEN_NUMERIC '\n'  */
#line 392 "bx_parser.y"
      {
        bx_dbg_bt_command((yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 2482 "bx_parser.cc"
    break;

  case 100: /* watch_point_command: BX_TOKEN_WATCH BX_TOKEN_STOP '\n'  */
#line 400 "bx_parser.y"
      {
          bx_dbg_watchpoint_continue(0);
          free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2491 "bx_parser.cc"
    break;

  case 101: /* watch_point_command: BX_TOKEN_WATCH BX_TOKEN_CONTINUE '\n'  */
#line 405 "bx_parser.y"
      {
          bx_dbg_watchpoint_continue(1);
          free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2500 "bx_parser.cc"
    break;

  case 102: /* watch_point_command: BX_TOKEN_WATCH '\n'  */
#line 410 "bx_parser.y"
      {
          bx_dbg_print_watchpoints();
          free((yyvsp[-1].sval));
      }
#line 2509 "bx_parser.cc"
    break;

  case 103: /* watch_point_command: BX_TOKEN_WATCH BX_TOKEN_R expression '\n'  */
#line 415 "bx_parser.y"
      {
          bx_dbg_watch(0, (yyvsp[-1].uval), 1); /* BX_READ */
          free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2518 "bx_parser.cc"
    break;

  case 104: /* watch_point_command: BX_TOKEN_WATCH BX_TOKEN_READ expression '\n'  */
#line 420 "bx_parser.y"
      {
          bx_dbg_watch(0, (yyvsp[-1].uval), 1); /* BX_READ */
          free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2527 "bx_parser.cc"
    break;

  case 105: /* watch_point_command: BX_TOKEN_WATCH BX_TOKEN_WRITE expression '\n'  */
#line 425 "bx_parser.y"
      {
          bx_dbg_watch(1, (yyvsp[-1].uval), 1); /* BX_WRITE */
          free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2536 "bx_parser.cc"
    break;

  case 106: /* watch_point_command: BX_TOKEN_WATCH BX_TOKEN_R expression expression '\n'  */
#line 430 "bx_parser.y"
      {
          bx_dbg_watch(0, (yyvsp[-2].uval), (yyvsp[-1].uval)); /* BX_READ */
          free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 2545 "bx_parser.cc"
    break;

  case 107: /* watch_point_command: BX_TOKEN_WATCH BX_TOKEN_READ expression expression '\n'  */
#line 435 "bx_parser.y"
      {
          bx_dbg_watch(0, (yyvsp[-2].uval), (yyvsp[-1].uval)); /* BX_READ */
          free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 2554 "bx_parser.cc"
    break;

  case 108: /* watch_point_command: BX_TOKEN_WATCH BX_TOKEN_WRITE expression expression '\n'  */
#line 440 "bx_parser.y"
      {
          bx_dbg_watch(1, (yyvsp[-2].uval), (yyvsp[-1].uval)); /* BX_WRITE */
          free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 2563 "bx_parser.cc"
    break;

  case 109: /* watch_point_command: BX_TOKEN_UNWATCH '\n'  */
#line 445 "bx_parser.y"
      {
          bx_dbg_unwatch_all();
          free((yyvsp[-1].sval));
      }
#line 2572 "bx_parser.cc"
    break;

  case 110: /* watch_point_command: BX_TOKEN_UNWATCH expression '\n'  */
#line 450 "bx_parser.y"
      {
          bx_dbg_unwatch((yyvsp[-1].uval));
          free((yyvsp[-2].sval));
      }
#line 2581 "bx_parser.cc"
    break;

  case 111: /* vwatch_point_command: BX_TOKEN_VWATCH '\n'  */
#line 458 "bx_parser.y"
      {
          bx_dbg_print_vwatchpoints();
          free((yyvsp[-1].sval));
      }
#line 2590 "bx_parser.cc"
    break;

  case 112: /* vwatch_point_command: BX_TOKEN_VWATCH BX_TOKEN_R expression '\n'  */
#line 463 "bx_parser.y"
      {
          bx_dbg_vwatch(0, (yyvsp[-1].uval), 1); /* BX_READ */
          free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2599 "bx_parser.cc"
    break;

  case 113: /* vwatch_point_command: BX_TOKEN_VWATCH BX_TOKEN_READ expression '\n'  */
#line 468 "bx_parser.y"
      {
          bx_dbg_vwatch(0, (yyvsp[-1].uval), 1); /* BX_READ */
          free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2608 "bx_parser.cc"
    break;

  case 114: /* vwatch_point_command: BX_TOKEN_VWATCH BX_TOKEN_WRITE expression '\n'  */
#line 473 "bx_parser.y"
      {
          bx_dbg_vwatch(1, (yyvsp[-1].uval), 1); /* BX_WRITE */
          free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2617 "bx_parser.cc"
    break;

  case 115: /* vwatch_point_command: BX_TOKEN_VWATCH BX_TOKEN_R expression expression '\n'  */
#line 478 "bx_parser.y"
      {
          bx_dbg_vwatch(0, (yyvsp[-2].uval), (yyvsp[-1].uval)); /* BX_READ */
          free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 2626 "bx_parser.cc"
    break;

  case 116: /* vwatch_point_command: BX_TOKEN_VWATCH BX_TOKEN_READ expression expression '\n'  */
#line 483 "bx_parser.y"
      {
          bx_dbg_vwatch(0, (yyvsp[-2].uval), (yyvsp[-1].uval)); /* BX_READ */
          free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 2635 "bx_parser.cc"
    break;

  case 117: /* vwatch_point_command: BX_TOKEN_VWATCH BX_TOKEN_WRITE expression expression '\n'  */
#line 488 "bx_parser.y"
      {
          bx_dbg_vwatch(1, (yyvsp[-2].uval), (yyvsp[-1].uval)); /* BX_WRITE */
          free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 2644 "bx_parser.cc"
    break;

  case 118: /* vwatch_point_command: BX_TOKEN_VUNWATCH '\n'  */
#line 493 "bx_parser.y"
      {
          bx_dbg_vunwatch_all();
          free((yyvsp[-1].sval));
      }
#line 2653 "bx_parser.cc"
    break;

  case 119: /* vwatch_point_command: BX_TOKEN_VUNWATCH expression '\n'  */
#line 498 "bx_parser.y"
      {
          bx_dbg_vunwatch((yyvsp[-1].uval));
          free((yyvsp[-2].sval));
      }
#line 2662 "bx_parser.cc"
    break;

  case 120: /* symbol_command: BX_TOKEN_LOAD_SYMBOLS BX_TOKEN_STRING '\n'  */
#line 506 "bx_parser.y"
      {
        bx_dbg_symbol_command((yyvsp[-1].sval), 0, 0);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2671 "bx_parser.cc"
    break;

  case 121: /* symbol_command: BX_TOKEN_LOAD_SYMBOLS BX_TOKEN_STRING expression '\n'  */
#line 511 "bx_parser.y"
      {
        bx_dbg_symbol_command((yyvsp[-2].sval), 0, (yyvsp[-1].uval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2680 "bx_parser.cc"
    break;

  case 122: /* symbol_command: BX_TOKEN_LOAD_SYMBOLS BX_TOKEN_GLOBAL BX_TOKEN_STRING '\n'  */
#line 516 "bx_parser.y"
      {
        bx_dbg_symbol_command((yyvsp[-1].sval), 1, 0);
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2689 "bx_parser.cc"
    break;

  case 123: /* symbol_command: BX_TOKEN_LOAD_SYMBOLS BX_TOKEN_GLOBAL BX_TOKEN_STRING expression '\n'  */
#line 521 "bx_parser.y"
      {
        bx_dbg_symbol_command((yyvsp[-2].sval), 1, (yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2698 "bx_parser.cc"
    break;

  case 124: /* set_magic_break_points_command: BX_TOKEN_SET_MAGIC_BREAK_POINTS '\n'  */
#line 529 "bx_parser.y"
      {
        bx_dbg_set_magic_bp_mask(0);
        free((yyvsp[-1].sval));
      }
#line 2707 "bx_parser.cc"
    break;

  case 125: /* set_magic_break_points_command: BX_TOKEN_SET_MAGIC_BREAK_POINTS BX_TOKEN_STRING '\n'  */
#line 534 "bx_parser.y"
      {
        bx_dbg_set_magic_bp_mask(bx_dbg_get_magic_bp_mask_from_str((yyvsp[-1].sval)));
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2716 "bx_parser.cc"
    break;

  case 126: /* clr_magic_break_points_command: BX_TOKEN_CLEAR_MAGIC_BREAK_POINTS '\n'  */
#line 542 "bx_parser.y"
      {
        bx_dbg_set_magic_bp_mask(0);
        free((yyvsp[-1].sval));
      }
#line 2725 "bx_parser.cc"
    break;

  case 127: /* clr_magic_break_points_command: BX_TOKEN_CLEAR_MAGIC_BREAK_POINTS BX_TOKEN_STRING '\n'  */
#line 547 "bx_parser.y"
      {
        bx_dbg_clr_magic_bp_mask(bx_dbg_get_magic_bp_mask_from_str((yyvsp[-1].sval)));
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2734 "bx_parser.cc"
    break;

  case 128: /* where_command: BX_TOKEN_WHERE '\n'  */
#line 555 "bx_parser.y"
      {
        bx_dbg_where_command();
        free((yyvsp[-1].sval));
      }
#line 2743 "bx_parser.cc"
    break;

  case 129: /* print_string_command: BX_TOKEN_PRINT_STRING expression '\n'  */
#line 563 "bx_parser.y"
      {
        bx_dbg_print_string_command((yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 2752 "bx_parser.cc"
    break;

  case 130: /* continue_command: BX_TOKEN_CONTINUE '\n'  */
#line 571 "bx_parser.y"
      {
        bx_dbg_continue_command(1);
        free((yyvsp[-1].sval));
      }
#line 2761 "bx_parser.cc"
    break;

  case 131: /* continue_command: BX_TOKEN_CONTINUE BX_TOKEN_IF expression '\n'  */
#line 576 "bx_parser.y"
      {
        bx_dbg_continue_command((yyvsp[-1].uval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2770 "bx_parser.cc"
    break;

  case 132: /* stepN_command: BX_TOKEN_STEPN '\n'  */
#line 584 "bx_parser.y"
      {
        bx_dbg_stepN_command(dbg_cpu, 1);
        free((yyvsp[-1].sval));
      }
#line 2779 "bx_parser.cc"
    break;

  case 133: /* stepN_command: BX_TOKEN_STEPN BX_TOKEN_NUMERIC '\n'  */
#line 589 "bx_parser.y"
      {
        bx_dbg_stepN_command(dbg_cpu, (yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 2788 "bx_parser.cc"
    break;

  case 134: /* stepN_command: BX_TOKEN_STEPN BX_TOKEN_ALL BX_TOKEN_NUMERIC '\n'  */
#line 594 "bx_parser.y"
      {
        bx_dbg_stepN_command(-1, (yyvsp[-1].uval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2797 "bx_parser.cc"
    break;

  case 135: /* stepN_command: BX_TOKEN_STEPN BX_TOKEN_NUMERIC BX_TOKEN_NUMERIC '\n'  */
#line 599 "bx_parser.y"
      {
        bx_dbg_stepN_command((yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-3].sval));
      }
#line 2806 "bx_parser.cc"
    break;

  case 136: /* step_over_command: BX_TOKEN_STEP_OVER '\n'  */
#line 607 "bx_parser.y"
      {
        bx_dbg_step_over_command();
        free((yyvsp[-1].sval));
      }
#line 2815 "bx_parser.cc"
    break;

  case 137: /* run_to_laddr_command: BX_TOKEN_RUN_TO_LADDR expression '\n'  */
#line 615 "bx_parser.y"
      {
        bx_dbg_run_to_laddr((yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 2824 "bx_parser.cc"
    break;

  case 138: /* cpu_command: BX_TOKEN_CPU BX_TOKEN_NUMERIC '\n'  */
#line 623 "bx_parser.y"
      {
        bx_dbg_set_symbol_command("$cpu", (yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 2833 "bx_parser.cc"
    break;

  case 139: /* set_command: BX_TOKEN_SET BX_TOKEN_DISASM BX_TOKEN_TOGGLE_ON_OFF '\n'  */
#line 630 "bx_parser.y"
      {
        bx_dbg_set_auto_disassemble((yyvsp[-1].bval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 2842 "bx_parser.cc"
    break;

  case 140: /* set_command: BX_TOKEN_SET BX_TOKEN_SYMBOLNAME '=' expression '\n'  */
#line 635 "bx_parser.y"
      {
        bx_dbg_set_symbol_command((yyvsp[-3].sval), (yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 2851 "bx_parser.cc"
    break;

  case 141: /* set_command: BX_TOKEN_SET BX_TOKEN_8BL_REG '=' expression '\n'  */
#line 640 "bx_parser.y"
      {
        bx_dbg_set_reg8l_value((yyvsp[-3].uval), (yyvsp[-1].uval));
      }
#line 2859 "bx_parser.cc"
    break;

  case 142: /* set_command: BX_TOKEN_SET BX_TOKEN_8BH_REG '=' expression '\n'  */
#line 644 "bx_parser.y"
      {
        bx_dbg_set_reg8h_value((yyvsp[-3].uval), (yyvsp[-1].uval));
      }
#line 2867 "bx_parser.cc"
    break;

  case 143: /* set_command: BX_TOKEN_SET BX_TOKEN_16B_REG '=' expression '\n'  */
#line 648 "bx_parser.y"
      {
        bx_dbg_set_reg16_value((yyvsp[-3].uval), (yyvsp[-1].uval));
      }
#line 2875 "bx_parser.cc"
    break;

  case 144: /* set_command: BX_TOKEN_SET BX_TOKEN_32B_REG '=' expression '\n'  */
#line 652 "bx_parser.y"
      {
        bx_dbg_set_reg32_value((yyvsp[-3].uval), (yyvsp[-1].uval));
      }
#line 2883 "bx_parser.cc"
    break;

  case 145: /* set_command: BX_TOKEN_SET BX_TOKEN_64B_REG '=' expression '\n'  */
#line 656 "bx_parser.y"
      {
        bx_dbg_set_reg64_value((yyvsp[-3].uval), (yyvsp[-1].uval));
      }
#line 2891 "bx_parser.cc"
    break;

  case 146: /* set_command: BX_TOKEN_SET BX_TOKEN_REG_EIP '=' expression '\n'  */
#line 660 "bx_parser.y"
      {
        bx_dbg_set_rip_value((yyvsp[-1].uval));
      }
#line 2899 "bx_parser.cc"
    break;

  case 147: /* set_command: BX_TOKEN_SET BX_TOKEN_REG_RIP '=' expression '\n'  */
#line 664 "bx_parser.y"
      {
        bx_dbg_set_rip_value((yyvsp[-1].uval));
      }
#line 2907 "bx_parser.cc"
    break;

  case 148: /* set_command: BX_TOKEN_SET BX_TOKEN_SEGREG '=' expression '\n'  */
#line 668 "bx_parser.y"
      {
        bx_dbg_load_segreg((yyvsp[-3].uval), (yyvsp[-1].uval));
      }
#line 2915 "bx_parser.cc"
    break;

  case 149: /* breakpoint_command: BX_TOKEN_VBREAKPOINT '\n'  */
#line 675 "bx_parser.y"
      {
        bx_dbg_vbreakpoint_command(bkAtIP, 0, 0, NULL);
        free((yyvsp[-1].sval));
      }
#line 2924 "bx_parser.cc"
    break;

  case 150: /* breakpoint_command: BX_TOKEN_VBREAKPOINT vexpression ':' vexpression '\n'  */
#line 680 "bx_parser.y"
      {
        bx_dbg_vbreakpoint_command(bkRegular, (yyvsp[-3].uval), (yyvsp[-1].uval), NULL);
        free((yyvsp[-4].sval));
      }
#line 2933 "bx_parser.cc"
    break;

  case 151: /* breakpoint_command: BX_TOKEN_VBREAKPOINT vexpression ':' vexpression BX_TOKEN_IF BX_TOKEN_STRING '\n'  */
#line 685 "bx_parser.y"
      {
        bx_dbg_vbreakpoint_command(bkRegular, (yyvsp[-5].uval), (yyvsp[-3].uval), (yyvsp[-1].sval));
        free((yyvsp[-6].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2942 "bx_parser.cc"
    break;

  case 152: /* breakpoint_command: BX_TOKEN_LBREAKPOINT '\n'  */
#line 690 "bx_parser.y"
      {
        bx_dbg_lbreakpoint_command(bkAtIP, 0, NULL);
        free((yyvsp[-1].sval));
      }
#line 2951 "bx_parser.cc"
    break;

  case 153: /* breakpoint_command: BX_TOKEN_LBREAKPOINT expression '\n'  */
#line 695 "bx_parser.y"
      {
        bx_dbg_lbreakpoint_command(bkRegular, (yyvsp[-1].uval), NULL);
        free((yyvsp[-2].sval));
      }
#line 2960 "bx_parser.cc"
    break;

  case 154: /* breakpoint_command: BX_TOKEN_LBREAKPOINT expression BX_TOKEN_IF BX_TOKEN_STRING '\n'  */
#line 700 "bx_parser.y"
      {
        bx_dbg_lbreakpoint_command(bkRegular, (yyvsp[-3].uval), (yyvsp[-1].sval));
        free((yyvsp[-4].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2969 "bx_parser.cc"
    break;

  case 155: /* breakpoint_command: BX_TOKEN_LBREAKPOINT BX_TOKEN_STRING '\n'  */
#line 705 "bx_parser.y"
      {
        bx_dbg_lbreakpoint_symbol_command((yyvsp[-1].sval), NULL);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2978 "bx_parser.cc"
    break;

  case 156: /* breakpoint_command: BX_TOKEN_LBREAKPOINT BX_TOKEN_STRING BX_TOKEN_IF BX_TOKEN_STRING '\n'  */
#line 710 "bx_parser.y"
      {
        bx_dbg_lbreakpoint_symbol_command((yyvsp[-3].sval), (yyvsp[-1].sval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 2987 "bx_parser.cc"
    break;

  case 157: /* breakpoint_command: BX_TOKEN_PBREAKPOINT '\n'  */
#line 715 "bx_parser.y"
      {
        bx_dbg_pbreakpoint_command(bkAtIP, 0, NULL);
        free((yyvsp[-1].sval));
      }
#line 2996 "bx_parser.cc"
    break;

  case 158: /* breakpoint_command: BX_TOKEN_PBREAKPOINT expression '\n'  */
#line 720 "bx_parser.y"
      {
        bx_dbg_pbreakpoint_command(bkRegular, (yyvsp[-1].uval), NULL);
        free((yyvsp[-2].sval));
      }
#line 3005 "bx_parser.cc"
    break;

  case 159: /* breakpoint_command: BX_TOKEN_PBREAKPOINT expression BX_TOKEN_IF BX_TOKEN_STRING '\n'  */
#line 725 "bx_parser.y"
      {
        bx_dbg_pbreakpoint_command(bkRegular, (yyvsp[-3].uval), (yyvsp[-1].sval));
        free((yyvsp[-4].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3014 "bx_parser.cc"
    break;

  case 160: /* breakpoint_command: BX_TOKEN_PBREAKPOINT '*' expression '\n'  */
#line 730 "bx_parser.y"
      {
        bx_dbg_pbreakpoint_command(bkRegular, (yyvsp[-1].uval), NULL);
        free((yyvsp[-3].sval));
      }
#line 3023 "bx_parser.cc"
    break;

  case 161: /* breakpoint_command: BX_TOKEN_PBREAKPOINT '*' expression BX_TOKEN_IF BX_TOKEN_STRING '\n'  */
#line 735 "bx_parser.y"
      {
        bx_dbg_pbreakpoint_command(bkRegular, (yyvsp[-3].uval), (yyvsp[-1].sval));
        free((yyvsp[-5].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3032 "bx_parser.cc"
    break;

  case 162: /* blist_command: BX_TOKEN_LIST_BREAK '\n'  */
#line 743 "bx_parser.y"
      {
        bx_dbg_info_bpoints_command();
        free((yyvsp[-1].sval));
      }
#line 3041 "bx_parser.cc"
    break;

  case 163: /* slist_command: BX_TOKEN_LIST_SYMBOLS '\n'  */
#line 751 "bx_parser.y"
      {
        bx_dbg_info_symbols_command(0);
        free((yyvsp[-1].sval));
      }
#line 3050 "bx_parser.cc"
    break;

  case 164: /* slist_command: BX_TOKEN_LIST_SYMBOLS BX_TOKEN_STRING '\n'  */
#line 756 "bx_parser.y"
      {
        bx_dbg_info_symbols_command((yyvsp[-1].sval));
        free((yyvsp[-2].sval));free((yyvsp[-1].sval));
      }
#line 3059 "bx_parser.cc"
    break;

  case 165: /* info_command: BX_TOKEN_INFO BX_TOKEN_PIPELINE '\n'  */
#line 764 "bx_parser.y"
      {
        bx_dbg_info_pipeline_command();
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3068 "bx_parser.cc"
    break;

  case 166: /* info_command: BX_TOKEN_INFO BX_TOKEN_PBREAKPOINT '\n'  */
#line 769 "bx_parser.y"
      {
        bx_dbg_info_bpoints_command();
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3077 "bx_parser.cc"
    break;

  case 167: /* info_command: BX_TOKEN_INFO BX_TOKEN_CPU '\n'  */
#line 774 "bx_parser.y"
      {
        bx_dbg_info_registers_command(-1);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3086 "bx_parser.cc"
    break;

  case 168: /* info_command: BX_TOKEN_INFO BX_TOKEN_IDT optional_numeric optional_numeric '\n'  */
#line 779 "bx_parser.y"
      {
        bx_dbg_info_idt_command((yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3095 "bx_parser.cc"
    break;

  case 169: /* info_command: BX_TOKEN_INFO BX_TOKEN_IVT optional_numeric optional_numeric '\n'  */
#line 784 "bx_parser.y"
      {
        bx_dbg_info_ivt_command((yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3104 "bx_parser.cc"
    break;

  case 170: /* info_command: BX_TOKEN_INFO BX_TOKEN_GDT optional_numeric optional_numeric '\n'  */
#line 789 "bx_parser.y"
      {
        bx_dbg_info_gdt_command((yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3113 "bx_parser.cc"
    break;

  case 171: /* info_command: BX_TOKEN_INFO BX_TOKEN_LDT optional_numeric optional_numeric '\n'  */
#line 794 "bx_parser.y"
      {
        bx_dbg_info_ldt_command((yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3122 "bx_parser.cc"
    break;

  case 172: /* info_command: BX_TOKEN_INFO BX_TOKEN_TAB '\n'  */
#line 799 "bx_parser.y"
      {
        bx_dbg_dump_table();
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3131 "bx_parser.cc"
    break;

  case 173: /* info_command: BX_TOKEN_INFO BX_TOKEN_TLB '\n'  */
#line 804 "bx_parser.y"
      {
        bx_dbg_info_tlb_command();
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3140 "bx_parser.cc"
    break;

  case 174: /* info_command: BX_TOKEN_INFO BX_TOKEN_TSS '\n'  */
#line 809 "bx_parser.y"
      {
        bx_dbg_info_tss_command();
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3149 "bx_parser.cc"
    break;

  case 175: /* info_command: BX_TOKEN_INFO BX_TOKEN_FLAGS '\n'  */
#line 814 "bx_parser.y"
      {
        bx_dbg_info_flags();
        free((yyvsp[-2].sval));
      }
#line 3158 "bx_parser.cc"
    break;

  case 176: /* info_command: BX_TOKEN_INFO BX_TOKEN_LINUX '\n'  */
#line 819 "bx_parser.y"
      {
        bx_dbg_info_linux_command();
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3167 "bx_parser.cc"
    break;

  case 177: /* info_command: BX_TOKEN_INFO BX_TOKEN_SYMBOLS '\n'  */
#line 824 "bx_parser.y"
      {
        bx_dbg_info_symbols_command(0);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3176 "bx_parser.cc"
    break;

  case 178: /* info_command: BX_TOKEN_INFO BX_TOKEN_SYMBOLS BX_TOKEN_STRING '\n'  */
#line 829 "bx_parser.y"
      {
        bx_dbg_info_symbols_command((yyvsp[-1].sval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3185 "bx_parser.cc"
    break;

  case 179: /* info_command: BX_TOKEN_INFO BX_TOKEN_DEVICE '\n'  */
#line 834 "bx_parser.y"
      {
        bx_dbg_info_device("", "");
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3194 "bx_parser.cc"
    break;

  case 180: /* info_command: BX_TOKEN_INFO BX_TOKEN_DEVICE BX_TOKEN_GENERIC '\n'  */
#line 839 "bx_parser.y"
      {
        bx_dbg_info_device((yyvsp[-1].sval), "");
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 3203 "bx_parser.cc"
    break;

  case 181: /* info_command: BX_TOKEN_INFO BX_TOKEN_DEVICE BX_TOKEN_IRQ '\n'  */
#line 844 "bx_parser.y"
      {
        bx_dbg_info_device("irq", "");
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3212 "bx_parser.cc"
    break;

  case 182: /* info_command: BX_TOKEN_INFO BX_TOKEN_DEVICE BX_TOKEN_GENERIC BX_TOKEN_STRING '\n'  */
#line 849 "bx_parser.y"
      {
        bx_dbg_info_device((yyvsp[-2].sval), (yyvsp[-1].sval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3221 "bx_parser.cc"
    break;

  case 183: /* info_command: BX_TOKEN_INFO BX_TOKEN_DEVICE BX_TOKEN_STRING '\n'  */
#line 854 "bx_parser.y"
      {
        bx_dbg_info_device((yyvsp[-1].sval), "");
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 3230 "bx_parser.cc"
    break;

  case 184: /* info_command: BX_TOKEN_INFO BX_TOKEN_DEVICE BX_TOKEN_STRING BX_TOKEN_STRING '\n'  */
#line 859 "bx_parser.y"
      {
        bx_dbg_info_device((yyvsp[-2].sval), (yyvsp[-1].sval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3239 "bx_parser.cc"
    break;

  case 185: /* optional_numeric: %empty  */
#line 866 "bx_parser.y"
               { (yyval.uval) = EMPTY_ARG; }
#line 3245 "bx_parser.cc"
    break;

  case 187: /* regs_command: BX_TOKEN_REGISTERS '\n'  */
#line 871 "bx_parser.y"
      {
        bx_dbg_info_registers_command(BX_INFO_GENERAL_PURPOSE_REGS);
        free((yyvsp[-1].sval));
      }
#line 3254 "bx_parser.cc"
    break;

  case 188: /* fpu_regs_command: BX_TOKEN_FPU '\n'  */
#line 879 "bx_parser.y"
      {
        bx_dbg_info_registers_command(BX_INFO_FPU_REGS);
        free((yyvsp[-1].sval));
      }
#line 3263 "bx_parser.cc"
    break;

  case 189: /* mmx_regs_command: BX_TOKEN_MMX '\n'  */
#line 887 "bx_parser.y"
      {
        bx_dbg_info_registers_command(BX_INFO_MMX_REGS);
        free((yyvsp[-1].sval));
      }
#line 3272 "bx_parser.cc"
    break;

  case 190: /* xmm_regs_command: BX_TOKEN_XMM '\n'  */
#line 895 "bx_parser.y"
      {
        bx_dbg_info_registers_command(BX_INFO_SSE_REGS);
        free((yyvsp[-1].sval));
      }
#line 3281 "bx_parser.cc"
    break;

  case 191: /* ymm_regs_command: BX_TOKEN_YMM '\n'  */
#line 903 "bx_parser.y"
      {
        bx_dbg_info_registers_command(BX_INFO_YMM_REGS);
        free((yyvsp[-1].sval));
      }
#line 3290 "bx_parser.cc"
    break;

  case 192: /* zmm_regs_command: BX_TOKEN_ZMM '\n'  */
#line 911 "bx_parser.y"
      {
        bx_dbg_info_registers_command(BX_INFO_ZMM_REGS);
        free((yyvsp[-1].sval));
      }
#line 3299 "bx_parser.cc"
    break;

  case 193: /* amx_regs_command: BX_TOKEN_AMX '\n'  */
#line 919 "bx_parser.y"
      {
        bx_dbg_info_registers_command(BX_INFO_AMX_REGS);
        free((yyvsp[-1].sval));
      }
#line 3308 "bx_parser.cc"
    break;

  case 194: /* print_tile_command: BX_TOKEN_TILE BX_TOKEN_NUMERIC '\n'  */
#line 927 "bx_parser.y"
      {
        bx_dbg_print_amx_tile_command((yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 3317 "bx_parser.cc"
    break;

  case 195: /* segment_regs_command: BX_TOKEN_SEGMENT_REGS '\n'  */
#line 935 "bx_parser.y"
      {
        bx_dbg_info_segment_regs_command();
        free((yyvsp[-1].sval));
      }
#line 3326 "bx_parser.cc"
    break;

  case 196: /* control_regs_command: BX_TOKEN_CONTROL_REGS '\n'  */
#line 943 "bx_parser.y"
      {
        bx_dbg_info_control_regs_command();
        free((yyvsp[-1].sval));
      }
#line 3335 "bx_parser.cc"
    break;

  case 197: /* debug_regs_command: BX_TOKEN_DEBUG_REGS '\n'  */
#line 951 "bx_parser.y"
      {
        bx_dbg_info_debug_regs_command();
        free((yyvsp[-1].sval));
      }
#line 3344 "bx_parser.cc"
    break;

  case 198: /* delete_command: BX_TOKEN_DEL_BREAKPOINT BX_TOKEN_NUMERIC '\n'  */
#line 959 "bx_parser.y"
      {
        bx_dbg_del_breakpoint_command((yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 3353 "bx_parser.cc"
    break;

  case 199: /* bpe_command: BX_TOKEN_ENABLE_BREAKPOINT BX_TOKEN_NUMERIC '\n'  */
#line 967 "bx_parser.y"
      {
        bx_dbg_en_dis_breakpoint_command((yyvsp[-1].uval), 1);
        free((yyvsp[-2].sval));
      }
#line 3362 "bx_parser.cc"
    break;

  case 200: /* bpd_command: BX_TOKEN_DISABLE_BREAKPOINT BX_TOKEN_NUMERIC '\n'  */
#line 974 "bx_parser.y"
      {
        bx_dbg_en_dis_breakpoint_command((yyvsp[-1].uval), 0);
        free((yyvsp[-2].sval));
      }
#line 3371 "bx_parser.cc"
    break;

  case 201: /* quit_command: BX_TOKEN_QUIT '\n'  */
#line 982 "bx_parser.y"
      {
        bx_dbg_quit_command();
        free((yyvsp[-1].sval));
      }
#line 3380 "bx_parser.cc"
    break;

  case 202: /* examine_command: BX_TOKEN_EXAMINE BX_TOKEN_XFORMAT expression '\n'  */
#line 990 "bx_parser.y"
      {
        bx_dbg_examine_command((yyvsp[-3].sval), (yyvsp[-2].sval),1, (yyvsp[-1].uval), 1);
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 3389 "bx_parser.cc"
    break;

  case 203: /* examine_command: BX_TOKEN_EXAMINE BX_TOKEN_XFORMAT '\n'  */
#line 995 "bx_parser.y"
      {
        bx_dbg_examine_command((yyvsp[-2].sval), (yyvsp[-1].sval),1, 0, 0);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3398 "bx_parser.cc"
    break;

  case 204: /* examine_command: BX_TOKEN_EXAMINE expression '\n'  */
#line 1000 "bx_parser.y"
      {
        bx_dbg_examine_command((yyvsp[-2].sval), NULL,0, (yyvsp[-1].uval), 1);
        free((yyvsp[-2].sval));
      }
#line 3407 "bx_parser.cc"
    break;

  case 205: /* examine_command: BX_TOKEN_EXAMINE '\n'  */
#line 1005 "bx_parser.y"
      {
        bx_dbg_examine_command((yyvsp[-1].sval), NULL,0, 0, 0);
        free((yyvsp[-1].sval));
      }
#line 3416 "bx_parser.cc"
    break;

  case 206: /* restore_command: BX_TOKEN_RESTORE BX_TOKEN_STRING BX_TOKEN_STRING '\n'  */
#line 1013 "bx_parser.y"
      {
        bx_dbg_restore_command((yyvsp[-2].sval), (yyvsp[-1].sval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3425 "bx_parser.cc"
    break;

  case 207: /* snapshot_command: BX_TOKEN_SNAPSHOT BX_TOKEN_STRING BX_TOKEN_STRING '\n'  */
#line 1021 "bx_parser.y"
      {
        bx_dbg_snapshot_command((yyvsp[-2].sval), (yyvsp[-1].sval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3434 "bx_parser.cc"
    break;

  case 208: /* writemem_command: BX_TOKEN_WRITEMEM BX_TOKEN_STRING expression expression '\n'  */
#line 1029 "bx_parser.y"
      {
        bx_dbg_writemem_command((yyvsp[-3].sval), (yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3443 "bx_parser.cc"
    break;

  case 209: /* loadmem_command: BX_TOKEN_LOADMEM BX_TOKEN_STRING expression '\n'  */
#line 1037 "bx_parser.y"
      {
        bx_dbg_loadmem_command((yyvsp[-2].sval), (yyvsp[-1].uval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 3452 "bx_parser.cc"
    break;

  case 210: /* setpmem_command: BX_TOKEN_SETPMEM expression expression expression '\n'  */
#line 1045 "bx_parser.y"
      {
        bx_dbg_setpmem_command((yyvsp[-3].uval), (yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-4].sval));
      }
#line 3461 "bx_parser.cc"
    break;

  case 211: /* deref_command: BX_TOKEN_DEREF expression expression '\n'  */
#line 1053 "bx_parser.y"
      {
        bx_dbg_deref_command((yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-3].sval));
      }
#line 3470 "bx_parser.cc"
    break;

  case 212: /* query_command: BX_TOKEN_QUERY BX_TOKEN_PENDING '\n'  */
#line 1061 "bx_parser.y"
      {
        bx_dbg_query_command((yyvsp[-1].sval));
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3479 "bx_parser.cc"
    break;

  case 213: /* take_command: BX_TOKEN_TAKE BX_TOKEN_DMA '\n'  */
#line 1069 "bx_parser.y"
      {
        bx_dbg_take_command((yyvsp[-1].sval), 1);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3488 "bx_parser.cc"
    break;

  case 214: /* take_command: BX_TOKEN_TAKE BX_TOKEN_DMA BX_TOKEN_NUMERIC '\n'  */
#line 1074 "bx_parser.y"
      {
        bx_dbg_take_command((yyvsp[-2].sval), (yyvsp[-1].uval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 3497 "bx_parser.cc"
    break;

  case 215: /* take_command: BX_TOKEN_TAKE BX_TOKEN_IRQ '\n'  */
#line 1079 "bx_parser.y"
      {
        bx_dbg_take_command((yyvsp[-1].sval), 1);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3506 "bx_parser.cc"
    break;

  case 216: /* take_command: BX_TOKEN_TAKE BX_TOKEN_SMI '\n'  */
#line 1084 "bx_parser.y"
      {
        bx_dbg_take_command((yyvsp[-1].sval), 1);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3515 "bx_parser.cc"
    break;

  case 217: /* take_command: BX_TOKEN_TAKE BX_TOKEN_NMI '\n'  */
#line 1089 "bx_parser.y"
      {
        bx_dbg_take_command((yyvsp[-1].sval), 1);
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3524 "bx_parser.cc"
    break;

  case 218: /* disassemble_command: BX_TOKEN_DISASM '\n'  */
#line 1097 "bx_parser.y"
      {
        bx_dbg_disassemble_current(NULL);
        free((yyvsp[-1].sval));
      }
#line 3533 "bx_parser.cc"
    break;

  case 219: /* disassemble_command: BX_TOKEN_DISASM expression '\n'  */
#line 1102 "bx_parser.y"
      {
        bx_dbg_disassemble_command(NULL, (yyvsp[-1].uval), (yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 3542 "bx_parser.cc"
    break;

  case 220: /* disassemble_command: BX_TOKEN_DISASM expression expression '\n'  */
#line 1107 "bx_parser.y"
      {
        bx_dbg_disassemble_command(NULL, (yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-3].sval));
      }
#line 3551 "bx_parser.cc"
    break;

  case 221: /* disassemble_command: BX_TOKEN_DISASM BX_TOKEN_DISFORMAT '\n'  */
#line 1112 "bx_parser.y"
      {
        bx_dbg_disassemble_current((yyvsp[-1].sval));
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3560 "bx_parser.cc"
    break;

  case 222: /* disassemble_command: BX_TOKEN_DISASM BX_TOKEN_DISFORMAT expression '\n'  */
#line 1117 "bx_parser.y"
      {
        bx_dbg_disassemble_command((yyvsp[-2].sval), (yyvsp[-1].uval), (yyvsp[-1].uval));
        free((yyvsp[-3].sval)); free((yyvsp[-2].sval));
      }
#line 3569 "bx_parser.cc"
    break;

  case 223: /* disassemble_command: BX_TOKEN_DISASM BX_TOKEN_DISFORMAT expression expression '\n'  */
#line 1122 "bx_parser.y"
      {
        bx_dbg_disassemble_command((yyvsp[-3].sval), (yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3578 "bx_parser.cc"
    break;

  case 224: /* disassemble_command: BX_TOKEN_DISASM BX_TOKEN_SWITCH_MODE '\n'  */
#line 1127 "bx_parser.y"
      {
        bx_dbg_disassemble_switch_mode();
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3587 "bx_parser.cc"
    break;

  case 225: /* disassemble_command: BX_TOKEN_DISASM BX_TOKEN_SIZE '=' BX_TOKEN_NUMERIC '\n'  */
#line 1132 "bx_parser.y"
      {
        bx_dbg_set_disassemble_size((yyvsp[-1].uval));
        free((yyvsp[-4].sval)); free((yyvsp[-3].sval));
      }
#line 3596 "bx_parser.cc"
    break;

  case 226: /* instrument_command: BX_TOKEN_INSTRUMENT BX_TOKEN_STOP '\n'  */
#line 1140 "bx_parser.y"
      {
        bx_dbg_instrument_command((yyvsp[-1].sval));
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3605 "bx_parser.cc"
    break;

  case 227: /* instrument_command: BX_TOKEN_INSTRUMENT BX_TOKEN_STRING '\n'  */
#line 1146 "bx_parser.y"
      {
        bx_dbg_instrument_command((yyvsp[-1].sval));
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3614 "bx_parser.cc"
    break;

  case 228: /* instrument_command: BX_TOKEN_INSTRUMENT BX_TOKEN_GENERIC '\n'  */
#line 1151 "bx_parser.y"
      {
        bx_dbg_instrument_command((yyvsp[-1].sval));
        free((yyvsp[-2].sval)); free((yyvsp[-1].sval));
      }
#line 3623 "bx_parser.cc"
    break;

  case 229: /* doit_command: BX_TOKEN_DOIT expression '\n'  */
#line 1159 "bx_parser.y"
      {
        bx_dbg_doit_command((yyvsp[-1].uval));
        free((yyvsp[-2].sval));
      }
#line 3632 "bx_parser.cc"
    break;

  case 230: /* crc_command: BX_TOKEN_CRC expression expression '\n'  */
#line 1167 "bx_parser.y"
      {
        bx_dbg_crc_command((yyvsp[-2].uval), (yyvsp[-1].uval));
        free((yyvsp[-3].sval));
      }
#line 3641 "bx_parser.cc"
    break;

  case 231: /* help_command: BX_TOKEN_HELP BX_TOKEN_QUIT '\n'  */
#line 1175 "bx_parser.y"
       {
         dbg_printf("q|quit|exit - quit debugger and emulator execution\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3650 "bx_parser.cc"
    break;

  case 232: /* help_command: BX_TOKEN_HELP BX_TOKEN_CONTINUE '\n'  */
#line 1180 "bx_parser.y"
       {
         dbg_printf("c|cont|continue - continue executing\n");
         dbg_printf("c|cont|continue if \"expression\" - continue executing only if expression is true\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3660 "bx_parser.cc"
    break;

  case 233: /* help_command: BX_TOKEN_HELP BX_TOKEN_STEPN '\n'  */
#line 1186 "bx_parser.y"
       {
         dbg_printf("s|step [count] - execute #count instructions on current processor (default is one instruction)\n");
         dbg_printf("s|step [cpu] <count> - execute #count instructions on processor #cpu\n");
         dbg_printf("s|step all <count> - execute #count instructions on all the processors\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3671 "bx_parser.cc"
    break;

  case 234: /* help_command: BX_TOKEN_HELP BX_TOKEN_STEP_OVER '\n'  */
#line 1193 "bx_parser.y"
       {
         dbg_printf("n|next|p - execute instruction stepping over subroutines\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3680 "bx_parser.cc"
    break;

  case 235: /* help_command: BX_TOKEN_HELP BX_TOKEN_RUN_TO_LADDR '\n'  */
#line 1198 "bx_parser.y"
       {
         dbg_printf("rla <addr> - continue until reaching the linear address\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3689 "bx_parser.cc"
    break;

  case 236: /* help_command: BX_TOKEN_HELP BX_TOKEN_VBREAKPOINT '\n'  */
#line 1203 "bx_parser.y"
       {
         dbg_printf("vb|vbreak <seg:offset> - set a virtual address instruction breakpoint\n");
         dbg_printf("vb|vbreak <seg:offset> if \"expression\" - set a conditional virtual address instruction breakpoint\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3699 "bx_parser.cc"
    break;

  case 237: /* help_command: BX_TOKEN_HELP BX_TOKEN_LBREAKPOINT '\n'  */
#line 1209 "bx_parser.y"
       {
         dbg_printf("lb|lbreak <addr> - set a linear address instruction breakpoint\n");
         dbg_printf("lb|lbreak <addr> if \"expression\" - set a conditional linear address instruction breakpoint\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3709 "bx_parser.cc"
    break;

  case 238: /* help_command: BX_TOKEN_HELP BX_TOKEN_PBREAKPOINT '\n'  */
#line 1215 "bx_parser.y"
       {
         dbg_printf("b|pb|break|pbreak <addr> - set a physical address instruction breakpoint\n");
         dbg_printf("b|pb|break|pbreak <addr> if \"expression\" - set a conditional physical address instruction breakpoint\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3719 "bx_parser.cc"
    break;

  case 239: /* help_command: BX_TOKEN_HELP BX_TOKEN_DEL_BREAKPOINT '\n'  */
#line 1221 "bx_parser.y"
       {
         dbg_printf("d|del|delete <n> - delete a breakpoint\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3728 "bx_parser.cc"
    break;

  case 240: /* help_command: BX_TOKEN_HELP BX_TOKEN_ENABLE_BREAKPOINT '\n'  */
#line 1226 "bx_parser.y"
       {
         dbg_printf("bpe <n> - enable a breakpoint\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3737 "bx_parser.cc"
    break;

  case 241: /* help_command: BX_TOKEN_HELP BX_TOKEN_DISABLE_BREAKPOINT '\n'  */
#line 1231 "bx_parser.y"
       {
         dbg_printf("bpd <n> - disable a breakpoint\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3746 "bx_parser.cc"
    break;

  case 242: /* help_command: BX_TOKEN_HELP BX_TOKEN_LIST_BREAK '\n'  */
#line 1236 "bx_parser.y"
       {
         dbg_printf("blist - list all breakpoints (same as 'info break')\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3755 "bx_parser.cc"
    break;

  case 243: /* help_command: BX_TOKEN_HELP BX_TOKEN_MODEBP '\n'  */
#line 1241 "bx_parser.y"
       {
         dbg_printf("modebp - toggles mode switch breakpoint\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3764 "bx_parser.cc"
    break;

  case 244: /* help_command: BX_TOKEN_HELP BX_TOKEN_VMEXITBP '\n'  */
#line 1246 "bx_parser.y"
       {
         dbg_printf("vmexitbp - toggles VMEXIT switch breakpoint\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3773 "bx_parser.cc"
    break;

  case 245: /* help_command: BX_TOKEN_HELP BX_TOKEN_CRC '\n'  */
#line 1251 "bx_parser.y"
       {
         dbg_printf("crc <addr1> <addr2> - show CRC32 for physical memory range addr1..addr2\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3782 "bx_parser.cc"
    break;

  case 246: /* help_command: BX_TOKEN_HELP BX_TOKEN_TRACE '\n'  */
#line 1256 "bx_parser.y"
       {
         dbg_printf("trace on  - print disassembly for every executed instruction\n");
         dbg_printf("trace off - disable instruction tracing\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3792 "bx_parser.cc"
    break;

  case 247: /* help_command: BX_TOKEN_HELP BX_TOKEN_TRACEREG '\n'  */
#line 1262 "bx_parser.y"
       {
         dbg_printf("trace-reg on  - print all registers before every executed instruction\n");
         dbg_printf("trace-reg off - disable registers state tracing\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3802 "bx_parser.cc"
    break;

  case 248: /* help_command: BX_TOKEN_HELP BX_TOKEN_TRACEMEM '\n'  */
#line 1268 "bx_parser.y"
       {
         dbg_printf("trace-mem on  - print all memory accesses occurred during instruction execution\n");
         dbg_printf("trace-mem off - disable memory accesses tracing\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3812 "bx_parser.cc"
    break;

  case 249: /* help_command: BX_TOKEN_HELP BX_TOKEN_RESTORE '\n'  */
#line 1274 "bx_parser.y"
       {
         dbg_printf("restore <param_name> [path] - restore bochs root param from the file\n");
         dbg_printf("for example:\n");
         dbg_printf("restore \"cpu0\" - restore CPU #0 from file \"cpu0\" in current directory\n");
         dbg_printf("restore \"cpu0\" \"/save\" - restore CPU #0 from file \"cpu0\" located in directory \"/save\"\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3824 "bx_parser.cc"
    break;

  case 250: /* help_command: BX_TOKEN_HELP BX_TOKEN_SNAPSHOT '\n'  */
#line 1282 "bx_parser.y"
       {
         dbg_printf("snapshot \"save\"|\"load\" \"path\" - save/load the non-x86 object-graph snapshot\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3833 "bx_parser.cc"
    break;

  case 251: /* help_command: BX_TOKEN_HELP BX_TOKEN_PTIME '\n'  */
#line 1287 "bx_parser.y"
       {
         dbg_printf("ptime - print current time (number of ticks since start of simulation)\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3842 "bx_parser.cc"
    break;

  case 252: /* help_command: BX_TOKEN_HELP BX_TOKEN_TIMEBP '\n'  */
#line 1292 "bx_parser.y"
       {
         dbg_printf("sb <delta> - insert a time breakpoint delta instructions into the future\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3851 "bx_parser.cc"
    break;

  case 253: /* help_command: BX_TOKEN_HELP BX_TOKEN_TIMEBP_ABSOLUTE '\n'  */
#line 1297 "bx_parser.y"
       {
         dbg_printf("sba <time> - insert breakpoint at specific time\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3860 "bx_parser.cc"
    break;

  case 254: /* help_command: BX_TOKEN_HELP BX_TOKEN_PRINT_STACK '\n'  */
#line 1302 "bx_parser.y"
       {
         dbg_printf("print-stack [num_words] - print the num_words top 16 bit words on the stack\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3869 "bx_parser.cc"
    break;

  case 255: /* help_command: BX_TOKEN_HELP BX_TOKEN_BT '\n'  */
#line 1307 "bx_parser.y"
       {
         dbg_printf("bt [num_entries] - prints backtrace\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3878 "bx_parser.cc"
    break;

  case 256: /* help_command: BX_TOKEN_HELP BX_TOKEN_LOAD_SYMBOLS '\n'  */
#line 1312 "bx_parser.y"
       {
         dbg_printf("ldsym [global] <filename> [offset] - load symbols from file\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3887 "bx_parser.cc"
    break;

  case 257: /* help_command: BX_TOKEN_HELP BX_TOKEN_SET_MAGIC_BREAK_POINTS '\n'  */
#line 1317 "bx_parser.y"
       {
         dbg_printf("setmagicbps \"cx dx bx sp bp si di\" - set new magic breakpoints. You can specify multiple at once. Using the setmagicbps command without any arguments will disable all of them\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3896 "bx_parser.cc"
    break;

  case 258: /* help_command: BX_TOKEN_HELP BX_TOKEN_CLEAR_MAGIC_BREAK_POINTS '\n'  */
#line 1322 "bx_parser.y"
       {
         dbg_printf("clrmagicbps \"cx dx bx sp bp si di\" - clear magic breakpoints. You can specify multiple at once. Using the clrmagicbps command without any arguments will disable all of them\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3905 "bx_parser.cc"
    break;

  case 259: /* help_command: BX_TOKEN_HELP BX_TOKEN_LIST_SYMBOLS '\n'  */
#line 1327 "bx_parser.y"
       {
         dbg_printf("slist [string] - list symbols whose preffix is string (same as 'info symbols')\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3914 "bx_parser.cc"
    break;

  case 260: /* help_command: BX_TOKEN_HELP BX_TOKEN_REGISTERS '\n'  */
#line 1332 "bx_parser.y"
       {
         dbg_printf("r|reg|regs|registers - list of CPU registers and their contents (same as 'info registers')\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3923 "bx_parser.cc"
    break;

  case 261: /* help_command: BX_TOKEN_HELP BX_TOKEN_FPU '\n'  */
#line 1337 "bx_parser.y"
       {
         dbg_printf("fp|fpu - print FPU state\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3932 "bx_parser.cc"
    break;

  case 262: /* help_command: BX_TOKEN_HELP BX_TOKEN_MMX '\n'  */
#line 1342 "bx_parser.y"
       {
         dbg_printf("mmx - print MMX state\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3941 "bx_parser.cc"
    break;

  case 263: /* help_command: BX_TOKEN_HELP BX_TOKEN_XMM '\n'  */
#line 1347 "bx_parser.y"
       {
         dbg_printf("xmm|sse - print SSE state\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3950 "bx_parser.cc"
    break;

  case 264: /* help_command: BX_TOKEN_HELP BX_TOKEN_YMM '\n'  */
#line 1352 "bx_parser.y"
       {
         dbg_printf("ymm - print AVX state\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3959 "bx_parser.cc"
    break;

  case 265: /* help_command: BX_TOKEN_HELP BX_TOKEN_ZMM '\n'  */
#line 1357 "bx_parser.y"
       {
         dbg_printf("zmm - print AVX-512 state\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3968 "bx_parser.cc"
    break;

  case 266: /* help_command: BX_TOKEN_HELP BX_TOKEN_AMX '\n'  */
#line 1362 "bx_parser.y"
       {
         dbg_printf("amx - print AMX state\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3977 "bx_parser.cc"
    break;

  case 267: /* help_command: BX_TOKEN_HELP BX_TOKEN_SEGMENT_REGS '\n'  */
#line 1367 "bx_parser.y"
       {
         dbg_printf("sreg - show segment registers\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3986 "bx_parser.cc"
    break;

  case 268: /* help_command: BX_TOKEN_HELP BX_TOKEN_CONTROL_REGS '\n'  */
#line 1372 "bx_parser.y"
       {
         dbg_printf("creg - show control registers\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 3995 "bx_parser.cc"
    break;

  case 269: /* help_command: BX_TOKEN_HELP BX_TOKEN_DEBUG_REGS '\n'  */
#line 1377 "bx_parser.y"
       {
         dbg_printf("dreg - show debug registers\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4004 "bx_parser.cc"
    break;

  case 270: /* help_command: BX_TOKEN_HELP BX_TOKEN_WRITEMEM '\n'  */
#line 1382 "bx_parser.y"
       {
         dbg_printf("writemem <filename> <laddr> <len> - dump 'len' bytes of virtual memory starting from the linear address 'laddr' into the file\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4013 "bx_parser.cc"
    break;

  case 271: /* help_command: BX_TOKEN_HELP BX_TOKEN_LOADMEM '\n'  */
#line 1387 "bx_parser.y"
       {
         dbg_printf("loadmem <filename> <laddr> - load file bytes to virtual memory starting from the linear address 'laddr'\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4022 "bx_parser.cc"
    break;

  case 272: /* help_command: BX_TOKEN_HELP BX_TOKEN_SETPMEM '\n'  */
#line 1392 "bx_parser.y"
       {
         dbg_printf("setpmem <addr> <datasize> <val> - set physical memory location of size 'datasize' to value 'val'\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4031 "bx_parser.cc"
    break;

  case 273: /* help_command: BX_TOKEN_HELP BX_TOKEN_DEREF '\n'  */
#line 1397 "bx_parser.y"
       {
         dbg_printf("deref <addr> <deep> - pointer dereference. For example: get value of [[[rax]]] or ***rax: deref rax 3\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4040 "bx_parser.cc"
    break;

  case 274: /* help_command: BX_TOKEN_HELP BX_TOKEN_DISASM '\n'  */
#line 1402 "bx_parser.y"
       {
         dbg_printf("u|disasm [/count] <start> <end> - disassemble instructions for given linear address\n");
         dbg_printf("    Optional 'count' is the number of disassembled instructions\n");
         dbg_printf("u|disasm switch-mode - switch between Intel and AT&T disassembler syntax\n");
         dbg_printf("u|disasm hex on/off - control disasm offsets and displacements format\n");
         dbg_printf("u|disasm size = n - tell debugger what segment size [16|32|64] to use\n");
         dbg_printf("       when \"disassemble\" command is used.\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4054 "bx_parser.cc"
    break;

  case 275: /* help_command: BX_TOKEN_HELP BX_TOKEN_WATCH '\n'  */
#line 1412 "bx_parser.y"
       {
         dbg_printf("watch - print current watch point status\n");
         dbg_printf("watch stop - stop simulation when a watchpoint is encountred\n");
         dbg_printf("watch continue - do not stop the simulation when watch point is encountred\n");
         dbg_printf("watch r|read addr - insert a read watch point at physical address addr\n");
         dbg_printf("watch w|write addr - insert a write watch point at physical address addr\n");
         dbg_printf("watch r|read addr <len> - insert a read watch point at physical address addr with range <len>\n");
         dbg_printf("watch w|write addr <len> - insert a write watch point at physical address addr with range <len>\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4069 "bx_parser.cc"
    break;

  case 276: /* help_command: BX_TOKEN_HELP BX_TOKEN_UNWATCH '\n'  */
#line 1423 "bx_parser.y"
       {
         dbg_printf("unwatch      - remove all watch points\n");
         dbg_printf("unwatch addr - remove a watch point\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4079 "bx_parser.cc"
    break;

  case 277: /* help_command: BX_TOKEN_HELP BX_TOKEN_EXAMINE '\n'  */
#line 1429 "bx_parser.y"
       {
         dbg_printf("x  /nuf <addr> - examine memory at linear address\n");
         dbg_printf("xp /nuf <addr> - examine memory at physical address\n");
         dbg_printf("    nuf is a sequence of numbers (how much values to display)\n");
         dbg_printf("    and one or more of the [mxduotcsibhwg] format specificators:\n");
         dbg_printf("    x,d,u,o,t,c,s,i select the format of the output (they stand for\n");
         dbg_printf("        hex, decimal, unsigned, octal, binary, char, asciiz, instr)\n");
         dbg_printf("    b,h,w,g select the size of a data element (for byte, half-word,\n");
         dbg_printf("        word and giant word)\n");
         dbg_printf("    m selects an alternative output format (memory dump)\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4096 "bx_parser.cc"
    break;

  case 278: /* help_command: BX_TOKEN_HELP BX_TOKEN_INSTRUMENT '\n'  */
#line 1442 "bx_parser.y"
       {
         dbg_printf("instrument <command|\"string command\"> - calls BX_INSTR_DEBUG_CMD instrumentation callback with <command|\"string command\">\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4105 "bx_parser.cc"
    break;

  case 279: /* help_command: BX_TOKEN_HELP BX_TOKEN_SET '\n'  */
#line 1447 "bx_parser.y"
       {
         dbg_printf("set <regname> = <expr> - set register value to expression\n");
         dbg_printf("set eflags = <expr> - set eflags value to expression, not all flags can be modified\n");
         dbg_printf("set $cpu = <N> or just cpu <N> - move debugger control to cpu <N> in SMP simulation\n");
         dbg_printf("set $auto_disassemble = 1 -> cause debugger to disassemble current instruction\n");
         dbg_printf("       every time execution stops\n");
         dbg_printf("set u|disasm on  - same as 'set $auto_disassemble = 1'\n");
         dbg_printf("set u|disasm off - same as 'set $auto_disassemble = 0'\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4120 "bx_parser.cc"
    break;

  case 280: /* help_command: BX_TOKEN_HELP BX_TOKEN_PAGE '\n'  */
#line 1458 "bx_parser.y"
       {
         dbg_printf("page <laddr> - show linear to physical xlation for linear address laddr\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4129 "bx_parser.cc"
    break;

  case 281: /* help_command: BX_TOKEN_HELP BX_TOKEN_INFO '\n'  */
#line 1463 "bx_parser.y"
       {
         dbg_printf("info break - show information about current breakpoint status\n");
         dbg_printf("info cpu - show dump of all cpu registers\n");
         dbg_printf("info idt - show interrupt descriptor table\n");
         dbg_printf("info ivt - show interrupt vector table\n");
         dbg_printf("info gdt - show global descriptor table\n");
         dbg_printf("info tss - show current task state segment\n");
         dbg_printf("info tab - show page tables\n");
         dbg_printf("info eflags - show decoded EFLAGS register\n");
         dbg_printf("info symbols [string] - list symbols whose prefix is string\n");
         dbg_printf("info device - show list of devices supported by this command\n");
         dbg_printf("info device [string] - show state of device specified in string\n");
         dbg_printf("info device [string] [string] - show state of device with options\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4149 "bx_parser.cc"
    break;

  case 282: /* help_command: BX_TOKEN_HELP BX_TOKEN_SHOW '\n'  */
#line 1479 "bx_parser.y"
       {
         dbg_printf("show <command> - toggles show symbolic info (calls to begin with)\n");
         dbg_printf("show - shows current show mode\n");
         dbg_printf("show mode - show, when processor switch mode\n");
         dbg_printf("show int - show, when an interrupt happens\n");
         dbg_printf("show softint - show, when software interrupt happens\n");
         dbg_printf("show extint - show, when external interrupt happens\n");
         dbg_printf("show call - show, when call is happens\n");
         dbg_printf("show iret - show, when iret is happens\n");
         dbg_printf("show all - turns on all symbolic info\n");
         dbg_printf("show off - turns off symbolic info\n");
         dbg_printf("show dbg_all - turn on all bx_dbg flags\n");
         dbg_printf("show dbg_none - turn off all bx_dbg flags\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4169 "bx_parser.cc"
    break;

  case 283: /* help_command: BX_TOKEN_HELP BX_TOKEN_CALC '\n'  */
#line 1495 "bx_parser.y"
       {
         dbg_printf("calc|? <expr> - calculate a expression and display the result.\n");
         dbg_printf("    'expr' can reference any general-purpose, opmask and segment\n");
         dbg_printf("    registers, use any arithmetic and logic operations, and\n");
         dbg_printf("    also the special ':' operator which computes the linear\n");
         dbg_printf("    address of a segment:offset (in real and v86 mode) or of\n");
         dbg_printf("    a selector:offset (in protected mode) pair. Use $ operator\n");
         dbg_printf("    for dereference, for example get value of [[[rax]]] or\n");
         dbg_printf("    ***rax: rax$3\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4185 "bx_parser.cc"
    break;

  case 284: /* help_command: BX_TOKEN_HELP BX_TOKEN_ADDLYT '\n'  */
#line 1507 "bx_parser.y"
       {
         dbg_printf("addlyt <file> - cause debugger to execute a script file every time execution stops.\n");
         dbg_printf("    Example of use: 1. Create a script file (script.txt) with the following content:\n");
         dbg_printf("             regs\n");
         dbg_printf("             print-stack 7\n");
         dbg_printf("             u /10\n");
         dbg_printf("             <EMPTY NEW LINE>\n");
         dbg_printf("    2. Execute: addlyt \"script.txt\"\n");
         dbg_printf("    Then, when you execute a step/DebugBreak... you will see: registers, stack and disasm.\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4201 "bx_parser.cc"
    break;

  case 285: /* help_command: BX_TOKEN_HELP BX_TOKEN_REMLYT '\n'  */
#line 1519 "bx_parser.y"
       {
         dbg_printf("remlyt - stops debugger to execute the script file added previously with addlyt command.\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4210 "bx_parser.cc"
    break;

  case 286: /* help_command: BX_TOKEN_HELP BX_TOKEN_LYT '\n'  */
#line 1524 "bx_parser.y"
       {
         dbg_printf("lyt - cause debugger to execute script file added previously with addlyt command.\n");
         dbg_printf("    Use it as a refresh/context.\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4220 "bx_parser.cc"
    break;

  case 287: /* help_command: BX_TOKEN_HELP BX_TOKEN_PRINT_STRING '\n'  */
#line 1530 "bx_parser.y"
       {
         dbg_printf("print-string <addr> - prints a null-ended string from a linear address.\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4229 "bx_parser.cc"
    break;

  case 288: /* help_command: BX_TOKEN_HELP BX_TOKEN_SOURCE '\n'  */
#line 1535 "bx_parser.y"
       {
         dbg_printf("source <file> - cause debugger to execute a script file.\n");
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4238 "bx_parser.cc"
    break;

  case 289: /* help_command: BX_TOKEN_HELP BX_TOKEN_HELP '\n'  */
#line 1540 "bx_parser.y"
       {
         bx_dbg_print_help();
         free((yyvsp[-2].sval));free((yyvsp[-1].sval));
       }
#line 4247 "bx_parser.cc"
    break;

  case 290: /* help_command: BX_TOKEN_HELP '\n'  */
#line 1545 "bx_parser.y"
       {
         bx_dbg_print_help();
         free((yyvsp[-1].sval));
       }
#line 4256 "bx_parser.cc"
    break;

  case 291: /* calc_command: BX_TOKEN_CALC expression '\n'  */
#line 1553 "bx_parser.y"
   {
     eval_value = (yyvsp[-1].uval);
     bx_dbg_calc_command((yyvsp[-1].uval));
     free((yyvsp[-2].sval));
   }
#line 4266 "bx_parser.cc"
    break;

  case 292: /* addlyt_command: BX_TOKEN_ADDLYT BX_TOKEN_STRING '\n'  */
#line 1562 "bx_parser.y"
   {
     bx_dbg_addlyt((yyvsp[-1].sval));
     free((yyvsp[-2].sval));
     free((yyvsp[-1].sval));
   }
#line 4276 "bx_parser.cc"
    break;

  case 293: /* remlyt_command: BX_TOKEN_REMLYT '\n'  */
#line 1571 "bx_parser.y"
   {
     bx_dbg_remlyt();
     free((yyvsp[-1].sval));
   }
#line 4285 "bx_parser.cc"
    break;

  case 294: /* lyt_command: BX_TOKEN_LYT '\n'  */
#line 1579 "bx_parser.y"
   {
     bx_dbg_lyt();
     free((yyvsp[-1].sval));
   }
#line 4294 "bx_parser.cc"
    break;

  case 295: /* if_command: BX_TOKEN_IF expression '\n'  */
#line 1587 "bx_parser.y"
   {
     eval_value = (yyvsp[-1].uval) != 0;
     bx_dbg_calc_command((yyvsp[-1].uval));
     free((yyvsp[-2].sval));
   }
#line 4304 "bx_parser.cc"
    break;

  case 296: /* vexpression: BX_TOKEN_NUMERIC  */
#line 1596 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[0].uval); }
#line 4310 "bx_parser.cc"
    break;

  case 297: /* vexpression: BX_TOKEN_STRING  */
#line 1597 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_symbol_value((yyvsp[0].sval)); free((yyvsp[0].sval));}
#line 4316 "bx_parser.cc"
    break;

  case 298: /* vexpression: BX_TOKEN_SYMBOLNAME  */
#line 1598 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_symbol_or_reg_value((yyvsp[0].sval)); free((yyvsp[0].sval));}
#line 4322 "bx_parser.cc"
    break;

  case 299: /* vexpression: BX_TOKEN_8BL_REG  */
#line 1599 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg8l_value((yyvsp[0].uval)); }
#line 4328 "bx_parser.cc"
    break;

  case 300: /* vexpression: BX_TOKEN_8BH_REG  */
#line 1600 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg8h_value((yyvsp[0].uval)); }
#line 4334 "bx_parser.cc"
    break;

  case 301: /* vexpression: BX_TOKEN_16B_REG  */
#line 1601 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg16_value((yyvsp[0].uval)); }
#line 4340 "bx_parser.cc"
    break;

  case 302: /* vexpression: BX_TOKEN_32B_REG  */
#line 1602 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg32_value((yyvsp[0].uval)); }
#line 4346 "bx_parser.cc"
    break;

  case 303: /* vexpression: BX_TOKEN_64B_REG  */
#line 1603 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg64_value((yyvsp[0].uval)); }
#line 4352 "bx_parser.cc"
    break;

  case 304: /* vexpression: BX_TOKEN_OPMASK_REG  */
#line 1604 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_opmask_value((yyvsp[0].uval)); }
#line 4358 "bx_parser.cc"
    break;

  case 305: /* vexpression: BX_TOKEN_SEGREG  */
#line 1605 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_selector_value((yyvsp[0].uval)); }
#line 4364 "bx_parser.cc"
    break;

  case 306: /* vexpression: BX_TOKEN_REG_IP  */
#line 1606 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_ip (); }
#line 4370 "bx_parser.cc"
    break;

  case 307: /* vexpression: BX_TOKEN_REG_EIP  */
#line 1607 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_eip(); }
#line 4376 "bx_parser.cc"
    break;

  case 308: /* vexpression: BX_TOKEN_REG_RIP  */
#line 1608 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_rip(); }
#line 4382 "bx_parser.cc"
    break;

  case 309: /* vexpression: BX_TOKEN_REG_SSP  */
#line 1609 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_ssp(); }
#line 4388 "bx_parser.cc"
    break;

  case 310: /* vexpression: vexpression '+' vexpression  */
#line 1610 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) + (yyvsp[0].uval); }
#line 4394 "bx_parser.cc"
    break;

  case 311: /* vexpression: vexpression '-' vexpression  */
#line 1611 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) - (yyvsp[0].uval); }
#line 4400 "bx_parser.cc"
    break;

  case 312: /* vexpression: vexpression '*' vexpression  */
#line 1612 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) * (yyvsp[0].uval); }
#line 4406 "bx_parser.cc"
    break;

  case 313: /* vexpression: vexpression '/' vexpression  */
#line 1613 "bx_parser.y"
                                     { (yyval.uval) = ((yyvsp[0].uval) != 0) ? ((yyvsp[-2].uval) / (yyvsp[0].uval)) : 0; }
#line 4412 "bx_parser.cc"
    break;

  case 314: /* vexpression: vexpression BX_TOKEN_DEREF_CHR vexpression  */
#line 1614 "bx_parser.y"
                                                { (yyval.uval) = bx_dbg_deref((yyvsp[-2].uval), (yyvsp[0].uval), NULL, NULL); }
#line 4418 "bx_parser.cc"
    break;

  case 315: /* vexpression: vexpression BX_TOKEN_RSHIFT vexpression  */
#line 1615 "bx_parser.y"
                                             { (yyval.uval) = (yyvsp[-2].uval) >> (yyvsp[0].uval); }
#line 4424 "bx_parser.cc"
    break;

  case 316: /* vexpression: vexpression BX_TOKEN_LSHIFT vexpression  */
#line 1616 "bx_parser.y"
                                             { (yyval.uval) = (yyvsp[-2].uval) << (yyvsp[0].uval); }
#line 4430 "bx_parser.cc"
    break;

  case 317: /* vexpression: vexpression '|' vexpression  */
#line 1617 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) | (yyvsp[0].uval); }
#line 4436 "bx_parser.cc"
    break;

  case 318: /* vexpression: vexpression '^' vexpression  */
#line 1618 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) ^ (yyvsp[0].uval); }
#line 4442 "bx_parser.cc"
    break;

  case 319: /* vexpression: vexpression '&' vexpression  */
#line 1619 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) & (yyvsp[0].uval); }
#line 4448 "bx_parser.cc"
    break;

  case 320: /* vexpression: '!' vexpression  */
#line 1620 "bx_parser.y"
                                     { (yyval.uval) = !(yyvsp[0].uval); }
#line 4454 "bx_parser.cc"
    break;

  case 321: /* vexpression: '-' vexpression  */
#line 1621 "bx_parser.y"
                                     { (yyval.uval) = -(yyvsp[0].uval); }
#line 4460 "bx_parser.cc"
    break;

  case 322: /* vexpression: '(' vexpression ')'  */
#line 1622 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-1].uval); }
#line 4466 "bx_parser.cc"
    break;

  case 323: /* expression: BX_TOKEN_NUMERIC  */
#line 1628 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[0].uval); }
#line 4472 "bx_parser.cc"
    break;

  case 324: /* expression: BX_TOKEN_STRING  */
#line 1629 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_symbol_value((yyvsp[0].sval)); free((yyvsp[0].sval));}
#line 4478 "bx_parser.cc"
    break;

  case 325: /* expression: BX_TOKEN_SYMBOLNAME  */
#line 1630 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_symbol_or_reg_value((yyvsp[0].sval)); free((yyvsp[0].sval));}
#line 4484 "bx_parser.cc"
    break;

  case 326: /* expression: BX_TOKEN_8BL_REG  */
#line 1631 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg8l_value((yyvsp[0].uval)); }
#line 4490 "bx_parser.cc"
    break;

  case 327: /* expression: BX_TOKEN_8BH_REG  */
#line 1632 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg8h_value((yyvsp[0].uval)); }
#line 4496 "bx_parser.cc"
    break;

  case 328: /* expression: BX_TOKEN_16B_REG  */
#line 1633 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg16_value((yyvsp[0].uval)); }
#line 4502 "bx_parser.cc"
    break;

  case 329: /* expression: BX_TOKEN_32B_REG  */
#line 1634 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg32_value((yyvsp[0].uval)); }
#line 4508 "bx_parser.cc"
    break;

  case 330: /* expression: BX_TOKEN_64B_REG  */
#line 1635 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_reg64_value((yyvsp[0].uval)); }
#line 4514 "bx_parser.cc"
    break;

  case 331: /* expression: BX_TOKEN_OPMASK_REG  */
#line 1636 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_opmask_value((yyvsp[0].uval)); }
#line 4520 "bx_parser.cc"
    break;

  case 332: /* expression: BX_TOKEN_SEGREG  */
#line 1637 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_selector_value((yyvsp[0].uval)); }
#line 4526 "bx_parser.cc"
    break;

  case 333: /* expression: BX_TOKEN_REG_IP  */
#line 1638 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_ip (); }
#line 4532 "bx_parser.cc"
    break;

  case 334: /* expression: BX_TOKEN_REG_EIP  */
#line 1639 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_eip(); }
#line 4538 "bx_parser.cc"
    break;

  case 335: /* expression: BX_TOKEN_REG_RIP  */
#line 1640 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_rip(); }
#line 4544 "bx_parser.cc"
    break;

  case 336: /* expression: BX_TOKEN_REG_SSP  */
#line 1641 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_ssp(); }
#line 4550 "bx_parser.cc"
    break;

  case 337: /* expression: expression ':' expression  */
#line 1642 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_get_laddr ((yyvsp[-2].uval), (yyvsp[0].uval)); }
#line 4556 "bx_parser.cc"
    break;

  case 338: /* expression: expression '+' expression  */
#line 1643 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) + (yyvsp[0].uval); }
#line 4562 "bx_parser.cc"
    break;

  case 339: /* expression: expression '-' expression  */
#line 1644 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) - (yyvsp[0].uval); }
#line 4568 "bx_parser.cc"
    break;

  case 340: /* expression: expression '*' expression  */
#line 1645 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) * (yyvsp[0].uval); }
#line 4574 "bx_parser.cc"
    break;

  case 341: /* expression: expression '/' expression  */
#line 1646 "bx_parser.y"
                                     { (yyval.uval) = ((yyvsp[0].uval) != 0) ? (yyvsp[-2].uval) / (yyvsp[0].uval) : 0; }
#line 4580 "bx_parser.cc"
    break;

  case 342: /* expression: expression BX_TOKEN_DEREF_CHR expression  */
#line 1647 "bx_parser.y"
                                              { (yyval.uval) = bx_dbg_deref((yyvsp[-2].uval), (yyvsp[0].uval), NULL, NULL); }
#line 4586 "bx_parser.cc"
    break;

  case 343: /* expression: expression BX_TOKEN_RSHIFT expression  */
#line 1648 "bx_parser.y"
                                           { (yyval.uval) = (yyvsp[-2].uval) >> (yyvsp[0].uval); }
#line 4592 "bx_parser.cc"
    break;

  case 344: /* expression: expression BX_TOKEN_LSHIFT expression  */
#line 1649 "bx_parser.y"
                                           { (yyval.uval) = (yyvsp[-2].uval) << (yyvsp[0].uval); }
#line 4598 "bx_parser.cc"
    break;

  case 345: /* expression: expression '|' expression  */
#line 1650 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) | (yyvsp[0].uval); }
#line 4604 "bx_parser.cc"
    break;

  case 346: /* expression: expression '^' expression  */
#line 1651 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) ^ (yyvsp[0].uval); }
#line 4610 "bx_parser.cc"
    break;

  case 347: /* expression: expression '&' expression  */
#line 1652 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) & (yyvsp[0].uval); }
#line 4616 "bx_parser.cc"
    break;

  case 348: /* expression: expression '>' expression  */
#line 1653 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) > (yyvsp[0].uval); }
#line 4622 "bx_parser.cc"
    break;

  case 349: /* expression: expression '<' expression  */
#line 1654 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-2].uval) < (yyvsp[0].uval); }
#line 4628 "bx_parser.cc"
    break;

  case 350: /* expression: expression BX_TOKEN_EQ expression  */
#line 1655 "bx_parser.y"
                                       { (yyval.uval) = (yyvsp[-2].uval) == (yyvsp[0].uval); }
#line 4634 "bx_parser.cc"
    break;

  case 351: /* expression: expression BX_TOKEN_NE expression  */
#line 1656 "bx_parser.y"
                                       { (yyval.uval) = (yyvsp[-2].uval) != (yyvsp[0].uval); }
#line 4640 "bx_parser.cc"
    break;

  case 352: /* expression: expression BX_TOKEN_LE expression  */
#line 1657 "bx_parser.y"
                                       { (yyval.uval) = (yyvsp[-2].uval) <= (yyvsp[0].uval); }
#line 4646 "bx_parser.cc"
    break;

  case 353: /* expression: expression BX_TOKEN_GE expression  */
#line 1658 "bx_parser.y"
                                       { (yyval.uval) = (yyvsp[-2].uval) >= (yyvsp[0].uval); }
#line 4652 "bx_parser.cc"
    break;

  case 354: /* expression: '!' expression  */
#line 1659 "bx_parser.y"
                                     { (yyval.uval) = !(yyvsp[0].uval); }
#line 4658 "bx_parser.cc"
    break;

  case 355: /* expression: '-' expression  */
#line 1660 "bx_parser.y"
                                     { (yyval.uval) = -(yyvsp[0].uval); }
#line 4664 "bx_parser.cc"
    break;

  case 356: /* expression: '*' expression  */
#line 1661 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_lin_indirect((yyvsp[0].uval)); }
#line 4670 "bx_parser.cc"
    break;

  case 357: /* expression: '@' expression  */
#line 1662 "bx_parser.y"
                                     { (yyval.uval) = bx_dbg_phy_indirect((yyvsp[0].uval)); }
#line 4676 "bx_parser.cc"
    break;

  case 358: /* expression: '(' expression ')'  */
#line 1663 "bx_parser.y"
                                     { (yyval.uval) = (yyvsp[-1].uval); }
#line 4682 "bx_parser.cc"
    break;


#line 4686 "bx_parser.cc"

      default: break;
    }
  /* User semantic actions sometimes alter yychar, and that requires
     that yytoken be updated with the new translation.  We take the
     approach of translating immediately before every use of yytoken.
     One alternative is translating here after every semantic action,
     but that translation would be missed if the semantic action invokes
     YYABORT, YYACCEPT, or YYERROR immediately after altering yychar or
     if it invokes YYBACKUP.  In the case of YYABORT or YYACCEPT, an
     incorrect destructor might then be invoked immediately.  In the
     case of YYERROR or YYBACKUP, subsequent parser actions might lead
     to an incorrect destructor call or verbose syntax error message
     before the lookahead is translated.  */
  YY_SYMBOL_PRINT ("-> $$ =", YY_CAST (yysymbol_kind_t, yyr1[yyn]), &yyval, &yyloc);

  YYPOPSTACK (yylen);
  yylen = 0;

  *++yyvsp = yyval;

  /* Now 'shift' the result of the reduction.  Determine what state
     that goes to, based on the state we popped back to and the rule
     number reduced by.  */
  {
    const int yylhs = yyr1[yyn] - YYNTOKENS;
    const int yyi = yypgoto[yylhs] + *yyssp;
    yystate = (0 <= yyi && yyi <= YYLAST && yycheck[yyi] == *yyssp
               ? yytable[yyi]
               : yydefgoto[yylhs]);
  }

  goto yynewstate;


/*--------------------------------------.
| yyerrlab -- here on detecting error.  |
`--------------------------------------*/
yyerrlab:
  /* Make sure we have latest lookahead translation.  See comments at
     user semantic actions for why this is necessary.  */
  yytoken = yychar == YYEMPTY ? YYSYMBOL_YYEMPTY : YYTRANSLATE (yychar);
  /* If not already recovering from an error, report this error.  */
  if (!yyerrstatus)
    {
      ++yynerrs;
      yyerror (YY_("syntax error"));
    }

  if (yyerrstatus == 3)
    {
      /* If just tried and failed to reuse lookahead token after an
         error, discard it.  */

      if (yychar <= YYEOF)
        {
          /* Return failure if at end of input.  */
          if (yychar == YYEOF)
            YYABORT;
        }
      else
        {
          yydestruct ("Error: discarding",
                      yytoken, &yylval);
          yychar = YYEMPTY;
        }
    }

  /* Else will try to reuse lookahead token after shifting the error
     token.  */
  goto yyerrlab1;


/*---------------------------------------------------.
| yyerrorlab -- error raised explicitly by YYERROR.  |
`---------------------------------------------------*/
yyerrorlab:
  /* Pacify compilers when the user code never invokes YYERROR and the
     label yyerrorlab therefore never appears in user code.  */
  if (0)
    YYERROR;
  ++yynerrs;

  /* Do not reclaim the symbols of the rule whose action triggered
     this YYERROR.  */
  YYPOPSTACK (yylen);
  yylen = 0;
  YY_STACK_PRINT (yyss, yyssp);
  yystate = *yyssp;
  goto yyerrlab1;


/*-------------------------------------------------------------.
| yyerrlab1 -- common code for both syntax error and YYERROR.  |
`-------------------------------------------------------------*/
yyerrlab1:
  yyerrstatus = 3;      /* Each real token shifted decrements this.  */

  /* Pop stack until we find a state that shifts the error token.  */
  for (;;)
    {
      yyn = yypact[yystate];
      if (!yypact_value_is_default (yyn))
        {
          yyn += YYSYMBOL_YYerror;
          if (0 <= yyn && yyn <= YYLAST && yycheck[yyn] == YYSYMBOL_YYerror)
            {
              yyn = yytable[yyn];
              if (0 < yyn)
                break;
            }
        }

      /* Pop the current state because it cannot handle the error token.  */
      if (yyssp == yyss)
        YYABORT;


      yydestruct ("Error: popping",
                  YY_ACCESSING_SYMBOL (yystate), yyvsp);
      YYPOPSTACK (1);
      yystate = *yyssp;
      YY_STACK_PRINT (yyss, yyssp);
    }

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END


  /* Shift the error token.  */
  YY_SYMBOL_PRINT ("Shifting", YY_ACCESSING_SYMBOL (yyn), yyvsp, yylsp);

  yystate = yyn;
  goto yynewstate;


/*-------------------------------------.
| yyacceptlab -- YYACCEPT comes here.  |
`-------------------------------------*/
yyacceptlab:
  yyresult = 0;
  goto yyreturnlab;


/*-----------------------------------.
| yyabortlab -- YYABORT comes here.  |
`-----------------------------------*/
yyabortlab:
  yyresult = 1;
  goto yyreturnlab;


/*-----------------------------------------------------------.
| yyexhaustedlab -- YYNOMEM (memory exhaustion) comes here.  |
`-----------------------------------------------------------*/
yyexhaustedlab:
  yyerror (YY_("memory exhausted"));
  yyresult = 2;
  goto yyreturnlab;


/*----------------------------------------------------------.
| yyreturnlab -- parsing is finished, clean up and return.  |
`----------------------------------------------------------*/
yyreturnlab:
  if (yychar != YYEMPTY)
    {
      /* Make sure we have latest lookahead translation.  See comments at
         user semantic actions for why this is necessary.  */
      yytoken = YYTRANSLATE (yychar);
      yydestruct ("Cleanup: discarding lookahead",
                  yytoken, &yylval);
    }
  /* Do not reclaim the symbols of the rule whose action triggered
     this YYABORT or YYACCEPT.  */
  YYPOPSTACK (yylen);
  YY_STACK_PRINT (yyss, yyssp);
  while (yyssp != yyss)
    {
      yydestruct ("Cleanup: popping",
                  YY_ACCESSING_SYMBOL (+*yyssp), yyvsp);
      YYPOPSTACK (1);
    }
#ifndef yyoverflow
  if (yyss != yyssa)
    YYSTACK_FREE (yyss);
#endif

  return yyresult;
}

#line 1666 "bx_parser.y"


#endif  /* if BX_DEBUGGER */
/* The #endif is appended by the makefile after running yacc. */
