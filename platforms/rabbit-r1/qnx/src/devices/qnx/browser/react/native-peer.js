// Metro uses ScopedVariables without the Uniwind class compiler on this
// target. Resolve the utilities emitted by the QNX Sheet and List exports
// at the RN peer boundary. NYC-Tron still owns the controls and their state.
import React from 'react';
import flatten from 'react-native/Libraries/StyleSheet/flattenStyle';
export const StyleSheet={flatten};
export {default as ActivityIndicator} from 'react-native/Libraries/Components/ActivityIndicator/ActivityIndicator';
import NativeView from 'react-native/Libraries/Components/View/View';
import NativePressable from 'react-native/Libraries/Components/Pressable/Pressable';
import NativeText from 'react-native/Libraries/Text/Text';
import NativeScrollView from 'react-native/Libraries/Components/ScrollView/ScrollView';
export {default as Platform} from 'react-native/Libraries/Utilities/Platform';
export {default as useColorScheme} from 'react-native/Libraries/Utilities/useColorScheme';
export {default as Modal} from 'react-native/Libraries/Modal/Modal';
export {default as useWindowDimensions} from 'react-native/Libraries/Utilities/useWindowDimensions';

/** @typedef {Record<string,object>} Utilities */
/** @param {import('@nyc-tron/core/theme').TronTheme} theme */
export function panelUtilities({colors,shape}) {
  return {
    'w-full':{width:'100%'}, 'min-w-0':{minWidth:0}, 'min-h-11':{minHeight:44},
    'flex-1':{flex:1}, 'flex-row':{flexDirection:'row'}, 'shrink-0':{flexShrink:0},
    'items-center':{alignItems:'center'}, 'justify-center':{justifyContent:'center'},
    'gap-0.5':{gap:2}, 'gap-1':{gap:4}, 'gap-3':{gap:12},
    'px-3':{paddingHorizontal:12}, 'py-2.5':{paddingVertical:10},
    'px-4':{paddingHorizontal:16}, 'pe-2':{paddingEnd:8}, 'ps-4':{paddingStart:16},
    'pt-2':{paddingTop:8}, 'pb-6':{paddingBottom:24},
    'overflow-hidden':{overflow:'hidden'}, 'rounded-control':{borderRadius:shape.controlRadius},
    'rounded-t-card':{borderTopLeftRadius:shape.cardRadius,borderTopRightRadius:shape.cardRadius},
    'border':{borderWidth:shape.borderWidth}, 'border-b':{borderBottomWidth:shape.borderWidth},
    'border-border':{borderColor:colors.border}, 'border-transparent':{borderColor:'transparent'},
    'text-base':{fontSize:16}, 'text-sm':{fontSize:14}, 'text-lg':{fontSize:18},
    'font-semibold':{fontWeight:'600'}, 'leading-6':{lineHeight:24},
    'bg-text':{backgroundColor:colors.text}, 'bg-text-muted':{backgroundColor:colors.textMuted},
    'text-text':{color:colors.text}, 'text-text-muted':{color:colors.textMuted},
    'bg-primary':{backgroundColor:colors.primary}, 'text-on-primary':{color:colors.onPrimary},
    'bg-danger':{backgroundColor:colors.danger}, 'text-on-danger':{color:colors.onDanger},
    'border-danger':{borderColor:colors.danger}, 'gap-2':{gap:8}, 'py-2':{paddingVertical:8},
    'bg-surface-raised':{backgroundColor:colors.surfaceRaised},
    'bg-surface-sunken':{backgroundColor:colors.surfaceSunken},
    'bg-primary/10':{backgroundColor:colors.primary+'1a'},
    'opacity-80':{opacity:0.8}, 'opacity-50':{opacity:0.5},
    'focus-visible:ring-2':{outlineWidth:2,outlineColor:colors.focus,outlineOffset:-2},
  };
}

export const PanelStyles = React.createContext(/** @type {Utilities|null} */(null));

/** @param {React.ElementType} Primitive */
function bind(Primitive) {
  /** @param {Record<string,unknown> & {className?:string, contentContainerClassName?:string}} props */
  return function StyledPrimitive(props) {
    const rules = React.useContext(PanelStyles);
    const [focused,setFocused]=React.useState(false);
    if (!rules) return React.createElement(Primitive,props);
    const {className='',contentContainerClassName='',style,...rest}=props;
    /** @param {string} names */
    const resolve = names => Object.assign({},...names.split(/\s+/).filter(token=>!token.includes(':')).map(token=>rules[token]));
    if (contentContainerClassName)
      rest.contentContainerStyle=[resolve(contentContainerClassName),rest.contentContainerStyle];
    const base=resolve(className);
    if (Primitive===NativePressable && className.includes('focus-visible:ring-2')) {
      const {onFocus,onBlur}=rest;
      rest.onFocus=(/** @type {unknown} */ event)=>{
        setFocused(true);
        if (typeof onFocus==='function') onFocus(event);
      };
      rest.onBlur=(/** @type {unknown} */ event)=>{
        setFocused(false);
        if (typeof onBlur==='function') onBlur(event);
      };
    }
    /** @param {{pressed:boolean}} state */
    const interactive=state=>[base,state.pressed && className.includes('active:opacity-80') && rules['opacity-80'],
      focused && rules['focus-visible:ring-2'],
      typeof style==='function'?style(state):style];
    return React.createElement(Primitive,{...rest,style:Primitive===NativePressable?interactive:[base,style]});
  };
}

export const View=bind(NativeView);
export const Text=bind(NativeText);
export const Pressable=bind(NativePressable);
export const ScrollView=bind(NativeScrollView);
