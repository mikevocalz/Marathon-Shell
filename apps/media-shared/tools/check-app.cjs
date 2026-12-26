/* Static checks shared by apps/media-shared, apps/photos-rn and
 * apps/camera-rn: the state-hook ban, the media lint rules and the type
 * check. Each app's check.cjs calls checkApp() with its own source dirs,
 * then runs its tests. */
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {tronTypePaths} = require('./tron-exports.cjs');

const shared = path.resolve(__dirname, '..');

function sources(root, dir) {
  const full = path.join(root, dir);
  if (!fs.existsSync(full)) return [];
  return fs.readdirSync(full, {recursive: true, withFileTypes: true})
    .filter(entry => entry.isFile() && /\.tsx?$/.test(entry.name))
    .map(entry => path.join(entry.parentPath, entry.name));
}

/** Rules every media app source file follows. Each returns a message or undefined. */
const RULES = [
  // Zustand only (WAVES-BRIEF hard rule).
  source => /\buse(State|Reducer)\b/.exec(source)?.[0] && 'uses ' + /\buse(State|Reducer)\b/.exec(source)[0] + '; use a Zustand store',
  // LegendList's synchronous-scroll adapter does not exist on QNX (out/02-native.md 12.1).
  source => /\bsynchronous\s*(=|:)/.test(source) && 'passes `synchronous` to a list; QNX has no synchronous-scroll adapter',
  source => /@legendapp\/list-synchronous-scroll/.test(source) && 'imports @legendapp/list-synchronous-scroll',
  // AGENTS.md bans Expo native modules at the app boundary; PHASE0 6a strikes expo-image.
  source => /from\s+['"]expo-image['"]/.test(source) && 'imports expo-image; use React Native Image with pre-sized thumbnails',
  // Only one list library for media grids (owner decision).
  source => /\bFlatList\b|VirtualList/.test(source) && 'uses FlatList or VirtualList; media lists use @legendapp/list',
  // No player webviews or iframes anywhere.
  source => /\b(WebView|iframe)\b/.test(source) && 'uses a WebView or iframe',
];

function lint(files, root) {
  for (const file of files) {
    if (file.includes(path.join('src', 'tron') + path.sep)) continue; // the copied Tron peer wraps FlatList for Tron itself
    const source = fs.readFileSync(file, 'utf8');
    for (const rule of RULES) {
      const problem = rule(source);
      if (problem) throw new Error(path.relative(root, file) + ' ' + problem);
    }
  }
}

/**
 * @param root app directory
 * @param dirs source directories under root to check
 * @param framework react-native-qnx checkout (installed)
 * @param tron NYC-Tron checkout (built)
 * @param output scratch directory
 */
function checkApp({root, dirs, framework, tron, output}) {
  const modules = path.join(framework, 'node_modules');
  const router = path.join(framework, 'apps/expo-router-example/node_modules');
  const own = dirs.flatMap(dir => sources(root, dir));
  const files = root === shared ? own : [...own, ...sources(shared, 'src')];
  lint(files, root);
  console.log('PASS state-hook ban and media lint rules in', files.length, 'files');

  const types = path.join(modules, 'react-native/types_generated');
  const project = path.join(output, 'types-' + path.basename(root) + '.json');
  fs.mkdirSync(output, {recursive: true});
  fs.writeFileSync(project, JSON.stringify({
    compilerOptions: {
      strict: true, noEmit: true, target: 'ES2022', module: 'preserve', moduleResolution: 'bundler',
      jsx: 'react-jsx', esModuleInterop: true, skipLibCheck: true, types: [],
      noUncheckedIndexedAccess: true, noImplicitOverride: true, lib: ['ES2022'],
      paths: {
        react: [path.join(modules, '@types/react/index.d.ts')],
        'react/*': [path.join(modules, '@types/react/*')],
        'react-native': [path.join(types, 'index.d.ts')],
        'react-native/*': [path.join(types, '*')],
        zustand: [path.join(modules, 'zustand/index.d.ts')],
        'expo-router': [path.join(router, 'expo-router/build/index.d.ts')],
        '@legendapp/list/react-native': [path.join(shared, 'node_modules/@legendapp/list/react-native.d.ts')],
        ...tronTypePaths(tron),
        '@nyc-tron/ui/*': [path.join(tron, 'packages/ui/dist/*')],
        '@nyc-tron/core/*': [path.join(tron, 'packages/core/dist/*')],
      },
    },
    files,
  }, null, 2));
  execFileSync(path.join(modules, '.bin/tsc'), ['--noEmit', '-p', project], {cwd: root, stdio: 'inherit'});
  console.log('PASS type check', path.basename(root));
}

module.exports = {checkApp, sources};
