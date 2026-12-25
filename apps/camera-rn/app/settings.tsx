/*
 * Camera settings: the self-timer and free photo storage. The timer is kept
 * in memory, and the screen says so, because QNX has no settings storage yet.
 *
 * Mobbin references (structure only, nothing copied):
 * - Future Pro https://mobbin.com/screens/7f1ecd07-20f7-4a90-b8a8-d13577ba6cad
 *   (timer as a short segmented strip)
 * - Instagram https://mobbin.com/screens/ace230e4-6aa4-40f0-bd14-6a844084dd42 and
 *   Snapchat https://mobbin.com/screens/d2c8f277-b54d-4c4e-9337-13177fc55d4b
 *   (Off and a few second counts, nothing else)
 * - VSCO https://mobbin.com/screens/893b687d-9903-4714-afc7-38d9142320a4
 *   (one setting per row with its current value)
 *
 * States: default (timer and storage), loading (reading free space), error
 * (storage unreadable, with code), empty (does not apply: both settings
 * always exist), offline (library service unreachable, with code), success
 * (the chosen timer is marked selected at once).
 */
import {useEffect} from 'react';
import {Text, View} from 'react-native';
import {router} from 'expo-router';
import {listenToMediaInput} from '../../media-shared/src/native/media-input';
import {bytes, copy} from '../../media-shared/src/ui/copy';
import {BarButton, Frame} from '../../media-shared/src/ui/Frame';
import {useTheme} from '../../media-shared/src/ui/theme';
import {useCapacity} from '../src/capacity';
import {TIMER_CHOICES, useTimer} from '../src/timer';

const back = () => (router.canGoBack() ? router.back() : router.replace('/'));

export default function Settings() {
  const seconds = useTimer(s => s.seconds);
  const status = useCapacity(s => s.status);
  const load = useCapacity(s => s.load);
  const {colors} = useTheme();

  useEffect(() => {
    void load();
  }, [load]);
  useEffect(() => listenToMediaInput({onCommand: command => command === 'back' && back()}), []);

  const storage =
    status.kind === 'ready'
      ? copy.settings.storageFree(bytes(status.capacity.freeBytes))
      : status.kind === 'loading'
        ? copy.loading
        : `${status.kind === 'offline' ? copy.library.offlineTitle : copy.settings.storageUnknown} ${copy.codeLabel(status.code)}`;

  return (
    <Frame title={copy.camera.settingsTitle} onBack={back} backLabel={copy.cameraApp} subtitle={copy.settings.notSaved}>
      <View style={{padding: 16, gap: 8}}>
        <Text style={{color: colors.text, fontSize: 20}}>{copy.settings.timer}</Text>
        <Text style={{color: colors.textMuted, fontSize: 16}}>{copy.settings.timerHint}</Text>
        <View accessibilityRole="radiogroup" style={{flexDirection: 'row', flexWrap: 'wrap', gap: 4}}>
          {TIMER_CHOICES.map(choice => (
            <BarButton
              key={choice}
              title={choice === 0 ? copy.settings.timerOff : copy.settings.timerSeconds(choice)}
              selected={seconds === choice}
              onPress={() => useTimer.getState().setSeconds(choice)}
            />
          ))}
        </View>
        <Text style={{color: colors.text, fontSize: 20, marginTop: 16}}>{copy.settings.storage}</Text>
        <Text testID={`storage-${status.kind}`} accessibilityLiveRegion="polite" style={{color: colors.textMuted, fontSize: 18}}>
          {storage}
        </Text>
        {status.kind === 'error' || status.kind === 'offline' ? <BarButton title={copy.tryAgain} onPress={() => void load()} /> : null}
      </View>
    </Frame>
  );
}
