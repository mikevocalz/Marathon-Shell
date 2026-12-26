// Every string a person can read or hear in SailTube.
import type {CatalogErrorCode} from '../catalog/catalog';
import type {UnavailableReason} from '../native/nitro';
import type {PlaybackErrorCode, PlaybackPhase} from '../native/playback';
import type {AuthNotice} from '../stores/auth';

export const copy = {
  appName: 'SailTube',
  back: 'Back',
  on: 'On',
  off: 'Off',
  home: {
    listLabel: 'Home',
    search: 'Search',
    library: 'Library',
    settings: 'Settings',
    nowPlaying: 'Now playing',
  },
  catalog: {
    notConfiguredTitle: 'No video catalog yet',
    notConfiguredDetail: 'This build of SailTube can’t reach PeerTube.',
    loading: 'Loading videos…',
    errorTitle: 'Couldn’t load videos',
    offlineDetail: 'Check the connection, then select to try again.',
    missingDetail: 'The server doesn’t share this. Select to try again.',
    serverDetail: 'The server’s answer couldn’t be read. Select to try again.',
    emptyTitle: 'No videos found',
  },
  search: {
    title: 'Search',
    fieldLabel: 'Search PeerTube',
    listLabel: 'Search results',
    recentLabel: 'Recent searches',
    clearRecent: 'Clear recent searches',
    emptyDetail: 'Try different words.',
  },
  library: {
    title: 'Library',
    listLabel: 'Library',
    history: 'History',
    historyDetail: 'Videos you opened since SailTube started',
    historyEmptyTitle: 'No history yet',
    historyEmptyDetail: 'Videos you open show up here until SailTube closes.',
    clearHistory: 'Clear history',
  },
  channel: {title: 'Channel', listLabel: 'Channel videos'},
  player: {
    title: 'Player',
    play: 'Play',
    pause: 'Pause',
    seekBack: '−10 s',
    seekBackLabel: 'Back 10 seconds',
    seekForward: '+10 s',
    seekForwardLabel: 'Forward 10 seconds',
    more: 'More',
    actionsTitle: 'Player options',
    closeActions: 'Close player options',
    preciseSeek: 'Wheel seeks 1 second at a time',
    openChannel: 'Go to channel',
    fullscreen: 'Full screen',
    exitFullscreen: 'Exit full screen',
    speed: 'Speed',
    speedValue: (rate: number) => `${rate}×`,
    quality: 'Picture quality',
    qualityValue: (height: number) => `${height}p`,
    captions: 'Captions',
    captionsNone: 'This video has none',
    positionLabel: 'Playback position',
    commandFailed: (code: string) => `That didn’t work (${code}).`,
    unavailableTitle: 'Playback isn’t available',
    miniOpen: 'Open player',
  },
  settings: {
    title: 'Settings',
    listLabel: 'Settings',
    account: 'YouTube account',
    server: 'PeerTube server',
    searchEverywhere: 'Search all of PeerTube',
    searchEverywhereDetail: 'Off searches only your server',
    catalog: 'Video catalog',
    playback: 'Playback',
    available: 'Available',
    notSetUp: 'Not set up in this build',
    notCheckedYet: 'Checked when you first play a video',
    hardware: 'Wheel and side button',
  },
  server: {
    title: 'PeerTube server',
    fieldLabel: 'Server address',
    save: 'Use this server',
    reset: 'Use the default server',
    invalid: 'Enter a server address, such as peertube.tv.',
    detail: 'The home feed comes from this server until SailTube closes.',
  },
  account: {
    title: 'YouTube account',
    listLabel: 'YouTube account',
    connect: 'Connect YouTube',
    connectDetail: 'Approve on your phone or computer. No password on this device.',
    disconnect: 'Disconnect',
    signedOut: 'Not connected',
    connected: 'Connected',
    starting: 'Getting a code…',
    waiting: 'Waiting for approval',
    notConfiguredTitle: 'Account connection isn’t set up',
    notConfiguredDetail: 'This build has no Google client ID.',
    unavailableTitle: 'Account connection isn’t available',
    confirmTitle: 'Disconnect YouTube?',
    confirmDetail: 'SailTube removes this account from the device. You can connect again later.',
    confirmAction: 'Disconnect account',
    keepAction: 'Keep connected',
    closeConfirm: 'Close',
  },
  pairing: {
    title: 'Connect YouTube',
    stepUrl: 'On your phone or computer, go to',
    stepCode: 'Then enter this code',
    waiting: 'Waiting for approval on your phone',
    cancel: 'Cancel',
    expiresAt: (time: string) => `Code works until ${time}`,
    done: 'Done',
  },
} as const;

/** Why a native feature is missing, in words for the person holding the device. */
export function unavailableDetail(reason: UnavailableReason): string {
  switch (reason) {
    case 'nitro-not-installed':
      return 'This device’s system software doesn’t include SailTube’s native services.';
    case 'class-not-registered':
      return 'This build of the system doesn’t include this feature.';
    case 'construction-failed':
      return 'The feature failed to start. Restart SailTube and try again.';
  }
}

export function phaseText(phase: PlaybackPhase): string {
  switch (phase) {
    case 'idle':
      return 'Nothing playing';
    case 'loading':
      return 'Loading…';
    case 'paused':
      return 'Paused';
    case 'playing':
      return 'Playing';
    case 'buffering':
      return 'Buffering…';
    case 'ended':
      return 'Finished';
  }
}

export function playbackErrorText(code: PlaybackErrorCode | CatalogErrorCode): string {
  switch (code) {
    case 'invalid-media-id':
      return 'This video link isn’t valid.';
    case 'unavailable-content':
      return 'This video isn’t available.';
    case 'unsupported-format':
      return 'This device can’t play this video’s format.';
    case 'auth-required':
      return 'The server keeps this video private.';
    case 'network-unavailable':
      return 'No connection. Check the network and try again.';
    case 'timeout':
      return 'The video took too long to load. Try again.';
    case 'malformed-response':
      return 'The server’s answer couldn’t be read. Try again.';
    case 'decoder-failure':
      return 'Playback stopped because of a decoding problem.';
  }
}

export function authNoticeText(notice: AuthNotice): string {
  switch (notice) {
    case 'denied':
      return 'Access wasn’t approved. Connect again if that was a mistake.';
    case 'expired':
      return 'The code expired before it was approved. Connect again for a new one.';
    case 'cancelled':
      return 'Pairing cancelled.';
    case 'network-unavailable':
      return 'No connection. Check the network and connect again.';
    case 'invalid-grant':
      return 'YouTube access ended. Connect again.';
    case 'scope-mismatch':
      return 'Google didn’t grant the access SailTube asked for. Connect again and approve it.';
    case 'credential-store-failed':
      return 'SailTube couldn’t save the account on this device. Connect again.';
    case 'malformed-response':
      return 'Google sent something SailTube couldn’t read. Connect again.';
    case 'start-failed':
      return 'Pairing couldn’t start. Connect again.';
  }
}

/** `3:07` or `1:02:45`. */
export function clockText(ms: number): string {
  const total = Math.floor(ms / 1000);
  const seconds = String(total % 60).padStart(2, '0');
  const minutes = Math.floor(total / 60) % 60;
  const hours = Math.floor(total / 3600);
  return hours > 0 ? `${hours}:${String(minutes).padStart(2, '0')}:${seconds}` : `${minutes}:${seconds}`;
}
