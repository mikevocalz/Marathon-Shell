// Loads the media apps' TypeScript, NYC-Tron's built components and the
// pinned Expo Router into plain Node, with tests/react-native.cjs in place of
// React Native and tests/legend-list.cjs in place of @legendapp/list. Modules
// resolve the way the Metro build resolves them. Adapted from
// apps/sailtube/tests/loader.cjs; `MEDIA_APP_ROOT` names the app whose
// routes `mountApp()` renders (apps/photos-rn or apps/camera-rn).
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const Module = require('node:module');
const {compileFunction} = require('node:vm');
const {tronSubpaths} = require('../tools/tron-exports.cjs');

const [framework, tron] = process.argv.slice(2).map(x => path.resolve(x));
assert.ok(framework && tron, 'Usage: node tests/<test>.cjs <react-native-qnx> <nyc-tron-ui>');
const shared = path.resolve(__dirname, '..');
const appRoot = process.env.MEDIA_APP_ROOT ? path.resolve(process.env.MEDIA_APP_ROOT) : shared;
const sdk = Module.createRequire(path.join(framework, 'package.json'));
const router = Module.createRequire(path.join(framework, 'apps/expo-router-example/package.json'));
const adapter = path.join(framework, 'packages/expo-router-qnx/src');
const babel = sdk('@babel/core');
const store = path.join(framework, 'node_modules/.pnpm');
const [typescript] = fs.readdirSync(store).filter(x => x.startsWith('@babel+plugin-transform-typescript@'));
const transformTypes = path.join(store, typescript, 'node_modules/@babel/plugin-transform-typescript');
const subpaths = tronSubpaths(tron);
const uniwind = path.join(tron, 'packages/ui/node_modules/uniwind/src/components/ScopedVariables/ScopedVariables.native.tsx');
const uiDist = path.join(tron, 'packages/ui/dist') + path.sep;
const peer = path.join(shared, 'src/tron/native-peer.tsx');

process.env.EXPO_OS = 'qnx';
process.env.EXPO_ROUTER_IMPORT_MODE = 'sync';
globalThis.IS_REACT_ACT_ENVIRONMENT = true;
globalThis.__DEV__ = false;
globalThis.requestAnimationFrame = callback => setImmediate(callback);
globalThis.cancelAnimationFrame = clearImmediate;

const React = require(sdk.resolve('react'));
const reactNative = require('./react-native.cjs')(React);
const legendList = require('./legend-list.cjs')(React);
const loaded = new Map();

function routeContext() {
  const dir = path.join(appRoot, 'app');
  const keys = fs.readdirSync(dir, {recursive: true})
    .filter(file => /\.tsx$/.test(file))
    .map(file => './' + file.split(path.sep).join('/'));
  const context = key => load(path.join(dir, key));
  context.keys = () => keys;
  context.resolve = key => key;
  context.id = 'app';
  return {ctx: context};
}

const {createExpoRouterResolveRequest} = require(path.join(adapter, 'resolver.js'));
const resolveQnx = createExpoRouterResolveRequest((context, name) => ({
  type: 'sourceFile',
  filePath: Module._resolveFilename(name, context.parent),
}));
const expoModulesCore = new Proxy(
  {
    requireOptionalNativeModule: () => null,
    Platform: {OS: 'qnx', select: options => options.qnx ?? options.native ?? options.default},
  },
  {
    get(target, name) {
      if (name in target || typeof name === 'symbol' || name === '__esModule' || name === 'default') return target[name];
      throw new Error('tests/loader.cjs has no expo-modules-core.' + String(name));
    },
  }
);
const substitutes = {
  'react-native': () => reactNative,
  'expo-router/_ctx': routeContext,
  'expo-modules-core': () => expoModulesCore,
  expo: () => expoModulesCore,
  'expo-constants': () => ({__esModule: true, default: {expoConfig: {}, manifest: null}, ExecutionEnvironment: {}}),
};
require.extensions['.png'] = module => {
  module.exports = 1;
};
const nodeLoad = Module._load;
Module._load = function (request, parent, isMain) {
  if (!parent || Module.isBuiltin(request)) return nodeLoad.call(this, request, parent, isMain);
  const substitute = substitutes[request];
  if (substitute) return substitute();
  if (request.startsWith('react-native/Libraries/')) {
    const member = reactNative[path.basename(request)];
    return {__esModule: true, default: member, ...member};
  }
  if (request === 'react' || request.startsWith('react/')) return nodeLoad.call(this, sdk.resolve(request), parent, isMain);
  const resolved = resolveQnx({parent}, request, 'qnx').filePath;
  const native = resolved.replace(/\.js$/, '.native.js');
  const file = native !== resolved && fs.existsSync(native) ? native : resolved;
  if (/[\\/]node_modules[\\/]expo(?!-router)[^\\/]*[\\/]/.test(file) && /\.[jt]sx?$/.test(file)) return load(file);
  return nodeLoad.call(this, file, parent, isMain);
};

