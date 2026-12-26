// Performs what the dispatcher decided. Hardware events arrive through
// handleInput; touch controls call handleInput or perform with the same
// events and commands.
import {router} from 'expo-router';
import {cancelPairing} from '../auth/controller';
import {seekBy, togglePlayback} from '../player/controller';
import {useInputStore} from '../stores/input';
import {movedFocus} from './dispatcher';
import type {Command, HardwareEvent} from './dispatcher';

/** A mounted list the wheel can move through. The last one registered is the active one. */
export interface FocusableList {
  readonly key: string;
  readonly count: number;
  rowKey(index: number): string | undefined;
  activate(index: number): void;
  scrollToRow(index: number): void;
}

/** The mounted search field, so the side button can submit it and Back can leave it. */
export interface FocusableText {
  submit(): void;
  blur(): unknown;
}

const lists: FocusableList[] = [];
let text: FocusableText | undefined;

/** Registers a list for as long as it is mounted. Returns the function that removes it. */
export function registerList(list: FocusableList): () => void {
  lists.push(list);
  return () => {
    lists.splice(lists.indexOf(list), 1);
  };
}

export function registerText(field: FocusableText): () => void {
  text = field;
  return () => {
    if (text === field) text = undefined;
  };
}

export function perform(command: Command): void {
  const list = lists.at(-1);
  switch (command.type) {
    case 'none':
    case 'overlay-opened':
      return;
    case 'move-focus': {
      if (!list) return;
      const {focusedRow, focusRow} = useInputStore.getState();
      const index = movedFocus(focusedRow[list.key] ?? 0, command.steps, list.count);
      focusRow(list.key, index, list.rowKey(index));
      list.scrollToRow(index);
      return;
    }
    case 'activate':
      list?.activate(useInputStore.getState().focusedRow[list.key] ?? 0);
      return;
    case 'seek':
      seekBy(command.deltaMs);
      return;
    case 'toggle-playback':
      togglePlayback();
      return;
    case 'submit-text':
      text?.submit();
      return;
    case 'blur-text':
      text?.blur();
      return;
    case 'overlay-dismissed':
      // Leaving the pairing layer cancels the device authorization, then leaves its route.
      if (command.id === 'auth-pairing') {
        void cancelPairing();
        router.back();
      }
      return;
    case 'route-back':
      if (router.canGoBack()) router.back();
  }
}

export function handleInput(event: HardwareEvent): void {
  perform(useInputStore.getState().dispatch(event));
}
