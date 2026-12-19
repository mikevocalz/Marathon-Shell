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
  ActivityIndicator:'ActivityIndicator',flattenStyle:style=>Object.assign({},...[style].flat(Infinity)),
  useColorScheme:() => null, useWindowDimensions:()=>({width:480,height:640}),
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
  const sources = new Set();
  let expectedRevision = 0;
  globalThis.marathonBrowserAction = (name,revision) => {
    assert.equal(revision,expectedRevision);
    emitted.push(name);
  };
  read(path.join(__dirname,'index.js'));
  let tree;
  const scrolls=[];
  await act(async()=>{ tree = create(react.createElement(Browser),{
    createNodeMock:node=>node.type==='ScrollView'?{scrollTo:command=>scrolls.push(command)}:null,
  }); });
  for (const [width,height,night,page,busy] of [[220,44,false,false,false],[262,44,true,true,true],
    [440,88,true,false,false],[524,88,false,true,false]]) {
    const model = {width,height,page,busy,back:true,next:false,tabCount:7,dark:night,focusIndex:3};
    await act(async()=>globalThis.marathonUpdateBrowser(model));
    const controls = tree.root.findAllByType('Pressable');
    assert.equal(controls.length,5);
    assert.deepEqual(controls.map(c=>c.props.accessibilityLabel), page
      ? ['Back','Forward',busy?'Stop loading':'Reload','Tabs, 7 open','More']
      : ['History','Bookmarks','New tab','Tabs, 7 open','More']);
    const styles = controls.map(c=>Object.assign({},...c.props.style({pressed:false})));
    assert.equal(styles.reduce((n,s)=>s.width+n,0),width);
    assert(styles.every(s=>s.height===height));
    assert(styles[3].borderWidth>0 && !styles[1].borderWidth);
    assert.equal(controls[1].props.disabled, page);
    const icons = tree.root.findAllByType('Image');
    assert.equal(icons.length,4);
    for (const image of icons) {
      assert.match(image.props.source.uri,/^data:image\/svg\+xml;base64,/);
      sources.add(image.props.source.uri);
      const svg = Buffer.from(image.props.source.uri.split(',')[1],'base64').toString();
      assert(svg.includes('<path d="M') && !svg.includes('undefined'));
    }
    const before = emitted.length;
    await act(async()=>controls[2].props.onPress());
    assert.equal(emitted.length,before+1);
    assert.equal(emitted.at(-1),page ? (busy?'stop':'reload') : 'new');
  }
  for (const [width,height] of [[220,44],[440,44],[440,88],[524,88]]) {
    await act(async()=>globalThis.marathonUpdateBrowser({width,height,page:true,busy:false,retry:true,revision:++expectedRevision}));
    const keys = tree.root.findAllByType('Pressable');
    assert.equal(keys.length,5);
    assert.equal(keys[2].props.accessibilityLabel,'Try again');
    assert.equal(keys[2].findAllByType('Text').some(t=>t.props.children==='Retry'),height>=72 && width>=360);
    const before = emitted.length;
    await act(async()=>keys[2].props.onPress());
    assert.deepEqual(emitted.slice(before),['reload']);
    await act(async()=>globalThis.marathonUpdateBrowser({retry:false,revision:++expectedRevision}));
    const reload = tree.root.findAllByType('Pressable')[2];
    assert.notEqual(reload,keys[2]);
    assert.equal(reload.props.accessibilityLabel,'Reload');
  }
  for (const [width,height,dark] of [[220,44,false],[440,64,true],[524,88,false]]) {
    for (const [matchCount,matchPosition,switchTab,labels,commands,submitKind=0] of [
      [2,0,false,['Review 2 matches','Search the web'],['previewMatch','submitAddress'],1],
      [1,0,false,['Review 1 match','Go to address'],['previewMatch','submitAddress'],2],
      [1,0,false,['Review 1 match'],['previewMatch']],
      [2,0,true,['Review 2 matches'],['previewMatch']],
      [2,1,true,['Edit search','Switch to tab, 1 of 2','Next match'],['cancelMatch','acceptMatch','previewMatch']],
      [1,1,false,['Edit search','Open page, 1 of 1'],['cancelMatch','acceptMatch']],
      [8,8,false,['Edit search','Open page, 8 of 8','Next match'],['cancelMatch','acceptMatch','previewMatch']],
    ]) {
      await act(async()=>globalThis.marathonUpdateBrowser({width,height,dark,submitKind,matchCount,matchPosition,switchTab,revision:++expectedRevision}));
      const keys = tree.root.findAllByType('Pressable');
      assert.deepEqual(keys.map(key=>key.props.accessibilityLabel),labels);
      const styles = keys.map(key=>Object.assign({},...key.props.style({pressed:false})));
      assert(styles.every(s=>s.width>=44 && s.height>=44));
      assert.equal(styles.reduce((n,s)=>n+s.width,0)+8*(keys.length-1),width);
      if (matchPosition) assert.notEqual(styles[0].backgroundColor,styles[1].backgroundColor);
      const before = emitted.length;
      for (const key of keys) await act(async()=>key.props.onPress());
      assert.deepEqual(emitted.slice(before),commands);
      if (matchPosition === 1 && matchCount === 2) {
        await act(async()=>globalThis.marathonUpdateBrowser({matchPosition:2,revision:++expectedRevision}));
        const second = tree.root.findAllByType('Pressable')[1];
        assert.notEqual(second,keys[1], 'press target reused after the result changed');
        assert.equal(second.props.accessibilityLabel,'Switch to tab, 2 of 2');
        await act(async()=>second.props.onPress());
        assert.equal(emitted.at(-1),'acceptMatch');
      }
    }
    await act(async()=>globalThis.marathonUpdateBrowser({matchCount:0,matchPosition:0,switchTab:false}));
    assert.equal(tree.root.findAllByType('Pressable').length,5);
  }
  for (const width of [220,300,429,430,440,524]) {
    await act(async()=>globalThis.marathonUpdateBrowser({width,addressKeys:true,submitKind:0,revision:++expectedRevision}));
    const keys = tree.root.findAllByType('Pressable');
    const styles = keys.map(k=>Object.assign({},...k.props.style({pressed:false})));
    assert.equal(keys.length,width >= 430 ? 7 : width >= 378 ? 6 : width >= 326 ? 5 : width >= 266 ? 4 : 3);
    assert(styles.every(s=>s.width>=44 && s.height>=44));
    assert.equal(styles.reduce((sum,s)=>sum+s.width,0)+8*(keys.length-1),width);
    assert.equal(keys[0].props.accessibilityLabel,'Insert HTTPS prefix');
    const before = emitted.length;
    for (const key of keys) await act(async()=>key.props.onPress());
    assert.deepEqual(emitted.slice(before),['keyHttps','keyWww','keyCom','keyOrg','keyNet','keyHyphen','keyAt'].slice(0,keys.length));
  }
  for (const width of [220,221,239,280,319,440,524,640]) {
    for (const [submitKind,label] of [[1,'Search the web'],[2,'Go to address']]) {
      await act(async()=>globalThis.marathonUpdateBrowser({width,addressKeys:true,submitKind,matchCount:0,revision:++expectedRevision}));
      const keys = tree.root.findAllByType('Pressable');
      assert.equal(keys.at(-1).props.accessibilityLabel,label);
      assert.equal(keys[0].props.accessibilityLabel,'Insert HTTPS prefix');
      const styles = keys.map(k=>Object.assign({},...k.props.style({pressed:false})));
      assert(styles.every(s=>s.width>=44 && s.height>=44));
      assert.equal(styles.reduce((sum,s)=>sum+s.width,0)+8*(keys.length-1),width);
      assert.notEqual(styles[0].backgroundColor,styles.at(-1).backgroundColor);
      const before = emitted.length;
      await act(async()=>keys.at(-1).props.onPress());
      assert.deepEqual(emitted.slice(before),['submitAddress']);
    }
  }
  const sheet = JSON.stringify({
    title:'Tabs',
    rows:[
      {label:'Start page',detail:'',selected:true,removable:true,removeLabel:'Close tab Start page'},
      {label:'New tab',detail:'',selected:false,removable:false},
    ],
  });
  await act(async()=>globalThis.marathonUpdateBrowser({sheetJson:sheet,addressKeys:false,revision:++expectedRevision}));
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
    assert.equal(flatten(tree.root.findAllByType('View').find(node=>node.props.accessibilityLabel==='Tabs').props.style).backgroundColor,colors.surfaceRaised);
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
  const sheetKeys = tree.root.findAllByType('Pressable');
  assert.deepEqual(sheetKeys.map(key=>key.props.accessibilityLabel).filter(Boolean),
    ['Close','Start page','Close tab Start page','New tab']);
  assert.equal(sheetKeys.find(key=>key.props.accessibilityLabel==='Start page').props.accessibilityState.selected,true);
  assert.equal(sheetKeys.find(key=>key.props.accessibilityLabel==='New tab').props.accessibilityState.selected,false);
  const beforeSheet = emitted.length;
  await act(async()=>sheetKeys.find(key=>key.props.accessibilityLabel==='Start page').props.onPress());
  await act(async()=>sheetKeys.find(key=>key.props.accessibilityLabel==='Close tab Start page').props.onPress());
  assert.deepEqual(emitted.slice(beforeSheet),['sheetPick:0','sheetRemove:0']);
  const history={title:'History',rows:Array.from({length:8},(_,i)=>({label:String(i)}))};
  await act(async()=>globalThis.marathonUpdateBrowser({sheetJson:JSON.stringify(history),revision:++expectedRevision}));
  const layout=height=>({nativeEvent:{layout:{height}}});
  const viewport=tree.root.findByType('ScrollView');
  const measured=viewport.findAllByType('View').filter(node=>node.props.onLayout);
  assert.equal(measured.length,8);
  await act(async()=>{
    viewport.props.onLayout(layout(180));
    measured.forEach((row,i)=>row.props.onLayout(layout(i===1?88:44)));
  });
  assert.equal(scrolls.length,0);
  history.rows[7].selected=true;
  await act(async()=>globalThis.marathonUpdateBrowser({sheetJson:JSON.stringify(history)}));
  assert.deepEqual(scrolls.pop(),{y:232,animated:false});
  history.rows[7].selected=false;
  history.rows[0].selected=true;
  await act(async()=>globalThis.marathonUpdateBrowser({sheetJson:JSON.stringify(history)}));
  assert.deepEqual(scrolls.pop(),{y:9,animated:false});
  for (const labels of [['Cancel','Save shortcut'],['Move left','Move right','Remove','Cancel','Save shortcut']]) {
    const editor=JSON.stringify({editor:true,title:'Shortcut',rows:labels.map(label=>({label,disabled:label==='Move left'}))});
    await act(async()=>globalThis.marathonUpdateBrowser({sheetJson:editor,revision:++expectedRevision}));
    const keys=tree.root.findAllByType('Pressable');
    assert.deepEqual(keys.map(key=>key.props.accessibilityLabel),labels);
    assert.equal(keys[0].props.disabled,labels.length===5);
    assert.equal(flatten(keys.at(-1).props.style({pressed:false})).minHeight,58);
    await act(async()=>keys.at(-1).props.onPress());
    assert.equal(emitted.at(-1),'sheetPick:'+(labels.length-1));
  }
  await act(async()=>globalThis.marathonUpdateBrowser({sheetJson:'',revision:++expectedRevision}));
  assert.equal(tree.root.findAllByType('Pressable').length,5);
  await act(async()=>tree.unmount());
  assert.equal(sources.size,8);
  if (process.argv[4]) fs.writeFileSync(process.argv[4],Array.from(sources).join('\n')+'\n');
  console.log('PASS mounted Tron controls and theme, four sizes, live tabs, busy state, focus and action dispatch (host RN primitives)');
}
main().catch(error=>{ console.error(error); process.exitCode=1; });
