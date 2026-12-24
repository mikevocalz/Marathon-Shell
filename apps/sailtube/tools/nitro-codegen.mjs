#!/usr/bin/env node
// Generates the Nitro v1 HybridClass registration for each spec in
// native/specs with the pinned react-native-qnx adapter, the same functions
// that produce QnxWindows.binding.cpp there. Upstream Nitrogen has no QNX or
// Marathon target at the pinned version.
// Usage: node tools/nitro-codegen.mjs <react-native-qnx> --write|--check
import assert from 'node:assert/strict';
import { readFile, readdir, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const [framework, mode] = process.argv.slice(2);
if (!framework || (mode !== '--write' && mode !== '--check')) {
  throw new Error('Usage: node tools/nitro-codegen.mjs <react-native-qnx> --write|--check');
}
const { parseHybridSpec, renderGeneralBinding } = await import(
  pathToFileURL(path.resolve(framework, 'scripts/nitro-platform-codegen.mjs')).href
);
const native = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../native');
const specs = (await readdir(path.join(native, 'specs'))).filter((file) => file.endsWith('.nitro.ts')).sort();
assert.ok(specs.length > 0, 'No Nitro specs found');
for (const file of specs) {
  const className = file.slice(0, -'.nitro.ts'.length);
  const spec = parseHybridSpec(await readFile(path.join(native, 'specs', file), 'utf8'), className);
  const expected = renderGeneralBinding(spec);
  const output = path.join(native, 'generated', className + '.binding.cpp');
  if (mode === '--write') {
    await writeFile(output, expected, 'utf8');
  } else {
    const actual = await readFile(output, 'utf8').catch(() => '');
    assert.ok(
      actual === expected,
      `native/generated/${path.basename(output)} is out of date; run tools/nitro-codegen.mjs with --write`
    );
  }
}
console.log(`PASS Nitro v1 bindings ${mode === '--check' ? 'match' : 'written for'} ${specs.length} specs`);
