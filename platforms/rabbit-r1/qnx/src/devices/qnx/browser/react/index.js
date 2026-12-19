// The trusted Marathon controls run in Hermes. The web page process never
// receives this bridge or the shell's MMKV data.
import React, {useLayoutEffect, useMemo, useRef} from 'react';
import ScrollView from 'react-native/Libraries/Components/ScrollView/ScrollView';
import {AppRegistry} from 'react-native/Libraries/ReactNative/AppRegistry';
import View from 'react-native/Libraries/Components/View/View';
import Image from 'react-native/Libraries/Image/Image';
import Text from 'react-native/Libraries/Text/Text';
import Platform from 'react-native/Libraries/Utilities/Platform';
import {create} from 'zustand';
import {IconButton} from '@nyc-tron/ui/components/IconButton';
import {Button} from '@nyc-tron/ui/components/Button';
import {List, ListItem} from '@nyc-tron/ui/components/List';
import {Sheet} from '@nyc-tron/ui/components/overlays/Sheet';
import {TronThemeProvider, useTronTheme} from '@nyc-tron/ui/components/theme/TronThemeProvider';
import {createTronTheme} from '@nyc-tron/core/theme';
import {PanelStyles, panelUtilities} from './native-peer';
import {tronDarkTheme, tronLightTheme} from '@nyc-tron/core/presets/tron';
import {addressKeys} from './address-keys';
import {MatchControls} from './MatchControls';
import {actions, geometry} from './dock';
import {imageFor} from './dock-art';

if (Platform.OS !== 'marathon') throw new Error('Use the Marathon Metro target');

// Both illustrated footers are dark teal. The high-contrast toolbar tokens
// intentionally stay constant while the surface underneath follows the OS.
const footer = {
  colors:{primary:'#60f7df', onPrimary:'#062b31', focus:'#60f7df', text:'#ffffff'},
  shape:{controlRadius:14},
};
const light = createTronTheme(tronLightTheme, footer);
const dark = createTronTheme(tronDarkTheme, footer);
const useBrowser = create(() => ({
  busy:false, retry:false, back:false, next:false, page:false, tabCount:1,
  addressKeys:false, revision:0, submitKind:0, matchCount:0, matchPosition:0, switchTab:false, focusIndex:-1, dark:false, width:220, height:44, sheetJson:'',
}));
globalThis.marathonUpdateBrowser = snapshot => useBrowser.setState(snapshot);

/** @param {{item:DockItem, size:number, ink:string}} props */
function Glyph({item, size, ink}) {
  const source = useMemo(() => item.name === 'tabs' ? undefined : imageFor(item.name, ink), [item.name, ink]);
  if (item.name === 'tabs') {
    const digits = String(item.count).length;
    return (
      <View style={{
        width:size * (digits > 2 ? 1.48 : 1), height:size, borderWidth:size * 1.5 / 22,
        borderRadius:size * 6 / 22, borderColor:ink, justifyContent:'center', alignItems:'center',
      }}>
        <Text style={{fontSize:size * 12 / 22, fontWeight:'600', color:ink, textAlign:'center'}}
          numberOfLines={1} maxFontSizeMultiplier={1.15}>{item.count}</Text>
      </View>
    );
  }
  return <Image accessible={false} resizeMode="contain" source={source} style={{width:size, height:size}} />;
}

