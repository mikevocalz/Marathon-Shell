// Match the Metro public subpaths and the platform implementation selected by
// React Native QNX. Run the native ABI build separately via export-sdk.py.
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const assert = require('node:assert/strict');
const [framework, tron, output] = process.argv.slice(2).map(x=>path.resolve(x));
const modules = path.join(framework,'node_modules');
const ui = path.join(tron,'packages/ui/dist');
const types = path.join(modules,'react-native/types_generated');
const config = {
  compilerOptions:{
    allowJs:true, checkJs:true, strict:true, noEmit:true, target:'ES2022', module:'preserve',
    moduleResolution:'bundler', allowImportingTsExtensions:true, jsx:'react-jsx',
    esModuleInterop:true, skipLibCheck:true, types:[],
    paths:{
      react:[path.join(modules,'@types/react/index.d.ts')],
      'react/*':[path.join(modules,'@types/react/*')],
      'react-native':[path.join(types,'index.d.ts')],
      'react-native/*':[path.join(types,'*')],
      'react-native/Libraries/Utilities/Platform':[path.join(framework,'packages/react-native-marathon/Libraries/Utilities/Platform.js')],
      zustand:[path.join(modules,'zustand/index.d.ts')],
      '@nyc-tron/ui/components/theme/TronThemeProvider':[path.join(ui,'components/theme/TronThemeProvider.native.d.ts')],
      '@nyc-tron/ui/*':[path.join(ui,'*')],
      '@nyc-tron/core/*':[path.join(tron,'packages/core/dist/*')],
    },
  },
  files:['index.js','native-peer.js','dock-art.js','dock.js','binary-to-base64.d.ts','dock-contract.d.ts'].map(x=>path.join(__dirname,x)),
};
fs.mkdirSync(output,{recursive:true});
const project = path.join(output,'types.json');
fs.writeFileSync(project,JSON.stringify(config,null,2));
const run = (file, args) => execFileSync(file,args,{cwd:__dirname,stdio:'inherit'});
run(path.join(modules,'.bin/tsc'),['--noEmit','-p',project]);
run(process.execPath,['--test','dock.test.cjs']);
run(process.execPath,['test-mounted.cjs',framework,tron]);

const qnx = path.resolve(__dirname,'../..');
const cmake = fs.readFileSync(path.join(qnx,'CMakeLists.txt'),'utf8');
const dock = fs.readFileSync(path.join(__dirname,'../BrowserDock.qml'),'utf8');
const host = fs.readFileSync(path.join(__dirname,'FabricBar.cpp'),'utf8');
assert.match(cmake,/CMAKE_SYSTEM_NAME STREQUAL "QNX" AND NOT R1_MARATHON_SDK/);
assert.match(dock,/board\.testing === true && !dock\.tronReady/);
assert.match(host,/dynamic_cast<BrowserBar \*>\(bar\)/,
  'native updates must reject a stale or foreign QObject instead of casting it unchecked');
console.log('PASS QNX images require the NYC-Tron SDK and keep QML dock art in host fixtures');
