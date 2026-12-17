// The trusted Marathon browser controls run in Hermes. Page code runs in a
// separate process and never receives these bindings or the shell's MMKV data.
import React from 'react';
import {AppRegistry} from 'react-native/Libraries/ReactNative/AppRegistry';
import View from 'react-native/Libraries/Components/View/View';
import Pressable from 'react-native/Libraries/Components/Pressable/Pressable';
import Text from 'react-native/Libraries/Text/Text';
import Platform from 'react-native/Libraries/Utilities/Platform';
import {create} from 'zustand';
import {tronDarkTheme} from 'marathon-tron';

if (Platform.OS !== 'marathon') throw new Error('Use the Marathon Metro target');
const {colors, shape} = tronDarkTheme;
const useBrowser = create(() => ({
  busy: false, back: false, next: false, page: false,
  saved: false, marked: false, canSave: false,
}));
globalThis.marathonUpdateBrowser = model => useBrowser.setState(model);
const row = {flexDirection:'row', width:'100%', height:46, gap:6};
const caption = {color:colors.text, fontSize:16, fontWeight:'600', textAlign:'center'};
function Control({action, label, enabled = true, width}) {
  return (
    <Pressable
      accessibilityRole="button" accessibilityLabel={label} disabled={!enabled}
      onPress={() => globalThis.marathonBrowserAction(action)}
      style={({pressed}) => ({
        width, flexGrow:width ? 0 : 1, height:46, alignItems:'center', justifyContent:'center',
        backgroundColor:pressed ? colors.border : colors.surfaceRaised,
        borderRadius:shape.controlRadius, borderColor:colors.border, borderWidth:shape.borderWidth,
        opacity:enabled ? 1 : 0.47,
      })}>
      <Text style={caption} numberOfLines={1}>{label}</Text>
    </Pressable>
  );
}
function MarathonBrowser() {
  const busy = useBrowser(s => s.busy);
  const back = useBrowser(s => s.back);
  const next = useBrowser(s => s.next);
  const page = useBrowser(s => s.page);
  const saved = useBrowser(s => s.saved);
  const marked = useBrowser(s => s.marked);
  const canSave = useBrowser(s => s.canSave);
  return (
    <View style={row}>
      <Control action="back" label="Back" enabled={!busy && back} width={65} />
      <Control action="next" label="Next" enabled={!busy && next} width={65} />
      <Control action="reload" label="Reload" enabled={!busy && page} width={77} />
      <Control action="save" label={marked ? 'Unsave' : 'Save'} enabled={!busy && canSave} width={88} />
      <Control action="saved" label={saved && page ? 'Page' : 'Saved'} enabled={!busy} />
    </View>
  );
}
AppRegistry.registerComponent('MarathonBrowser', () => MarathonBrowser);
