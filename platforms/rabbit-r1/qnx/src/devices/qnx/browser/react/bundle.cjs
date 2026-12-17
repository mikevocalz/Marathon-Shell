/* Run with the framework's pinned workspace and a built NYC-Tron core. */
const {createRequire} = require('node:module');
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const [framework, tron, output] = process.argv.slice(2).map(p => path.resolve(p));
const sdk = createRequire(path.join(framework, 'package.json'));
const metro = sdk('metro');
const {getMarathonMetroConfig, MARATHON_PLATFORM} = sdk('./packages/metro-config-marathon');
const modules = path.join(framework, 'node_modules');
const store = path.join(modules,'.pnpm');
const pinned = name => {
  const paths = fs.readdirSync(store).filter(p=>p.startsWith(name));
  if (paths.length !== 1) throw new Error('Expected exactly one '+name);
  return path.join(store,paths[0],'node_modules');
};
process.env.R1_RN_BABEL_PRESET = path.join(pinned('@react-native+babel-preset@0.88.1_'),'@react-native/babel-preset');
const compiler = path.join(pinned('hermes-compiler@260318099.0.5'),'hermes-compiler/hermesc',
    process.platform==='darwin'?'osx-bin':'linux64-bin','hermesc');
const core = path.join(tron, 'packages/core/dist');
const config = getMarathonMetroConfig(__dirname, {
  watchFolders:[__dirname,framework,core], maxWorkers:2,
  resolver:{useWatchman:false,nodeModulesPaths:[path.join(framework,'apps/rn-playground/node_modules'),modules],disableHierarchicalLookup:false},
});
const resolve = config.resolver.resolveRequest;
const selected = new Set();
config.resolver.resolveRequest = (ctx, name, platform) => {
  if (name==='marathon-tron') return {type:'sourceFile',filePath:path.join(core,'presets/tron.js')};
  const result=resolve(ctx,name,platform);
  if (result.filePath?.includes('/packages/react-native-marathon/Libraries/Utilities/Platform.js'))
    selected.add('marathon');
  if (result.filePath?.includes('/packages/react-native-qnx/Libraries/')) selected.add('qnx-views');
  return result;
};
async function main() {
  fs.mkdirSync(output,{recursive:true});
  const js=path.join(output,'MarathonBrowser.js');
  const hbc=path.join(output,'MarathonBrowser.hbc');
  if (MARATHON_PLATFORM!=='marathon') throw new Error('Missing Marathon platform');
  await metro.runBuild(config,{entry:'index.js',out:js,platform:MARATHON_PLATFORM,
    minify:true,dev:false,sourceMap:false});
  if (!selected.has('marathon') || !selected.has('qnx-views')) throw new Error('Unexpected renderer graph');
  execFileSync(compiler,['-O','-emit-binary','-out',hbc,js],{stdio:'inherit'});
  console.log('PASS Marathon platform, QNX component overrides and Hermes bytecode',fs.statSync(hbc).size);
}
main().catch(error=>{console.error(error);process.exitCode=1});
