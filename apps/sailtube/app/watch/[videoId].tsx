import {useEffect} from 'react';
import {router, useLocalSearchParams} from 'expo-router';
import {Button} from '@nyc-tron/ui/components/Button';
import {EmptyState} from '@nyc-tron/ui/components/feedback/EmptyState';
import {Sheet} from '@nyc-tron/ui/components/overlays/Sheet';
import {handleInput, perform} from '../../src/input/controller';
import {placeVideo, RATES, setCaptionLanguage, setMaxHeight, setRate, watch} from '../../src/player/controller';
import {useCatalogStore} from '../../src/stores/catalog';
import {useHistoryStore} from '../../src/stores/history';
import {useInputStore} from '../../src/stores/input';
import {playingHeight, usePlayerStore} from '../../src/stores/player';
import {Pressable, Text, View} from '../../src/tron/native-peer';
import {copy, phaseText, playbackErrorText, unavailableDetail} from '../../src/ui/copy';
import {RowList} from '../../src/ui/RowList';
import type {Row} from '../../src/ui/RowList';
import {Screen} from '../../src/ui/Screen';
import {SeekRail} from '../../src/ui/SeekRail';

const {player} = copy;

/** The value after `current`, going back to the first after the last. */
function after<T>(values: readonly T[], current: T): T | undefined {
  return values[(values.indexOf(current) + 1) % values.length];
}

/** What the session is doing, until there is a picture to show instead. */
function Status() {
  const backend = usePlayerStore(state => state.backend);
  const phase = usePlayerStore(state => state.snapshot?.phase ?? 'loading');
  const failure = usePlayerStore(state =>
    state.snapshot?.phase === 'failed' ? state.snapshot.errorCode : state.streamError
  );
  const commandError = usePlayerStore(state => state.commandError);
  if (backend.status === 'unavailable') {
    return <EmptyState title={player.unavailableTitle} description={unavailableDetail(backend.reason)} />;
  }
  if (failure === undefined && commandError === undefined && (phase === 'playing' || phase === 'paused')) return null;
  const status =
    failure !== undefined
      ? playbackErrorText(failure)
      : commandError !== undefined
        ? player.commandFailed(commandError)
        : phaseText(phase === 'failed' ? 'loading' : phase);
  return (
    <View className="rounded-control bg-surface-raised px-3 py-2">
      <Text accessibilityLiveRegion="polite" className="text-center text-base text-text">
        {status}
      </Text>
    </View>
  );
}

