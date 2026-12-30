#pragma once
/*
 * shared.h - numbers one thread writes and another reads: who LOADs a value
 * sees all that was written before it was STOREd.
 */
#ifdef __TINYC__
/* TinyCC, the compiler on LeptOS, lacks these functions of GCC's. It keeps
   the order of the program, and so does an x86-64 processor for loads among
   themselves and stores among themselves: volatile is enough. */
#define LOAD(x)     (*(volatile __typeof__(x) *)&(x))
#define STORE(x, v) ((void)(*(volatile __typeof__(x) *)&(x) = (v)))
#else
#define LOAD(x)     __atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define STORE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELEASE)
#endif
