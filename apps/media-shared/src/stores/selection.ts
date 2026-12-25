// Grid selection. Select starts it from the bottom bar, because the R1 side
// key cannot send a long press to an app (out/04-design.md 4.8).
import {create} from 'zustand';

interface SelectionStore {
  active: boolean;
  ids: ReadonlySet<string>;
  start: () => void;
  toggle: (id: string) => void;
  end: () => void;
}

export const useSelection = create<SelectionStore>()((set, get) => ({
  active: false,
  ids: new Set(),
  start: () => set({active: true, ids: new Set()}),
  toggle: id => {
    const ids = new Set(get().ids);
    if (ids.has(id)) ids.delete(id);
    else ids.add(id);
    set({ids});
  },
  end: () => set({active: false, ids: new Set()}),
}));
