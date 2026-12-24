import {router} from 'expo-router';
import type {CatalogErrorCode, Video} from '../catalog/catalog';
import type {Loadable} from '../stores/catalog';
import {clockText, copy} from './copy';
import type {Row} from './RowList';

export function videoRow(video: Video): Row {
  return {
    key: video.id,
    title: video.title,
    detail: video.channelTitle,
    onActivate: () => router.push(`/watch/${encodeURIComponent(video.id)}`),
    ...(video.durationMs === undefined ? {} : {trailing: clockText(video.durationMs)}),
    ...(video.thumbnailUrl === undefined ? {} : {imageUrl: video.thumbnailUrl}),
  };
}

/** Trying again is offered for every failure, and named for the ones it can fix. */
function errorDetail(code: CatalogErrorCode): string {
  const {catalog} = copy;
  switch (code) {
    case 'network-unavailable':
    case 'timeout':
      return catalog.offlineDetail;
    case 'unavailable-content':
    case 'auth-required':
    case 'invalid-media-id':
      return catalog.missingDetail;
    case 'malformed-response':
    case 'unsupported-format':
      return catalog.serverDetail;
  }
}

/** The rows for a catalog request: its videos, or one row that says why there are none. */
export function catalogRows(
  request: Loadable<readonly Video[]>,
  retry: () => void,
  emptyDetail?: string
): Row[] {
  const {catalog} = copy;
  switch (request.status) {
    case 'idle':
      return [];
    case 'not-configured':
      return [{key: 'catalog', title: catalog.notConfiguredTitle, detail: catalog.notConfiguredDetail}];
    case 'loading':
      return [{key: 'catalog', title: catalog.loading}];
    case 'error':
      return [{key: 'catalog', title: catalog.errorTitle, detail: errorDetail(request.code), onActivate: retry}];
    case 'ready':
      if (request.data.length > 0) return request.data.map(videoRow);
      return [
        emptyDetail === undefined
          ? {key: 'catalog', title: catalog.emptyTitle}
          : {key: 'catalog', title: catalog.emptyTitle, detail: emptyDetail},
      ];
  }
}
