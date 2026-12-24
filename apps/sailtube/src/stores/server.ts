import {create} from 'zustand';

interface ServerStore {
  /** The PeerTube server the home feed comes from. Kept for this run only. */
  readonly host: string;
  /** Search every indexed server, or only `host`. */
  readonly searchEverywhere: boolean;
}

/** Framasoft, who develop PeerTube, run this server and list videos from the servers it follows. */
export const DEFAULT_SERVER = 'framatube.org';

export const useServerStore = create<ServerStore>()(() => ({
  host: DEFAULT_SERVER,
  searchEverywhere: true,
}));

/** What is typed on the server screen, and whether the last submit was refused. */
export const useServerDraft = create<{readonly text: string; readonly invalid: boolean}>()(() => ({
  text: DEFAULT_SERVER,
  invalid: false,
}));
