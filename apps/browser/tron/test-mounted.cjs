// Host-only component test. The RN primitives are test-renderer host nodes.
// Render NYC-Tron's installed IconButton, native provider, Uniwind variables,
// the real Zustand store and the app's action handlers without loading Qt.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {createRequire} = require('node:module');
const {compileFunction} = require('node:vm');
const [framework, tron] = process.argv.slice(2).map(x => path.resolve(x));
const sdk = createRequire(path.join(framework,'package.json'));
const react = sdk('react');
const {create, act} = sdk('react-test-renderer');
const babel = sdk('@babel/core');
const store = path.join(framework,'node_modules/.pnpm');
const ts = fs.readdirSync(store).filter(x=>x.startsWith('@babel+plugin-transform-typescript@'));
assert.equal(ts.length,1);
const transformTypes = path.join(store,ts[0],'node_modules/@babel/plugin-transform-typescript');
const uniwind = path.join(tron,'packages/ui/node_modules/uniwind/src/components/ScopedVariables/ScopedVariables.native.tsx');
const mounted = new Map();
const platform = {OS:'marathon'};
let Browser;
const rn = {
  AppRegistry:{registerComponent:(name, make) => {
    assert.equal(name,'MarathonBrowser');
    Browser = make();
  }},
  Platform:platform, View:'View', Text:'Text', Image:'Image', Pressable:'Pressable',
  ScrollView:'ScrollView', Modal:'Modal',
  useColorScheme:() => null, useWindowDimensions:()=>({width:540,height:1140}),
  binaryToBase64:bytes => Buffer.from(bytes).toString('base64'),
};
function read(file) {
  if (mounted.has(file)) return mounted.get(file);
  const module = {exports:{}};
  const plugins = [sdk.resolve('@babel/plugin-transform-react-jsx'),sdk.resolve('@babel/plugin-transform-modules-commonjs')];
  if (/\.tsx?$/.test(file)) plugins.unshift([transformTypes,{isTSX:file.endsWith('.tsx')}]);
  const {code} = babel.transformFileSync(file,{configFile:false,babelrc:false,plugins});
  function resolve(name) {
    if (name==='react-native') return read(path.join(__dirname,'native-peer.js'));
    if (name.startsWith('react-native/Libraries/')) {
      const symbol = name.split('/').pop();
      assert(Object.hasOwn(rn,symbol),symbol);
      return symbol==='AppRegistry' ? rn : rn[symbol];
    }
    if (name==='uniwind') return read(uniwind);
    if (name.startsWith('@nyc-tron/')) {
      const [scope,pkg,...members] = name.split('/');
      const dir = path.join(tron,'packages',pkg);
      const manifest = require(path.join(dir,'package.json'));
      assert.equal(manifest.name,scope+'/'+pkg);
      const entry = manifest.exports['./'+members.join('/')];
      if (name==='@nyc-tron/ui/components/overlays/Sheet') assert.ok(entry.qnx,'QNX sheet required');
      const native = entry.qnx || entry['react-native'];
      return read(path.join(dir,native));
    }
    if (name.startsWith('.')) {
      const source = path.resolve(path.dirname(file),name);
      const target = [source,source+'.js',source+'.ts'].find(p=>fs.existsSync(p));
      assert(target,source);
      return read(target);
    }
    return sdk(name);
  }
  compileFunction(code,['module','exports','require','__DEV__'],{filename:file})(module,module.exports,resolve,false);
  mounted.set(file,module.exports);
  return module.exports;
}

