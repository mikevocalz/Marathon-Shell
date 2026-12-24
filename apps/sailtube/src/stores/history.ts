import {create} from 'zustand';
import type {Video} from '../catalog/catalog';

interface HistoryStore {
  /** Videos opened in this run, newest first. Nothing is written to disk yet. */
  readonly videos: readonly Video[];
  record(video: Video): void;
  clear(): void;
}

export const useHistoryStore = create<HistoryStore>()(set => ({
  videos: [],
  record: video =>
    set(state => ({videos: [video, ...state.videos.filter(past => past.id !== video.id)]})),
  clear: () => set({videos: []}),
}));
