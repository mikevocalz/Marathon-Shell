// Test doubles for the native objects and the catalog. They exist only
// under tests/: the release bundle has no player, feed or account of its own.

/** Installs Nitro classes that record what the app asks of them. */
function installNativeDoubles() {
  const native = {
    calls: [],
    /** Sends a hardware event the way the R1 input adapter would. */
    input: undefined,
    /** Answers SailTubeHttp. Only the PeerTube test sets it. */
    http: undefined,
    /** The last frame given to setSurface, and the last caption drawn. */
    surface: undefined,
    caption: '',
    emitSnapshot: undefined,
    emitAuthState: undefined,
    account: {subject: '', displayName: '', email: '', avatarUrl: ''},
    snapshot: {mediaId: '', phase: 'idle', positionMs: 0, durationMs: 0, bufferedMs: 0, errorCode: ''},
  };
  const record = (...call) => {
    native.calls.push(call);
    return Promise.resolve();
  };
  const publish = change => {
    native.snapshot = {...native.snapshot, ...change};
    native.emitSnapshot(native.snapshot);
  };
  const classes = {
    SailTubeInput: class {
      addOnInputListener(listener) {
        native.input = listener;
        return 1;
      }
      removeListener() {}
    },
    SailTubePlaybackSession: class {
      capabilities = ['seek', 'rate', 'captions'];
      load(mediaId, url, maxHeight, startMs) {
        publish({mediaId, phase: 'paused', positionMs: startMs, durationMs: 60_000});
        return record('load', mediaId, url, maxHeight, startMs);
      }
      setRate(rate) {
        return record('setRate', rate);
      }
      setSurface(...frame) {
        native.surface = frame;
      }
      setCaption(text) {
        native.caption = text;
      }
      play() {
        publish({phase: 'playing'});
        return record('play');
      }
      pause() {
        publish({phase: 'paused'});
        return record('pause');
      }
      seekTo(positionMs) {
        publish({positionMs});
        return record('seekTo', positionMs);
      }
      addOnSnapshotListener(listener) {
        native.emitSnapshot = now =>
          listener(now.mediaId, now.phase, now.positionMs, now.durationMs, now.bufferedMs, now.errorCode);
        native.emitSnapshot(native.snapshot);
        return 1;
      }
      removeListener() {}
      dispose() {}
    },
    SailTubeHttp: class {
      get(requestId, url) {
        return native.http(url);
      }
      cancel() {}
    },
    SailTubeGoogleAuth: class {
      isConfigured = true;
      startPairing() {
        native.calls.push(['startPairing']);
        return Promise.resolve({
          verificationUrl: 'https://www.google.com/device',
          userCode: 'GQVQ-JKEC',
          intervalSeconds: 5,
          expiresAtMs: Date.UTC(2030, 0, 1, 12, 30),
        });
      }
      cancelPairing() {
        native.emitAuthState({status: 'cancelled', intervalSeconds: 0, errorCode: ''});
        return record('cancelPairing');
      }
      addOnStateChangedListener(listener) {
        native.emitAuthState = listener;
        listener({status: 'signed-out', intervalSeconds: 0, errorCode: ''});
        return 1;
      }
      removeListener() {}
      getAccount() {
        return Promise.resolve(native.account);
      }
      disconnect() {
        native.account = {subject: '', displayName: '', email: '', avatarUrl: ''};
        return record('disconnect');
      }
    },
    SailTubeSecureStore: class {
      remove(name) {
        return record('remove', name);
      }
    },
  };
  globalThis.NitroModulesProxy = {
    hasHybridClass: name => name in classes,
    getHybridClass: name => classes[name],
  };
  return native;
}

const VIDEOS = [1, 2, 3, 4, 5, 6].map(n => ({
  id: 'video-' + n,
  title: 'Test video ' + n,
  channelId: 'channel-1',
  channelTitle: 'Test channel',
  durationMs: n * 61_000,
}));

const catalogDouble = {
  getHomeFeed: async () => VIDEOS,
  searchVideos: async query => VIDEOS.filter(video => video.title.includes(query)),
  getChannel: async id => ({id, title: 'Test channel', videos: VIDEOS}),
  getVideo: async id => VIDEOS.find(video => video.id === id),
  getStream: async (id, maxHeight) => ({url: `https://media.test/${id}-${maxHeight}.mp4`, heights: [240, 360, 720]}),
  getCaptionTracks: async () => [{id: 'fr', label: 'French', url: 'https://media.test/fr.vtt'}],
  getCaptionText: async () => 'WEBVTT\n\n00:10.000 --> 00:12.000\nBonjour\n',
};

module.exports = {installNativeDoubles, catalogDouble, VIDEOS};
