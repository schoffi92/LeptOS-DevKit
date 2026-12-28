//! A shared object in Rust, as a Lua C module is one: `checks shared FILE`
//! loads it. It has a std of its own, with its own thread-locals and unwinder.

use std::cell::Cell;

thread_local!(static CALLS: Cell<i32> = const { Cell::new(0) });

#[unsafe(no_mangle)]
pub extern "C" fn cmod_add(a: i32, b: i32) -> i32 {
    CALLS.set(CALLS.get() + 1);
    a + b
}

#[unsafe(no_mangle)]
pub extern "C" fn cmod_calls() -> i32 {
    CALLS.get()
}

/// -1: it panicked, and that was caught here.
#[unsafe(no_mangle)]
pub extern "C" fn cmod_index(i: usize) -> i32 {
    std::panic::set_hook(Box::new(|_| ()));
    std::panic::catch_unwind(|| vec![10, 20, 30][i]).unwrap_or(-1)
}

#[unsafe(no_mangle)]
pub extern "C" fn cmod_thread() -> i32 {
    std::thread::spawn(|| cmod_add(1, 2) * 100 + cmod_calls()).join().unwrap_or(-1)
}
