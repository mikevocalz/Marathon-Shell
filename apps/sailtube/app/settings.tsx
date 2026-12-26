import {router} from 'expo-router';
import {getCatalogProvider} from '../src/catalog/catalog';
import {useAuthStore} from '../src/stores/auth';
import {useInputStore} from '../src/stores/input';
import {usePlayerStore} from '../src/stores/player';
import {useCatalogStore} from '../src/stores/catalog';
import {useServerStore} from '../src/stores/server';
import {copy, unavailableDetail} from '../src/ui/copy';
import {RowList} from '../src/ui/RowList';
import {Screen} from '../src/ui/Screen';

const {settings, account} = copy;

export default function Settings() {
  const auth = useAuthStore(state => state.view);
  const backend = usePlayerStore(state => state.backend);
  const hardware = useInputStore(state => state.hardware);
  const preciseSeek = useInputStore(state => state.preciseSeek);
  const {host, searchEverywhere} = useServerStore();
  const setPreciseSeek = useInputStore(state => state.setPreciseSeek);
  const accountDetail =
    auth.status === 'connected'
      ? auth.account.displayName
      : auth.status === 'unavailable'
        ? account.unavailableTitle
        : auth.status === 'not-configured'
          ? account.notConfiguredTitle
          : auth.status === 'signed-out'
            ? account.signedOut
            : account.waiting;
  const playbackDetail =
    backend.status === 'ready'
      ? settings.available
      : backend.status === 'idle'
        ? settings.notCheckedYet
        : unavailableDetail(backend.reason);
  return (
    <Screen title={settings.title}>
      <RowList
        listKey="settings"
        label={settings.listLabel}
        rows={[
          {
            key: 'server',
            title: settings.server,
            detail: host,
            onActivate: () => router.push('/settings/server'),
          },
          {
            key: 'everywhere',
            title: settings.searchEverywhere,
            detail: settings.searchEverywhereDetail,
            trailing: searchEverywhere ? copy.on : copy.off,
            onActivate: () => {
              useServerStore.setState({searchEverywhere: !searchEverywhere});
              useCatalogStore.getState().resetSearch();
            },
          },
          {
            key: 'account',
            title: settings.account,
            detail: accountDetail,
            onActivate: () => router.push('/settings/account'),
          },
          {
            key: 'precise',
            title: copy.player.preciseSeek,
            trailing: preciseSeek ? copy.on : copy.off,
            onActivate: () => setPreciseSeek(!preciseSeek),
          },
          {
            key: 'catalog',
            title: settings.catalog,
            detail: getCatalogProvider() ? settings.available : settings.notSetUp,
          },
          {key: 'playback', title: settings.playback, detail: playbackDetail},
          {
            key: 'hardware',
            title: settings.hardware,
            detail: hardware === 'connected' ? settings.available : unavailableDetail(hardware),
          },
        ]}
      />
    </Screen>
  );
}
