// The one playback session. It lives here, above every route, so pushing or
// leaving /watch never opens a second decoder. Routes call these functions;
// they never hold the native object.
import {openPlaybackSession} from '../native/playback';
import type {PlaybackSession} from '../native/playback';
import {usePlayerStore} from '../stores/player';

let session: PlaybackSession | undefined;

function report(error: unknown): void {
  const message = error instanceof Error ? error.message : String(error);
  const code = message.split(':', 1)[0] ?? message;
  // A newer load replaced this one. The newer one reports its own outcome.
  if (code === 'SESSION_REPLACED') return;
  usePlayerStore.setState({commandError: code});
}

/** Plays `mediaId` in the shared session. Asking for the media that is already loaded does nothing. */
export function watch(mediaId: string): void {
  if (usePlayerStore.getState().mediaId === mediaId) return;
  if (!session) {
    const opened = openPlaybackSession();
    if (!opened.available) {
      usePlayerStore.setState({backend: {status: 'unavailable', reason: opened.reason}});
      return;
    }
    session = opened.object;
    usePlayerStore.setState({backend: {status: 'ready', canSeek: session.canSeek}});
    session.addOnSnapshotListener(snapshot => usePlayerStore.setState({snapshot}));
  }
  usePlayerStore.setState({mediaId, commandError: undefined});
  const current = session;
  current.load(mediaId).then(() => current.play()).catch(report);
}

export function togglePlayback(): void {
  const phase = usePlayerStore.getState().snapshot?.phase;
  if (!session || phase === undefined) return;
  if (phase === 'playing' || phase === 'buffering') session.pause().catch(report);
  else if (phase === 'paused' || phase === 'ended') session.play().catch(report);
}

export function seekBy(deltaMs: number): void {
  const {snapshot, backend} = usePlayerStore.getState();
  if (!session || !snapshot || backend.status !== 'ready' || !backend.canSeek) return;
  session.seekTo(Math.max(0, snapshot.positionMs + deltaMs)).catch(report);
}
