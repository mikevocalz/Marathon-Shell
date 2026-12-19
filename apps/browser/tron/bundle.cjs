/* Run with the framework's pinned workspace and a built NYC-Tron core. */
const {createRequire} = require('node:module');
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const [framework, tron, output] = process.argv.slice(2).map(p => path.resolve(p));
const sdk = createRequire(path.join(framework, 'package.json'));
const modules = path.join(framework, 'node_modules');
const store = path.join(modules,'.pnpm');
const pinned = name => {
  const paths = fs.readdirSync(store).filter(p=>p.startsWith(name));
  if (paths.length !== 1) throw new Error('Expected exactly one '+name);
  return path.join(store,paths[0],'node_modules');
};
process.env.SHURI_RN_BABEL_PRESET = path.join(pinned('@react-native+babel-preset@0.88.1_'),'@react-native/babel-preset');
const compiler = path.join(pinned('hermes-compiler@260318099.0.5'),'hermes-compiler/hermesc',
    process.platform==='darwin'?'osx-bin':'linux64-bin','hermesc');
// Release the Metro graph before starting the native Hermes compiler.
if (process.argv[5] !== '--metro') {
  execFileSync(process.execPath,[...process.execArgv,__filename,framework,tron,output,'--metro'],{stdio:'inherit'});
  const js=path.join(output,'MarathonBrowser.js');
  const hbc=path.join(output,'MarathonBrowser.hbc');
  const temp = fs.mkdtempSync(path.join(output,'.hermes-'));
  try {
    const pending=path.join(temp,'MarathonBrowser.hbc');
    execFileSync(compiler,['-O','-emit-binary','-out',pending,js],{stdio:'inherit'});
    const bytes=fs.statSync(pending).size;
    if (bytes===0 || bytes>2097152) throw new Error('Marathon bundle outside native size limit');
    fs.renameSync(pending,hbc);
  } finally {
    fs.rmSync(temp,{recursive:true,force:true});
  }
  console.log('PASS Marathon platform, QNX component overrides and Hermes bytecode',fs.statSync(hbc).size);
}
else {
const metro = sdk('metro');
const {getMarathonMetroConfig, MARATHON_PLATFORM} = sdk('./packages/metro-config-marathon');
const core = path.join(tron, 'packages/core/dist');
const ui = path.join(tron, 'packages/ui/dist');
const uniwind = fs.realpathSync(path.join(tron, 'packages/ui/node_modules/uniwind'));
const registry = JSON.parse(fs.readFileSync(path.join(tron,'registry/components.json'), 'utf8'));
const subpaths = new Map();
for (const [pkg, names] of [
  ['core', ['theme','presets/tron']],
  ['ui', ['components/IconButton','components/List','components/overlays/Sheet','components/theme/TronThemeProvider']],
]) {
  const dir = path.join(tron,'packages',pkg);
  const manifest = JSON.parse(fs.readFileSync(path.join(dir,'package.json'),'utf8'));
  for (const subpath of names) {
    const key = manifest.name + '/' + subpath;
    if (pkg==='ui' && !registry.items.some(item=>item.preferred && item.importPath===key))
      throw new Error('Unregistered NYC-Tron component '+key);
    const entry = manifest.exports['./'+subpath];
    if (subpath==='components/overlays/Sheet' && !entry?.qnx)
      throw new Error('Use the NYC-Tron UI build with the QNX Sheet export for Marathon.');
    const target = entry?.qnx || entry?.['react-native'];
    if (!target) throw new Error('Missing React Native export '+key);
    subpaths.set(key,path.join(dir,target));
  }
}
const config = getMarathonMetroConfig(__dirname, {
  watchFolders:[__dirname,path.resolve(__dirname,"../components"),framework,core,ui,uniwind], maxWorkers:1,
  resolver:{useWatchman:false,nodeModulesPaths:[path.join(framework,'apps/rn-playground/node_modules'),modules],disableHierarchicalLookup:false},
});
const resolve = config.resolver.resolveRequest;
const selected = new Set();
config.resolver.resolveRequest = (ctx, name, platform) => {
  if (subpaths.has(name)) {
    selected.add(name);
    return {type:'sourceFile',filePath:subpaths.get(name)};
  }
  if (ctx.originModulePath.startsWith(ui+path.sep)) {
    if (name==='react-native') return {type:'sourceFile',filePath:path.join(__dirname,'native-peer.js')};
    // The optional Uniwind peer is used only for ScopedVariables. Include the
    // installed native implementation without bringing in its style compiler.
    if (name==='uniwind') {
      selected.add('ScopedVariables');
      return {type:'sourceFile',filePath:path.join(uniwind,'src/components/ScopedVariables/ScopedVariables.native.tsx')};
    }
  }
  // Pin the component packages and the Expo-free Marathon host to one React.
  if (name==='react' || name.startsWith('react/')) ctx={...ctx,originModulePath:path.join(__dirname,'index.js')};
  const result=resolve(ctx,name,platform);
  if (result.filePath?.includes('/packages/react-native-marathon/Libraries/Utilities/Platform.js'))
    selected.add('marathon');
  if (result.filePath?.includes('/packages/react-native-qnx/Libraries/')) selected.add('qnx-views');
  return result;
};
async function main() {
  fs.mkdirSync(output,{recursive:true});
  const js=path.join(output,'MarathonBrowser.js');
  if (MARATHON_PLATFORM!=='marathon') throw new Error('Missing Marathon platform');
  await metro.runBuild(config,{entry:'index.js',out:js,platform:MARATHON_PLATFORM,
    minify:true,dev:false,sourceMap:false});
  if (!selected.has('marathon') || !selected.has('qnx-views')) throw new Error('Unexpected renderer graph');
  for (const key of [...subpaths.keys(),'ScopedVariables']) {
    if (!selected.has(key)) throw new Error('Missing native component '+key);
  }
  console.log('Verified native resolution',Array.from(selected).join(', '));
  const notices = path.join(output,'notices');
  fs.mkdirSync(notices,{recursive:true});
  for (const [name,source] of [
    ['NYC-Tron',path.join(tron,'LICENSE')],
    ['uniwind',path.join(uniwind,'LICENSE')],
    ['base64-js',path.join(pinned('base64-js@1.5.1'),'base64-js/LICENSE')],
  ]) fs.copyFileSync(source,path.join(notices,name+'.txt'));
 }
main().catch(error=>{console.error(error);process.exitCode=1});
}
