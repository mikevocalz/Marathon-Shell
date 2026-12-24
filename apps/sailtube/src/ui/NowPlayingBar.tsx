import {router, usePathname} from 'expo-router';
import {ListItem} from '@nyc-tron/ui/components/List';
import {useCatalogStore} from '../stores/catalog';
import {usePlayerStore} from '../stores/player';
import {copy, phaseText} from './copy';
import {ROW_HEIGHT} from './RowList';

/**
 * The way back to the player from the routes below home. It reads the phase
 * but not the position, so a progress tick does not render it.
 */
export function NowPlayingBar() {
  const mediaId = usePlayerStore(state => state.mediaId);
  const phase = usePlayerStore(state => state.snapshot?.phase);
  const title = useCatalogStore(state =>
    state.video.status === 'ready' && state.video.data.id === mediaId ? state.video.data.title : undefined
  );
  const pathname = usePathname();
  // Home lists the same entry as a row the wheel can reach.
  if (mediaId === undefined || pathname === '/' || pathname.startsWith('/watch')) return null;
  return (
    <ListItem
      style={{height: ROW_HEIGHT}}
      accessibilityHint={copy.player.miniOpen}
      supportingText={phase === undefined || phase === 'failed' ? undefined : phaseText(phase)}
      onPress={() => router.push(`/watch/${encodeURIComponent(mediaId)}`)}>
      {title ?? copy.home.nowPlaying}
    </ListItem>
  );
}
