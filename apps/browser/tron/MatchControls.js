import React from 'react';
import View from 'react-native/Libraries/Components/View/View';
import Text from 'react-native/Libraries/Text/Text';
import {IconButton} from '@nyc-tron/ui/components/IconButton';
import {useTronTheme} from '@nyc-tron/ui/components/theme/TronThemeProvider';

/**
 * The host previews the destination in its address editor. Only position,
 * count and action type cross the surface boundary.
 * @param {{width:number,height:number,matchCount:number,matchPosition:number,
 * recoveryKind:number,submitKind:number,switchTab:boolean,dispatch:(name:'recoverPage'|'submitAddress'|'previewMatch'|'acceptMatch'|'cancelMatch')=>void}} props
 */
export function MatchControls({width,height,matchCount,matchPosition,recoveryKind,submitKind,switchTab,dispatch}) {
  const context = useTronTheme();
  if (!context || (!recoveryKind && !matchCount && !submitKind)) return null;
  const {colors,shape} = context.theme;
  const active = matchPosition > 0;
  const side = Math.max(44, Math.floor(width/4));
  const label = active
    ? (switchTab ? 'Switch' : 'Open') + ' ' + matchPosition + '/' + matchCount
    : 'Review ' + matchCount + (matchCount === 1 ? ' match' : ' matches');
  /** @param {'recoverPage'|'submitAddress'|'previewMatch'|'acceptMatch'|'cancelMatch'} name @param {string} title @param {number} size */
  function control(name,title,size) {
    const primary = name === 'recoverPage' || name === 'acceptMatch' || name === 'submitAddress' || (!active && !submitKind);
    const accessible = name === 'recoverPage' ? title : name === 'submitAddress' ? (submitKind === 2 ? 'Go to address' : 'Search the web')
      : !active ? label : name === 'cancelMatch' ? 'Edit search' : name === 'previewMatch' && active
      ? 'Next match' : active ? (switchTab ? 'Switch to tab' : 'Open page') + ', ' + matchPosition + ' of ' + matchCount : title;
    // A gesture that starts on one result must not finish on a different one.
    return <IconButton key={name+':'+matchPosition+':'+submitKind+':'+recoveryKind} unstyled targetSize={44} aria-label={accessible} onPress={()=>dispatch(name)}
      style={({pressed})=>({width:size,height,alignItems:'center',justifyContent:'center',
        backgroundColor:primary?colors.primary:colors.onPrimary,borderRadius:shape.controlRadius,opacity:pressed?0.7:1})}
      icon={<Text numberOfLines={1} style={{color:primary?colors.onPrimary:colors.primary,fontWeight:primary?'600':'500',
        fontSize:Math.min(22,Math.max(14,width/20))}}>{title}</Text>}/>;
  }
  if (recoveryKind) {
    return control('recoverPage',recoveryKind === 2 ? 'Reload' : 'Try again',width);
  }
  if (!active && submitKind) {
    const submitWidth = matchCount ? Math.floor((width-8)/2) : width;
    return <View style={{width,height,flexDirection:'row',justifyContent:'space-between'}}>
      {matchCount > 0 && control('previewMatch',matchCount+(matchCount===1?' match':' matches'),width-submitWidth-8)}
      {control('submitAddress',submitKind===2?'Go':'Search',submitWidth)}
    </View>;
  }
  const next = active && matchCount > 1;
  return <View style={{width,height,flexDirection:'row',justifyContent:'space-between'}}>
    {active && control('cancelMatch','Edit',side)}
    {control(active?'acceptMatch':'previewMatch',label,width-(active?side+8:0)-(next?side+8:0))}
    {next && control('previewMatch','Next',side)}
  </View>;
}
