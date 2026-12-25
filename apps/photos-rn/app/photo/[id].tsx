// The viewer route. The screen is the shared PhotoViewer (Mobbin references
// and six states in apps/media-shared/src/ui/PhotoViewer.tsx); this file
// maps route params to it. Edit is offered outside Recently deleted.
import {router, useLocalSearchParams} from 'expo-router';
import {PhotoViewer} from '../../../media-shared/src/ui/PhotoViewer';
import {useClock} from '../../src/clock';
import {firstParam, photoHref, scopeFromParam} from '../../src/scope';

export default function Photo() {
  const params = useLocalSearchParams<{id: string; scope?: string}>();
  const scope = scopeFromParam(params.scope);
  const nowMs = useClock(s => s.nowMs);
  return (
    <PhotoViewer
      scope={scope}
      assetId={firstParam(params.id)}
      nowMs={nowMs}
      onBack={() => (router.canGoBack() ? router.back() : router.replace('/'))}
      onShow={id => router.replace(photoHref(scope, id))}
      onEdit={scope.kind === 'trash' ? undefined : id => router.push(`/edit/${encodeURIComponent(id)}`)}
    />
  );
}
