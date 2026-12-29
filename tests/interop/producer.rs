//! Independent, effect-free wire fixture. Compile directly with rustc, without UE or Cargo.
#[path = "../../src/interop/bounded_wire.rs"]
mod wire;
use std::io::{self, ErrorKind, Write};
use wire::{REPS, VERSION, endpoint, prefix, receive, reply, require};

const NAMES: [&[u8]; 3] = [b"sample.bytes", b"sample.text", b"sample.records"];
const HOST_NAMES: [&[u8]; 3] = [b"sample.bytes", b"sample.text", b"sample.addends"];
fn validate(names: &[&[u8]; 3], index: usize, frame: &[u8]) -> io::Result<()> {
    require(index < 3)?;
    let size = 40 + names[index].len() + REPS[index].len();
    require(frame.len() >= size && frame.len() <= size + 8192)?;
    require(frame.starts_with(&prefix(names[index], REPS[index], frame.len() - size)))?;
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
fn catalog(names: &[&[u8]; 3]) -> Vec<u8> {
    let mut b = vec![0, 3];
    for &name in names {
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
    let (names, mode) = match mode.strip_prefix("host_") {
        Some(mode) => (&HOST_NAMES, mode),
        None => (&NAMES, mode.as_str()),
    };
    let token = args
        .next()
        .and_then(|v| v.parse().ok())
        .ok_or(ErrorKind::InvalidInput)?;
    require(args.next().is_none())?;
    let mut pipe = endpoint(token)?;
    require(receive(&mut pipe)? == [1, 0, 0, 0, 0, 0, 0, 0, 0])?;
    let mut hello = reply(2, 0, &catalog(names));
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
        validate(names, index, frame)?;
        // Refused calls use a distinct nonempty payload. The first dispatched
        // frame in the fragmented test must be the empty bytes fixture at ID 1.
        if mode == "fragment" && next == 1 {
            require(index == 0 && frame == prefix(names[0], REPS[0], 0))?;
        }
        let mut result = reply(6, next, frame);
        match mode {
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
