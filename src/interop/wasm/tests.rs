use super::*;
use runtime::Failure::*;
use wire::{REPS, prefix};

fn records(id: &[u8], rows: &[(&[u8], u64)]) -> Vec<u8> {
    let mut body = (rows.len() as u16).to_be_bytes().to_vec();
    for (key, n) in rows {
        body.push(key.len() as u8);
        body.extend(*key);
        body.extend(n.to_be_bytes());
    }
    let mut frame = prefix(id, REPS[2], body.len());
    frame.extend(body);
    frame
}

#[test]
fn exact_grouping_and_fresh_state() {
    let rt = Runtime::prepare(MODULE).unwrap();
    let input = records(
        b"sample.addends",
        &[(b"z\0", 12), (b"a", u64::MAX), (b"z\0", 8)],
    );
    let expected = records(b"sample.grouped", &[(b"z\0", 20), (b"a", u64::MAX)]);
    assert_eq!(rt.run(&input).unwrap(), expected);
    assert_eq!(
        rt.run(&records(b"sample.addends", &[(b"a", 1), (b"a", u64::MAX)])),
        Err(Invalid)
    );
    assert_eq!(
        rt.run(&records(b"sample.addends", &[])).unwrap(),
        records(b"sample.grouped", &[])
    );
    assert_eq!(rt.run(&input).unwrap(), expected);
}

#[test]
fn maximum_rows_and_long_common_prefix() {
    let mut keys = [[b'x'; 32]; 128];
    for (i, key) in keys.iter_mut().enumerate() {
        key[31] = i as u8;
    }
    let rows: Vec<_> = keys.iter().map(|k| (k.as_slice(), u64::MAX)).collect();
    let rt = Runtime::prepare(MODULE).unwrap();
    assert_eq!(
        rt.run(&records(b"sample.addends", &rows)).unwrap(),
        records(b"sample.grouped", &rows)
    );
}

#[test]
fn refuse_bad_frames() {
    let rt = Runtime::prepare(MODULE).unwrap();
    let input = records(b"sample.addends", &[(b"x", 1)]);
    for n in 0..input.len() {
        assert_eq!(rt.run(&input[..n]), Err(Invalid));
    }
    for pos in [5, 8, 19, 31, 40, 55, 75, 76, 77] {
        let mut bad = input.clone();
        bad[pos] = 255;
        assert_eq!(rt.run(&bad), Err(Invalid));
    }
    assert_eq!(rt.run(&[0; 8743]), Err(Invalid));
}

// Minimal binary fixtures are test-only. No WAT parser or guest selection in the worker.
fn section(id: u8, data: &[u8]) -> Vec<u8> {
    assert!(data.len() < 128);
    let mut v = vec![id, data.len() as u8];
    v.extend(data);
    v
}
fn fixture(code: &[u8], output: &[u8]) -> Vec<u8> {
    let mut m = b"\0asm\x01\0\0\0".to_vec();
    m.extend(section(1, &[1, 0x60, 1, 0x7f, 1, 0x7f]));
    m.extend(section(3, &[1, 0]));
    m.extend(section(5, &[1, 1, 2, 2]));
    let mut globals = vec![2, 0x7f, 0, 0x41, 0, 11, 0x7f, 0, 0x41];
    globals.extend(output);
    globals.push(11);
    m.extend(section(6, &globals));
    m.extend(section(
        7,
        b"\x04\x06memory\x02\0\x08ue_input\x03\0\x09ue_output\x03\x01\x0cue_invoke_v1\0\0",
    ));
    let mut body = vec![1, (code.len() + 2) as u8, 0];
    body.extend(code);
    body.push(11);
    m.extend(section(10, &body));
    m
}
const OUTPUT: &[u8] = &[0x80, 0x80, 1]; // 16384

