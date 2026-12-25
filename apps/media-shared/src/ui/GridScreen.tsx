/*
 * Shared by Photos and Camera (Camera opens Recently deleted and the
 * library from its storage-full state).
 *
 * One grid screen for the library, an album, Favourites and Recently
 * deleted. Routes pass the scope, the title and the copy for the empty state.
 *
 * Mobbin references (structure only, nothing copied):
 * - corner https://mobbin.com/screens/b084c6a7-0399-4d47-bb01-e86fd67bb933
 *   (plain month headers over edge-to-edge thumbnails)
 * - Google Gemini library https://mobbin.com/screens/51fbb8b7-1915-4263-8b27-da143f4f3f6d
 *   (uniform square media grid under a section title)
 * - Instagram "Your instants" https://mobbin.com/screens/a1ec2600-f29f-4bef-b16b-269a7e8371ef
 *   (day header on black, actions at the bottom)
 * - Apple Photos selection https://mobbin.com/screens/d55c8518-c10c-4dc4-a83b-5da9531f741b
 *   (count in the bar between the actions, check marks on cells)
 * - Google Photos selection https://mobbin.com/screens/a0249152-98cb-466e-863c-f7a8e3baff9c
 *   (one control exits selection and shows the count)
 * - Canva trash https://mobbin.com/screens/78318af1-b616-4b39-b4f0-6a56109ae3c2 and
 *   CapCut trash https://mobbin.com/screens/fc2d7eac-f881-4b49-9270-1590a6bde4b1
 *   (one line stating the retention period above the items, days left per item)
 *
 * States: default (grid), loading, error (with code), empty, offline (library
 * service unreachable, with code), success (notice after an action). Select
 * sits in the bottom bar because the R1 side key cannot send a long press.
 */
import {useEffect} from 'react';
import {router} from 'expo-router';
import {listenToMediaInput} from '../native/media-input';
import {TRASH_RETENTION_DAYS} from '../native/media-library';
import type {MediaAsset} from '../native/media-library';
import {assetListStore, useAssetList} from '../stores/assets';
import type {AssetScope} from '../stores/assets';
import {useConfirm} from '../stores/confirm';
import {deletePermanently, restore, setFavorite, trash} from '../stores/library-actions';
import {useSelection} from '../stores/selection';
import {dismissConfirmation} from './ConfirmLayer';
import {copy, daysUntil} from './copy';
import {BarButton, Frame} from './Frame';
import {PhotoGrid} from './PhotoGrid';
import {StateView} from './StateView';
import {r1StatusIfR1} from '../native/r1-camera-status';

export interface GridScreenProps {
  scope: AssetScope;
  title: string;
  emptyTitle: string;
  emptyLine: string;
  /** The library route is the root: no Back. */
  root?: boolean;
  /** Header actions, for example Albums on the library. */
  actions?: React.ReactNode;
  /** Now, for day headers and days left. */
  nowMs: number;
  /** Opens a photo; the app owns its viewer route. */
  onOpen: (asset: MediaAsset) => void;
}

const back = () => (router.canGoBack() ? router.back() : router.replace('/'));

