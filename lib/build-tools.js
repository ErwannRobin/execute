import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";

export function runCommand([program, ...args], cwd) {
  execFileSync(program, args, { cwd, stdio: "inherit" });
}

export function outputOf([program, ...args], cwd) {
  return execFileSync(program, args, { cwd, encoding: "utf8", maxBuffer: 128 * 1024 * 1024 });
}

export function readText(path) {
  return readFileSync(path, "utf8");
}

export function readWords(bytes) {
  const words = [];
  for (let offset = 0; offset < bytes.length; offset += 2) words.push(bytes.readUInt16LE(offset));
  return words;
}

// Source transformations must fail if the pinned Wine or WAT text no longer matches.
export function indexOf(source, marker, start = 0) {
  const position = source.indexOf(marker, start);
  if (position < 0) throw Error("Missing build input marker: " + marker);
  return position;
}
