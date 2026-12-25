/* Metro build for the Marathon platform, then Hermes bytecode, for the
 * Camera and Photos apps. Adapted from apps/sailtube/bundle.cjs; the app
 * passes its directory and bundle name, and apps/media-shared (with its
 * pinned @legendapp/list) joins the graph.
 * Usage: node tools/bundle-app.cjs <app dir> <name> <ceiling bytes> <react-native-qnx> <nyc-tron-ui> <output dir>
 * Needs the framework's installed workspace, a built NYC-Tron workspace and
 * `npm ci` in apps/media-shared. */
const {createRequire} = require('node:module');
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {tronSubpaths, uiPeerImports} = require('./tron-exports.cjs');

const shared = path.resolve(__dirname, '..');
const [appRoot, name, ceiling, ...rest] = process.argv.slice(2);
const app = path.resolve(appRoot);
const BYTECODE_CEILING = Number(ceiling);
const [framework, tron, output] = rest.slice(0, 3).map(p => path.resolve(p));
const metroOnly = rest[3] === '--metro';
const sdk = createRequire(path.join(framework, 'package.json'));
const router = path.join(framework, 'apps/expo-router-example');
const modules = path.join(framework, 'node_modules');
const store = path.join(modules, '.pnpm');
const pinned = name => {
  const paths = fs.readdirSync(store).filter(p => p.startsWith(name));
  if (paths.length !== 1) throw new Error('Expected exactly one ' + name);
  return path.join(store, paths[0], 'node_modules');
};
// expo-router reads process.env.EXPO_OS and EXPO_ROUTER_IMPORT_MODE; only
// Expo's preset inlines them. The pinned Router example uses the same preset.
process.env.MEDIA_BABEL_PRESET = path.join(modules, 'babel-preset-expo');
const compiler = path.join(pinned('hermes-compiler@260318099.0.5'), 'hermes-compiler/hermesc',
  process.platform === 'darwin' ? 'osx-bin' : 'linux64-bin', 'hermesc');


