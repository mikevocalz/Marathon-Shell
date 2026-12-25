// The library, opened from the full state's "Delete photos" so photos can be
// selected and deleted without leaving Camera. Shared GridScreen; Mobbin
// references and states in apps/media-shared/src/ui/GridScreen.tsx.
import {router} from 'expo-router';
import {copy} from '../../media-shared/src/ui/copy';
import {GridScreen} from '../../media-shared/src/ui/GridScreen';

export default function Library() {
  return (
    <GridScreen
      scope={{kind: 'library'}}
      title={copy.photosApp}
      emptyTitle={copy.library.emptyTitle}
      emptyLine={copy.library.emptyLine}
      nowMs={Date.now()}
      onOpen={asset => router.push(`/photo/${encodeURIComponent(asset.id)}`)}
    />
  );
}
