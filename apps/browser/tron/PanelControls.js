import React from 'react';
import {List, ListItem} from '@nyc-tron/ui/components/List';
import {Sheet} from '@nyc-tron/ui/components/overlays/Sheet';

/** @typedef {{label?:string,detail?:string,disabled?:boolean}} PanelRow */
/**
 * The native Marathon owner supplies bounded labels and handles every action.
 * NYC-Tron's QNX exports own the visible sheet and accessible list controls.
 * @param {{panelJson:string,revision:number,dispatch:(name:'panelClose'|`panelPick:${number}`)=>void}} props
 */
export function PanelControls({panelJson,revision,dispatch}) {
  /** @type {{title:string,rows:PanelRow[]}|null} */
  let panel=null;
  try {
    panel=JSON.parse(panelJson);
  } catch {
    return null;
  }
  if (!panel || typeof panel.title!=='string' || !Array.isArray(panel.rows)) return null;
  return <Sheet open title={panel.title} closeLabel="Close"
    onOpenChange={open=>{if(!open)dispatch('panelClose')}}>
    <List aria-label={panel.title}>
      {panel.rows.slice(0,32).map((row,index)=><ListItem key={revision+':'+index}
        supportingText={row.detail||undefined} disabled={!!row.disabled}
        onPress={()=>dispatch(`panelPick:${index}`)}>{String(row.label||'')}</ListItem>)}
    </List>
  </Sheet>;
}
