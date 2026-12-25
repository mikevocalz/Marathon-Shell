// The success or error line of the last action, above the bottom bar.
// Success ("Deleted 3 photos") may carry Undo; an error carries its code.
import {Text, View} from 'react-native';
import {Button} from '@nyc-tron/ui/components/Button';
import {useNotice} from '../stores/notice';
import {copy} from './copy';
import {useMediaLayout, useTheme} from './theme';

export function NoticeLine() {
  const notice = useNotice(state => state.notice);
  const clear = useNotice(state => state.clear);
  const {colors} = useTheme();
  const {target} = useMediaLayout();
  if (notice === undefined) return null;
  return (
    <View
      testID={`notice-${notice.tone}`}
      accessibilityLiveRegion={notice.tone === 'error' ? 'assertive' : 'polite'}
      style={{flexDirection: 'row', alignItems: 'center', gap: 12, paddingHorizontal: 16, paddingVertical: 8, backgroundColor: colors.surfaceRaised}}
    >
      <View style={{flex: 1}}>
        <Text style={{color: notice.tone === 'error' ? colors.danger : colors.text, fontSize: 16}}>{notice.text}</Text>
        {notice.code ? <Text style={{color: colors.textMuted, fontSize: 14}}>{copy.codeLabel(notice.code)}</Text> : null}
      </View>
      {notice.action ? (
        <Button
          title={notice.action.label}
          variant="ghost"
          targetSize={target}
          onPress={() => {
            const run = notice.action?.run;
            clear();
            run?.();
          }}
        />
      ) : null}
    </View>
  );
}
