//! Bounded child endpoint and UEBF 1.0 envelope. No engine linkage.
use std::io::{self, ErrorKind, Read};
#[cfg(target_os = "linux")]
use std::time::Duration;

#[cfg(target_os = "linux")]
pub(crate) fn endpoint(token: usize) -> io::Result<std::os::unix::net::UnixStream> {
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
    use std::io::Write;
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
pub(crate) use windows::endpoint;

const PROTOCOL: &[u8] = b"ue.process.bounded_interaction";
pub(crate) const REPS: [&[u8]; 3] = [
    b"ue.boundary.bytes",
    b"ue.boundary.utf8",
    b"ue.interop.keyed_u64",
];
pub(crate) const VERSION: [u8; 12] = [0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0];
const HEADER: &[u8] = b"UEBF\0\x01\0\0";

pub(crate) fn require(ok: bool) -> io::Result<()> {
    if ok {
        Ok(())
    } else {
        Err(ErrorKind::InvalidData.into())
    }
}
pub(crate) fn prefix(semantic: &[u8], representation: &[u8], payload: usize) -> Vec<u8> {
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
pub(crate) fn receive(s: &mut impl Read) -> io::Result<Vec<u8>> {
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
pub(crate) fn reply(kind: u8, id: u64, data: &[u8]) -> Vec<u8> {
    let mut b = prefix(PROTOCOL, REPS[0], 9 + data.len());
    b.push(kind);
    b.extend(id.to_be_bytes());
    b.extend(data);
    b
}
