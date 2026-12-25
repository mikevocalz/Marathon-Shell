/*
 * The photo viewer, mounted by Photos (/photo/[id]) and by Camera (its last
 * photo), so opening the thumbnail does not start a second process.
 *
 * Mobbin references (structure only, nothing copied):
 * - Halide "Gallery" flow https://mobbin.com/flows/7e5f7588-b01c-4ef7-a43a-0d3eb2a656d4
 *   (dark viewer, back to grid, bottom tray of actions)
 * - Apple Photos https://mobbin.com/screens/6a012417-7088-411c-a285-08337b11e49f
 *   (date title, share / favourite / info / delete bar)
 * - ChatGPT https://mobbin.com/screens/3bbf8ca1-553f-412c-97e2-033723c2954b
 *   (black canvas, actions as words: the R1 pattern)
 * - Google Photos https://mobbin.com/screens/4c2ae966-e6e2-4575-bbb0-6854054af466
 *   (in the trash: days left above Restore and Delete)
 *
 * States: default (the photo), loading, error (library missing or failed,
 * with code), empty (the photo is gone: "moved or deleted outside Photos"),
 * offline (library service unreachable), success (notice after an action).
 * The wheel pages to the previous or next photo; pinch waits for
 * react-native-qnx pinch (N15).
 */
import {useEffect, useRef} from 'react';
import type {ReactNode} from 'react';
import {Image, Text, View} from 'react-native';
import {listenToMediaInput} from '../native/media-input';
import type {MediaAsset} from '../native/media-library';
import {useAssetList} from '../stores/assets';
import type {AssetScope} from '../stores/assets';
import {useConfirm} from '../stores/confirm';
import {deletePermanently, restore, setFavorite, trash} from '../stores/library-actions';
import {useViewerUi} from '../stores/viewer-ui';
import {dismissConfirmation} from './ConfirmLayer';
import {copy, daysUntil, shortDateTime} from './copy';
import {BarButton, Frame} from './Frame';
import {StateView} from './StateView';
import {CANVAS, useMediaLayout, useTheme} from './theme';

export interface PhotoViewerProps {
  scope: AssetScope;
  assetId: string;
  nowMs: number;
  onBack: () => void;
  /** Shows another photo of the same list (wheel paging). */
  onShow: (assetId: string) => void;
  /** Opens the editor; absent where editing is not offered. */
  onEdit?: (assetId: string) => void;
}

