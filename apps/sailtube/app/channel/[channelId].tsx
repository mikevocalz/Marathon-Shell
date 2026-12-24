import {useEffect} from 'react';
import {useLocalSearchParams} from 'expo-router';
import {useCatalogStore} from '../../src/stores/catalog';
import {copy} from '../../src/ui/copy';
import {RowList} from '../../src/ui/RowList';
import {catalogRows} from '../../src/ui/rows';
import {Screen} from '../../src/ui/Screen';

export default function ChannelScreen() {
  const {channelId} = useLocalSearchParams<{channelId: string}>();
  const channel = useCatalogStore(state => state.channel);
  const loadChannel = useCatalogStore(state => state.loadChannel);
  useEffect(() => loadChannel(channelId), [channelId, loadChannel]);
  const loaded = channel.status === 'ready' && channel.data.id === channelId ? channel.data : undefined;
  return (
    <Screen title={loaded?.title ?? copy.channel.title}>
      <RowList
        listKey={'channel:' + channelId}
        label={copy.channel.listLabel}
        rows={catalogRows(
          loaded ? {status: 'ready', data: loaded.videos} : channel.status === 'ready' ? {status: 'loading'} : channel,
          () => loadChannel(channelId)
        )}
      />
    </Screen>
  );
}
