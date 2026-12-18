import React from 'react';
import View from 'react-native/Libraries/Components/View/View';
import Text from 'react-native/Libraries/Text/Text';
import {IconButton} from '@nyc-tron/ui/components/IconButton';
import {useTronTheme} from '@nyc-tron/ui/components/theme/TronThemeProvider';

/**
 * The host previews the destination in its address editor. Only position,
 * count and action type cross the surface boundary.
 * @param {{width:number,height:number,matchCount:number,matchPosition:number,
 * switchTab:boolean,dispatch:(name:'previewMatch'|'acceptMatch'|'cancelMatch')=>void}} props
 */
export function MatchControls({width,height,matchCount,matchPosition,switchTab,dispatch}) {
  const context = useTronTheme();
  if (!context || !matchCount) return null;
  const {colors,shape} = context.theme;
  const active = matchPosition > 0;
  const side = Math.max(44, Math.floor(width/4));
  const label = active
    ? (switchTab ? 'Switch' : 'Open') + ' ' + matchPosition + '/' + matchCount
    : 'Review ' + matchCount + (matchCount === 1 ? ' match' : ' matches');
  /** @param {'previewMatch'|'acceptMatch'|'cancelMatch'} name @param {string} title @param {number} size */
  function control(name,title,size) {
    return <IconButton unstyled targetSize={44} aria-label={title} onPress={()=>dispatch(name)}
      style={({pressed})=>({width:size,height,alignItems:'center',justifyContent:'center',
        backgroundColor:colors.primary,borderRadius:shape.controlRadius,opacity:pressed?0.7:1})}
      icon={<Text numberOfLines={1} style={{color:colors.onPrimary,fontWeight:'600',
        fontSize:Math.min(22,Math.max(14,width/20))}}>{title}</Text>}/>;
  }
  const next = active && matchCount > 1;
  return <View style={{width,height,flexDirection:'row',justifyContent:'space-between'}}>
    {active && control('cancelMatch','Edit',side)}
    {control(active?'acceptMatch':'previewMatch',label,width-(active?side+4:0)-(next?side+4:0))}
    {next && control('previewMatch','Next',side)}
  </View>;
}