#[test]
fn refused_module_profiles() {
    assert!(Runtime::prepare(&[]).is_err());
    assert!(Runtime::prepare(&[0; 262145]).is_err());
    assert!(Runtime::prepare(&MODULE[..MODULE.len() - 1]).is_err());
    // Valid binaries must be denied by policy, independently of Wasm validation.
    let mut imported = fixture(&[0x41, 1], OUTPUT);
    imported.splice(
        16..16,
        section(2, b"\x01\x16wasi_snapshot_preview1\x07fd_read\0\0"),
    );
    let mut start = fixture(&[0x41, 1], OUTPUT);
    // Add a second type and an empty void function, mark that function as start.
    start.splice(
        8..20,
        [
            section(1, &[2, 0x60, 1, 0x7f, 1, 0x7f, 0x60, 0, 0]),
            section(3, &[2, 0, 1]),
        ]
        .concat(),
    );
    start.truncate(start.len() - 8);
    start.extend(section(8, &[1]));
    start.extend(section(10, &[2, 4, 0, 0x41, 1, 11, 2, 0, 11]));
    for m in [imported, start] {
        wasmparser::Validator::new().validate_all(&m).unwrap();
        assert!(matches!(Runtime::prepare(&m), Err(Invalid)));
    }
    for offset in [&[0][..], &[0x7f], &[0x80, 0x80, 8]] {
        assert!(Runtime::prepare(&fixture(&[0x41, 1], offset)).is_err());
    }
    for code in [
        &[0x41, 1, 0x40, 0][..],
        &[0x43, 0, 0, 0, 0, 0x1a, 0x41, 1],
        &[0x20, 0, 0x41, 0, 0x11, 0, 0],
    ] {
        assert!(Runtime::prepare(&fixture(code, OUTPUT)).is_err());
    }
    let mut bad = fixture(&[0x41, 1], OUTPUT);
    let pos = bad.windows(6).position(|w| w == b"memory").unwrap();
    bad[pos] = b'X';
    assert!(Runtime::prepare(&bad).is_err());
}

#[test]
fn traps_fuel_recursion_and_lengths() {
    let run = |code: &[u8]| Runtime::prepare(&fixture(code, OUTPUT)).unwrap().run(&[42]);
    assert_eq!(run(&[0x41, 1]), Ok(vec![0]));
    assert_eq!(run(&[0]), Err(Execution)); // unreachable
    assert_eq!(run(&[0x03, 0x40, 0x0c, 0, 11, 0x41, 1]), Err(Exhausted)); // loop
    assert_eq!(run(&[0x20, 0, 0x10, 0]), Err(Exhausted)); // recursive call
    assert_eq!(run(&[0x41, 0]), Err(Execution));
    assert_eq!(run(&[0x41, 0x80, 0x80, 1]), Err(Execution));
}

#[test]
fn memory_table_and_window_limits() {
    let valid = fixture(&[0x41, 1], OUTPUT);
    for (initial, maximum) in [(1, 1), (2, 3), (3, 3)] {
        let mut m = valid.clone();
        m[24] = initial;
        m[25] = maximum;
        wasmparser::Validator::new().validate_all(&m).unwrap();
        assert!(Runtime::prepare(&m).is_err());
    }
    for n in [15, 16, 17] {
        let mut m = valid.clone();
        m.splice(20..20, section(4, &[1, 0x70, 1, n, n]));
        assert_eq!(Runtime::prepare(&m).is_ok(), n <= 16);
    }
    for n in [8741usize, 8742, 8743] {
        let offset = [(n as u8 & 127) | 128, ((n >> 7) as u8) | 128, 0];
        let rt = Runtime::prepare(&fixture(&[0x41, 1], &offset));
        assert_eq!(rt.is_ok(), n >= 8742);
    }
    let read = Runtime::prepare(&fixture(&[0x41, 1], OUTPUT)).unwrap();
    assert_eq!(read.run(&[0; 8742]), Ok(vec![0]));
    assert_eq!(read.run(&[0; 8743]), Err(Invalid));
}

#[test]
fn no_memory_reuse() {
    // Increment the first output byte. Reusing an instance would return 2.
    let code = [
        0x41, 0x80, 0x80, 1, 0x41, 0x80, 0x80, 1, 0x2d, 0, 0, 0x41, 1, 0x6a, 0x3a, 0, 0, 0x41, 1,
    ];
    let rt = Runtime::prepare(&fixture(&code, OUTPUT)).unwrap();
    for _ in 0..2 {
        assert_eq!(rt.run(&[]), Ok(vec![1]));
    }
}
