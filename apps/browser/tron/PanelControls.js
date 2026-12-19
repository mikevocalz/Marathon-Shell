import React from 'react';
import View from 'react-native/Libraries/Components/View/View';
import Text from 'react-native/Libraries/Text/Text';
import {IconButton} from '@nyc-tron/ui/components/IconButton';
import {useTronTheme} from '@nyc-tron/ui/components/theme/TronThemeProvider';
import {List, ListItem} from '@nyc-tron/ui/components/List';
import {Sheet} from '@nyc-tron/ui/components/overlays/Sheet';

/** @typedef {{label?:string,detail?:string,disabled?:boolean,selected?:boolean,removeLabel?:string}} PanelRow */
/**
 * The native Marathon owner supplies bounded labels and handles every action.
 * NYC-Tron's QNX exports own the visible sheet and accessible list controls.
 * @param {{panelJson:string,revision:number,dispatch:(name:'panelClose'|`panelPick:${number}`|`panelRemove:${number}`)=>void}} props
 */
export function PanelControls({panelJson,revision,dispatch}) {
  const theme=useTronTheme()?.theme;
  /** @type {{title:string,rows:PanelRow[]}|null} */
  let panel=null;
  try {
    panel=JSON.parse(panelJson);
  } catch {
    return null;
  }
  if (!panel || typeof panel.title!=='string' || !Array.isArray(panel.rows)) return null;
  return <Sheet open title={panel.title} closeLabel="Close"
    style={{flexShrink:1,maxHeight:'100%',maxWidth:720,alignSelf:'center'}}
    onOpenChange={open=>{if(!open)dispatch('panelClose')}}>
    <List aria-label={panel.title}>
      {panel.rows.slice(0,32).map((row,index)=><View key={revision+':'+index} style={{flexDirection:'row',alignItems:'center'}}>
        <View style={{flex:1}}>
          <ListItem supportingText={row.detail||undefined} selected={row.selected} disabled={!!row.disabled}
            onPress={()=>dispatch(`panelPick:${index}`)}>{String(row.label||'')}</ListItem>
        </View>
        {row.removeLabel?<IconButton aria-label={row.removeLabel} targetSize={44}
          variant="ghost" disabled={!!row.disabled} onPress={()=>dispatch(`panelRemove:${index}`)}
          icon={<Text style={{fontSize:24,color:theme?.colors.text}}>×</Text>}/>:null}
      </View>)}
    </List>
  </Sheet>;
}
