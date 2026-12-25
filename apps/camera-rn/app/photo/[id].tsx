// The last photo, opened from the thumbnail, in the shared PhotoViewer
// (Mobbin references and six states in apps/media-shared/src/ui/PhotoViewer.tsx).
// Camera offers no editor; Photos does.
import {router, useLocalSearchParams} from 'expo-router';
import {PhotoViewer} from '../../../media-shared/src/ui/PhotoViewer';

const firstParam = (value: string | string[] | undefined) => (Array.isArray(value) ? value[0] : value) ?? '';

export default function Photo() {
  const params = useLocalSearchParams<{id: string; scope?: string}>();
  const scope = firstParam(params.scope) === 'trash' ? ({kind: 'trash'} as const) : ({kind: 'library'} as const);
  return (
    <PhotoViewer
      scope={scope}
      assetId={firstParam(params.id)}
      nowMs={Date.now()}
      onBack={() => (router.canGoBack() ? router.back() : router.replace('/'))}
      onShow={id => router.replace(`/photo/${encodeURIComponent(id)}${scope.kind === 'trash' ? '?scope=trash' : ''}`)}
    />
  );
}
