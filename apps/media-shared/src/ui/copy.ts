// Every string the Camera and Photos apps show, from out/04-design.md
// section 5. Sentence case, "photo" for the thing, "Front" and "Back" for
// the sides. Counts go through `count`, never "photo(s)". Errors name the
// problem, then the next step.

/** "1 photo", "3 photos". */
export function count(n: number, one: string, many: string): string {
  return `${n} ${n === 1 ? one : many}`;
}
export const photos = (n: number) => count(n, 'photo', 'photos');

/** No VisionCamera class, or one with no camera source linked in. */
const CAMERA_NOT_IN_BUILD = {title: "This build can't use the camera", line: 'The camera backend is not part of this build yet.'};

export const copy = {
  photosApp: 'Photos',
  cameraApp: 'Camera',
  back: 'Back',
  tryAgain: 'Try again',
  done: 'Done',
  cancel: 'Cancel',
  undo: 'Undo',
  codeLabel: (code: string) => `Code: ${code}`,
  loading: 'Looking for photos',

  library: {
    albums: 'Albums',
    select: 'Select',
    selectNone: 'Select photos',
    selected: (n: number) => `${n} selected`,
    emptyTitle: 'No photos yet',
    emptyLine: 'Photos you take with Camera show up here.',
    offlineTitle: "Photos can't reach your library",
    offlineLine: 'The photo library service is not running. Try again in a moment.',
    errorTitle: "Photos couldn't load",
    errorLine: 'Something stopped the library from loading. Try again.',
    unavailableTitle: "This build can't open your library",
    unavailableLine: 'The photo library is not part of this build yet.',
    today: 'Today',
    yesterday: 'Yesterday',
    cell: (position: number, total: number, date: string) => `Photo ${position} of ${total}, ${date}`,
    video: (date: string) => `Video, ${date}`,
    loadingMore: 'Loading more photos',
    loadMoreFailed: "Couldn't load more photos. Scroll down to try again.",
  },

  actions: {
    favourite: 'Favourite',
    unfavourite: 'Unfavourite',
    edit: 'Edit',
    delete: 'Delete',
    details: 'Details',
    restore: 'Restore',
    deleteNow: 'Delete now',
    restoreAll: 'Restore all',
    deleteAll: 'Delete all',
    deleted: (n: number) => `Deleted ${photos(n)}`,
    restored: (n: number) => `Restored ${photos(n)}`,
    favourited: (n: number) => `Added ${photos(n)} to Favourites`,
    unfavourited: (n: number) => `Removed ${photos(n)} from Favourites`,
    deleteFailed: (n: number) => `Couldn't delete ${photos(n)}. They may be in use. Try again.`,
    restoreFailed: "Couldn't restore the photo. Its original folder is missing.",
    favouriteFailed: "Couldn't change Favourites. Try again.",
    deleteNowTitle: (n: number) => `Delete ${photos(n)} now?`,
    deleteNowBody: "They'll be gone from this device. This can't be undone.",
    deleteAllTitle: (n: number) => `Delete all ${photos(n)}?`,
    deleteAllBody: "This can't be undone.",
    deleteConfirm: (n: number) => `Delete ${photos(n)}`,
    /** R1 only: kept and recently deleted photos share one small store. */
    deleteSharedSpaceBody: "Recently deleted shares space with your photos. Deleting these makes room for new ones. This can't be undone.",
  },

  albums: {
    title: 'Albums',
    favourites: 'Favourites',
    recentlyDeleted: 'Recently deleted',
    countLine: (n: number) => photos(n),
    emptyTitle: 'No albums',
    emptyLine: 'Albums you make show up here.',
    albumEmptyTitle: 'This album is empty',
    albumEmptyLine: 'Photos you add to it show up here.',
    favouritesEmptyTitle: 'No favourites',
    favouritesEmptyLine: 'Tap Favourite on a photo to keep it here.',
  },

  trash: {
    title: 'Recently deleted',
    retention: 'Photos stay here for 30 days.',
    emptyTitle: 'Nothing here',
    emptyLine: 'Deleted photos stay here for 30 days.',
    daysLeft: (days: number) => (days <= 0 ? 'Today' : count(days, 'day', 'days')),
    daysLeftLong: (days: number) => (days <= 0 ? 'Deleted today' : `${count(days, 'day', 'days')} left`),
  },

  viewer: {
    title: (date: string) => date,
    position: (n: number, total: number) => `Photo ${n} of ${total}`,
    missingTitle: 'This photo was moved or deleted outside Photos.',
    missingLine: 'Go back to see the rest of your library.',
    corruptTitle: "Can't open this photo. The file may be damaged.",
    detailsTaken: 'Taken',
    detailsSize: 'Size',
    detailsFile: 'File',
    sizeValue: (w: number, h: number) => `${w} × ${h}`,
    backToLibrary: 'Back to library',
  },

  editor: {
    title: 'Edit',
    cancel: 'Cancel',
    saving: 'Saving',
    rendering: 'Showing your edit',
    previewLabel: 'Edited photo preview',
    shapeOriginal: 'Original',
    shapeSquare: 'Square',
    shapeWide: '4:3',
    shapeTall: '3:4',
    saveCopy: 'Save copy',
    crop: 'Crop',
    adjust: 'Adjust',
    rotate: 'Rotate',
    flip: 'Flip',
    exposure: 'Exposure',
    contrast: 'Contrast',
    warmth: 'Warmth',
    reset: 'Reset',
    less: (name: string) => `Less ${name.toLowerCase()}`,
    more: (name: string) => `More ${name.toLowerCase()}`,
    value: (v: number) => (v > 0 ? `+${v.toFixed(1)}` : v.toFixed(1)),
    saved: 'Saved as a copy',
    view: 'View',
    openingTitle: 'Opening photo',
    unavailableTitle: "This build can't edit photos",
    unavailableLine: 'The photo editor is not part of this build yet.',
    openFailedTitle: "Couldn't open this photo for editing",
    openFailedLine: 'Go back and try again.',
    previewFailed: "Couldn't show the edit. Try again.",
    saveFailed: "Copy wasn't saved. Free up space and try again.",
    discardTitle: 'Discard changes?',
    discardBody: "Your edits to this photo won't be saved.",
    discard: 'Discard',
    keepEditing: 'Keep editing',
  },

  camera: {
    settings: 'Settings',
    settingsTitle: 'Camera settings',
    front: 'Front',
    back: 'Back',
    frontName: 'Front camera',
    backName: 'Back camera',
    takePhoto: 'Take photo',
    takePhotoUnavailable: (reason: string) => `Take photo, unavailable. ${reason}`,
    cancelTimer: (s: number) => `Cancel timer, ${count(s, 'second', 'seconds')} left`,
    takingPhoto: 'Taking photo',
    readyPress: 'Press to take a photo',
    readyTap: 'Tap to take a photo',
    starting: 'Starting camera',
    turningTo: (side: 'front' | 'back') => (side === 'front' ? 'Turning to front camera' : 'Turning to back camera'),
    saved: 'Photo saved',
    lastPhoto: 'Last photo',
    lastPhotoLabel: 'Last photo, not a live view',
    lastPhotoButton: (time: string) => `Last photo, taken ${time}. Opens the photo.`,
    noPhotos: 'No photos yet',
    paused: 'Camera paused',
    pausedLine: 'Camera stops while another app is in front.',
    resume: 'Resume',
    // R1 storage (PHASE0 6a): plain counts, neutral until the store is full.
    photosLeft: (n: number) => `About ${photos(n)} left`,
    photosLeftLow: (n: number) => `About ${photos(n)} left. Delete some to make room.`,
    replacingDeleted: 'Full. New photos replace ones in Recently deleted.',
    fullTitle: 'R1 is full.',
    fullLine: 'Delete photos to take more. Emptying Recently deleted frees space right away.',
    fullShutter: 'R1 is full',
    openRecentlyDeleted: 'Open Recently deleted',
    deletePhotos: 'Delete photos',
  },

  settings: {
    timer: 'Timer',
    timerOff: 'Off',
    timerSeconds: (s: number) => `${s} s`,
    timerHint: 'Waits before it takes the photo.',
    storage: 'Photo storage',
    storageFree: (free: string) => `${free} free`,
    storageUnknown: "Can't read free space right now.",
    notSaved: 'Settings reset when Camera closes.',
  },

  /** Camera failure messages by stable code. */
  cameraErrors: {
    'permission/denied': {title: 'Camera access is off', line: 'Turn it on in Settings to take photos.'},
    'device/none': {title: 'This device has no camera.', line: 'You can still view and edit photos in Photos.'},
    'device/busy': {title: 'Camera is in use by another app.', line: 'Close it and try again.'},
    'r1/too-hot': {title: 'Camera is too warm.', line: "Let R1 cool down for a few minutes. It'll be ready again on its own."},
    'r1/too-cold': {title: 'Camera is too cold.', line: "Warm R1 up a little. It'll be ready again on its own."},
    'r1/quarantined': {title: 'Camera stopped after repeated faults.', line: 'Restart R1 to use the camera again.'},
    'r1/timeout': {title: 'Photo took too long and was cancelled.', line: 'Try again.'},
    'r1/sensor': {title: "Camera sensor didn't respond.", line: 'Try again.'},
    'session/start-failed': {title: "Camera didn't start.", line: 'Try again. If it keeps happening, restart the device.'},
    'session/disposed': {title: 'Camera closed before the photo finished.', line: 'Try again.'},
    'capture/failed': {title: "Couldn't take the photo.", line: 'Try again.'},
    'storage/full': {title: 'Storage is full.', line: 'Delete some photos or videos to take more.'},
    'storage/write-failed': {title: "Photo wasn't saved.", line: 'Free up space and try again.'},
    'r1/storage-full': {title: 'R1 is full.', line: 'Delete photos to take more. Emptying Recently deleted frees space right away.'},
    'camera/backend-unavailable': CAMERA_NOT_IN_BUILD,
    'camera/frame-processors-unsupported': CAMERA_NOT_IN_BUILD,
  } as Record<string, {title: string; line: string} | undefined>,
  cameraMissing: CAMERA_NOT_IN_BUILD,
} as const;

