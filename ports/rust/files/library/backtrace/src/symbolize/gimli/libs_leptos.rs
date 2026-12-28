// LeptOS has no dl_iterate_phdr. All Rust code is in the program itself (std
// is linked statically), or in the shared object this copy of std is in: its
// ELF header, which the linker names, tells where its segments are.

use super::mystd::env;
use super::mystd::ffi::OsString;
use super::{Library, LibrarySegment};
use alloc::vec::Vec;
use core::slice;

#[repr(C)]
struct Ehdr {
    e_ident: [u8; 16],
    e_type: u16,
    e_machine: u16,
    e_version: u32,
    e_entry: u64,
    e_phoff: u64,
    e_shoff: u64,
    e_flags: u32,
    e_ehsize: u16,
    e_phentsize: u16,
    e_phnum: u16,
}

#[repr(C)]
struct Phdr {
    p_type: u32,
    p_flags: u32,
    p_offset: u64,
    p_vaddr: u64,
    p_paddr: u64,
    p_filesz: u64,
    p_memsz: u64,
    p_align: u64,
}

const ET_EXEC: u16 = 2;
const PT_LOAD: u32 = 1;

unsafe extern "C" {
    static __ehdr_start: Ehdr;
}

pub(super) fn native_libraries() -> Vec<Library> {
    let mut libraries = Vec::new();
    unsafe {
        let ehdr = &raw const __ehdr_start;
        // A shared object's file has no name we could ask for.
        if (*ehdr).e_type != ET_EXEC {
            return libraries;
        }
        let headers = slice::from_raw_parts(
            ehdr.cast::<u8>().add((*ehdr).e_phoff as usize).cast::<Phdr>(),
            (*ehdr).e_phnum as usize,
        );
        libraries.push(Library {
            name: env::current_exe().map(OsString::from).unwrap_or_default(),
            segments: headers
                .iter()
                .filter(|p| p.p_type == PT_LOAD)
                .map(|p| LibrarySegment {
                    len: p.p_memsz as usize,
                    stated_virtual_memory_address: p.p_vaddr as usize,
                })
                .collect(),
            bias: 0,
        });
    }
    libraries
}
