//! What a Rust program does on LeptOS, checked. `checks` runs all of it,
//! `checks files net` only those parts. It exits with 1 if one went wrong.
//! On LeptOS itself: put it in /home and run it from a terminal.

mod layout;

use std::cell::RefCell;
use std::collections::HashMap;
use std::ffi::OsString;
use std::io::{self, BufRead, ErrorKind, Read, Seek, SeekFrom, Write};
use std::net::{Ipv4Addr, Shutdown, TcpListener, TcpStream, UdpSocket};
use std::os::unix::fs::{MetadataExt, OpenOptionsExt, PermissionsExt};
use std::os::unix::process::{CommandExt, ExitStatusExt};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::atomic::{AtomicUsize, Ordering::SeqCst};
use std::sync::{Arc, Barrier, Condvar, Mutex, Once, OnceLock, RwLock, mpsc};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
use std::{env, fs, panic, thread};

type Res = Result<(), Box<dyn std::error::Error>>;

/// A folder of this run's own, gone afterwards.
struct Tmp(PathBuf);
impl Tmp {
    fn new(name: &str) -> io::Result<Tmp> {
        let p = env::temp_dir().join(format!("rust-checks-{}-{name}", std::process::id()));
        fs::create_dir_all(&p)?;
        Ok(Tmp(p.canonicalize()?))
    }
}
impl Drop for Tmp {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

fn threads() -> Res {
    let sum = Arc::new(Mutex::new(0u64));
    let hs: Vec<_> = (0..16u64)
        .map(|i| {
            let sum = sum.clone();
            thread::spawn(move || {
                for _ in 0..1000 {
                    *sum.lock().unwrap() += i;
                }
                i * i
            })
        })
        .collect();
    let squares: u64 = hs.into_iter().map(|h| h.join().unwrap()).sum();
    assert_eq!((squares, *sum.lock().unwrap()), (1240, 120_000));

    // More than can live at once, one after another: none is lost.
    for i in 0..200 {
        assert_eq!(thread::spawn(move || i).join().unwrap(), i);
    }

    let pair = Arc::new((Mutex::new(false), Condvar::new()));
    let p2 = pair.clone();
    let t = thread::spawn(move || {
        thread::sleep(Duration::from_millis(30));
        *p2.0.lock().unwrap() = true;
        p2.1.notify_one();
    });
    let mut g = pair.0.lock().unwrap();
    while !*g {
        g = pair.1.wait(g).unwrap();
    }
    t.join().unwrap();
    // A wait that nobody ends takes its time, and no longer.
    let t0 = Instant::now();
    let (_g, r) = pair.1.wait_timeout_while(g, Duration::from_millis(60), |_| true).unwrap();
    assert!(r.timed_out());
    assert!((60..2000).contains(&t0.elapsed().as_millis()), "{:?}", t0.elapsed());

    let rw = RwLock::new(5);
    {
        let (a, b) = (rw.read().unwrap(), rw.read().unwrap());
        assert_eq!(*a + *b, 10);
        assert!(rw.try_write().is_err());
    }
    *rw.write().unwrap() += 1;
    assert_eq!(rw.into_inner().unwrap(), 6);

    let (tx, rx) = mpsc::sync_channel(2);
    thread::scope(|s| {
        for i in 0..4 {
            let tx = tx.clone();
            s.spawn(move || (0..50).for_each(|n| tx.send(i * 50 + n).unwrap()));
        }
        drop(tx);
        assert_eq!(rx.iter().sum::<i32>(), 199 * 100);
    });
    let (_tx, rx) = mpsc::channel::<()>();
    assert!(rx.recv_timeout(Duration::from_millis(20)).is_err());

    let b = Barrier::new(4);
    let leaders = AtomicUsize::new(0);
    thread::scope(|s| {
        for _ in 0..4 {
            s.spawn(|| b.wait().is_leader().then(|| leaders.fetch_add(1, SeqCst)));
        }
    });
    assert_eq!(leaders.load(SeqCst), 1);

    static ONCE: Once = Once::new();
    static CELL: OnceLock<String> = OnceLock::new();
    ONCE.call_once(|| ());
    assert!(ONCE.is_completed());
    assert_eq!(CELL.get_or_init(|| "x".into()), "x");

    let me = thread::current();
    let t = thread::spawn(move || me.unpark());
    thread::park();
    t.join().unwrap();
    let t0 = Instant::now();
    thread::park_timeout(Duration::from_millis(20));
    assert!(t0.elapsed() < Duration::from_secs(2));

    // Room on the stack: 400 KiB of the default's, 3 MiB when asked for.
    fn deep(n: usize) -> usize {
        let a = std::hint::black_box([n as u8; 1024]);
        if n == 0 { 0 } else { deep(n - 1) + a[1023] as usize * 0 + 1 }
    }
    assert_eq!(thread::spawn(|| deep(400)).join().unwrap(), 400);
    let b = thread::Builder::new().name("a-name-longer-than-a-kernel-keeps".into());
    let h = b.stack_size(3 << 20).spawn(|| {
        assert_eq!(thread::current().name(), Some("a-name-longer-than-a-kernel-keeps"));
        deep(2500)
    })?;
    assert_eq!(h.join().unwrap(), 2500);
    // The main thread has std's 1 MiB, not 16 KiB.
    assert_eq!(deep(700), 700);
    assert!(thread::available_parallelism()?.get() >= 1);
    Ok(())
}

fn tls() -> Res {
    static DROPS: AtomicUsize = AtomicUsize::new(0);
    struct D(usize);
    impl Drop for D {
        fn drop(&mut self) {
            DROPS.fetch_add(self.0, SeqCst);
        }
    }
    thread_local! {
        static N: RefCell<Vec<D>> = const { RefCell::new(Vec::new()) };
        static M: RefCell<HashMap<i32, D>> = RefCell::default();
    }
    for i in 1..=10 {
        thread::spawn(move || {
            N.with_borrow_mut(|v| v.push(D(i)));
            M.with_borrow_mut(|m| m.insert(1, D(100)));
            assert_eq!(N.with_borrow(|v| v.len()), 1);
        })
        .join()
        .unwrap();
    }
    assert_eq!(DROPS.load(SeqCst), 55 + 1000);
    Ok(())
}

#[inline(never)]
fn a_function_that_panics(n: i32) -> i32 {
    if std::hint::black_box(n) > 0 { panic!("number {n}") }
    n
}

fn panics() -> Res {
    let old = panic::take_hook();
    let trace = Arc::new(Mutex::new(String::new()));
    let t2 = trace.clone();
    panic::set_hook(Box::new(move |i| {
        let bt = std::backtrace::Backtrace::force_capture();
        *t2.lock().unwrap() = format!("{}\n{bt}", i.location().unwrap());
    }));
    static DROPS: AtomicUsize = AtomicUsize::new(0);
    struct D;
    impl Drop for D {
        fn drop(&mut self) {
            DROPS.fetch_add(1, SeqCst);
        }
    }
    let r = panic::catch_unwind(|| {
        let _d = D;
        a_function_that_panics(7)
    });
    let in_thread = thread::spawn(|| {
        let _d = D;
        let v: Vec<i32> = Vec::new();
        v[std::hint::black_box(3)]
    })
    .join();
    let m = Mutex::new(());
    let poisoned = thread::scope(|s| {
        let _ = s.spawn(|| { let _g = m.lock(); a_function_that_panics(1) }).join();
        m.is_poisoned()
    });
    let text = trace.lock().unwrap().clone();
    panic::set_hook(old);
    assert_eq!(r.unwrap_err().downcast_ref::<String>().unwrap(), "number 7");
    assert!(in_thread.unwrap_err().downcast_ref::<String>().unwrap().contains("out of bounds"));
    assert!(poisoned);
    assert_eq!(DROPS.load(SeqCst), 2);
    // Names and lines, from the program's own file.
    assert!(text.contains("a_function_that_panics"), "{text}");
    assert!(text.contains("main.rs:"), "{text}");
    Ok(())
}

fn files() -> Res {
    let t = Tmp::new("files")?;
    let f = t.0.join("a.txt");
    assert_eq!(fs::read(&f).unwrap_err().kind(), ErrorKind::NotFound);
    fs::write(&f, "one\ntwo\n")?;
    fs::OpenOptions::new().append(true).open(&f)?.write_all(b"three\n")?;
    let lines: Vec<_> = io::BufReader::new(fs::File::open(&f)?).lines().collect::<Result<_, _>>()?;
    assert_eq!(lines, ["one", "two", "three"]);
    let e = fs::OpenOptions::new().write(true).create_new(true).open(&f).unwrap_err();
    assert_eq!(e.kind(), ErrorKind::AlreadyExists);
    assert!(!e.to_string().is_empty());

    let mut h = fs::File::options().read(true).write(true).open(&f)?;
    assert_eq!(h.seek(SeekFrom::End(-6))?, 8);
    let mut s = String::new();
    h.read_to_string(&mut s)?;
    assert_eq!(s, "three\n");
    h.set_len(3)?;
    h.sync_all()?;
    h.sync_data()?;
    assert_eq!(h.metadata()?.len(), 3);
    {
        use std::os::unix::fs::FileExt;
        h.write_all_at(b"XY", 1)?;
        let mut b = [0; 2];
        h.read_exact_at(&mut b, 0)?;
        assert_eq!(&b, b"oX");
    }
    let mut h2 = h.try_clone()?;
    h2.rewind()?;
    assert_eq!(h.stream_position()?, 0);
    let when = UNIX_EPOCH + Duration::from_secs(1_000_000_000);
    h.set_modified(when)?;
    assert_eq!(fs::metadata(&f)?.modified()?, when);
    assert_eq!(fs::metadata(&f)?.mtime(), 1_000_000_000);

    fs::set_permissions(&f, PermissionsExt::from_mode(0o640))?;
    assert_eq!(fs::metadata(&f)?.permissions().mode() & 0o777, 0o640);
    let g = t.0.join("b.txt");
    assert_eq!(fs::copy(&f, &g)?, 3);
    assert_eq!(fs::metadata(&g)?.permissions().mode() & 0o777, 0o640);
    // Over a file with another mode as well: the copy has the original's.
    fs::set_permissions(&g, PermissionsExt::from_mode(0o600))?;
    fs::copy(&f, &g)?;
    assert_eq!(fs::metadata(&g)?.permissions().mode() & 0o777, 0o640);
    let x = t.0.join("mode");
    fs::OpenOptions::new().write(true).create(true).mode(0o600).open(&x)?;
    assert_eq!(fs::metadata(&x)?.permissions().mode() & 0o777, 0o600);
    fs::rename(&g, t.0.join("c.txt"))?;
    assert!(!g.try_exists()?);

    // Folders, and links in them, which remove_dir_all must not follow.
    let keep = t.0.join("keep");
    fs::create_dir(&keep)?;
    fs::write(keep.join("precious"), "x")?;
    let d = t.0.join("d/e/f");
    fs::create_dir_all(&d)?;
    fs::write(d.join("file"), "x")?;
    std::os::unix::fs::symlink(&keep, d.join("link"))?;
    assert_eq!(fs::read_link(d.join("link"))?, keep);
    assert!(fs::symlink_metadata(d.join("link"))?.file_type().is_symlink());
    let mut names: Vec<(OsString, &str)> = Vec::new();
    for e in fs::read_dir(&d)? {
        let e = e?;
        let ty = e.file_type()?;
        let what = if ty.is_symlink() { "link" } else if ty.is_dir() { "dir" } else { "file" };
        assert_eq!(e.metadata()?.file_type(), ty);
        names.push((e.file_name(), what));
    }
    names.sort();
    assert_eq!(names, [("file".into(), "file"), ("link".into(), "link")]);
    assert_eq!(fs::remove_dir(&d).unwrap_err().kind(), ErrorKind::DirectoryNotEmpty);
    fs::remove_dir_all(t.0.join("d"))?;
    assert!(keep.join("precious").exists() && !t.0.join("d").exists());
    assert_eq!(t.0.join("keep/../a.txt").canonicalize()?, f);

    // What LeptOS cannot do is an error, not a silent nothing.
    if env::consts::OS == "leptos" {
        let e = h.set_permissions(PermissionsExt::from_mode(0o600)).unwrap_err();
        assert_eq!(e.kind(), ErrorKind::Unsupported);
        assert_eq!(h.lock().unwrap_err().kind(), ErrorKind::Unsupported);
        let e = std::os::unix::fs::chown(&f, Some(65536), None).unwrap_err();
        assert_eq!(e.kind(), ErrorKind::InvalidInput);
    }
    let big: Vec<u8> = (0..300_000u32).map(|i| (i * 7) as u8).collect();
    fs::write(&f, &big)?;
    assert!(fs::read(&f)? == big);
    // More buffers than LeptOS's writev takes at once (64).
    let parts: Vec<_> = big.chunks(100).take(200).map(io::IoSlice::new).collect();
    let n = fs::File::create(&f)?.write_vectored(&parts)?;
    assert!(n > 0 && n <= 6400 && fs::read(&f)? == big[..n]);
    Ok(())
}

fn processes() -> Res {
    let exe = env::current_exe()?;
    let me = || {
        let mut c = Command::new(&exe);
        c.env_remove("RUST_BACKTRACE");
        c
    };
    let o = me().args(["--child", "echo", "a b", "", "é"]).env("K", "v").output()?;
    assert_eq!(String::from_utf8(o.stdout)?, "[\"a b\", \"\", \"é\"] v\n");
    assert_eq!(me().args(["--child", "exit", "7"]).status()?.code(), Some(7));

    // Both ways through: 200 KB is more than a pipe holds.
    let mut c = me().args(["--child", "cat"]).stdin(Stdio::piped()).stdout(Stdio::piped()).spawn()?;
    let data = vec![b'x'; 200_000];
    let mut stdin = c.stdin.take().unwrap();
    let d2 = data.clone();
    let w = thread::spawn(move || stdin.write_all(&d2));
    let o = c.wait_with_output()?;
    w.join().unwrap()?;
    assert!(o.status.success() && o.stdout == data);

    // Output on both pipes at once.
    let o = me().args(["--child", "both"]).output()?;
    assert_eq!((o.stdout.len(), o.stderr.len()), (100_000, 100_000));

    // posix_spawn has no way to change the folder: this goes by fork.
    let t = Tmp::new("cwd")?;
    let o = me().args(["--child", "cwd"]).current_dir(&t.0).output()?;
    assert_eq!(String::from_utf8(o.stdout)?.trim(), t.0.to_str().unwrap());
    let c = unsafe { me().args(["--child", "exit", "0"]).pre_exec(|| Err(io::Error::from_raw_os_error(libc::EPERM))).spawn() };
    assert_eq!(c.unwrap_err().raw_os_error(), Some(libc::EPERM));

    let e = Command::new("/no/such/program").spawn().unwrap_err();
    assert_eq!(e.kind(), ErrorKind::NotFound);
    let e = Command::new("no-such-program").current_dir("/").spawn().unwrap_err();
    assert_eq!(e.kind(), ErrorKind::NotFound);

    let mut c = me().args(["--child", "sleep"]).spawn()?;
    assert!(c.try_wait()?.is_none());
    c.kill()?;
    assert_eq!(c.wait()?.signal(), Some(libc::SIGKILL));
    let s = me().args(["--child", "abort"]).stderr(Stdio::null()).status()?;
    assert_eq!(s.signal(), Some(libc::SIGABRT));
    let o = me().args(["--child", "panic"]).output()?;
    assert_eq!(o.status.code(), Some(101));
    let err = String::from_utf8(o.stderr)?;
    assert!(err.contains("panicked at") && err.contains("number 3"), "{err}");

    // A program whose reader has gone gets an error, not a signal.
    let mut c = me().args(["--child", "epipe"]).stdout(Stdio::piped()).spawn()?;
    drop(c.stdout.take());
    assert_eq!(c.wait()?.code(), Some(32));
    // exec takes this process' place.
    let s = me().args(["--child", "exec", exe.to_str().unwrap()]).status()?;
    assert_eq!(s.code(), Some(9));
    Ok(())
}

fn child(args: &[String]) -> i32 {
    let mut out = io::stdout();
    match args[0].as_str() {
        "echo" => println!("{:?} {}", &args[1..], env::var("K").unwrap()),
        "exit" => return args[1].parse().unwrap(),
        "cat" => drop(io::copy(&mut io::stdin(), &mut out).unwrap()),
        "both" => {
            for _ in 0..1000 {
                out.write_all(&[b'o'; 100]).unwrap();
                io::stderr().write_all(&[b'e'; 100]).unwrap();
            }
        }
        "cwd" => println!("{}", env::current_dir().unwrap().display()),
        "sleep" => thread::sleep(Duration::from_secs(60)),
        "abort" => std::process::abort(),
        "panic" => drop(a_function_that_panics(3)),
        "epipe" => loop {
            if let Err(e) = out.write_all(&[b'\n'; 4096]) {
                return if e.kind() == ErrorKind::BrokenPipe { 32 } else { 1 };
            }
        },
        "exec" => {
            let e = Command::new(&args[1]).args(["--child", "exit", "9"]).exec();
            eprintln!("exec: {e}");
            return 1;
        }
        _ => return 2,
    }
    0
}

fn net() -> Res {
    let l = TcpListener::bind((Ipv4Addr::LOCALHOST, 0))?;
    let addr = l.local_addr()?;
    assert!(addr.ip().is_loopback() && addr.port() != 0);
    let server = thread::spawn(move || -> io::Result<usize> {
        let (mut s, peer) = l.accept()?;
        assert!(peer.ip().is_loopback());
        let mut b = Vec::new();
        s.read_to_end(&mut b)?;
        s.write_all(&b)?;
        Ok(b.len())
    });
    let mut c = TcpStream::connect(addr)?;
    c.set_nodelay(true)?;
    let data: Vec<u8> = (0..100_000u32).map(|i| i as u8).collect();
    c.write_all(&data)?;
    c.shutdown(Shutdown::Write)?;
    let mut back = Vec::new();
    c.read_to_end(&mut back)?;
    assert!(back == data);
    assert_eq!(server.join().unwrap()?, data.len());

    let l = TcpListener::bind("127.0.0.1:0")?;
    l.set_nonblocking(true)?;
    assert_eq!(l.accept().unwrap_err().kind(), ErrorKind::WouldBlock);
    let addr = l.local_addr()?;
    let mut c = TcpStream::connect_timeout(&addr, Duration::from_secs(5))?;
    c.set_read_timeout(Some(Duration::from_millis(50)))?;
    assert_eq!(c.read_timeout()?, Some(Duration::from_millis(50)));
    let e = c.read(&mut [0; 8]).unwrap_err().kind();
    assert!(matches!(e, ErrorKind::WouldBlock | ErrorKind::TimedOut), "{e:?}");
    drop((c, l));
    assert_eq!(TcpStream::connect(addr).unwrap_err().kind(), ErrorKind::ConnectionRefused);

    let (a, b) = (UdpSocket::bind("127.0.0.1:0")?, UdpSocket::bind("127.0.0.1:0")?);
    a.send_to(b"datagram", b.local_addr()?)?;
    let mut buf = [0; 32];
    let (n, from) = b.recv_from(&mut buf)?;
    assert_eq!((&buf[..n], from), (&b"datagram"[..], a.local_addr()?));
    Ok(())
}

fn time() -> Res {
    // Later than when this was written: the clock is the wall's.
    assert!(SystemTime::now().duration_since(UNIX_EPOCH)?.as_secs() > 1_790_000_000);
    let t = Instant::now();
    thread::sleep(Duration::from_millis(50));
    let e = t.elapsed();
    assert!(e >= Duration::from_millis(50) && e < Duration::from_secs(2), "{e:?}");
    Ok(())
}

fn environment() -> Res {
    unsafe { env::set_var("RUST_CHECK", "1") };
    assert_eq!(env::var("RUST_CHECK")?, "1");
    assert!(env::vars().any(|(k, _)| k == "RUST_CHECK"));
    unsafe { env::remove_var("RUST_CHECK") };
    assert!(env::var_os("RUST_CHECK").is_none());
    assert_eq!((env::consts::OS, env::consts::FAMILY), ("leptos", "unix"));
    assert!(env::current_exe()?.is_absolute());
    let t = Tmp::new("env")?;
    let old = env::current_dir()?;
    env::set_current_dir(&t.0)?;
    assert_eq!(env::current_dir()?, t.0);
    assert!(Path::new(".").canonicalize()? == t.0);
    env::set_current_dir(old)?;
    // Every error number has its kind and its text.
    for (n, k) in [
        (libc::ENOENT, ErrorKind::NotFound),
        (libc::EACCES, ErrorKind::PermissionDenied),
        (libc::EAGAIN, ErrorKind::WouldBlock),
        (libc::ETIMEDOUT, ErrorKind::TimedOut),
        (libc::ECONNREFUSED, ErrorKind::ConnectionRefused),
        (libc::EADDRINUSE, ErrorKind::AddrInUse),
        (libc::ENOTEMPTY, ErrorKind::DirectoryNotEmpty),
    ] {
        assert_eq!(io::Error::from_raw_os_error(n).kind(), k);
        assert!(io::Error::from_raw_os_error(n).to_string().len() > 15);
    }
    Ok(())
}

fn memory() -> Res {
    #[repr(align(4096))]
    struct Page([u8; 4096]);
    let v: Vec<Box<Page>> = (0..20).map(|i| Box::new(Page([i; 4096]))).collect();
    for (i, p) in v.iter().enumerate() {
        assert_eq!(&raw const **p as usize % 4096, 0);
        assert!(p.0.iter().all(|&b| b == i as u8));
    }
    let mut v = Vec::new();
    for i in 0..1_000_000u32 {
        v.push(i);
    }
    assert_eq!(v.iter().map(|&x| x as u64).sum::<u64>(), 499_999_500_000);
    assert!(vec![0u8; 1 << 20].iter().all(|&b| b == 0));
    // Two maps have different keys, from the system's random numbers.
    use std::hash::{BuildHasher, RandomState};
    let k = thread::spawn(|| RandomState::new().hash_one(1)).join().unwrap();
    assert_ne!(k, RandomState::new().hash_one(1));
    assert_eq!((2f64.sqrt().sin() * 1e6).round(), 987_766.0);
    assert_eq!(format!("{:.3} {:e}", 1f64 / 3.0, 1234.5f32), "0.333 1.2345e3");
    Ok(())
}

/// `checks shared FILE`: a cdylib (test/cmod), loaded by dlopen.
fn shared(file: &str) -> Res {
    use std::ffi::{CStr, CString, c_int, c_void};
    let name = CString::new(file)?;
    let h = unsafe { libc::dlopen(name.as_ptr(), libc::RTLD_NOW) };
    if h.is_null() {
        return Err(unsafe { CStr::from_ptr(libc::dlerror()) }.to_str()?.into());
    }
    let sym = |n: &CStr| -> *mut c_void {
        let p = unsafe { libc::dlsym(h, n.as_ptr()) };
        assert!(!p.is_null(), "{n:?}");
        p
    };
    unsafe {
        let add: extern "C" fn(c_int, c_int) -> c_int = std::mem::transmute(sym(c"cmod_add"));
        let calls: extern "C" fn() -> c_int = std::mem::transmute(sym(c"cmod_calls"));
        let index: extern "C" fn(usize) -> c_int = std::mem::transmute(sym(c"cmod_index"));
        let thread: extern "C" fn() -> c_int = std::mem::transmute(sym(c"cmod_thread"));
        assert_eq!((add(2, 3), add(4, 5), calls()), (5, 9, 2));
        assert_eq!((index(1), index(9), index(2)), (20, -1, 30));
        // A thread has thread-locals of its own.
        assert_eq!((thread(), calls()), (301, 2));
    }
    Ok(())
}

const PARTS: &[(&str, fn() -> Res)] = &[
    ("memory", memory),
    ("threads", threads),
    ("tls", tls),
    ("panics", panics),
    ("files", files),
    ("processes", processes),
    ("net", net),
    ("time", time),
    ("environment", environment),
];

fn main() {
    let args: Vec<String> = env::args().skip(1).collect();
    if args.first().is_some_and(|a| a == "--child") {
        std::process::exit(child(&args[1..]));
    }
    if let [what, file] = &args[..]
        && what == "shared"
    {
        shared(file).unwrap();
        println!("ok     shared");
        return;
    }
    let mut bad = 0;
    for (name, f) in PARTS {
        if !args.is_empty() && !args.iter().any(|a| a == name) {
            continue;
        }
        let t = Instant::now();
        let r = panic::catch_unwind(f);
        let ok = matches!(r, Ok(Ok(())));
        if let Ok(Err(e)) = &r {
            eprintln!("{name}: {e}");
        }
        println!("{} {name} ({} ms)", if ok { "ok    " } else { "FAILED" }, t.elapsed().as_millis());
        bad += !ok as i32;
    }
    std::process::exit((bad != 0) as i32);
}
