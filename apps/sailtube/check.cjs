/* Checks SailTube against the pinned React Native QNX and NYC-Tron UI
 * checkouts. Usage: node check.cjs <react-native-qnx> <nyc-tron-ui> <output> */
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {tronTypePaths} = require('./tools/tron-exports.cjs');

const [framework, tron, output] = process.argv.slice(2).map(x => path.resolve(x));
if (!framework || !tron || !output) throw new Error('Usage: node check.cjs <react-native-qnx> <nyc-tron-ui> <output>');
const modules = path.join(framework, 'node_modules');
const router = path.join(framework, 'apps/expo-router-example/node_modules');
const run = (file, args) => execFileSync(file, args, {cwd: __dirname, stdio: 'inherit'});

function sources(dir) {
  return fs.readdirSync(path.join(__dirname, dir), {recursive: true, withFileTypes: true})
    .filter(entry => entry.isFile() && /\.tsx?$/.test(entry.name))
    .map(entry => path.join(entry.parentPath, entry.name));
}
const app = [...sources('app'), ...sources('src'), ...sources('native/specs')];

// State lives in Zustand stores. React's own state hooks are not used.
for (const file of app) {
  const hook = /\buse(State|Reducer)\b/.exec(fs.readFileSync(file, 'utf8'));
  if (hook) throw new Error(path.relative(__dirname, file) + ' uses ' + hook[0] + '; use a Zustand store');
}
console.log('PASS no useState or useReducer in', app.length, 'files');

run(process.execPath, ['tools/nitro-codegen.mjs', framework, '--check']);

const types = path.join(modules, 'react-native/types_generated');
const project = path.join(output, 'types.json');
fs.mkdirSync(output, {recursive: true});
fs.writeFileSync(project, JSON.stringify({
  compilerOptions: {
    strict: true, noEmit: true, target: 'ES2022', module: 'preserve', moduleResolution: 'bundler',
    jsx: 'react-jsx', esModuleInterop: true, skipLibCheck: true, types: [],
    noUncheckedIndexedAccess: true, noImplicitOverride: true,
    paths: {
      react: [path.join(modules, '@types/react/index.d.ts')],
      'react/*': [path.join(modules, '@types/react/*')],
      'react-native': [path.join(types, 'index.d.ts')],
      'react-native/*': [path.join(types, '*')],
      zustand: [path.join(modules, 'zustand/index.d.ts')],
      'nitro-core': [path.join(modules, 'nitro-core/js/lib/typescript/module/index.d.ts')],
      'expo-router': [path.join(router, 'expo-router/build/index.d.ts')],
      ...tronTypePaths(tron),
      '@nyc-tron/ui/*': [path.join(tron, 'packages/ui/dist/*')],
      '@nyc-tron/core/*': [path.join(tron, 'packages/core/dist/*')],
    },
  },
  files: app,
}, null, 2));
run(path.join(modules, '.bin/tsc'), ['--noEmit', '-p', project]);
console.log('PASS type check');

for (const test of ['unit', 'peertube', 'mounted-absent', 'mounted-doubles', 'mounted-peertube']) run(process.execPath, ['tests/' + test + '.cjs', framework, tron]);
