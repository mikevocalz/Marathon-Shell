// What Camera does around the session machine: open on start, stop while
// another app is in front, take a photo now or after the timer, and refresh
// the library so the thumbnail shows the new photo.
import {AppState} from 'react-native';
import {router} from 'expo-router';
import {listenToMediaInput} from '../../media-shared/src/native/media-input';
import {assetListStore} from '../../media-shared/src/stores/assets';
import {cameraSessionStore} from '../../media-shared/src/stores/camera-session';
import {useNotice} from '../../media-shared/src/stores/notice';
import {copy} from '../../media-shared/src/ui/copy';
import {useTimer} from './timer';

const session = () => cameraSessionStore.getState();
const library = () => assetListStore({kind: 'library'});

async function shoot() {
  const before = session().lastCapture;
  await session().takePhoto();
  if (session().lastCapture === before) return;
  await library().getState().load();
  // The success state: the photo is saved, and View opens it once the library lists it.
  const newest = library().getState().assets[0];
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

/** Starts the session and its listeners; returns the stop function. */
export function startCamera(): () => void {
  void session().open();
  void library().getState().load();
  const appState = AppState.addEventListener('change', next => {
    if (next === 'active') void session().open();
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
