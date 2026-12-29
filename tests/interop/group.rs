//! Standalone integer-only guest. No host linkage, imports or allocator.
#![no_std]
#![deny(warnings)]

const WINDOW: usize = 8742;
const INPUT_ID: &[u8] = b"sample.addends";
const OUTPUT_ID: &[u8] = b"sample.grouped";
const RECORDS: &[u8] = b"ue.interop.keyed_u64";
const VERSION: [u8; 12] = [0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0];
const HEADER: usize = 40 + INPUT_ID.len() + RECORDS.len();

#[unsafe(no_mangle)]
pub static mut ue_input: [u8; WINDOW] = [0; WINDOW];
#[unsafe(no_mangle)]
pub static mut ue_output: [u8; WINDOW] = [0; WINDOW];

#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    core::arch::wasm32::unreachable()
}

fn group(input: &[u8], output: &mut [u8; WINDOW]) -> Option<usize> {
    if input.len() < HEADER + 2
        || input.len() > HEADER + 5250
        || &input[..8] != b"UEBF\0\x01\0\0"
        || input[8..12] != ((input.len() - 12) as u32).to_be_bytes()
        || input[12..14] != (INPUT_ID.len() as u16).to_be_bytes()
        || input[14..16] != (RECORDS.len() as u16).to_be_bytes()
        || input[16..28] != VERSION
        || input[28..40] != VERSION
        || &input[40..40 + INPUT_ID.len()] != INPUT_ID
        || &input[40 + INPUT_ID.len()..HEADER] != RECORDS
    {
        return None;
    }
    let count = u16::from_be_bytes([input[HEADER], input[HEADER + 1]]);
    if count > 128 {
        return None;
    }
    output[..HEADER].copy_from_slice(&input[..HEADER]);
    output[40..40 + OUTPUT_ID.len()].copy_from_slice(OUTPUT_ID);
    // A sorted index of offsets bounds key comparisons while leaving output
    // in encounter order. All offsets fit u16 under the frame limit.
    let mut offsets = [0u16; 128];
    let mut groups = 0usize;
    let mut end = HEADER + 2;
    let mut rows = &input[end..];
    for _ in 0..count {
        let n = *rows.first()? as usize;
        if !(1..=32).contains(&n) || rows.len() < n + 9 {
            return None;
        }
        let key = rows.get(1..=n)?;
        core::str::from_utf8(key).ok()?;
        let mut low = 0;
        let mut high = groups;
        let mut found = None;
        while low < high {
            let mid = low + (high - low) / 2;
            let pos = *offsets.get(mid)? as usize;
            let len = *output.get(pos)? as usize;
            match output.get(pos + 1..=pos + len)?.cmp(key) {
                core::cmp::Ordering::Less => low = mid + 1,
                core::cmp::Ordering::Greater => high = mid,
                core::cmp::Ordering::Equal => {
                    found = Some(pos);
                    break;
                }
            }
        }
        if let Some(pos) = found {
            let at = pos + n + 1;
            let total = output.get_mut(at..)?.first_chunk_mut::<8>()?;
            let old = u64::from_be_bytes(*total);
            let add = u64::from_be_bytes(*rows.get(n + 1..)?.first_chunk::<8>()?);
            *total = old.checked_add(add)?.to_be_bytes();
        } else {
            offsets.get_mut(low..=groups)?.rotate_right(1);
            *offsets.get_mut(low)? = end as u16;
            let dest = output.get_mut(end..end + n + 9)?;
            for (dst, src) in dest.iter_mut().zip(rows) {
                *dst = *src;
            }
            end += n + 9;
            groups += 1;
        }
        rows = rows.get(n + 9..)?;
    }
    if !rows.is_empty() {
        return None;
    }
    output[8..12].copy_from_slice(&((end - 12) as u32).to_be_bytes());
    output[HEADER..HEADER + 2].copy_from_slice(&(groups as u16).to_be_bytes());
    Some(end)
}

#[unsafe(no_mangle)]
pub extern "C" fn ue_invoke_v1(length: i32) -> i32 {
    if !(0..=WINDOW as i32).contains(&length) {
        return -1;
    }
    // SAFETY: disjoint static arrays in a fresh single-threaded instance.
    // No calls out of the guest and no retained references across invocations.
    unsafe {
        let input = &*core::ptr::addr_of!(ue_input);
        let output = &mut *core::ptr::addr_of_mut!(ue_output);
        group(&input[..length as usize], output).map_or(-1, |n| n as i32)
    }
}
