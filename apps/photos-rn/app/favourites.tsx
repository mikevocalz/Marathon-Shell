// Favourites, as a grid. Mobbin references and states: see apps/media-shared/src/ui/GridScreen.tsx.
import {router} from 'expo-router';
import {copy} from '../../media-shared/src/ui/copy';
import {GridScreen} from '../../media-shared/src/ui/GridScreen';
import {useClock} from '../src/clock';
import {photoHref} from '../src/scope';

export default function Favourites() {
  const nowMs = useClock(s => s.nowMs);
  return (
    <GridScreen
      nowMs={nowMs}
      onOpen={asset => router.push(photoHref({kind: 'favorites'}, asset.id))}
      scope={{kind: 'favorites'}}
      title={copy.albums.favourites}
      emptyTitle={copy.albums.favouritesEmptyTitle}
      emptyLine={copy.albums.favouritesEmptyLine}
    />
  );
}