export function GridScreen(props: GridScreenProps) {
  const {scope} = props;
  const status = useAssetList(scope, s => s.status);
  const assets = useAssetList(scope, s => s.assets);
  const totalCount = useAssetList(scope, s => s.totalCount);
  const load = useAssetList(scope, s => s.load);
  const loadMore = useAssetList(scope, s => s.loadMore);
  const selecting = useSelection(s => s.active);
  const selected = useSelection(s => s.ids);
  const {nowMs} = props;
  const inTrash = scope.kind === 'trash';

  useEffect(() => {
    void load();
    return () => useSelection.getState().end();
  }, [load]);

  useEffect(
    () =>
      listenToMediaInput({
        onCommand: command => {
          if (command !== 'back' || dismissConfirmation()) return;
          if (useSelection.getState().active) useSelection.getState().end();
          else if (!props.root) back();
        },
      }),
    [props.root]
  );

  const open = props.onOpen;
  const ids = [...selected];

  const frame = (children: React.ReactNode, bottomBar?: React.ReactNode) => (
    <Frame
      title={selecting ? (ids.length ? copy.library.selected(ids.length) : copy.library.selectNone) : props.title}
      subtitle={inTrash ? copy.trash.retention : undefined}
      onBack={props.root || selecting ? undefined : back}
      actions={selecting ? <BarButton title={copy.done} onPress={() => useSelection.getState().end()} /> : props.actions}
      bottomBar={bottomBar}
    >
      {children}
    </Frame>
  );

  if (status.kind === 'idle' || (status.kind === 'loading' && assets.length === 0))
    return frame(<StateView kind="loading" line={copy.loading} />);
  if (status.kind === 'offline')
    return frame(<StateView kind="offline" title={copy.library.offlineTitle} line={copy.library.offlineLine} code={status.code} action={{label: copy.tryAgain, onPress: () => void load()}} />);
  if (status.kind === 'error' && assets.length === 0) {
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
  if (assets.length === 0) return frame(<StateView kind="empty" title={props.emptyTitle} line={props.emptyLine} />);

  // "All" means every photo in the list, not only the loaded pages.
  const everyId = async () => {
    const store = assetListStore(scope);
    while (store.getState().next !== undefined) {
      const before = store.getState().assets.length;
      await store.getState().loadMore();
      if (store.getState().assets.length === before) break; // the failure is on the notice line
    }
    return store.getState().next === undefined ? store.getState().assets.map(a => a.id) : undefined;
  };
  const restoreAll = async () => {
    const all = await everyId();
    if (all) await restore(all);
  };
  const deleteAll = async () => {
    const all = await everyId();
    if (all) confirmDelete(all, true);
  };

  const confirmDelete = (targets: string[], all: boolean) =>
    useConfirm.getState().ask({
      title: all ? copy.actions.deleteAllTitle(targets.length) : copy.actions.deleteNowTitle(targets.length),
      // On the R1, kept and recently deleted photos share one small store (PHASE0 6a).
      body: r1StatusIfR1() ? copy.actions.deleteSharedSpaceBody : all ? copy.actions.deleteAllBody : copy.actions.deleteNowBody,
      confirmLabel: copy.actions.deleteConfirm(targets.length),
      cancelLabel: copy.cancel,
      destructive: true,
      onConfirm: () => void deletePermanently(targets).then(() => useSelection.getState().end()),
    });

  const bar = inTrash ? (
    selecting ? (
      <>
        <BarButton title={copy.actions.restore} disabled={!ids.length} onPress={() => void restore(ids).then(() => useSelection.getState().end())} />
        <BarButton title={copy.actions.deleteNow} danger disabled={!ids.length} onPress={() => confirmDelete(ids, false)} />
      </>
    ) : (
      <>
        <BarButton title={copy.library.select} onPress={() => useSelection.getState().start()} />
        <BarButton title={copy.actions.restoreAll} onPress={() => void restoreAll()} />
        <BarButton title={copy.actions.deleteAll} danger onPress={() => void deleteAll()} />
      </>
    )
  ) : selecting ? (
    <>
      <BarButton title={copy.actions.favourite} disabled={!ids.length} onPress={() => void setFavorite(ids, true).then(() => useSelection.getState().end())} />
      <BarButton title={copy.actions.delete} disabled={!ids.length} onPress={() => void trash(ids).then(() => useSelection.getState().end())} />
    </>
  ) : (
    <BarButton title={copy.library.select} onPress={() => useSelection.getState().start()} />
  );

  return frame(
    <PhotoGrid
      assets={assets}
      totalCount={totalCount}
      nowMs={nowMs}
      onOpen={open}
      selected={selecting ? selected : undefined}
      onToggle={asset => useSelection.getState().toggle(asset.id)}
      headers={!inTrash}
      cellLabel={
        inTrash
          ? asset => copy.trash.daysLeft(daysUntil(asset.trashExpiresAtMs ?? asset.createdAtMs + TRASH_RETENTION_DAYS * 86_400_000, nowMs))
          : undefined
      }
      onEndReached={() => void loadMore()}
    />,
    bar
  );
}
