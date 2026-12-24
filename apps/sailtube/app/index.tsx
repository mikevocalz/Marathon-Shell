import {useEffect} from 'react';
import {router} from 'expo-router';
import {useCatalogStore} from '../src/stores/catalog';
import {usePlayerStore} from '../src/stores/player';
import {copy} from '../src/ui/copy';
import {RowList} from '../src/ui/RowList';
import type {Row} from '../src/ui/RowList';
import {catalogRows} from '../src/ui/rows';
import {Screen} from '../src/ui/Screen';

const {home} = copy;
const SECTIONS: readonly Row[] = [
  {key: 'search', title: home.search, onActivate: () => router.push('/search')},
  {key: 'library', title: home.library, onActivate: () => router.push('/library')},
  {key: 'settings', title: home.settings, onActivate: () => router.push('/settings')},
];

export default function Home() {
  const feed = useCatalogStore(state => state.home);
  const loadHome = useCatalogStore(state => state.loadHome);
  const mediaId = usePlayerStore(state => state.mediaId);
  useEffect(loadHome, [loadHome]);
  const nowPlaying: Row[] =
    mediaId === undefined
      ? []
      : [
          {
            key: 'now-playing',
            title: home.nowPlaying,
            onActivate: () => router.push(`/watch/${encodeURIComponent(mediaId)}`),
          },
        ];
  return (
    <Screen title={copy.appName} root>
      <RowList
        listKey="home"
        label={home.listLabel}
        rows={[...nowPlaying, ...SECTIONS, ...catalogRows(feed, loadHome)]}
      />
    </Screen>
  );
}
