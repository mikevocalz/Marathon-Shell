import {useEffect} from 'react';
import {Slot} from 'expo-router';
import {TronThemeProvider} from '@nyc-tron/ui/components/theme/TronThemeProvider';
import {tronDarkTheme} from '@nyc-tron/core/presets/tron';
import {startClock} from '../src/clock';

// The pinned React Native QNX has no native stack navigator, so the root is a
// Slot: Expo Router keeps the route history and Back in JavaScript.
export default function RootLayout() {
  useEffect(startClock, []);
  return (
    <TronThemeProvider theme={tronDarkTheme} colorScheme="dark">
      <Slot />
    </TronThemeProvider>
  );
}
