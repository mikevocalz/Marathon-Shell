// The library: every photo, newest first, under day headers.
// Mobbin references and states: see apps/media-shared/src/ui/GridScreen.tsx.
import {router} from 'expo-router';
import {copy} from '../../media-shared/src/ui/copy';
import {BarButton} from '../../media-shared/src/ui/Frame';
import {GridScreen} from '../../media-shared/src/ui/GridScreen';
import {useClock} from '../src/clock';
import {photoHref} from '../src/scope';

export default function Library() {
  const nowMs = useClock(s => s.nowMs);
  return (
    <GridScreen
      nowMs={nowMs}
      onOpen={asset => router.push(photoHref({kind: 'library'}, asset.id))}
      scope={{kind: 'library'}}
      title={copy.photosApp}
      emptyTitle={copy.library.emptyTitle}
      emptyLine={copy.library.emptyLine}
      root
      actions={<BarButton title={copy.library.albums} onPress={() => router.push('/albums')} />}
    />
  );
}
