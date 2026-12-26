// Loads SailTube's TypeScript, NYC-Tron's built components and the pinned
// Expo Router into plain Node, with tests/react-native.cjs in place of React
// Native. Modules resolve the way bundle.cjs resolves them.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const Module = require('node:module');
const {compileFunction} = require('node:vm');
const {tronSubpaths} = require('../tools/tron-exports.cjs');

const [framework, tron] = process.argv.slice(2).map(x => path.resolve(x));
assert.ok(framework && tron, 'Usage: node tests/run.cjs <react-native-qnx> <nyc-tron-ui>');
const root = path.resolve(__dirname, '..');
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
const peer = path.join(root, 'src/tron/native-peer.tsx');

process.env.EXPO_OS = 'qnx';
process.env.EXPO_ROUTER_IMPORT_MODE = 'sync';
globalThis.IS_REACT_ACT_ENVIRONMENT = true;
globalThis.__DEV__ = false;
globalThis.requestAnimationFrame = callback => setImmediate(callback);
globalThis.cancelAnimationFrame = clearImmediate;

const React = require(sdk.resolve('react'));
const reactNative = require('./react-native.cjs')(React);
const loaded = new Map();

/** The route modules, shaped like Metro's `require.context` in app-ctx.js. */
function routeContext() {
  const dir = path.join(root, 'app');
  const keys = fs.readdirSync(dir, {recursive: true})
    .filter(file => /\.tsx$/.test(file))
    .map(file => './' + file.split(path.sep).join('/'));
  const context = key => load(path.join(dir, key));
  context.keys = () => keys;
  context.resolve = key => key;
  context.id = 'app';
  return {ctx: context};
}

// What Node loads itself (Expo Router and what it requires) resolves through
// the pinned adapter's resolver, the one bundle.cjs gives Metro, so the same
// QNX shims are in place here.
const {createExpoRouterResolveRequest} = require(path.join(adapter, 'resolver.js'));
const resolveQnx = createExpoRouterResolveRequest((context, name) => ({
  type: 'sourceFile',
  filePath: Module._resolveFilename(name, context.parent),
}));
// Expo's native-module layer is untranspiled ES modules that only Metro
// loads. Nothing in it is reachable without a native host.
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
// Metro turns an image into an asset id.
require.extensions['.png'] = module => {
  module.exports = 1;
};
const nodeLoad = Module._load;
Module._load = function (request, parent, isMain) {
  if (!parent || Module.isBuiltin(request)) return nodeLoad.call(this, request, parent, isMain);
  const substitute = substitutes[request];
  if (substitute) return substitute();
  // A deep import of a React Native source file gets the stand-in of that name.
  if (request.startsWith('react-native/Libraries/')) {
    const member = reactNative[path.basename(request)];
    return {__esModule: true, default: member, ...member};
  }
  // One React for the app, NYC-Tron and Expo Router.
  if (request === 'react' || request.startsWith('react/')) return nodeLoad.call(this, sdk.resolve(request), parent, isMain);
  // Metro prefers a file's `.native.js` variant on a native platform.
  const resolved = resolveQnx({parent}, request, 'qnx').filePath;
  const native = resolved.replace(/\.js$/, '.native.js');
  const file = native !== resolved && fs.existsSync(native) ? native : resolved;
  // Expo's own packages ship ES modules for Metro; load them like app source.
  if (/[\\/]node_modules[\\/]expo(?!-router)[^\\/]*[\\/]/.test(file) && /\.[jt]sx?$/.test(file)) return load(file);
  return nodeLoad.call(this, file, parent, isMain);
};

/** Loads one source file, transforming TypeScript, JSX and ES modules. */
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
    if (name === 'uniwind' && file.startsWith(uiDist)) return load(uniwind);
    if (name === 'app-ctx' || name.endsWith('/app-ctx')) return routeContext();
    if (name.startsWith('.')) {
      const source = path.resolve(path.dirname(file), name);
      const target = [source, source + '.ts', source + '.tsx', source + '.native.js', source + '.js', path.join(source, 'index.js')].find(
        candidate => fs.existsSync(candidate) && fs.statSync(candidate).isFile()
      );
      assert.ok(target, `${name} from ${file}`);
      // The adapter replaces this file for QNX: there is no ExpoLinking native module.
      if (/[\\/]expo-linking[\\/]build[\\/]ExpoLinking\.js$/.test(target)) return require(path.join(adapter, 'shims/expo-linking-native.js'));
      return load(target);
    }
    if (name === '@rn-qnx/expo-router-qnx') return require(path.join(adapter, 'index.js'));
    if (name.startsWith('expo-router')) return router(name);
    return file.startsWith(root) || file.startsWith(tron) ? sdk(name) : Module.createRequire(file)(name);
  };
  compileFunction(code, ['module', 'exports', 'require'], {filename: file})(module, module.exports, resolve);
  loaded.set(file, module.exports);
  return module.exports;
}

const renderer = sdk('react-test-renderer');
const flatten = style => (Array.isArray(style) ? Object.assign({}, ...style.map(flatten)) : style || {});

/** Mounts the whole app through the real Expo Router and returns ways to read and drive it. */
async function mountApp() {
  const {SailTubeApp} = load(path.join(root, 'src/SailTubeApp.tsx'));
  let tree;
  await renderer.act(async () => {
    tree = renderer.create(React.createElement(SailTubeApp));
  });
  const controls = () => tree.root.findAll(node => node.type === 'Pressable');
  return {
    tree,
    /** Runs an action and lets React and pending promises settle. */
    act: action => renderer.act(async () => {
      await action();
    }),
    /** Every string on screen, in reading order. */
    texts: () => tree.root.findAll(node => node.type === 'Text')
      .flatMap(node => node.children.filter(child => typeof child === 'string')),
    controls,
    find: type => tree.root.find(node => node.type === type),
    /** Presses the control whose accessible name starts with `label`. */
    press(label) {
      const control = controls().find(node => String(node.props.accessibilityLabel).startsWith(label));
      assert.ok(control, 'No control named ' + label);
      return this.act(() => control.props.onPress());
    },
    styleOf: node => flatten(typeof node.props.style === 'function' ? node.props.style({pressed: false}) : node.props.style),
  };
}

module.exports = {
  mountApp,
  /** The Expo Router instance the app uses. */
  router: router('expo-router').router,
  React,
  reactNative,
  /** Loads a SailTube module by its path from apps/sailtube. */
  app: file => load(path.join(root, file)),
};
