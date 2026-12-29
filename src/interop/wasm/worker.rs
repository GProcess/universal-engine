//! Dedicated trusted child. Never accept executable code from the channel.
#![deny(warnings)]
mod runtime;
#[path = "../bounded_wire.rs"]
mod wire;
use runtime::Runtime;
use std::io::{self, ErrorKind, Write};
use wire::{VERSION, receive, reply, require};

const MODULE: &[u8] = include_bytes!(env!("UE_MODULE"));
const ID: &str = env!("UE_MODULE_SHA256");

fn catalog() -> Vec<u8> {
    let mut b = vec![0, 1, 3];
    b.extend(VERSION);
    b.extend(VERSION);
    for name in ["sample.group", "sample.wasm", "sample.grouping"] {
        b.extend(name.as_bytes());
        b.resize(b.len() + 128 - name.len(), 0);
    }
    b
}

fn serve() -> io::Result<()> {
    let mut args = std::env::args().skip(1);
    require(args.next().as_deref() == Some(ID))?;
    let token = args
        .next()
        .and_then(|v| v.parse().ok())
        .ok_or(ErrorKind::InvalidInput)?;
    require(args.next().is_none())?;
    let mut pipe = wire::endpoint(token)?;
    require(receive(&mut pipe)? == [1, 0, 0, 0, 0, 0, 0, 0, 0])?;
    let runtime = Runtime::prepare(MODULE).map_err(|_| ErrorKind::InvalidData)?;
    pipe.write_all(&reply(2, 0, &catalog()))?;
    for id in 1u64..=u64::MAX {
        let msg = receive(&mut pipe)?;
        require(
            msg.len() >= 11 && msg[0] == 3 && msg[1..9] == id.to_be_bytes() && msg[9..11] == [0, 0],
        )?;
        let response = match runtime.run(&msg[11..]) {
            Ok(frame) => reply(6, id, &frame),
            Err(code) => reply(7, id, &(code as u64).to_be_bytes()),
        };
        pipe.write_all(&response)?;
    }
    Ok(())
}
fn main() {
    if let Err(e) = serve() {
        if !matches!(e.kind(), ErrorKind::UnexpectedEof | ErrorKind::BrokenPipe) {
            std::process::exit(1)
        }
    }
}

#[cfg(test)]
mod tests;