export function PhotoViewer(props: PhotoViewerProps) {
  const {scope, assetId} = props;
  const status = useAssetList(scope, s => s.status);
  const assets = useAssetList(scope, s => s.assets);
  const load = useAssetList(scope, s => s.load);
  const chromeHidden = useViewerUi(s => s.chromeHidden);
  const index = assets.findIndex(a => a.id === assetId);
  const asset: MediaAsset | undefined = assets[index];

  useEffect(() => {
    if (status.kind === 'idle') void load();
  }, [status.kind, load]);

  // The newest callbacks, so the input listener is not resubscribed on every render.
  const latest = useRef(props);
  latest.current = props;
  useEffect(
    () =>
      listenToMediaInput({
        onWheel: steps => {
          const next = assets[Math.min(assets.length - 1, Math.max(0, index + Math.sign(steps)))];
          if (next && next.id !== assetId) latest.current.onShow(next.id);
        },
        onCommand: command => {
          if (command === 'back' && !dismissConfirmation()) latest.current.onBack();
          if (command === 'action') useViewerUi.getState().toggleChrome();
        },
      }),
    [assets, index, assetId]
  );

  const frame = (children: ReactNode, bottomBar?: ReactNode, title: string = copy.photosApp) => (
    <Frame title={title} onBack={props.onBack} bottomBar={bottomBar}>
      {children}
    </Frame>
  );

  if (asset === undefined) {
    if (status.kind === 'idle' || status.kind === 'loading') return frame(<StateView kind="loading" line={copy.loading} />);
    if (status.kind === 'offline')
      return frame(<StateView kind="offline" title={copy.library.offlineTitle} line={copy.library.offlineLine} code={status.code} action={{label: copy.tryAgain, onPress: () => void load()}} />);
    if (status.kind === 'error')
      return frame(<StateView kind="error" title={copy.library.unavailableTitle} line={copy.library.unavailableLine} code={status.code} action={{label: copy.tryAgain, onPress: () => void load()}} />);
    return frame(
      <StateView kind="empty" title={copy.viewer.missingTitle} line={copy.viewer.missingLine} code="library/file-missing" action={{label: copy.viewer.backToLibrary, onPress: props.onBack}} />
    );
  }

  const inTrash = scope.kind === 'trash';
  const ids = [asset.id];
  const bar = inTrash ? (
    <>
      <BarButton title={copy.actions.restore} onPress={() => void restore(ids).then(ok => ok && props.onBack())} />
      <BarButton
        title={copy.actions.deleteNow}
        danger
        onPress={() =>
          useConfirm.getState().ask({
            title: copy.actions.deleteNowTitle(1),
            body: copy.actions.deleteNowBody,
            confirmLabel: copy.actions.deleteConfirm(1),
            cancelLabel: copy.cancel,
            destructive: true,
            onConfirm: () => void deletePermanently(ids).then(ok => ok && props.onBack()),
          })
        }
      />
    </>
  ) : (
    <>
      <BarButton
        title={asset.isFavorite ? copy.actions.unfavourite : copy.actions.favourite}
        onPress={() => void setFavorite(ids, !asset.isFavorite)}
      />
      {props.onEdit ? <BarButton title={copy.actions.edit} onPress={() => props.onEdit?.(asset.id)} /> : null}
      <BarButton title={copy.actions.delete} onPress={() => void trash(ids).then(ok => ok && props.onBack())} />
      <BarButton title={copy.actions.details} onPress={() => useViewerUi.getState().toggleDetails()} />
    </>
  );
  const body = <ViewerBody asset={asset} position={index + 1} total={Math.max(assets.length, index + 1)} nowMs={props.nowMs} inTrash={inTrash} />;
  // The side key hides the header and actions so the photo has the whole screen.
  if (chromeHidden) return body;
  return frame(body, bar, shortDateTime(asset.createdAtMs));
}

function ViewerBody(props: {asset: MediaAsset; position: number; total: number; nowMs: number; inTrash: boolean}) {
  const {asset} = props;
  const {colors} = useTheme();
  const {width} = useMediaLayout();
  const details = useViewerUi(s => s.details);
  const height = Math.round((width * asset.heightPx) / Math.max(1, asset.widthPx));
  return (
    <View style={{flex: 1, backgroundColor: CANVAS, justifyContent: 'center'}}>
      {props.inTrash && asset.trashExpiresAtMs !== undefined ? (
        <Text style={{color: colors.textMuted, fontSize: 16, textAlign: 'center', padding: 8}}>
          {copy.trash.daysLeftLong(daysUntil(asset.trashExpiresAtMs, props.nowMs))}
        </Text>
      ) : null}
      <Image
        accessibilityLabel={`${copy.viewer.position(props.position, props.total)}, ${shortDateTime(asset.createdAtMs)}`}
        source={{uri: asset.uri}}
        resizeMode="contain"
        style={{width, height, maxHeight: '100%', alignSelf: 'center'}}
      />
      {details ? (
        <View style={{padding: 12, gap: 4, backgroundColor: colors.surfaceSunken}}>
          <Text style={{color: colors.text, fontSize: 16}}>{`${copy.viewer.detailsTaken}: ${shortDateTime(asset.createdAtMs)}`}</Text>
          <Text style={{color: colors.text, fontSize: 16}}>{`${copy.viewer.detailsSize}: ${copy.viewer.sizeValue(asset.widthPx, asset.heightPx)}`}</Text>
          <Text style={{color: colors.text, fontSize: 16}}>{`${copy.viewer.detailsFile}: ${asset.uri.replace(/^.*\//, '')}`}</Text>
        </View>
      ) : null}
    </View>
  );
}
