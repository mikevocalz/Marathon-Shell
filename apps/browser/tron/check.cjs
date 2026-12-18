const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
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
  files:['index.js','native-peer.js','contract.d.ts'].map(x=>path.join(__dirname,x)),
};
fs.mkdirSync(output,{recursive:true});
const project = path.join(output,'types.json');
fs.writeFileSync(project,JSON.stringify(config,null,2));
const run = (file, args) => execFileSync(file,args,{cwd:__dirname,stdio:'inherit'});
run(path.join(modules,'.bin/tsc'),['--noEmit','-p',project]);
run(process.execPath,['test-mounted.cjs',framework,tron]);

const cmake = fs.readFileSync(path.resolve(__dirname,'../CMakeLists.txt'),'utf8');
if (!/CMAKE_SYSTEM_NAME STREQUAL "QNX".*SHURI_RN_ROOT.*SHURI_TRON_ROOT/s.test(cmake))
  throw new Error('QNX browser builds must require the React Native and NYC-Tron roots');
const graph = cmake.indexOf('set(RNQNX_BUILD_REACT_QNX ON');
const hermes = cmake.indexOf('set(RNQNX_BUILD_HERMES_QNX ON');
const mount = cmake.indexOf('add_subdirectory("${SHURI_RN_ROOT}"');
if (graph < 0 || hermes < 0 || mount < 0 || graph > mount || hermes > mount)
  throw new Error('QNX browser builds must enable Hermes and the full React host before mounting the workspace');
console.log('PASS QNX browser build requires the NYC-Tron Fabric inputs');
