/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * atom.h - values that two threads share: C11's atomics, and the same for
 * TinyCC, LeptOS's own compiler, which has none.
 *
 * An atom_int, atom_uint or atom_float is read and written like any other.
 * No ++ or += : there is only what is below to change one that others change
 * as well.
 */
#ifndef SACL_ATOM_H
#define SACL_ATOM_H

#ifdef __TINYC__
/* TinyCC moves no reads or writes about, and an x86-64 processor keeps the
   order in which one thread writes. */
#ifndef __x86_64__
#error "atom.h: with TinyCC for x86-64 only"
#endif
typedef volatile int atom_int;
typedef volatile unsigned atom_uint;
typedef volatile float atom_float;

/* If it is *was, it becomes `to`: 1. If not, *was is what it is: 0. */
static inline int atom_change(atom_int *at, int *was, int to)
{
    int found = *was;
    __asm__ volatile("lock; cmpxchgl %2, %1" : "=a"(found), "+m"(*at) : "r"(to), "0"(found) : "memory", "cc");
    const int same = found == *was;
    *was = found;
    return same;
}

/* It becomes `to`; what it was. */
static inline int atom_swap(atom_int *at, int to)
{
    __asm__ volatile("xchgl %0, %1" : "=r"(to), "+m"(*at) : "0"(to) : "memory");
    return to;
}
#else
#include <stdatomic.h>
typedef atomic_int atom_int;
typedef atomic_uint atom_uint;
typedef _Atomic float atom_float;
static inline int atom_change(atom_int *at, int *was, int to) { return atomic_compare_exchange_strong(at, was, to); }
static inline int atom_swap(atom_int *at, int to) { return atomic_exchange(at, to); }
#endif

#endif
