import React from 'react';
import View from 'react-native/Libraries/Components/View/View';
import Text from 'react-native/Libraries/Text/Text';
import Image from 'react-native/Libraries/Image/Image';
import binaryToBase64 from 'react-native/Libraries/Utilities/binaryToBase64';
import {IconButton} from '@nyc-tron/ui/components/IconButton';
import {startLayout} from '../components/StartLayout';

const aqua = '#60f7df';
const ink = '#062b31';
/** @type {Record<string,string>} */
const paths = {
  night:'M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0Zm-2 5 6 6',
  address:'M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0Zm-2 5 6 6',
  arrow:'M4 12h16m-7-7 7 7-7 7',
  history:'M3 10a9 9 0 1 1 2 8M3 4v6h6m3-3v6l4 2',
  bookmarks:'M6 3h12v18l-6-4-6 4Z',
  newTab:'M4 12h16M12 4v16',
  more:'M4 12h.5m7 0h.5m7 0h.5',
};
const glyphs = Object.fromEntries(Object.entries(paths).map(([key,d])=>{
  const color = ['address','arrow','newTab'].includes(key) ? ink : '#ffffff';
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 24 24"><path d="${d}" fill="none" stroke="${color}" stroke-linecap="round" stroke-linejoin="round" stroke-width="${key==='more'?3:1.75}"/></svg>`;
  const bytes = new Uint8Array(svg.length);
  for (let i=0;i<svg.length;i++) bytes[i] = svg.charCodeAt(i);
  return [key,{uri:'data:image/svg+xml;base64,'+binaryToBase64(bytes)}];
}));

/** @param {{width:number,startFocus?:number,tabCount:number,dark:boolean,dispatch:(name:Parameters<typeof globalThis.marathonBrowserAction>[0])=>void}} props */
export function StartControls({width,startFocus=0,tabCount,dark,dispatch}) {
  const controls = startLayout(width,tabCount);
  const paper = dark ? '#163840' : '#f3f3ed';
  return <View style={{width,height:260}}>
    {controls.map(({action,label,left,top,width:w,height},i)=>{
      const search = action==='address';
      const primary = action==='newTab';
      const site = i<4;
      const icon = site ? (
        <View style={{alignItems:'center',width:w}}>
          <View style={{alignItems:'center',justifyContent:'center',width:64,height:64,borderRadius:19,backgroundColor:i<2?'white':'#101112'}}>
            <Image accessible={false} source={{uri:'qrc:/shuri/'+action+'.png'}} style={{width:42,height:42}}/>
          </View>
          <Text numberOfLines={1} style={{fontSize:16,fontWeight:'500',marginTop:8,color:'white'}}>{label}</Text>
        </View>
      ) : search ? (
        <View style={{flexDirection:'row',width:w-28,alignItems:'center',justifyContent:'space-between'}}>
          <View style={{flexDirection:'row',alignItems:'center',marginLeft:8}}>
            <Image accessible={false} source={dark?glyphs.night:glyphs.address} style={{width:26,height:26}}/>
            <Text numberOfLines={1} style={{fontSize:18,color:dark?'#e3f0ee':'#405b59',width:w-140,marginLeft:14}}>{label}</Text>
          </View>
          <View style={{width:44,height:44,borderRadius:16,backgroundColor:aqua,alignItems:'center',justifyContent:'center'}}>
            <Image accessible={false} source={glyphs.arrow} style={{width:26,height:26}}/>
          </View>
        </View>
      ) : action==='tabs' ? (
        <View style={{minWidth:28,height:28,borderWidth:2,borderColor:'white',borderRadius:8,alignItems:'center',justifyContent:'center'}}>
          <Text numberOfLines={1} style={{fontWeight:'600',fontSize:15,color:'white'}}>{tabCount}</Text>
        </View>
      ) : <Image accessible={false} source={glyphs[action]} style={{width:32,height:32}}/>;
      const size = primary ? Math.min(w-8,76) : w;
      return <IconButton key={action} unstyled targetSize={44} aria-label={label} icon={icon} onPress={()=>dispatch(/** @type {Parameters<typeof globalThis.marathonBrowserAction>[0]} */ (action))}
        style={({pressed})=>({position:'absolute',left:left+(w-size)/2,top,width:size,height,
          alignItems:'center',justifyContent:'center',opacity:pressed?0.66:1,
          borderWidth:startFocus===i+1?3:0,borderColor:primary?"white":aqua,
          borderRadius:search?32:22,backgroundColor:primary?aqua:search?paper:'transparent'})}/>;
    })}
  </View>;
}
