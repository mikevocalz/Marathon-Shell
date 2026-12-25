// Favourites, as a grid. Mobbin references and states: see src/GridScreen.tsx.
import {copy} from '../../media-shared/src/ui/copy';
import {GridScreen} from '../src/GridScreen';

export default function Favourites() {
  return (
    <GridScreen
      scope={{kind: 'favorites'}}
      title={copy.albums.favourites}
      emptyTitle={copy.albums.favouritesEmptyTitle}
      emptyLine={copy.albums.favouritesEmptyLine}
    />
  );
}
