import { join } from "node:path";
import { writeFileSync } from "node:fs";
import { outputOf, runCommand, indexOf } from "../build-tools.js";

export function buildWorkerModule(work, output) {
  let wat = outputOf(["wasm2wat", "--enable-all", join(work, "process.wasm")]);
  const memory = /^  \(memory \(;0;\) i64 (\d+)\)$/m.exec(wat);
  if (!memory || Number(memory[1]) > 256)
    throw Error("Native process state exceeds the initial 16 MiB allocation");
  wat = wat.replace(memory[0], "");
  const firstImport = indexOf(wat, "  (import ");
  wat =
    wat.slice(0, firstImport) +
    '  (import "browser" "memory" (memory i64 256 262144 shared))\n' +
    wat.slice(firstImport);
  const initializers = [];
  const activeData = /^  \(data \(;(\d+);\) \(i64.const (\d+)\) "((?:\\.|[^"\\])*)"\)/gm;
  wat = wat.replace(activeData, (_, index, address, value) => {
    const length = value.match(/\\(?:[0-9a-fA-F]{2}|.)|[^\\]/g)?.length ?? 0;
    initializers.push(`i64.const ${address} i32.const 0 i32.const ${length} memory.init ${index}`);
    return `  (data (;${index};) "${value}")`;
  });
  if (!initializers.length || wat.includes("(start "))
    throw Error("Unexpected process module initialization");
  wat =
    wat.trimEnd().slice(0, -1) +
    '(func (export "initializeProcessMemory")\n' +
    initializers.join("\n") +
    "))";
  const worker = join(work, "worker.wat");
  writeFileSync(worker, wat);
  runCommand(["wat2wasm", "--enable-memory64", "--enable-threads", worker, "-o", output]);
}
