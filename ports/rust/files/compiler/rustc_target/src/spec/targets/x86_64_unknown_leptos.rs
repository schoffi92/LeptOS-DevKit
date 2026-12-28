use crate::spec::crt_objects::new;
use crate::spec::{
    Arch, Cc, LinkOutputKind, LinkSelfContainedDefault, LinkerFlavor, Lld, Os, RelroLevel,
    StackProbeType, Target, TargetMetadata, TargetOptions, cvs,
};

/// LeptOS: ELF programs for `/lib/ld.so`, with LeptOS's `libc.so.2` (newlib and
/// its own POSIX layer). The link line is the devkit's (`bin/leptos-cc`), with
/// this machine's `ld`; `crt1.o` and `libc.so` are in the target's
/// `self-contained` folder.
pub(crate) fn target() -> Target {
    let pre_link_args = TargetOptions::link_args(
        LinkerFlavor::Gnu(Cc::No, Lld::No),
        &[
            "-dynamic-linker",
            "/lib/ld.so",
            "-z",
            "max-page-size=0x1000",
            "-z",
            "separate-code",
            "--hash-style=sysv",
        ],
    );

    Target {
        // The code is Linux's: the same ABI, thread-locals and object format.
        llvm_target: "x86_64-unknown-linux-gnu".into(),
        metadata: TargetMetadata {
            description: Some("64-bit LeptOS".into()),
            tier: Some(3),
            host_tools: Some(false),
            std: Some(true),
        },
        pointer_width: 64,
        data_layout:
            "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128".into(),
        arch: Arch::X86_64,
        options: TargetOptions {
            os: Os::LeptOs,
            families: cvs!["unix"],
            cpu: "x86-64".into(),
            max_atomic_width: Some(64),
            stack_probes: StackProbeType::Inline,
            linker_flavor: LinkerFlavor::Gnu(Cc::No, Lld::No),
            linker: Some("ld".into()),
            pre_link_args,
            pre_link_objects_self_contained: new(&[
                (LinkOutputKind::DynamicNoPicExe, &["crt1.o"]),
            ]),
            link_self_contained: LinkSelfContainedDefault::True,
            dynamic_linking: true,
            // std goes into each program and each cdylib: LeptOS has no libstd.
            only_cdylib: true,
            // Programs are linked for a fixed address, as all of LeptOS's.
            position_independent_executables: false,
            has_rpath: true,
            has_thread_local: true,
            relro_level: RelroLevel::Full,
            plt_by_default: false,
            default_uwtable: true,
            ..Default::default()
        },
    }
}
