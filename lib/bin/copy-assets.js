#!/usr/bin/env node
import { cp, copyFile, mkdir, readdir } from 'node:fs/promises';
import { resolve, join } from 'node:path';

const [destination, ...extra] = process.argv.slice(2);
if (!destination || extra.length) {
  console.error('Usage: execute-runtime-assets <static-directory>');
  process.exit(2);
}
const source = resolve(import.meta.dirname, '../dist/assets');
await mkdir(destination, { recursive: true });
for (const name of await readdir(source)) {
  await copyFile(join(source, name), join(destination, name));
}
await cp(resolve(import.meta.dirname, "../dist/licenses"), join(destination, "licenses"), { recursive: true });
