import React from 'react';
import {AppRegistry} from 'react-native/Libraries/ReactNative/AppRegistry';
import {create} from 'zustand';
import {createTronTheme} from '@nyc-tron/core/theme';
import {tronDarkTheme, tronLightTheme} from '@nyc-tron/core/presets/tron';
import {TronThemeProvider} from '@nyc-tron/ui/components/theme/TronThemeProvider';
import {StartControls} from './StartControls';
import {MatchControls} from './MatchControls';

const day = createTronTheme(tronLightTheme, {});
const night = createTronTheme(tronDarkTheme, {});
const useSearch = create(() => ({
  start:false, startFocus:0, tabCount:1, width:0, height:0, dark:false, recoveryKind:0, submitKind:0, matchCount:0, matchPosition:0, switchTab:false, revision:0,
}));
globalThis.marathonUpdateBrowser = snapshot => useSearch.setState(snapshot);

function MarathonBrowser() {
  const model = useSearch();
  return (
    <TronThemeProvider theme={model.dark ? night : day} colorScheme={model.dark ? 'dark' : 'light'}>
      {model.start
        ? <StartControls {...model} dispatch={name => globalThis.marathonBrowserAction(name,model.revision)}/>
        : <MatchControls {...model} dispatch={name => globalThis.marathonBrowserAction(name,model.revision)}/>}
    </TronThemeProvider>
  );
}

AppRegistry.registerComponent('MarathonBrowser', () => MarathonBrowser);
