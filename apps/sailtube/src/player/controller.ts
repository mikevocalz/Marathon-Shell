// The one playback session. It lives here, above every route, so pushing or
// leaving /watch never opens a second decoder. Routes call these functions;
// they never hold the native object.
import {CatalogError, getCatalogProvider} from '../catalog/catalog';
import {openPlaybackSession} from '../native/playback';
import type {PlaybackSession, PlaybackSnapshot, SurfaceFrame} from '../native/playback';
import {useCatalogStore} from '../stores/catalog';
import {usePlayerStore} from '../stores/player';
import {captionAt, parseWebVtt} from './captions';
import type {Cue} from './captions';

export const RATES = [1, 1.25, 1.5, 2, 0.75] as const;

let session: PlaybackSession | undefined;
/** Aborts what the current media still waits for from the catalog. */
let opening: AbortController | undefined;
let readingCaptions: AbortController | undefined;
let cues: readonly Cue[] = [];
let caption = '';

function report(error: unknown): void {
  const message = error instanceof Error ? error.message : String(error);
  const code = message.split(':', 1)[0] ?? message;
  // A newer load replaced this one. The newer one reports its own outcome.
  if (code === 'SESSION_REPLACED') return;
  usePlayerStore.setState({commandError: code});
}

function showCaption(positionMs: number): void {
  const text = captionAt(cues, positionMs);
  if (text === caption) return;
  caption = text;
  session?.setCaption(text);
}

function setCues(next: readonly Cue[]): void {
  cues = next;
  showCaption(usePlayerStore.getState().snapshot?.positionMs ?? 0);
}

function onSnapshot(snapshot: PlaybackSnapshot): void {
  // While the next video's stream is being found, the session still reports the last one.
  if (snapshot.mediaId !== usePlayerStore.getState().mediaId) return;
  usePlayerStore.setState({snapshot});
  showCaption(snapshot.positionMs);
}

function openSession(): PlaybackSession | undefined {
  if (session) return session;
  const opened = openPlaybackSession();
  if (!opened.available) {
    usePlayerStore.setState({backend: {status: 'unavailable', reason: opened.reason}});
    return undefined;
  }
  session = opened.object;
  const {canSeek, canSetRate, canShowCaptions} = session;
  usePlayerStore.setState({backend: {status: 'ready', canSeek, canSetRate, canShowCaptions}});
  session.addOnSnapshotListener(onSnapshot);
  return session;
}

/** Resolves the stream and opens it at `startMs`. Replaces whatever was opening before. */
async function openMedia(mediaId: string, startMs: number, play: boolean): Promise<void> {
  const provider = getCatalogProvider();
  const current = session;
  opening?.abort();
  if (!provider || !current) return;
  const {signal} = (opening = new AbortController());
  const {maxHeight} = usePlayerStore.getState();
  try {
    const stream = await provider.getStream(mediaId, maxHeight, signal);
    if (signal.aborted) return;
    usePlayerStore.setState({heights: stream.heights});
    await current.load({mediaId, url: stream.url, maxHeight, startMs});
    if (!signal.aborted && play) await current.play();
  } catch (error) {
    if (signal.aborted) return;
    if (error instanceof CatalogError) usePlayerStore.setState({streamError: error.code});
    else report(error);
  }
}

async function readCaptions(mediaId: string): Promise<void> {
  const provider = getCatalogProvider();
  const {backend} = usePlayerStore.getState();
  readingCaptions?.abort();
  setCues([]);
  if (!provider || backend.status !== 'ready' || !backend.canShowCaptions) return;
  const {signal} = (readingCaptions = new AbortController());
  // Captions are an addition: a video without them, or a server that fails to
  // list them, still plays and offers no caption choice.
  const tracks = await provider.getCaptionTracks(mediaId, signal).catch(() => []);
  if (signal.aborted) return;
  usePlayerStore.setState({captionTracks: tracks});
  await readChosenTrack(signal);
}

async function readChosenTrack(signal: AbortSignal): Promise<void> {
  const {captionTracks, captionLanguage} = usePlayerStore.getState();
  const track = captionTracks.find(candidate => candidate.id === captionLanguage);
  const text = track ? await getCatalogProvider()?.getCaptionText(track, signal).catch(() => undefined) : undefined;
  if (signal.aborted) return;
  setCues(text === undefined ? [] : parseWebVtt(text));
  // The menu must not claim captions that did not arrive.
  if (track && text === undefined) usePlayerStore.setState({captionLanguage: undefined});
}

/** Plays `mediaId` in the shared session. Asking for media that is already open does nothing. */
export function watch(mediaId: string): void {
  const player = usePlayerStore.getState();
  const failed = player.streamError !== undefined || player.snapshot?.phase === 'failed';
  if (player.mediaId === mediaId && !failed) return;
  useCatalogStore.getState().loadVideo(mediaId);
  if (!openSession()) return;
  // A video that is still playing must not be heard under the next one's title.
  if (player.snapshot?.phase === 'playing') session?.pause().catch(report);
  usePlayerStore.setState({
    mediaId,
    snapshot: undefined,
    streamError: undefined,
    commandError: undefined,
    heights: [],
    captionTracks: [],
  });
  void openMedia(mediaId, 0, true);
  void readCaptions(mediaId);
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

export function setRate(rate: number): void {
  if (!session) return;
  usePlayerStore.setState({rate});
  session.setRate(rate).catch(report);
}

/** Changes the picture height limit and reopens the media where it was. */
export function setMaxHeight(maxHeight: number): void {
  const {mediaId, snapshot} = usePlayerStore.getState();
  usePlayerStore.setState({maxHeight});
  if (mediaId === undefined || !snapshot) return;
  const playing = snapshot.phase === 'playing' || snapshot.phase === 'buffering';
  void openMedia(mediaId, snapshot.positionMs, playing);
}

/** Shows captions in `language`, or none. */
export function setCaptionLanguage(language: string | undefined): void {
  usePlayerStore.setState({captionLanguage: language});
  readingCaptions?.abort();
  readingCaptions = new AbortController();
  void readChosenTrack(readingCaptions.signal);
}

/** Places the video, or hides it while it keeps playing. */
export function placeVideo(frame: SurfaceFrame | undefined): void {
  session?.setSurface(frame);
  usePlayerStore.setState({turned: frame?.rotation === 90});
}