const ours = file => file.startsWith(appRoot + path.sep) || file.startsWith(shared + path.sep);

function load(file) {
  if (loaded.has(file)) return loaded.get(file);
  const module = {exports: {}};
  loaded.set(file, module.exports);
  const plugins = [
    [sdk.resolve('@babel/plugin-transform-react-jsx'), {runtime: 'automatic'}],
    sdk.resolve('@babel/plugin-transform-modules-commonjs'),
  ];
  if (/\.tsx?$/.test(file)) plugins.unshift([transformTypes, {isTSX: file.endsWith('.tsx')}]);
  const {code} = babel.transformFileSync(file, {configFile: false, babelrc: false, plugins});
  const resolve = name => {
    if (subpaths.has(name)) return load(subpaths.get(name));
    if (name === 'react-native') return file.startsWith(uiDist) ? load(peer) : reactNative;
    if (name === '@legendapp/list/react-native') return legendList;
    if (name === 'uniwind' && file.startsWith(uiDist)) return load(uniwind);
    if (name === 'app-ctx' || name.endsWith('/app-ctx')) return routeContext();
    if (name.startsWith('.')) {
      const source = path.resolve(path.dirname(file), name);
      const target = [source, source + '.ts', source + '.tsx', source + '.native.js', source + '.js', path.join(source, 'index.js')].find(
        candidate => fs.existsSync(candidate) && fs.statSync(candidate).isFile()
      );
      assert.ok(target, `${name} from ${file}`);
      if (/[\\/]expo-linking[\\/]build[\\/]ExpoLinking\.js$/.test(target)) return require(path.join(adapter, 'shims/expo-linking-native.js'));
      return load(target);
    }
    if (name === '@rn-qnx/expo-router-qnx') return require(path.join(adapter, 'index.js'));
    if (name.startsWith('expo-router')) return router(name);
    return ours(file) || file.startsWith(tron) ? sdk(name) : Module.createRequire(file)(name);
  };
  compileFunction(code, ['module', 'exports', 'require'], {filename: file})(module, module.exports, resolve);
  loaded.set(file, module.exports);
  return module.exports;
}

const renderer = sdk('react-test-renderer');
const flatten = style => (Array.isArray(style) ? Object.assign({}, ...style.map(flatten)) : style || {});

/** Reading and driving helpers over one rendered tree. */
function screenOf(tree) {
  const controls = () => tree.root.findAll(node => node.type === 'Pressable');
  return {
    tree,
    act: action => renderer.act(async () => {
      await action();
    }),
    /** Every string on screen, in reading order. */
    texts: () => tree.root.findAll(node => node.type === 'Text')
      .flatMap(node => node.children.filter(child => typeof child === 'string')),
    controls,
    has: testID => tree.root.findAll(node => node.props.testID === testID && typeof node.type === 'string').length > 0,
    labels: () => controls().map(node => String(node.props.accessibilityLabel)),
    /** Presses the control whose accessible name starts with `label`. */
    press(label) {
      const control = controls().find(node => String(node.props.accessibilityLabel).startsWith(label));
      assert.ok(control, 'No control named ' + label + '; saw ' + controls().map(n => n.props.accessibilityLabel).join(' | '));
      return this.act(() => control.props.onPress());
    },
    styleOf: node => flatten(typeof node.props.style === 'function' ? node.props.style({pressed: false}) : node.props.style),
    unmount: () => renderer.act(async () => tree.unmount()),
  };
}

/** Renders one element inside the dark Tron theme. */
async function render(element) {
  const {TronThemeProvider} = load(subpaths.get('@nyc-tron/ui/components/theme/TronThemeProvider'));
  const {tronDarkTheme} = load(subpaths.get('@nyc-tron/core/presets/tron'));
  let tree;
  await renderer.act(async () => {
    tree = renderer.create(React.createElement(TronThemeProvider, {theme: tronDarkTheme, colorScheme: 'dark'}, element));
  });
  return screenOf(tree);
}

/** Mounts the app at MEDIA_APP_ROOT through the real Expo Router. */
async function mountApp(component) {
  const entry = load(path.join(appRoot, 'src/App.tsx'));
  let tree;
  await renderer.act(async () => {
    tree = renderer.create(React.createElement(entry[component ?? 'App']));
  });
  return screenOf(tree);
}

/** Fakes for the Nitro classes: `install({MediaLibrary: class {...}})`. Absent names stay unregistered. */
function installNative(classes) {
  globalThis.NitroModulesProxy = {
    hasHybridClass: name => name in classes,
    getHybridClass: name => classes[name],
  };
}
function uninstallNative() {
  delete globalThis.NitroModulesProxy;
}

module.exports = {
  render,
  mountApp,
  installNative,
  uninstallNative,
  React,
  reactNative,
  legendList,
  router: router('expo-router').router,
  /** Loads a module by path from apps/media-shared. */
  shared: file => load(path.join(shared, file)),
  /** Loads a module by path from the app at MEDIA_APP_ROOT. */
  app: file => load(path.join(appRoot, file)),
};