function Dock() {
  const model = useBrowser();
  const context = useTronTheme();
  if (!context) throw new Error('Shuri dock needs a Tron theme');
  if (model.sheetJson) return <SheetControls model={model}/>;
  if (model.matchCount) return <MatchControls {...model} dispatch={name=>globalThis.marathonBrowserAction(name,model.revision)}/>;
  const {colors, shape} = context.theme;
  if (model.addressKeys) {
    return <View style={{width:model.width,height:model.height,flexDirection:'row',justifyContent:'space-between'}}>
      {addressKeys(model.width,model.submitKind).map(key => (
        <IconButton key={key.label} unstyled targetSize={44} aria-label={key.label}
          onPress={()=>globalThis.marathonBrowserAction(key.action,model.revision)}
          style={({pressed})=>({
            width:key.width, height:model.height, borderRadius:shape.controlRadius,
            alignItems:'center', justifyContent:'center', backgroundColor:key.action === 'submitAddress' ? colors.primary : colors.onPrimary,
            opacity:pressed?0.7:1,
          })}
          icon={<Text numberOfLines={1} style={{fontSize:16,color:key.action === 'submitAddress' ? colors.onPrimary : colors.text,fontWeight:key.action === 'submitAddress' ? '600' : '500'}}>{key.text}</Text>}/>
      ))}
    </View>;
  }
  return (
    <View style={{width:model.width, height:model.height, flexDirection:'row'}}>
      {actions(model).map((item, index) => {
        const {width,height,scale} = geometry(model.width, model.height, index);
        const primary = index === 2;
        const focus = model.focusIndex === index;
        const retry = model.retry && item.name === 'reload';
        return (
          <IconButton key={retry ? 'retry' : item.name} aria-label={item.label} unstyled targetSize={44}
            disabled={!!item.disabled}
            onPress={() => globalThis.marathonBrowserAction(item.name, model.revision)}
            style={({pressed}) => ({
              width, height, alignItems:'center', justifyContent:'center',
              borderWidth:focus ? Math.max(2, 2 * scale) : 0,
              borderColor:colors.focus, borderRadius:shape.controlRadius * scale,
              opacity:item.disabled ? 0.35 : pressed ? 0.68 : 1,
            })}
            icon={
              <View style={{
                width:40 * scale, height:40 * scale,
                backgroundColor:primary ? colors.primary : 'transparent',
                borderRadius:shape.controlRadius * scale, alignItems:'center', justifyContent:'center',
              }}>
                {retry && 40 * scale >= 64
                  ? <Text numberOfLines={1} style={{fontSize:16,fontWeight:'600',color:colors.onPrimary}}>Retry</Text>
                  : <Glyph item={item} size={22 * scale} ink={primary ? colors.onPrimary : colors.text}/>}
              </View>
            }
          />
        );
      })}
    </View>
  );
}

/** @typedef {{label?:string, detail?:string, disabled?:boolean, selected?:boolean, removable?:boolean, removeLabel?:string}} SheetRow */
/** @param {{model:ReturnType<typeof useBrowser.getState>}} props */
function SheetControls({model}) {
  const theme=useTronTheme()?.theme;
  /** @type {{title:string,editor?:boolean,rows:SheetRow[]}|null} */
  let sheet=null;
  try {
    sheet=JSON.parse(model.sheetJson);
  } catch {
    return null;
  }
  if (!sheet || typeof sheet.title!=='string' || !Array.isArray(sheet.rows)) return null;
  /** @param {'sheetClose' | `sheetPick:${number}` | `sheetRemove:${number}`} name */
  const dispatch=name=>globalThis.marathonBrowserAction(name,model.revision);
  if (sheet.editor) {
    const split=sheet.rows.length-2;
    if (split!==0 && split!==3) return null;
    /** @param {number} index */
    const action=index=>{
      const row=sheet.rows[index];
      return <Button key={index} title={String(row.label)} size="sm" disabled={!!row.disabled}
        variant={index===split+1?'primary':index===2?'danger':'secondary'}
        style={{flex:1,minHeight:58,borderWidth:row.selected?3:1,
          borderColor:row.selected?theme?.colors.focus:theme?.colors.border}}
        onPress={()=>dispatch(`sheetPick:${index}`)}/>;
    };
    return <View style={{flex:1,justifyContent:'flex-end',gap:10}}>
      {split?<View style={{flexDirection:'row',gap:8}}>{[0,1,2].map(action)}</View>:null}
      <View style={{flexDirection:'row',gap:8}}>{[split,split+1].map(action)}</View>
    </View>;
  }
  return <Sheet open title={sheet.title} closeLabel="Close" bodyMode="custom"
    style={{flexShrink:1,maxHeight:'100%',maxWidth:720,alignSelf:'center'}}
    onOpenChange={open=>{if(!open)dispatch('sheetClose')}}>
    <PanelList key={sheet.title} title={sheet.title} rows={sheet.rows.slice(0,64)}
      revision={model.revision} dispatch={dispatch}/>
  </Sheet>;
}