/** Asks the native session to draw the video behind this view, and to hide it when the view goes. */
function VideoRegion({fullscreen}: {fullscreen: boolean}) {
  const turned = usePlayerStore(state => state.turned);
  useEffect(() => () => placeVideo(undefined), []);
  return (
    <View
      className={fullscreen ? 'flex-1' : 'w-full items-center justify-center'}
      style={fullscreen ? undefined : {aspectRatio: 16 / 9}}
      onLayout={({nativeEvent: {layout}}) =>
        placeVideo({
          x: layout.x,
          y: layout.y,
          width: layout.width,
          height: layout.height,
          rotation: fullscreen && layout.height > layout.width ? 90 : 0,
        })
      }>
      {fullscreen ? (
        <Pressable
          className="flex-1 w-full items-center justify-center"
          accessibilityRole="button"
          accessibilityLabel={player.exitFullscreen}
          onPress={() => handleInput({kind: 'back'})}>
          <View style={turned ? {transform: [{rotate: '90deg'}]} : undefined}>
            <Status />
          </View>
        </Pressable>
      ) : (
        <Status />
      )}
    </View>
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

function useActions(videoId: string): Row[] {
  const video = useCatalogStore(state =>
    state.video.status === 'ready' && state.video.data.id === videoId ? state.video.data : undefined
  );
  const preciseSeek = useInputStore(state => state.preciseSeek);
  const backend = usePlayerStore(state => state.backend);
  const rate = usePlayerStore(state => state.rate);
  const heights = usePlayerStore(state => state.heights);
  const maxHeight = usePlayerStore(state => state.maxHeight);
  const tracks = usePlayerStore(state => state.captionTracks);
  const language = usePlayerStore(state => state.captionLanguage);
  const track = tracks.find(candidate => candidate.id === language);
  const height = playingHeight(heights, maxHeight);

  const rows: Row[] = [];
  if (backend.status === 'ready' && backend.canShowCaptions) {
    rows.push(
      tracks.length === 0
        ? {key: 'captions', title: player.captions, detail: player.captionsNone}
        : {
            key: 'captions',
            title: player.captions,
            trailing: track?.label ?? copy.off,
            onActivate: () => setCaptionLanguage(after([undefined, ...tracks.map(({id}) => id)], track?.id)),
          }
    );
  }
  if (height !== undefined) {
    rows.push({
      key: 'quality',
      title: player.quality,
      trailing: player.qualityValue(height),
      onActivate: () => setMaxHeight(after(heights, height) ?? height),
    });
  }
  if (backend.status === 'ready' && backend.canSetRate) {
    rows.push({
      key: 'speed',
      title: player.speed,
      trailing: player.speedValue(rate),
      onActivate: () => setRate(after<number>(RATES, rate) ?? 1),
    });
  }
  rows.push({
    key: 'precise',
    title: player.preciseSeek,
    trailing: preciseSeek ? copy.on : copy.off,
    onActivate: () => useInputStore.getState().setPreciseSeek(!preciseSeek),
  });
  if (video) {
    rows.push({
      key: 'channel',
      title: player.openChannel,
      detail: video.channelTitle,
      onActivate: () => {
        useInputStore.getState().dismiss('player-actions');
        router.push(`/channel/${encodeURIComponent(video.channelId)}`);
      },
    });
  }
  return rows;
}

export default function Watch() {
  const {videoId} = useLocalSearchParams<{videoId: string}>();
  const video = useCatalogStore(state =>
    state.video.status === 'ready' && state.video.data.id === videoId ? state.video.data : undefined
  );
  const actionsOpen = useInputStore(state => state.overlays.includes('player-actions'));
  const fullscreen = useInputStore(state => state.overlays.includes('fullscreen'));
  const backendReady = usePlayerStore(state => state.backend.status === 'ready');
  const actions = useActions(videoId);

  useEffect(() => {
    watch(videoId);
    useInputStore.getState().setSurface('player');
    return () => {
      const input = useInputStore.getState();
      input.dismiss('player-actions');
      input.dismiss('fullscreen');
      input.setSurface('list');
    };
  }, [videoId]);
  useEffect(() => {
    if (video) useHistoryStore.getState().record(video);
  }, [video]);

  return (
    <Screen
      title={player.title}
      overVideo
      bare={fullscreen}
      actions={
        <Button
          title={player.more}
          variant="ghost"
          size="sm"
          targetSize={44}
          onPress={() => useInputStore.getState().open('player-actions')}
        />
      }>
      <VideoRegion key={String(fullscreen)} fullscreen={fullscreen} />
      {fullscreen ? null : (
        <View className="flex-1 bg-surface-sunken">
          <View className="flex-1 gap-1 px-3 pt-2">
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
          {backendReady ? (
            <View className="items-center px-3 pb-2">
              <Button
                title={player.fullscreen}
                variant="ghost"
                targetSize={44}
                onPress={() => useInputStore.getState().open('fullscreen')}
              />
            </View>
          ) : null}
        </View>
      )}
      <Sheet
        open={actionsOpen}
        onOpenChange={open => {
          if (!open) useInputStore.getState().dismiss('player-actions');
        }}
        title={player.actionsTitle}
        closeLabel={player.closeActions}
        bodyMode="custom">
        {actionsOpen ? <RowList listKey="player-actions" label={player.actionsTitle} rows={actions} fitRows /> : null}
      </Sheet>
    </Screen>
  );
}
