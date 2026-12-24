import {useEffect} from 'react';
import {router, useLocalSearchParams} from 'expo-router';
import {Button} from '@nyc-tron/ui/components/Button';
import {EmptyState} from '@nyc-tron/ui/components/feedback/EmptyState';
import {Sheet} from '@nyc-tron/ui/components/overlays/Sheet';
import {perform} from '../../src/input/controller';
import {watch} from '../../src/player/controller';
import {useCatalogStore} from '../../src/stores/catalog';
import {useHistoryStore} from '../../src/stores/history';
import {useInputStore} from '../../src/stores/input';
import {usePlayerStore} from '../../src/stores/player';
import {Text, View} from '../../src/tron/native-peer';
import {copy, phaseText, playbackErrorText, unavailableDetail} from '../../src/ui/copy';
import {RowList} from '../../src/ui/RowList';
import type {Row} from '../../src/ui/RowList';
import {Screen} from '../../src/ui/Screen';
import {SeekRail} from '../../src/ui/SeekRail';

const {player} = copy;

/** What the session is doing, in the region the native video surface will occupy. */
function Surface() {
  const backend = usePlayerStore(state => state.backend);
  const phase = usePlayerStore(state => state.snapshot?.phase);
  const failure = usePlayerStore(state =>
    state.snapshot?.phase === 'failed' ? state.snapshot.errorCode : undefined
  );
  const commandError = usePlayerStore(state => state.commandError);
  if (backend.status === 'unavailable') {
    return <EmptyState title={player.unavailableTitle} description={unavailableDetail(backend.reason)} />;
  }
  const status =
    failure !== undefined
      ? playbackErrorText(failure)
      : commandError !== undefined
        ? player.commandFailed(commandError)
        : phaseText(phase === undefined || phase === 'failed' ? 'loading' : phase);
  return (
    <Text accessibilityLiveRegion="polite" className="px-4 text-center text-base text-text">
      {status}
    </Text>
  );
}

function Transport() {
  const ready = usePlayerStore(state => state.backend.status === 'ready' && state.snapshot !== undefined);
  const canSeek = usePlayerStore(state => state.backend.status === 'ready' && state.backend.canSeek);
  const playing = usePlayerStore(
    state => state.snapshot?.phase === 'playing' || state.snapshot?.phase === 'buffering'
  );
  return (
    <View className="flex-row items-center justify-center gap-3 px-3 py-2">
      <Button
        title={player.seekBack}
        accessibilityLabel={player.seekBackLabel}
        variant="secondary"
        targetSize={44}
        disabled={!ready || !canSeek}
        onPress={() => perform({type: 'seek', deltaMs: -10_000})}
      />
      <Button
        title={playing ? player.pause : player.play}
        size="lg"
        targetSize={56}
        disabled={!ready}
        onPress={() => perform({type: 'toggle-playback'})}
      />
      <Button
        title={player.seekForward}
        accessibilityLabel={player.seekForwardLabel}
        variant="secondary"
        targetSize={44}
        disabled={!ready || !canSeek}
        onPress={() => perform({type: 'seek', deltaMs: 10_000})}
      />
    </View>
  );
}

export default function Watch() {
  const {videoId} = useLocalSearchParams<{videoId: string}>();
  const video = useCatalogStore(state =>
    state.video.status === 'ready' && state.video.data.id === videoId ? state.video.data : undefined
  );
  const actionsOpen = useInputStore(state => state.overlays.includes('player-actions'));
  const preciseSeek = useInputStore(state => state.preciseSeek);
  const backendReady = usePlayerStore(state => state.backend.status === 'ready');

  useEffect(() => {
    watch(videoId);
    useCatalogStore.getState().loadVideo(videoId);
    useInputStore.getState().setSurface('player');
    return () => {
      const input = useInputStore.getState();
      input.dismiss('player-actions');
      input.setSurface('list');
    };
  }, [videoId]);
  useEffect(() => {
    if (video) useHistoryStore.getState().record(video);
  }, [video]);

  const actions: Row[] = [
    {
      key: 'precise',
      title: player.preciseSeek,
      trailing: preciseSeek ? copy.on : copy.off,
      onActivate: () => useInputStore.getState().setPreciseSeek(!preciseSeek),
    },
  ];
  if (video) {
    actions.push({
      key: 'channel',
      title: player.openChannel,
      detail: video.channelTitle,
      onActivate: () => {
        useInputStore.getState().dismiss('player-actions');
        router.push(`/channel/${encodeURIComponent(video.channelId)}`);
      },
    });
  }
  return (
    <Screen
      title={player.title}
      actions={
        <Button
          title={player.more}
          variant="ghost"
          size="sm"
          targetSize={44}
          onPress={() => useInputStore.getState().open('player-actions')}
        />
      }>
      <View className="flex-1 items-center justify-center bg-surface-sunken">
        <Surface />
      </View>
      <View className="gap-1 px-3 pt-2">
        {backendReady ? <SeekRail /> : null}
        {video ? (
          <>
            <Text numberOfLines={2} className="text-base font-semibold text-text">
              {video.title}
            </Text>
            <Text numberOfLines={1} className="text-sm text-text-muted">
              {video.channelTitle}
            </Text>
          </>
        ) : null}
      </View>
      {backendReady ? <Transport /> : null}
      <Sheet
        open={actionsOpen}
        onOpenChange={open => {
          if (!open) useInputStore.getState().dismiss('player-actions');
        }}
        title={player.actionsTitle}
        closeLabel={player.closeActions}
        bodyMode="custom">
        {actionsOpen ? <RowList listKey="player-actions" label={player.actionsTitle} rows={actions} /> : null}
      </Sheet>
    </Screen>
  );
}
