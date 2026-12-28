//! Independent, effect-free wire fixture. Compile directly with rustc, without UE or Cargo.
use std::io::{self, ErrorKind, Read, Write};
#[cfg(target_os = "linux")]
use std::time::Duration;

#[cfg(target_os = "linux")]
fn endpoint(token: usize) -> io::Result<std::os::unix::net::UnixStream> {
    use std::os::fd::FromRawFd;
    use std::os::unix::net::UnixStream;
    unsafe extern "C" {
        fn fcntl(fd: i32, cmd: i32, ...) -> i32;
    }
    // Linux x86-64 direct-child bootstrap: F_SETFD, FD_CLOEXEC.
    if token != 3 || unsafe { fcntl(3, 2, 1i32) } != 0 {
        return Err(ErrorKind::InvalidInput.into());
    }
    // SAFETY: the approved parent transfers sole ownership of descriptor 3.
    let stream = unsafe { UnixStream::from_raw_fd(3) };
    stream.set_nonblocking(false)?;
    stream.set_read_timeout(Some(Duration::from_secs(15)))?;
    stream.set_write_timeout(Some(Duration::from_secs(15)))?;
    Ok(stream)
}

#[cfg(windows)]
mod windows {
    use super::*;
    use std::os::windows::io::{AsRawHandle, FromRawHandle, OwnedHandle, RawHandle};
    use std::ptr::null_mut;

    #[repr(C)]
    #[derive(Default)]
    struct Overlapped {
        internal: usize,
        high: usize,
        offset: u64,
        event: RawHandle,
    }
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn GetFileType(h: RawHandle) -> u32;
        fn SetHandleInformation(h: RawHandle, mask: u32, flags: u32) -> i32;
        fn CreateEventW(sa: RawHandle, manual: i32, initial: i32, name: *const u16) -> RawHandle;
        fn ReadFile(h: RawHandle, buf: *mut u8, len: u32, n: *mut u32, op: *mut Overlapped) -> i32;
        fn WriteFile(
            h: RawHandle,
            buf: *const u8,
            len: u32,
            n: *mut u32,
            op: *mut Overlapped,
        ) -> i32;
        fn GetOverlappedResult(h: RawHandle, op: *mut Overlapped, n: *mut u32, wait: i32) -> i32;
        fn WaitForSingleObject(h: RawHandle, ms: u32) -> u32;
        fn CancelIoEx(h: RawHandle, op: *mut Overlapped) -> i32;
    }

    pub struct Pipe {
        handle: OwnedHandle,
        event: OwnedHandle,
    }
    pub fn endpoint(token: usize) -> io::Result<Pipe> {
        let raw = token as RawHandle;
        // SAFETY: the host passes an inheritable overlapped pipe. Check its
        // kind before adopting it, then prevent further inheritance.
        unsafe {
            if GetFileType(raw) != 3 {
                return Err(ErrorKind::InvalidInput.into());
            }
            let handle = OwnedHandle::from_raw_handle(raw);
            if SetHandleInformation(raw, 1, 0) == 0 {
                return Err(io::Error::last_os_error());
            }
            let event = CreateEventW(null_mut(), 1, 0, std::ptr::null());
            if event.is_null() {
                return Err(io::Error::last_os_error());
            }
            Ok(Pipe {
                handle,
                event: OwnedHandle::from_raw_handle(event),
            })
        }
    }
    impl Pipe {
        fn transfer(
            &mut self,
            start: impl FnOnce(RawHandle, *mut u32, *mut Overlapped) -> i32,
        ) -> io::Result<usize> {
            let h = self.handle.as_raw_handle();
            let mut op = Overlapped {
                event: self.event.as_raw_handle(),
                ..Default::default()
            };
            let mut done = 0;
            // Each call has exclusive pipe access. The system resets the event
            // when starting overlapped I/O. Drain even after cancellation, so
            // neither op nor the borrowed buffer can expire before completion.
            if start(h, &mut done, &mut op) == 0 {
                let error = io::Error::last_os_error();
                if error.raw_os_error() != Some(997) {
                    return Err(error);
                }
                unsafe {
                    if WaitForSingleObject(op.event, 15000) != 0 {
                        CancelIoEx(h, &mut op);
                        GetOverlappedResult(h, &mut op, &mut done, 1);
                        return Err(ErrorKind::TimedOut.into());
                    }
                    if GetOverlappedResult(h, &mut op, &mut done, 1) == 0 {
                        return Err(io::Error::last_os_error());
                    }
                }
            }
            Ok(done as usize)
        }
    }
    impl Read for Pipe {
        fn read(&mut self, b: &mut [u8]) -> io::Result<usize> {
            self.transfer(|h, n, op| unsafe { ReadFile(h, b.as_mut_ptr(), b.len() as u32, n, op) })
        }
    }
    impl Write for Pipe {
        fn write(&mut self, b: &[u8]) -> io::Result<usize> {
            self.transfer(|h, n, op| unsafe { WriteFile(h, b.as_ptr(), b.len() as u32, n, op) })
        }
        fn flush(&mut self) -> io::Result<()> {
            Ok(())
        }
    }
}
#[cfg(windows)]
use windows::endpoint;

const PROTOCOL: &[u8] = b"ue.process.bounded_interaction";
const NAMES: [&[u8]; 3] = [b"sample.bytes", b"sample.text", b"sample.records"];
const REPS: [&[u8]; 3] = [
    b"ue.boundary.bytes",
    b"ue.boundary.utf8",
    b"ue.interop.keyed_u64",
];
const VERSION: [u8; 12] = [0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0];
const HEADER: &[u8] = b"UEBF\0\x01\0\0";

