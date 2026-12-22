/*
 ============================================================================
 Name        : asm.h
 Author      : hev <git@hev.cc>
 Copyright   : Copyright (c) 2021 - 2026 hev
 Description :
 ============================================================================
 */

#if defined(__APPLE__) || defined(__MACH__)

#ifdef __arm__
# define NESTED(symbol) \
    .globl _##symbol; \
    .p2align 2; \
_##symbol:
#else
# define NESTED(symbol) \
    .globl _##symbol%% \
    .p2align 2%% \
_##symbol:
#endif

# define END(symbol)

#elif defined(_WIN32)

# define NESTED(symbol)          .globl symbol;          .p2align 2;      symbol:

# define END(symbol)

#else

# define NESTED(symbol) \
    .globl symbol; \
    .type symbol, %function; \
symbol:

# define END(symbol) \
    .size symbol, . - symbol;

#endif
