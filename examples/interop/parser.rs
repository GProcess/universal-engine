//! Two effect-free parsers with one explicitly declared grouping input contract.
#[path = "../../src/interop/bounded_wire.rs"]
mod wire;
use std::io::{self, ErrorKind, Write};
use wire::{REPS, VERSION, endpoint, prefix, receive, reply, require};

const INPUTS: [&[u8]; 2] = [b"sample.measurements", b"sample.logs"];
const OFFERS: [&[u8]; 2] = [b"sample.read_ms", b"sample.count_events"];

fn measurement(row: &str) -> Option<(&str, u64)> {
    let (key, value) = row.strip_suffix("\tms")?.split_once('\t')?;
    if !(1..=32).contains(&key.len())
        || !value.bytes().all(|n| n.is_ascii_digit())
        || (value.len() > 1 && value.starts_with('0'))
    {
        return None;
    }
    Some((key, value.parse().ok()?))
}

fn event(row: &str) -> Option<(&str, u64)> {
    let (level, message) = row.split_once('\t')?;
    if !matches!(level, "DEBUG" | "INFO" | "WARN" | "ERROR")
        || message.is_empty()
        || message.contains('\t')
    {
        return None;
    }
    Some((level, 1))
}

fn parse(index: usize, frame: &[u8]) -> Option<Vec<u8>> {
    let semantic = *INPUTS.get(index)?;
    let len = frame
        .len()
        .checked_sub(40 + semantic.len() + REPS[1].len())?;
    if len > 8192 || !frame.starts_with(&prefix(semantic, REPS[1], len)) {
        return None;
    }
    let text = std::str::from_utf8(&frame[frame.len() - len..]).ok()?;
    if text.starts_with('\u{feff}') {
        return None;
    }
    let mut payload = vec![0, 0];
    let mut count = 0u16;
    let mut crlf = None;
    for raw in text.split_inclusive('\n') {
        let row = if let Some(line) = raw.strip_suffix('\n') {
            let cr = line.ends_with('\r');
            if crlf.replace(cr).is_some_and(|previous| cr != previous) {
                return None;
            }
            line.strip_suffix('\r').unwrap_or(line)
        } else {
            raw
        };
        if count == 128 || row.bytes().any(|b| b.is_ascii_control() && b != b'\t') {
            return None;
        }
        let (key, value) = if index == 0 {
            measurement(row)?
        } else {
            event(row)?
        };
        payload.push(key.len() as u8);
        payload.extend(key.as_bytes());
        payload.extend(value.to_be_bytes());
        count += 1;
    }
    payload[..2].copy_from_slice(&count.to_be_bytes());
    let mut out = prefix(b"sample.addends", REPS[2], payload.len());
    out.extend(payload);
    Some(out)
}

fn run() -> io::Result<()> {
    let mut args = std::env::args_os().skip(1);
    let token = args
        .next()
        .and_then(|v| v.to_str()?.parse().ok())
        .ok_or(ErrorKind::InvalidInput)?;
    require(args.next().is_none())?;
    let mut pipe = endpoint(token)?;
    require(receive(&mut pipe)? == [1, 0, 0, 0, 0, 0, 0, 0, 0])?;
    let mut catalog = vec![0, 2];
    for id in OFFERS {
        catalog.push(3);
        catalog.extend(VERSION);
        catalog.extend(VERSION);
        for field in [id, b"sample.parser", id] {
            catalog.extend(field);
            catalog.resize(catalog.len() + 128 - field.len(), 0);
        }
    }
    pipe.write_all(&reply(2, 0, &catalog))?;
    let mut next = 1u64;
    loop {
        let msg = receive(&mut pipe)?;
        require(msg.len() >= 11 && msg[0] == 3 && msg[1..9] == next.to_be_bytes())?;
        let index = u16::from_be_bytes([msg[9], msg[10]]) as usize;
        require(index < INPUTS.len())?;
        let result = match parse(index, &msg[11..]) {
            Some(data) => reply(6, next, &data),
            None => reply(7, next, &1u64.to_be_bytes()),
        };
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

#[cfg(test)]
mod tests {
    use super::*;
    fn input(i: usize, bytes: &[u8]) -> Vec<u8> {
        let mut frame = prefix(INPUTS[i], REPS[1], bytes.len());
        frame.extend(bytes);
        frame
    }

    #[test]
    fn exact_addends() {
        let actual = parse(1, &input(1, b"WARN\tprivate\r\nWARN\tother")).unwrap();
        let mut expected = prefix(b"sample.addends", REPS[2], 28);
        expected.extend([0, 2]);
        for _ in 0..2 {
            expected.extend(b"\x04WARN");
            expected.extend(1u64.to_be_bytes());
        }
        assert_eq!(actual, expected);
        assert!(parse(0, &input(0, b"A\t18446744073709551615\tms")).is_some());
        assert!(parse(0, &input(0, b"A\t0\tms\n")).is_some());
    }

    #[test]
    fn strict_input() {
        for invalid in [
            "A\t01\tms",
            "A\t+1\tms",
            "A\t1\ts",
            "A\t18446744073709551616\tms",
            "\t1\tms",
            "A\t\tms",
            "A\t2\tms\n\n",
        ] {
            assert!(parse(0, &input(0, invalid.as_bytes())).is_none());
        }
        for invalid in [
            "INFO\tx\r\nWARN\ty\n",
            "INFO\t",
            "WARN\tx\tz",
            "OTHER\tx",
            "INFO\tx\0",
            "INFO\tx\r",
        ] {
            assert!(parse(1, &input(1, invalid.as_bytes())).is_none());
        }
        assert!(parse(1, &input(1, &b"INFO\tx\n".repeat(129))).is_none());
        assert!(parse(1, &input(1, b"INFO\t\xff")).is_none());
        assert!(parse(1, &input(0, b"INFO\tx")).is_none());
        let mut wrong = input(0, b"");
        wrong[19] = 2;
        assert!(parse(0, &wrong).is_none());
    }
}
