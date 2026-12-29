//! Private v1 profile. Only called for the independently approved, embedded guest.
use wasmi::{
    CompilationMode, Config, Engine, Instance, Memory, Module, Store, StoreLimits,
    StoreLimitsBuilder, TrapCode, TypedFunc,
};
use wasmparser::{Operator, Parser, Payload};

const MODULE_LIMIT: usize = 256 * 1024;
const MEMORY: usize = 128 * 1024;
const WINDOW: usize = 8742;
const FUEL: u64 = 10_000_000;

#[derive(Debug, PartialEq, Eq)]
pub enum Failure {
    Invalid = 1,
    Exhausted = 2,
    Execution = 3,
}

use Failure::*;
type Result<T> = std::result::Result<T, Failure>;

fn check(ok: bool) -> Result<()> {
    if ok { Ok(()) } else { Err(Invalid) }
}

impl From<wasmparser::BinaryReaderError> for Failure {
    fn from(_: wasmparser::BinaryReaderError) -> Self {
        Invalid
    }
}
impl From<wasmi::Error> for Failure {
    fn from(error: wasmi::Error) -> Self {
        match error.as_trap_code() {
            Some(TrapCode::OutOfFuel | TrapCode::StackOverflow) => Exhausted,
            _ => Execution,
        }
    }
}

// Bound structural work before eager validation and translation. No unchecked
// Wasmi entry points. Unknown sections and proposals fail closed.
fn profile(bytes: &[u8]) -> Result<()> {
    check(bytes.len() <= MODULE_LIMIT)?;
    let mut remaining = 65536usize;
    for section in Parser::new(0).parse_all(bytes) {
        match section? {
            Payload::Version {
                num: 1,
                encoding: wasmparser::Encoding::Module,
                ..
            } => (),
            Payload::TypeSection(types) => {
                check(types.count() <= 256)?;
                for ty in types.into_iter_err_on_gc_types() {
                    let ty = ty?;
                    check(ty.params().len() <= 16 && ty.results().len() <= 1)?;
                }
            }
            Payload::FunctionSection(f) => check(f.count() <= 256)?,
            Payload::TableSection(tables) => {
                check(tables.count() <= 1)?;
                for t in tables {
                    let t = t?.ty;
                    check(
                        !t.table64 && !t.shared && t.initial <= 16 && t.maximum == Some(t.initial),
                    )?;
                }
            }
            Payload::MemorySection(memories) => {
                check(memories.count() == 1)?;
                for m in memories {
                    let m = m?;
                    check(
                        !m.memory64
                            && !m.shared
                            && m.page_size_log2.is_none()
                            && m.initial == 2
                            && m.maximum == Some(2),
                    )?;
                }
            }
            Payload::GlobalSection(g) => check(g.count() <= 16)?,
            Payload::ExportSection(exports) => check(exports.count() == 4)?,
            Payload::ElementSection(e) => check(e.count() <= 16)?,
            Payload::DataSection(d) => check(d.count() <= 32)?,
            Payload::DataCountSection { count, .. } => check(count <= 32)?,
            Payload::CodeSectionStart { count, .. } => check(count <= 256)?,
            Payload::CodeSectionEntry(body) => {
                let mut locals = 256u32;
                for l in body.get_locals_reader()? {
                    locals = locals.checked_sub(l?.0).ok_or(Invalid)?;
                }
                for op in body.get_operators_reader()? {
                    remaining = remaining.checked_sub(1).ok_or(Invalid)?;
                    check(!matches!(
                        op?,
                        Operator::CallIndirect { .. }
                            | Operator::MemoryGrow { .. }
                            | Operator::TableGrow { .. }
                    ))?;
                }
            }
            Payload::End(_) => (),
            _ => return Err(Invalid),
        }
    }
    Ok(())
}

pub struct Runtime {
    engine: Engine,
    module: Module,
}
struct Call {
    store: Store<StoreLimits>,
    memory: Memory,
    invoke: TypedFunc<i32, i32>,
    input: usize,
    output: usize,
}
impl Runtime {
    pub fn prepare(bytes: &[u8]) -> Result<Self> {
        profile(bytes)?;
        let mut config = Config::default();
        config
            .allow_start_fn(false)
            .consume_fuel(true)
            .floats(false)
            .wasm_saturating_float_to_int(false)
            .wasm_multi_value(false)
            .wasm_multi_memory(false)
            .wasm_reference_types(false)
            .wasm_tail_call(false)
            .wasm_extended_const(false)
            .wasm_custom_page_sizes(false)
            .wasm_wide_arithmetic(false)
            .set_max_recursion_depth(32)
            .set_max_stack_height(65536)
            .set_max_cached_stacks(0)
            .compilation_mode(CompilationMode::Eager);
        let engine = Engine::new(&config);
        let module = Module::new(&engine, bytes).map_err(|_| Invalid)?;
        let runtime = Self { engine, module };
        // Check the exact exports and windows before advertising the catalog.
        runtime.fresh()?;
        Ok(runtime)
    }

    fn fresh(&self) -> Result<Call> {
        let limits = StoreLimitsBuilder::new()
            .instances(1)
            .memories(1)
            .memory_size(MEMORY)
            .tables(1)
            .table_elements(16)
            .trap_on_grow_failure(true)
            .build();
        let mut store = Store::new(&self.engine, limits);
        store.limiter(|limits| limits);
        store.set_fuel(FUEL)?;
        let instance = Instance::new(&mut store, &self.module, &[])?;
        let memory = instance.get_memory(&store, "memory").ok_or(Invalid)?;
        check(memory.data_size(&store) == MEMORY)?;
        let offset = |name| -> Result<usize> {
            let g = instance.get_global(&store, name).ok_or(Invalid)?;
            check(g.ty(&store).mutability().is_const())?;
            let n = g.get(&store).i32().ok_or(Invalid)? as usize;
            check(n <= MEMORY - WINDOW)?;
            Ok(n)
        };
        let input = offset("ue_input")?;
        let output = offset("ue_output")?;
        check(input.abs_diff(output) >= WINDOW)?;
        let invoke = instance
            .get_typed_func::<i32, i32>(&store, "ue_invoke_v1")
            .map_err(|_| Invalid)?;
        Ok(Call {
            store,
            memory,
            invoke,
            input,
            output,
        })
    }

    pub fn run(&self, frame: &[u8]) -> Result<Vec<u8>> {
        check(frame.len() <= WINDOW)?;
        let mut call = self.fresh()?;
        call.memory
            .write(&mut call.store, call.input, frame)
            .map_err(|_| Execution)?;
        let n = call.invoke.call(&mut call.store, frame.len() as i32)?;
        if n == -1 {
            return Err(Invalid);
        }
        if !(1..=WINDOW as i32).contains(&n) {
            return Err(Execution);
        }
        let mut result = vec![0; n as usize];
        call.memory
            .read(&call.store, call.output, &mut result)
            .map_err(|_| Execution)?;
        Ok(result)
    }
}
