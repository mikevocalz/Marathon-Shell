/*
 * One album as a grid. The Back label names the parent ("Albums").
 * Mobbin: Ladder https://mobbin.com/screens/89b9ec03-5dc7-4773-92e5-6d57ba38b71b
 * (parent name on Back, title centred); the grid follows src/GridScreen.tsx.
 */
import {useLocalSearchParams} from 'expo-router';
import {copy} from '../../../media-shared/src/ui/copy';
import {useAlbums} from '../../src/albums';
import {GridScreen} from '../../src/GridScreen';
import {firstParam} from '../../src/scope';

export default function Album() {
  const params = useLocalSearchParams<{id: string}>();
  const albumId = firstParam(params.id);
  const title = useAlbums(s => s.albums.find(a => a.id === albumId)?.title) ?? copy.albums.title;
  return (
    <GridScreen
      key={albumId}
      scope={{kind: 'album', albumId}}
      title={title}
      emptyTitle={copy.albums.albumEmptyTitle}
      emptyLine={copy.albums.albumEmptyLine}
    />
  );
}
