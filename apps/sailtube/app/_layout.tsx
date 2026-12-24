import {useEffect} from 'react';
import {Slot} from 'expo-router';
import {TronThemeProvider} from '@nyc-tron/ui/components/theme/TronThemeProvider';
import {startAuth} from '../src/auth/controller';
import {handleInput} from '../src/input/controller';
import {listenToHardwareInput} from '../src/native/input';
import {useInputStore} from '../src/stores/input';
import {View} from '../src/tron/native-peer';
import {NowPlayingBar} from '../src/ui/NowPlayingBar';

// The pinned React Native QNX has no native stack navigator, so the root is a
// Slot: Expo Router keeps the route history and Back in JavaScript. The
// playback session and the account object live in controllers above it and
// are not tied to any route. The root paints no background: the native video
// is drawn behind the app and shows wherever a route leaves its own out.
export default function RootLayout() {
  useEffect(() => {
    startAuth();
    const input = listenToHardwareInput(handleInput);
    useInputStore.setState({hardware: input.available ? 'connected' : input.reason});
    return () => {
      if (input.available) input.object.remove();
    };
  }, []);
  return (
    <TronThemeProvider>
      <View className="flex-1">
        <Slot />
        <NowPlayingBar />
      </View>
    </TronThemeProvider>
  );
}
