// The shutter, with its state drawn by shape as well as colour
// (out/04-design.md 4.3 and section 7): a filled disc when ready, a small
// square while a photo is being taken or the camera turns, the seconds left
// during the timer, an outlined ring with a bar through it when unavailable.
import {Pressable, Text, View} from 'react-native';
import {copy} from '../../media-shared/src/ui/copy';
import {useMediaLayout, useTheme} from '../../media-shared/src/ui/theme';

export type ShutterLook = 'ready' | 'busy' | 'timer' | 'unavailable' | 'starting';

export function Shutter(props: {look: ShutterLook; secondsLeft?: number; reason?: string; onPress: () => void}) {
  const {colors} = useTheme();
  const {compact} = useMediaLayout();
  const size = compact ? 96 : 80;
  const inner = size - 16;
  const label =
    props.look === 'timer'
      ? copy.camera.cancelTimer(props.secondsLeft ?? 0)
      : props.look === 'busy'
        ? copy.camera.takingPhoto
        : props.look === 'ready'
          ? copy.camera.takePhoto
          : copy.camera.takePhotoUnavailable(props.reason ?? copy.camera.starting);
  const disabled = props.look === 'unavailable' || props.look === 'starting' || props.look === 'busy';
  return (
    <Pressable
      testID={`shutter-${props.look}`}
      accessibilityRole="button"
      accessibilityLabel={label}
      accessibilityState={{disabled, busy: props.look === 'busy'}}
      disabled={disabled}
      onPress={props.onPress}
      style={{
        width: size,
        height: size,
        minHeight: size,
        borderRadius: size / 2,
        borderWidth: 4,
        borderColor: disabled ? colors.textMuted : colors.text,
        alignItems: 'center',
        justifyContent: 'center',
      }}
    >
      {props.look === 'ready' ? <View style={{width: inner, height: inner, borderRadius: inner / 2, backgroundColor: colors.text}} /> : null}
      {props.look === 'busy' ? <View style={{width: inner / 2, height: inner / 2, borderRadius: 6, backgroundColor: colors.text}} /> : null}
      {props.look === 'timer' ? <Text style={{color: colors.text, fontSize: 32, fontWeight: '600'}}>{String(props.secondsLeft ?? '')}</Text> : null}
      {props.look === 'unavailable' ? (
        <View style={{width: inner, height: 4, backgroundColor: colors.textMuted, transform: [{rotate: '-45deg'}]}} />
      ) : null}
    </Pressable>
  );
}
