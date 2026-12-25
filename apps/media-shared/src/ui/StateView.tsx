// The loading, empty, error and offline states every screen shares, drawn
// inside the region they block so the layout never jumps (out/04-design.md
// 4.13). Each has a title, one line and at most one action. Error and
// offline also show their stable code, so a report names the exact failure.
import type {ReactNode} from 'react';
import {Text, View} from 'react-native';
import {Button} from '@nyc-tron/ui/components/Button';
import {copy} from './copy';
import {useMediaLayout, useTheme} from './theme';

export type StateKind = 'loading' | 'empty' | 'error' | 'offline';

export function StateView(props: {
  kind: StateKind;
  title?: string;
  line?: string;
  code?: string;
  action?: {label: string; onPress: () => void};
  /** Drawn under the text, for example static skeleton cells. */
  children?: ReactNode;
}) {
  const theme = useTheme();
  const {target} = useMediaLayout();
  const {colors} = theme;
  const live = props.kind === 'error' || props.kind === 'offline' ? 'assertive' : 'polite';
  return (
    <View
      testID={`state-${props.kind}`}
      accessibilityLiveRegion={live}
      style={{flex: 1, alignItems: 'center', justifyContent: 'center', padding: 24, gap: 12}}
    >
      {props.title ? (
        <Text accessibilityRole="header" style={{color: colors.text, fontSize: 19, fontWeight: '600', textAlign: 'center'}}>
          {props.title}
        </Text>
      ) : null}
      {props.line ? (
        <Text style={{color: colors.textMuted, fontSize: 16, textAlign: 'center'}}>{props.line}</Text>
      ) : null}
      {props.code ? (
        <Text style={{color: colors.textMuted, fontSize: 14, fontVariant: ['tabular-nums']}}>{copy.codeLabel(props.code)}</Text>
      ) : null}
      {props.action ? (
        <Button title={props.action.label} variant="secondary" targetSize={target} onPress={props.action.onPress} />
      ) : null}
      {props.children}
    </View>
  );
}
