/*
 * Albums: Favourites and Recently deleted first, then the library's albums.
 * One column on every size; each row is a cover, a name and a count.
 *
 * Mobbin references (structure only, nothing copied):
 * - Google Photos albums https://mobbin.com/screens/5cc819d4-8347-4a02-aee9-e3b50f782bae
 *   (cover, title and count per album)
 * - Badoo https://mobbin.com/screens/6781da0e-1caf-48fb-98ad-abfe59f370e4 and
 *   Tinder https://mobbin.com/screens/6e5230da-93b5-4f68-8d5f-ea6b63a9f761
 *   (single-column album rows, the R1 shape)
 * - Ladder https://mobbin.com/screens/89b9ec03-5dc7-4773-92e5-6d57ba38b71b
 *   (Back carries the parent name)
 *
 * States: default (rows), loading, error (with code), empty (only the two
 * fixed rows, with "No albums" under them), offline (with code), success
 * (none of its own: actions happen inside an album).
 */
import {useEffect} from 'react';
import {Image, Pressable, Text, View} from 'react-native';
import {router} from 'expo-router';
import {LegendList} from '@legendapp/list/react-native';
import {listenToMediaInput} from '../../media-shared/src/native/media-input';
import {copy} from '../../media-shared/src/ui/copy';
import {Frame} from '../../media-shared/src/ui/Frame';
import {StateView} from '../../media-shared/src/ui/StateView';
import {useMediaLayout, useTheme} from '../../media-shared/src/ui/theme';
import {useAlbums} from '../src/albums';

interface Row {
  key: string;
  title: string;
  count?: number;
  line?: string;
  coverUri?: string;
  href: string;
}

const back = () => (router.canGoBack() ? router.back() : router.replace('/'));

export default function Albums() {
  const {target} = useMediaLayout();
  const status = useAlbums(s => s.status);
  const albums = useAlbums(s => s.albums);
  const load = useAlbums(s => s.load);

  useEffect(() => {
    void load();
  }, [load]);
  useEffect(() => listenToMediaInput({onCommand: command => command === 'back' && back()}), []);

  const frame = (children: React.ReactNode) => (
    <Frame title={copy.albums.title} onBack={back} backLabel={copy.photosApp}>
      {children}
    </Frame>
  );

  if (status.kind === 'idle' || status.kind === 'loading') return frame(<StateView kind="loading" line={copy.loading} />);
  if (status.kind === 'offline')
    return frame(<StateView kind="offline" title={copy.library.offlineTitle} line={copy.library.offlineLine} code={status.code} action={{label: copy.tryAgain, onPress: () => void load()}} />);
  if (status.kind === 'error') {
    const missing = status.code.startsWith('media-library/');
    return frame(
      <StateView
        kind="error"
        title={missing ? copy.library.unavailableTitle : copy.library.errorTitle}
        line={missing ? copy.library.unavailableLine : copy.library.errorLine}
        code={status.code}
        action={{label: copy.tryAgain, onPress: () => void load()}}
      />
    );
  }

  const rows: Row[] = [
    {key: 'favourites', title: copy.albums.favourites, href: '/favourites'},
    {key: 'trash', title: copy.albums.recentlyDeleted, line: copy.trash.retention, href: '/trash'},
    ...albums.map(album => ({
      key: 'album:' + album.id,
      title: album.title,
      count: album.assetCount,
      line: copy.albums.countLine(album.assetCount),
      coverUri: album.coverThumbnailUri,
      href: `/album/${encodeURIComponent(album.id)}`,
    })),
  ];

  return frame(
    <View style={{flex: 1}}>
      <LegendList<Row>
        data={rows}
        keyExtractor={row => row.key}
        estimatedItemSize={Math.max(64, target) + 16}
        recycleItems
        renderItem={({item}) => <AlbumRow row={item} />}
      />
      {albums.length === 0 ? <StateView kind="empty" title={copy.albums.emptyTitle} line={copy.albums.emptyLine} /> : null}
    </View>
  );
}

function AlbumRow({row}: {row: Row}) {
  const {colors, shape} = useTheme();
  const {target, width} = useMediaLayout();
  const cover = Math.max(64, target);
  const radius = Math.max(shape.cardRadius, Math.round(cover / 5));
  const countWidth = Math.round(Math.min(88, width * 0.17));
  return (
    <Pressable
      accessibilityRole="button"
      accessibilityLabel={row.line ? `${row.title}, ${row.line}` : row.title}
      onPress={() => router.push(row.href)}
      style={{flexDirection: 'row', alignItems: 'center', minHeight: target, paddingHorizontal: 12, paddingVertical: 8, gap: 12}}
    >
      <Text numberOfLines={1} adjustsFontSizeToFit style={{width: countWidth, color: colors.textMuted, textAlign: 'right', fontSize: 18}}>
        {row.count?.toLocaleString() ?? ''}
      </Text>
      <View style={{width: cover, height: cover, borderRadius: radius, overflow: 'hidden', backgroundColor: colors.surfaceRaised, alignItems: 'center', justifyContent: 'center'}}>
        {row.coverUri ? (
          <Image source={{uri: row.coverUri, width: cover, height: cover}} style={{width: cover, height: cover, borderRadius: radius}} resizeMode="cover" />
        ) : (
          <Text style={{color: colors.primary, fontSize: 26}}>{row.title.slice(0, 1)}</Text>
        )}
      </View>
      <View style={{flex: 1}}>
        <Text style={{color: colors.text, fontSize: width >= 400 ? 22 : 18}}>{row.title}</Text>
        {row.count === undefined && row.line ? <Text style={{color: colors.textMuted, fontSize: 16}}>{row.line}</Text> : null}
      </View>
    </Pressable>
  );
}
