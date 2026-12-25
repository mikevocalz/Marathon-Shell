// What the viewer shows around the photo: the details panel and, on the R1,
// whether the side key has hidden the chrome.
import {create} from 'zustand';

interface ViewerUi {
  details: boolean;
  chromeHidden: boolean;
  toggleDetails: () => void;
  toggleChrome: () => void;
}

export const useViewerUi = create<ViewerUi>()((set, get) => ({
  details: false,
  chromeHidden: false,
  toggleDetails: () => set({details: !get().details}),
  toggleChrome: () => set({chromeHidden: !get().chromeHidden}),
}));