/** Title and line for a camera failure code, including codes of missing native objects. */
export function cameraMessage(code: string): {title: string; line: string} {
  return copy.cameraErrors[code] ?? copy.cameraMissing;
}

/** "Today", "Yesterday", a weekday within a week, "12 December", or "December 2025". */
export function dateHeader(atMs: number, nowMs: number): string {
  const day = (ms: number) => {
    const d = new Date(ms);
    return new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime();
  };
  const days = Math.round((day(nowMs) - day(atMs)) / 86_400_000);
  const date = new Date(atMs);
  if (days === 0) return copy.library.today;
  if (days === 1) return copy.library.yesterday;
  if (days > 1 && days < 7) return date.toLocaleDateString(undefined, {weekday: 'long'});
  if (date.getFullYear() === new Date(nowMs).getFullYear())
    return date.toLocaleDateString(undefined, {day: 'numeric', month: 'long'});
  return date.toLocaleDateString(undefined, {month: 'long', year: 'numeric'});
}

/** "12 Dec, 14:02". */
export function shortDateTime(atMs: number): string {
  const d = new Date(atMs);
  return `${d.toLocaleDateString(undefined, {day: 'numeric', month: 'short'})}, ${d.toLocaleTimeString(undefined, {hour: '2-digit', minute: '2-digit'})}`;
}

/** Whole days until `expiresAtMs`, never negative. */
export function daysUntil(expiresAtMs: number, nowMs: number): number {
  return Math.max(0, Math.ceil((expiresAtMs - nowMs) / 86_400_000));
}

/** "1.2 GB", "340 MB". */
export function bytes(n: number): string {
  if (n >= 1e9) return `${(n / 1e9).toFixed(1)} GB`;
  return `${Math.round(n / 1e6)} MB`;
}
