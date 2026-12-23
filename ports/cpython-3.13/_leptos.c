/*
 * _leptos.c - LeptOS's builtin module for CPython 3.13 (Modules/Setup.local).
 *
 * Its job is posix_stack_size: LeptOS starts a program on a 16 KiB stack
 * unless the program defines this (docs/c-apps.md). CPython needs Linux's
 * 8 MiB (its C recursion limit is 10000). Threads get theirs from
 * THREAD_STACK_SIZE (config.site).
 */

#include "Python.h"
#include <stddef.h>

const size_t posix_stack_size = 8 * 1024 * 1024;

static struct PyModuleDef_Slot leptos_slots[] = {
    {Py_mod_multiple_interpreters, Py_MOD_PER_INTERPRETER_GIL_SUPPORTED},
    {Py_mod_gil, Py_MOD_GIL_NOT_USED},
    {0, NULL}
};

static struct PyModuleDef leptos_module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "_leptos",
    .m_doc = "LeptOS-only parts of CPython.",
    .m_size = 0,
    .m_slots = leptos_slots,
};

PyMODINIT_FUNC
PyInit__leptos(void)
{
    return PyModuleDef_Init(&leptos_module);
}