/**
 * The R1 wheel updates the selected row without moving native touch focus.
 * Use measured row heights since origins and scaled text can wrap.
 * @param {{title:string,rows:SheetRow[],revision:number,dispatch:(name:`sheetPick:${number}`|`sheetRemove:${number}`)=>void}} props
 */
function PanelList({title,rows,revision,dispatch}) {
  const theme=useTronTheme()?.theme;
  const border=theme?.shape.borderWidth??1;
  const scroll=useRef(/** @type {React.ComponentRef<typeof ScrollView>|null} */(null));
  const sizes=useRef(/** @type {number[]} */([]));
  const viewport=useRef(0);
  const offset=useRef(0);
  const selected=rows.findIndex(row=>row.selected);
  const reveal=React.useCallback(()=>{
    if (!scroll.current || !viewport.current || selected<0) return;
    let top=8+border;
    for (let i=0;i<selected;i++) {
      if (!sizes.current[i]) return;
      top+=sizes.current[i]+border;
    }
    const height=sizes.current[selected];
    if (!height) return;
    const y=Math.min(top,Math.max(offset.current,top+height-viewport.current));
    if (y!==offset.current) {
      offset.current=y;
      scroll.current.scrollTo({y,animated:false});
    }
  },[selected,border]);
  useLayoutEffect(reveal,[reveal,revision]);
  return <ScrollView ref={scroll} style={{minHeight:0,flexShrink:1,flexGrow:0}}
    contentContainerStyle={{paddingHorizontal:16,paddingTop:8,paddingBottom:24}}
    onLayout={e=>{viewport.current=e.nativeEvent.layout.height;reveal();}}
    onScroll={e=>{offset.current=e.nativeEvent.contentOffset.y;}} scrollEventThrottle={16}>
    <List aria-label={title}>
      {rows.map((row,index)=><View key={`${revision}:${index}`}
        onLayout={e=>{sizes.current[index]=e.nativeEvent.layout.height;reveal();}}
        style={{flexDirection:'row',alignItems:'center'}}>
        <View style={{flex:1}}>
          <ListItem supportingText={row.detail||undefined} selected={!!row.selected} disabled={!!row.disabled}
            onPress={()=>dispatch(`sheetPick:${index}`)}>{String(row.label||'')}</ListItem>
        </View>
        {row.removable?<IconButton aria-label={String(row.removeLabel||'Remove')} targetSize={44}
          onPress={()=>dispatch(`sheetRemove:${index}`)}
          variant="ghost" icon={<Text style={{fontSize:24,color:theme?.colors.text}}>×</Text>}/>:null}
      </View>)}
    </List>
  </ScrollView>;
}

const dayPanel=panelUtilities(tronLightTheme);
const nightPanel=panelUtilities(tronDarkTheme);

function MarathonBrowser() {
  const night = useBrowser(state => state.dark);
  const panel = useBrowser(state => !!state.sheetJson);
  const theme = panel ? (night ? tronDarkTheme : tronLightTheme) : (night ? dark : light);
  return (
    <TronThemeProvider theme={theme} colorScheme={night ? 'dark' : 'light'}>
      <PanelStyles.Provider value={panel ? (night ? nightPanel : dayPanel) : null}>
        <Dock/>
      </PanelStyles.Provider>
    </TronThemeProvider>
  );
}
AppRegistry.registerComponent('MarathonBrowser', () => MarathonBrowser);
