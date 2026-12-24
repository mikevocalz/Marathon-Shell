import {openHttp} from '../native/http';
import {useServerStore} from '../stores/server';
import {getCatalogProvider, installCatalogProvider} from './catalog';
import {createPeerTubeCatalog} from './peertube';

/**
 * Installs PeerTube as the catalog when this host can make HTTPS requests.
 * Without the native client no provider is installed and the screens say so.
 */
export function installPeerTube(): void {
  if (getCatalogProvider()) return;
  const http = openHttp();
  if (!http.available) return;
  installCatalogProvider(
    createPeerTubeCatalog({
      get: http.object,
      server: () => useServerStore.getState().host,
      searchEverywhere: () => useServerStore.getState().searchEverywhere,
    })
  );
}
