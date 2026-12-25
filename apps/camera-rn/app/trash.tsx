// Recently deleted, opened from the full state so space can be freed without
// leaving Camera. The screen is the shared GridScreen (Mobbin references and
// states in apps/media-shared/src/ui/GridScreen.tsx); on the R1 its delete
// prompt says Recently deleted shares space with kept photos.
import {router} from 'expo-router';
import {copy} from '../../media-shared/src/ui/copy';
import {GridScreen} from '../../media-shared/src/ui/GridScreen';

export default function Trash() {
  return (
    <GridScreen
      scope={{kind: 'trash'}}
      title={copy.trash.title}
      emptyTitle={copy.trash.emptyTitle}
      emptyLine={copy.trash.emptyLine}
      nowMs={Date.now()}
      onOpen={asset => router.push(`/photo/${encodeURIComponent(asset.id)}?scope=trash`)}
    />
  );
}