fn require(ok: bool) -> io::Result<()> {
    if ok {
        Ok(())
    } else {
        Err(ErrorKind::InvalidData.into())
    }
}
fn prefix(semantic: &[u8], representation: &[u8], payload: usize) -> Vec<u8> {
    let mut b = HEADER.to_vec();
    b.extend(((28 + semantic.len() + representation.len() + payload) as u32).to_be_bytes());
    b.extend((semantic.len() as u16).to_be_bytes());
    b.extend((representation.len() as u16).to_be_bytes());
    b.extend(VERSION);
    b.extend(VERSION);
    b.extend(semantic);
    b.extend(representation);
    b
}
fn validate(index: usize, frame: &[u8]) -> io::Result<()> {
    require(index < 3)?;
    let size = 40 + NAMES[index].len() + REPS[index].len();
    require(frame.len() >= size && frame.len() <= size + 8192)?;
    require(frame.starts_with(&prefix(NAMES[index], REPS[index], frame.len() - size)))?;
    let data = &frame[size..];
    if index == 1 {
        require(std::str::from_utf8(data).is_ok())?;
    }
    if index == 2 {
        require(data.len() >= 2)?;
        let count = u16::from_be_bytes([data[0], data[1]]);
        require(count <= 128)?;
        let mut rest = &data[2..];
        for _ in 0..count {
            require(!rest.is_empty())?;
            let n = rest[0] as usize;
            require((1..=32).contains(&n) && rest.len() >= n + 9)?;
            require(std::str::from_utf8(&rest[1..=n]).is_ok())?;
            rest = &rest[n + 9..];
        }
        require(rest.is_empty())?;
    }
    Ok(())
}
fn receive(s: &mut impl Read) -> io::Result<Vec<u8>> {
    let mut h = [0; 12];
    s.read_exact(&mut h)?;
    let len = u32::from_be_bytes(h[8..].try_into().unwrap()) as usize;
    let fixed = 28 + PROTOCOL.len() + REPS[0].len();
    require(&h[..8] == HEADER && (fixed + 9..=32768).contains(&len))?;
    let mut b = vec![0; len];
    s.read_exact(&mut b)?;
    require(b[..fixed] == prefix(PROTOCOL, REPS[0], len - fixed)[12..])?;
    Ok(b.split_off(fixed))
}
fn reply(kind: u8, id: u64, data: &[u8]) -> Vec<u8> {
    let mut b = prefix(PROTOCOL, REPS[0], 9 + data.len());
    b.push(kind);
    b.extend(id.to_be_bytes());
    b.extend(data);
    b
}
fn catalog() -> Vec<u8> {
    let mut b = vec![0, 3];
    for name in NAMES {
        b.push(3);
        b.extend(VERSION);
        b.extend(VERSION);
        for field in [name, b"sample.echo", name] {
            b.extend(field);
            b.resize(b.len() + 128 - field.len(), 0);
        }
    }
    b
}
fn run() -> io::Result<()> {
    let mut args = std::env::args().skip(1);
    let mode = args.next().ok_or(ErrorKind::InvalidInput)?;
    let token = args
        .next()
        .and_then(|v| v.parse().ok())
        .ok_or(ErrorKind::InvalidInput)?;
    require(args.next().is_none())?;
    let mut pipe = endpoint(token)?;
    require(receive(&mut pipe)? == [1, 0, 0, 0, 0, 0, 0, 0, 0])?;
    let mut hello = reply(2, 0, &catalog());
    if mode == "version" {
        hello[19] = 2;
    }
    if mode == "profile" {
        let start = hello.len() - 3 * 409;
        hello[start] = 1;
    }
    pipe.write_all(&hello)?;
    let mut next = 1u64;
    loop {
        let msg = receive(&mut pipe)?;
        require(msg.len() >= 11 && msg[0] == 3 && msg[1..9] == next.to_be_bytes())?;
        let index = u16::from_be_bytes([msg[9], msg[10]]) as usize;
        let frame = &msg[11..];
        validate(index, frame)?;
        // Refused calls use a distinct nonempty payload. The first dispatched
        // frame in the fragmented test must be the empty bytes fixture at ID 1.
        if mode == "fragment" && next == 1 {
            require(index == 0 && frame == prefix(NAMES[0], REPS[0], 0))?;
        }
        let mut result = reply(6, next, frame);
        match mode.as_str() {
            "exit" => return Ok(()),
            "truncated" => {
                pipe.write_all(&result[..result.len() - 1])?;
                return Ok(());
            }
            "failure" => result = reply(7, next, &1u64.to_be_bytes()),
            "stale" => result = reply(6, 0, frame),
            "effect" => result = reply(4, next, &1u64.to_be_bytes()),
            "wrong" => {
                let start = result.len() - frame.len();
                result[start + 19] = 2;
            }
            "fragment" => {
                for part in result.chunks(31) {
                    pipe.write_all(part)?;
                }
                next = next.checked_add(1).ok_or(ErrorKind::InvalidData)?;
                continue;
            }
            "good" => (),
            _ => return Err(ErrorKind::InvalidInput.into()),
        }
        pipe.write_all(&result)?;
        next = next.checked_add(1).ok_or(ErrorKind::InvalidData)?;
    }
}
fn main() {
    if let Err(e) = run() {
        if !matches!(e.kind(), ErrorKind::UnexpectedEof | ErrorKind::BrokenPipe) {
            std::process::exit(1)
        }
    }
}