// Release the Metro graph before starting the native Hermes compiler.
if (!metroOnly) {
  execFileSync(process.execPath, [...process.execArgv, __filename, app, name, ceiling, framework, tron, output, '--metro'], {stdio: 'inherit'});
  const js = path.join(output, name + '.js');
  const hbc = path.join(output, name + '.hbc');
  const temp = fs.mkdtempSync(path.join(output, '.hermes-'));
  try {
    const pending = path.join(temp, name + '.hbc');
    execFileSync(compiler, ['-O', '-emit-binary', '-out', pending, js], {stdio: 'inherit'});
    const bytes = fs.statSync(pending).size;
    if (bytes === 0 || bytes > BYTECODE_CEILING)
      throw new Error(name + ' bytecode is ' + bytes + ' bytes; the ceiling is ' + BYTECODE_CEILING);
    fs.renameSync(pending, hbc);
  } finally {
    fs.rmSync(temp, {recursive: true, force: true});
  }
  console.log('PASS Marathon platform, Expo Router shims, NYC-Tron exports and Hermes bytecode', fs.statSync(hbc).size);
} else {
  const metro = sdk('metro');
  const {getMarathonMetroConfig, MARATHON_PLATFORM} = sdk('./packages/metro-config-marathon');
  const {createExpoRouterResolveRequest} = sdk('./packages/expo-router-qnx/src/resolver');
  const core = path.join(tron, 'packages/core/dist');
  const ui = path.join(tron, 'packages/ui/dist');
  const uniwind = fs.realpathSync(path.join(tron, 'packages/ui/node_modules/uniwind'));
  const subpaths = tronSubpaths(tron);
  const reactNative = createRequire(createRequire(path.join(router, 'package.json')).resolve('react-native/package.json'));
  const peer = path.join(shared, 'src/tron/native-peer.tsx');
  const peerNames = uiPeerImports([...subpaths.values()]);
  const peerSource = fs.readFileSync(peer, 'utf8');
  for (const name of peerNames) {
    if (!new RegExp('\\b' + name + '\\b').test(peerSource))
      throw new Error('apps/media-shared/src/tron/native-peer.tsx does not export ' + name + ', which a NYC-Tron component imports');
  }
  const config = getMarathonMetroConfig(app, {
    watchFolders: [app, shared, framework, core, ui, uniwind],
    maxWorkers: 1,
    transformer: {unstable_allowRequireContext: true},
    resolver: {
      useWatchman: false,
      // The adapter's own sources are transformed with Babel helpers; the
      // pinned Router example supplies the runtime the same way.
      extraNodeModules: {'@babel/runtime': path.dirname(reactNative.resolve('@babel/runtime/package.json'))},
      nodeModulesPaths: [path.join(router, 'node_modules'), modules],
      disableHierarchicalLookup: false,
    },
  });
  const marathon = config.resolver.resolveRequest;
  // The adapter's resolver acts only for the `qnx` platform. Marathon needs
  // the same substitutions, so it is asked as `qnx` and the fallback resolves
  // as Marathon. Nothing is copied from the adapter.
  const withRouter = createExpoRouterResolveRequest(
    (ctx, name) => marathon(ctx, name, MARATHON_PLATFORM),
    {routerContext: path.join(app, 'app-ctx.js')});
  const selected = new Set();
  config.resolver.resolveRequest = (ctx, name, platform) => {
    if (subpaths.has(name)) {
      selected.add(name);
      return {type: 'sourceFile', filePath: subpaths.get(name)};
    }
    if (ctx.originModulePath.startsWith(ui + path.sep)) {
      if (name === 'react-native') return {type: 'sourceFile', filePath: peer};
      // Uniwind is used only for ScopedVariables. Include the installed
      // native implementation without bringing in its style compiler.
      if (name === 'uniwind') {
        selected.add('ScopedVariables');
        return {type: 'sourceFile', filePath: path.join(uniwind, 'src/components/ScopedVariables/ScopedVariables.native.tsx')};
      }
    }
    // Pin the component packages and the router to one React.
    if (name === 'react' || name.startsWith('react/')) ctx = {...ctx, originModulePath: path.join(app, 'index.js')};
    const result = platform === MARATHON_PLATFORM ? withRouter(ctx, name, 'qnx') : marathon(ctx, name, platform);
    const file = result.filePath || '';
    if ([app, shared].some(root => file.startsWith(path.join(root, 'tests') + path.sep) || file.startsWith(path.join(root, 'tools') + path.sep)))
      throw new Error('Test code must not be in the release bundle: ' + file);
    if (file.includes(path.join('@legendapp', 'list') + path.sep)) selected.add('legend-list');
    if (file.includes(path.join(shared, 'src') + path.sep)) selected.add('media-shared');
    if (file.includes('/packages/react-native-marathon/Libraries/Utilities/Platform.js')) selected.add('marathon');
    if (file.includes('/packages/react-native-qnx/Libraries/')) selected.add('qnx-views');
    if (file.includes('/packages/expo-router-qnx/src/shims/screens.js')) selected.add('router-screens-shim');
    if (file === path.join(app, 'app-ctx.js')) selected.add('router-context');
    return result;
  };
  async function main() {
    fs.mkdirSync(output, {recursive: true});
    const js = path.join(output, name + '.js');
    if (MARATHON_PLATFORM !== 'marathon') throw new Error('Missing Marathon platform');
    await metro.runBuild(config, {entry: 'index.js', out: js, platform: MARATHON_PLATFORM,
      minify: true, dev: false, sourceMap: false});
    for (const key of ['marathon', 'qnx-views', 'router-screens-shim', 'router-context', 'ScopedVariables', 'legend-list', 'media-shared', ...subpaths.keys()]) {
      if (!selected.has(key)) throw new Error('Missing from the Marathon graph: ' + key);
    }
    console.log('Verified native resolution', Array.from(selected).join(', '));
    const notices = path.join(output, 'notices');
    fs.mkdirSync(notices, {recursive: true});
    const routerModules = createRequire(path.join(router, 'package.json'));
    const licence = name => path.join(path.dirname(routerModules.resolve(name + '/package.json')), 'LICENSE');
    for (const [name, source] of [
      ['NYC-Tron', path.join(tron, 'LICENSE')],
      ['uniwind', path.join(uniwind, 'LICENSE')],
      // The expo-router package ships no licence file; it is released under the Expo repository's, which `expo` carries.
      ['expo', licence('expo')],
      ['zustand', licence('zustand')],
      ['legend-list', path.join(shared, 'node_modules/@legendapp/list/LICENSE')],
    ]) fs.copyFileSync(source, path.join(notices, name + '.txt'));
  }
  main().catch(error => { console.error(error); process.exitCode = 1; });
}
