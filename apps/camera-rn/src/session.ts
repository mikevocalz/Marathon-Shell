// What Camera does around the session machine: open on start, stop while
// another app is in front, take a photo now or after the timer, and refresh
// the library so the thumbnail shows the new photo.
import {AppState} from 'react-native';
import {router} from 'expo-router';
import {listenToMediaInput} from '../../media-shared/src/native/media-input';
import {r1StatusIfR1} from '../../media-shared/src/native/r1-camera-status';
import {assetListStore} from '../../media-shared/src/stores/assets';
import {cameraSessionStore} from '../../media-shared/src/stores/camera-session';
import {useNotice} from '../../media-shared/src/stores/notice';
import {copy} from '../../media-shared/src/ui/copy';
import {useCapacity} from './capacity';
import {useTimer} from './timer';

const session = () => cameraSessionStore.getState();
const library = () => assetListStore({kind: 'library'});

async function shoot() {
  const before = session().lastCapture;
  const previous = library().getState().assets[0]?.id;
  await session().takePhoto();
  if (session().lastCapture === before) return refreshCapacity();
  await library().getState().load();
  refreshCapacity();
  // The success state: the photo is saved. View is offered only when the
  // reloaded list shows a new newest photo, so it never opens an older one.
  const list = library().getState();
  const newest = list.status.kind === 'ready' && list.assets[0]?.id !== previous ? list.assets[0] : undefined;
  useNotice.getState().show({
    tone: 'success',
    text: copy.camera.saved,
    action: newest ? {label: copy.editor.view, run: () => router.push(`/photo/${encodeURIComponent(newest.id)}`)} : undefined,
  });
}

/** The shutter: cancels a running countdown, else starts one or shoots. */
export function pressShutter() {
  const timer = useTimer.getState();
  if (timer.left !== undefined) return timer.cancel();
  if (session().state.status !== 'ready') return;
  if (!timer.start(() => void shoot())) void shoot();
}

/** On the R1, the room left and the Recently deleted count behind the capacity line. */
function refreshCapacity() {
  if (!r1StatusIfR1()) return;
  void useCapacity.getState().load();
  void assetListStore({kind: 'trash'}).getState().load();
}

/** Starts the session and its listeners; returns the stop function. */
export function startCamera(): () => void {
  void session().open();
  void library().getState().load();
  refreshCapacity();
  const appState = AppState.addEventListener('change', next => {
    if (next === 'active') {
      if (session().state.status === 'interrupted') void session().open();
    }
    else {
      useTimer.getState().cancel();
      void session().interrupt('app-background');
    }
  });
  const input = listenToMediaInput({
    onCommand: command => {
      if (command === 'shutter' || command === 'action') pressShutter();
    },
  });
  return () => {
    appState.remove();
    input();
    useTimer.getState().cancel();
    void session().close();
  };
}
