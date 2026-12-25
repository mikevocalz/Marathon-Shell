// The one transient message line both apps share: the success state of an
// action ("Deleted 3 photos" with Undo) or the error of one that failed,
// with its stable code. It clears itself; a new notice replaces the old one.
import {create} from 'zustand';

export interface Notice {
  tone: 'success' | 'error';
  text: string;
  code?: string;
  action?: {label: string; run: () => void};
}

interface NoticeStore {
  notice?: Notice;
  show: (notice: Notice) => void;
  clear: () => void;
}

/** How long a notice stays, long enough to reach Undo. */
export const NOTICE_MS = 5000;

let timer: ReturnType<typeof setTimeout> | undefined;

export const useNotice = create<NoticeStore>()(set => ({
  notice: undefined,
  show: notice => {
    if (timer !== undefined) clearTimeout(timer);
    set({notice});
    timer = setTimeout(() => set({notice: undefined}), NOTICE_MS);
  },
  clear: () => {
    if (timer !== undefined) clearTimeout(timer);
    timer = undefined;
    set({notice: undefined});
  },
}));
