import {useEffect} from 'react';
import {ProgressBar} from '@nyc-tron/ui/components/feedback/ProgressBar';
import {connect} from '../../src/auth/controller';
import {handleInput} from '../../src/input/controller';
import {useAuthStore} from '../../src/stores/auth';
import {useInputStore} from '../../src/stores/input';
import {Text, View} from '../../src/tron/native-peer';
import {authNoticeText, copy, unavailableDetail} from '../../src/ui/copy';
import {RowList} from '../../src/ui/RowList';
import type {Row} from '../../src/ui/RowList';
import {Screen} from '../../src/ui/Screen';

const {pairing, account} = copy;
const leave = () => handleInput({kind: 'back'});

function clockTime(ms: number): string {
  const time = new Date(ms);
  return `${time.getHours()}:${String(time.getMinutes()).padStart(2, '0')}`;
}

export default function YouTubePairing() {
  const view = useAuthStore(state => state.view);
  const live = view.status === 'starting' || view.status === 'waiting';
  // While a code is live, Back cancels the authorization before it leaves.
  useEffect(() => {
    if (!live) return;
    useInputStore.getState().open('auth-pairing');
    return () => useInputStore.getState().dismiss('auth-pairing');
  }, [live]);

  let message: string;
  let action: Row;
  switch (view.status) {
    case 'starting':
    case 'waiting':
      message = view.status === 'starting' ? account.starting : pairing.waiting;
      action = {key: 'cancel', title: pairing.cancel, onActivate: leave};
      break;
    case 'connected':
      message = `${account.connected}: ${view.account.displayName}`;
      action = {key: 'done', title: pairing.done, onActivate: leave};
      break;
    case 'signed-out':
      message = view.notice === undefined ? account.signedOut : authNoticeText(view.notice);
      action = {key: 'retry', title: account.connect, onActivate: () => void connect()};
      break;
    case 'not-configured':
      message = account.notConfiguredDetail;
      action = {key: 'back', title: copy.back, onActivate: leave};
      break;
    case 'unavailable':
      message = unavailableDetail(view.reason);
      action = {key: 'back', title: copy.back, onActivate: leave};
  }
  return (
    <Screen title={pairing.title}>
      <View className="flex-1 justify-center gap-2 px-4">
        {view.status === 'waiting' ? (
          <>
            <Text className="text-sm text-text-muted">{pairing.stepUrl}</Text>
            <Text selectable className="text-lg font-semibold text-text">
              {view.pairing.verificationUrl}
            </Text>
            <Text className="text-sm text-text-muted">{pairing.stepCode}</Text>
            <Text selectable accessibilityLabel={view.pairing.userCode.split('').join(' ')} className="text-lg font-semibold text-text">
              {view.pairing.userCode}
            </Text>
            <Text className="text-sm text-text-muted">
              {pairing.expiresAt(clockTime(view.pairing.expiresAtMs))}
            </Text>
          </>
        ) : null}
        {live ? (
          <ProgressBar indeterminate label={message} />
        ) : (
          <Text accessibilityLiveRegion="polite" className="text-base text-text">
            {message}
          </Text>
        )}
      </View>
      <View style={{height: 64}}>
        <RowList listKey="pairing" label={pairing.title} rows={[action]} />
      </View>
    </Screen>
  );
}
