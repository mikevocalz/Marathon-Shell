// The library: every photo, newest first, under day headers.
// Mobbin references and states: see src/GridScreen.tsx.
import {router} from 'expo-router';
import {copy} from '../../media-shared/src/ui/copy';
import {BarButton} from '../../media-shared/src/ui/Frame';
import {GridScreen} from '../src/GridScreen';

export default function Library() {
  return (
    <GridScreen
      scope={{kind: 'library'}}
      title={copy.photosApp}
      emptyTitle={copy.library.emptyTitle}
      emptyLine={copy.library.emptyLine}
      root
      actions={<BarButton title={copy.library.albums} onPress={() => router.push('/albums')} />}
    />
  );
}
