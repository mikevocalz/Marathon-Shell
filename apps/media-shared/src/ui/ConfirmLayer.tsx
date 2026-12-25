// The pending confirmation, drawn over the screen it belongs to. Tron's
// AlertDialog maps to its web build on QNX and is not proven there yet
// (out/04-design.md 3.2), so this is plain views with Tron buttons.
import {Text, View} from 'react-native';
import {Button} from '@nyc-tron/ui/components/Button';
import {useConfirm} from '../stores/confirm';
import {SCRIM, useMediaLayout, useTheme} from './theme';

export function ConfirmLayer() {
  const pending = useConfirm(state => state.pending);
  const dismiss = useConfirm(state => state.dismiss);
  const {colors, shape} = useTheme();
  const {target} = useMediaLayout();
  if (pending === undefined) return null;
  return (
    <View
      accessibilityViewIsModal
      style={{position: 'absolute', top: 0, left: 0, right: 0, bottom: 0, backgroundColor: SCRIM, justifyContent: 'flex-end'}}
    >
      <View
        accessibilityRole="alert"
        style={{backgroundColor: colors.surfaceRaised, borderTopLeftRadius: shape.cardRadius, borderTopRightRadius: shape.cardRadius, padding: 20, gap: 12}}
      >
        <Text accessibilityRole="header" style={{color: colors.text, fontSize: 19, fontWeight: '600'}}>
          {pending.title}
        </Text>
        <Text style={{color: colors.textMuted, fontSize: 16}}>{pending.body}</Text>
        <Button
          title={pending.confirmLabel}
          variant={pending.destructive ? 'danger' : 'primary'}
          targetSize={target}
          onPress={() => {
            dismiss();
            pending.onConfirm();
          }}
        />
        <Button title={pending.cancelLabel} variant="secondary" targetSize={target} onPress={dismiss} />
      </View>
    </View>
  );
}

/** Back closes a pending confirmation first. Returns true when it did. */
export function dismissConfirmation(): boolean {
  if (useConfirm.getState().pending === undefined) return false;
  useConfirm.getState().dismiss();
  return true;
}