async function main() {
  globalThis.IS_REACT_ACT_ENVIRONMENT = true;
  const emitted = [];
  globalThis.marathonBrowserAction = (name,revision) => emitted.push([name,revision]);
  read(path.join(__dirname,'index.js'));
  let tree;
  await act(async()=>{ tree = create(react.createElement(Browser)); });
  assert.equal(tree.root.findAllByType('Pressable').length,0);
  let revision = 0;
  for (const width of [220,320,480,640]) {
    for (const dark of [false,true]) {
      for (const [recoveryKind,label] of [[1,'Try again'],[2,'Reload']]) {
        await act(async()=>globalThis.marathonUpdateBrowser({width,height:56,dark,recoveryKind,revision:++revision}));
        const controls = tree.root.findAllByType('Pressable');
        assert.equal(controls.length,1);
        assert.equal(controls[0].props.accessibilityLabel,label);
        const style = Object.assign({},...controls[0].props.style({pressed:false}));
        assert.equal(style.width,width);
        assert.equal(style.height,56);
        await act(async()=>controls[0].props.onPress());
        assert.deepEqual(emitted.splice(0),[['recoverPage',revision]]);
      }
      const model = {width,height:56,dark,recoveryKind:0,submitKind:0,matchCount:3,matchPosition:1,switchTab:true,revision:++revision};
      for (const [submitKind,count,labels] of [
        [1,0,['Search the web']],
        [2,0,['Go to address']],
        [1,2,['Review 2 matches','Search the web']],
      ]) {
        await act(async()=>globalThis.marathonUpdateBrowser({...model,submitKind,matchCount:count,matchPosition:0}));
        const actions = tree.root.findAllByType('Pressable');
        assert.deepEqual(actions.map(k=>k.props.accessibilityLabel),labels);
        await act(async()=>actions.at(-1).props.onPress());
        assert.deepEqual(emitted.splice(0),[['submitAddress',revision]]);
      }
      await act(async()=>globalThis.marathonUpdateBrowser(model));
      const keys = tree.root.findAllByType('Pressable');
      assert.deepEqual(keys.map(k=>k.props.accessibilityLabel),['Edit search','Switch to tab, 1 of 3','Next match']);
      const styles = keys.map(key=>Object.assign({},...key.props.style({pressed:false})));
      assert(styles.every(s=>s.width>=44 && s.height>=44));
      assert.equal(styles.reduce((n,s)=>n+s.width,0)+16,width);
      for (const key of keys) await act(async()=>key.props.onPress());
      assert.deepEqual(emitted.splice(0),[['cancelMatch',revision],['acceptMatch',revision],['previewMatch',revision]]);
      await act(async()=>globalThis.marathonUpdateBrowser({...model,matchPosition:2,revision:++revision}));
      const second = tree.root.findAllByType('Pressable')[1];
      assert.notEqual(second,keys[1], 'press target reused after the result changed');
      assert.equal(second.props.accessibilityLabel,'Switch to tab, 2 of 3');
      await act(async()=>second.props.onPress());
      assert.deepEqual(emitted.splice(0),[['acceptMatch',revision]]);
      await act(async()=>globalThis.marathonUpdateBrowser({...model,matchCount:0,matchPosition:0}));
      assert.equal(tree.root.findAllByType('Pressable').length,0);
    }
  }
  for (const width of [320,480,620]) {
    for (const dark of [false,true]) {
      await act(async()=>globalThis.marathonUpdateBrowser({width,height:260,start:true,startFocus:6,tabCount:12,dark,revision:++revision}));
      const controls = tree.root.findAllByType('Pressable');
      assert.deepEqual(controls.map(x=>x.props.accessibilityLabel),
        ['Google','YouTube','Figma','Mobbin','Search or enter URL','History','Bookmarks','New tab','Tabs, 12 open','More']);
      for (const control of controls) {
        const style = Object.assign({},...control.props.style({pressed:false}));
        assert.equal(style.borderWidth,control.props.accessibilityLabel==="History"?3:0);
        assert(style.width>=44 && style.height>=44 && style.left>=0 && style.left+style.width<=width && style.top+style.height<=260);
        await act(async()=>control.props.onPress());
      }
      assert.deepEqual(emitted.splice(0),['google','youtube','figma','mobbin','address','history','bookmarks','newTab','tabs','more'].map(name=>[name,revision]));
      await act(async()=>globalThis.marathonUpdateBrowser({start:false,submitKind:1,revision:++revision}));
      assert.equal(tree.root.findAllByType('Pressable').length,1);
    }
  }
  const panelJson=JSON.stringify({title:'Menu',rows:[
    {label:'New tab',detail:'',disabled:false},
    {label:'Forward',detail:'No next page',disabled:true},
  ]});
  await act(async()=>globalThis.marathonUpdateBrowser({panelJson,start:false,revision:++revision}));
  // Run the same RN peer as Metro. A mounted export with ignored className
  // props would leave the sheet transparent and the rows below target size.
  const flatten=style=>Object.assign({},...([style].flat(Infinity).filter(Boolean)));
  const {tronDarkTheme,tronLightTheme}=read(path.join(tron,'packages/core/dist/presets/tron.js'));
  for (const dark of [false,true]) {
    await act(async()=>globalThis.marathonUpdateBrowser({dark}));
    const {colors}=dark?tronDarkTheme:tronLightTheme;
    const title=tree.root.findAllByType('Text').find(node=>node.props.accessibilityRole==='header');
    assert.equal(flatten(title.props.style).color,colors.text);
    const surface=tree.root.findAllByType('View').map(node=>flatten(node.props.style))
      .find(style=>style.width==='100%' && style.maxHeight==='100%');
    assert.equal(surface.flexShrink,1,'keep the sheet header visible when scrolling long lists');
    assert.equal(surface.maxWidth,720);
    assert.equal(surface.alignSelf,'center');
    assert.equal(flatten(tree.root.findAllByType('View').find(node=>node.props.accessibilityLabel==='Menu').props.style).backgroundColor,colors.surfaceRaised);
    assert.equal(flatten(tree.root.findByType('ScrollView').props.contentContainerStyle).paddingBottom,24);
    const row=tree.root.findAllByType('Pressable').find(node=>node.props.accessibilityLabel==='New tab');
    const style=pressed=>flatten(row.props.style({pressed}));
    assert.equal(style(false).minHeight,44);
    assert.equal(style(false).outlineWidth,undefined);
    assert.equal(style(true).opacity,0.8);
    await act(async()=>row.props.onFocus());
    assert.equal(style(false).outlineColor,colors.focus);
    await act(async()=>row.props.onBlur());
    assert.equal(style(false).outlineWidth,undefined);
  }
  const panelKeys=tree.root.findAllByType('Pressable');
  const labeled=panelKeys.filter(key=>key.props.accessibilityLabel);
  assert.deepEqual(labeled.map(key=>key.props.accessibilityLabel),['Close','New tab','Forward, No next page']);
  assert.equal(labeled.at(-1).props.disabled,true);
  await act(async()=>labeled.find(key=>key.props.accessibilityLabel==='New tab').props.onPress());
  await act(async()=>labeled.find(key=>key.props.accessibilityLabel==='Close').props.onPress());
  assert.deepEqual(emitted.splice(0),[['panelPick:0',revision],['panelClose',revision]]);
  const tabs=JSON.stringify({title:'Tabs',rows:[{label:'Private tab 1',selected:true,removeLabel:'Close tab 1'}]});
  await act(async()=>globalThis.marathonUpdateBrowser({panelJson:tabs,revision:++revision}));
  const tabKeys=tree.root.findAllByType('Pressable');
  assert.equal(tabKeys.find(key=>key.props.accessibilityLabel==='Private tab 1').props.accessibilityState.selected,true);
  await act(async()=>tabKeys.find(key=>key.props.accessibilityLabel==='Close tab 1').props.onPress());
  assert.deepEqual(emitted.splice(0),[['panelRemove:0',revision]]);
  await act(async()=>globalThis.marathonUpdateBrowser({panelJson:'',start:false,recoveryKind:0,submitKind:0,matchCount:0,revision:++revision}));
  assert.equal(tree.root.findAllByType('Pressable').length,0);
  await act(async()=>tree.unmount());
  console.log('PASS Marathon Tron search and QNX panel surface, four widths, both appearances and versioned dispatch');
}
main().catch(error=>{ console.error(error); process.exitCode=1; });
