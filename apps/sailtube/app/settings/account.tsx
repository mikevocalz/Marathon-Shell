import {router} from 'expo-router';
import {Sheet} from '@nyc-tron/ui/components/overlays/Sheet';
import {connect, disconnect} from '../../src/auth/controller';
import {useAuthStore} from '../../src/stores/auth';
import {useInputStore} from '../../src/stores/input';
import {authNoticeText, copy, unavailableDetail} from '../../src/ui/copy';
import {RowList} from '../../src/ui/RowList';
import type {Row} from '../../src/ui/RowList';
import {Screen} from '../../src/ui/Screen';

const {account} = copy;
const openPairing = () => router.push('/auth/youtube');

export default function Account() {
  const view = useAuthStore(state => state.view);
  const confirming = useInputStore(state => state.overlays.includes('disconnect-confirm'));
  const closeConfirm = () => useInputStore.getState().dismiss('disconnect-confirm');

  let rows: Row[];
  switch (view.status) {
    case 'unavailable':
      rows = [{key: 'state', title: account.unavailableTitle, detail: unavailableDetail(view.reason)}];
      break;
    case 'not-configured':
      rows = [{key: 'state', title: account.notConfiguredTitle, detail: account.notConfiguredDetail}];
      break;
    case 'signed-out':
      rows = [
        view.notice === undefined
          ? {key: 'state', title: account.signedOut}
          : {key: 'state', title: account.signedOut, detail: authNoticeText(view.notice)},
        {
          key: 'connect',
          title: account.connect,
          detail: account.connectDetail,
          onActivate: () => {
            void connect();
            openPairing();
          },
        },
      ];
      break;
    case 'starting':
    case 'waiting':
      rows = [{key: 'state', title: account.waiting, onActivate: openPairing}];
      break;
    case 'connected':
      rows = [
        {key: 'state', title: view.account.displayName, detail: view.account.email, trailing: account.connected},
        {
          key: 'disconnect',
          title: account.disconnect,
          onActivate: () => useInputStore.getState().open('disconnect-confirm'),
        },
      ];
  }
  return (
    <Screen title={account.title}>
      <RowList listKey="account" label={account.listLabel} rows={rows} />
      <Sheet
        open={confirming}
        onOpenChange={open => {
          if (!open) closeConfirm();
        }}
        title={account.confirmTitle}
        closeLabel={account.closeConfirm}
        bodyMode="custom">
        {confirming ? (
          <RowList
            listKey="disconnect-confirm"
            fitRows
            label={account.confirmTitle}
            rows={[
              {key: 'detail', title: account.confirmDetail},
              {
                key: 'confirm',
                title: account.confirmAction,
                onActivate: () => {
                  closeConfirm();
                  void disconnect();
                },
              },
              {key: 'keep', title: account.keepAction, onActivate: closeConfirm},
            ]}
          />
        ) : null}
      </Sheet>
    </Screen>
  );
}
