/*
 * The viewfinder, laid out for the R1 first (out/04-design.md 4.4): the
 * image area on top, one control row (last photo, shutter, Front/Back) and
 * Settings on a second row. There is no live preview on QNX yet, so the
 * image area shows the newest photo, labelled "Last photo" (PHASE0 6a),
 * never a picture that pretends to be live.
 *
 * Mobbin references (structure only, nothing copied):
 * - Halide Mark III https://mobbin.com/screens/e1dd3e1a-e584-44d9-bd00-cae1e66f68dd
 *   (last photo left, shutter centre, secondary control right)
 * - Instagram https://mobbin.com/screens/970737b3-ae5f-4ae1-b14f-87cc8a6b13e4
 *   (one row of three controls under the image)
 * - AllTrails https://mobbin.com/screens/7d6479c4-41d8-47fb-b77c-a7cb682e3264
 *   (plain status line above the shutter)
 * - WhatsApp https://mobbin.com/screens/9f693fd3-d5f8-4f1a-a97f-8d7332713a2a
 *   (gallery entry and lens switch flank the shutter)
 * - eBay https://mobbin.com/screens/dd80275b-373c-455c-b4f9-5e7ab251969c
 *   (empty thumbnail slot as a plain outlined square)
 *
 * States: default (ready, last photo), loading (starting camera), error
 * (unavailable or failed, with the stable code and the fix), empty (no
 * photos yet), offline (library service unreachable: photos still save,
 * the thumbnail cannot update), success ("Photo saved" with View).
 */
import {useEffect} from 'react';
import {Image, Pressable, Text, View} from 'react-native';
import {IconButton} from '@nyc-tron/ui/components/IconButton';
import {router} from 'expo-router';
import {hardwareHints} from '../../media-shared/src/native/media-input';
import {r1StatusIfR1} from '../../media-shared/src/native/r1-camera-status';
import {useAssetList} from '../../media-shared/src/stores/assets';
import {cameraSessionStore, isBusy, useCameraSession} from '../../media-shared/src/stores/camera-session';
import type {CameraSessionState} from '../../media-shared/src/stores/camera-session';
import {cameraMessage, copy, shortDateTime} from '../../media-shared/src/ui/copy';
import {BarButton} from '../../media-shared/src/ui/Frame';
import {NoticeLine} from '../../media-shared/src/ui/NoticeLine';
import {CANVAS, SCRIM, useMediaLayout, useTheme} from '../../media-shared/src/ui/theme';
import {LOW_PHOTOS_LEFT, photosLeft, useCapacity} from '../src/capacity';
import {pressShutter, startCamera} from '../src/session';
import {Shutter} from '../src/Shutter';
import type {ShutterLook} from '../src/Shutter';
import {useTimer} from '../src/timer';

const LIBRARY = {kind: 'library'} as const;

function statusLine(state: CameraSessionState): string {
  switch (state.status) {
    case 'closed':
    case 'opening':
      return copy.camera.starting;
    case 'ready':
      return hardwareHints().hasShutterButton ? copy.camera.readyPress : copy.camera.readyTap;
    case 'moving':
      return copy.camera.turningTo(state.facing);
    case 'capturing':
    case 'saving':
    case 'recording':
      return copy.camera.takingPhoto;
    case 'interrupted':
      return copy.camera.paused;
    case 'unavailable':
    case 'failed':
      return cameraMessage(state.code).title;
  }
}

function shutterLook(state: CameraSessionState, timing: boolean): ShutterLook {
  if (timing) return 'timer';
  if (state.status === 'ready') return 'ready';
  if (isBusy(state)) return 'busy';
  if (state.status === 'opening' || state.status === 'closed') return 'starting';
  if (state.status === 'unavailable' && state.code === 'r1/storage-full') return 'full';
  return 'unavailable';
}

export default function Viewfinder() {
  const state = useCameraSession(s => s.state);
  const facing = useCameraSession(s => s.facing);
  const newest = useAssetList(LIBRARY, s => s.assets[0]);
  const libraryStatus = useAssetList(LIBRARY, s => s.status);
  const secondsLeft = useTimer(s => s.left);
  const {colors, shape} = useTheme();
  const {compact, target, width, height} = useMediaLayout();
  const side = Math.max(target, Math.min(80, Math.round(Math.min(width, height) / 6)));
  const radius = Math.min(side / 3, Math.max(shape.cardRadius, Math.round(side / 5)));

  useEffect(startCamera, []);

  const line = statusLine(state);
  const blocked = state.status === 'unavailable' || state.status === 'failed';
  const busyWithShot = isBusy(state) || secondsLeft !== undefined;

  return (
    <View style={{flex: 1, backgroundColor: CANVAS}}>
      <View style={{flex: 1, backgroundColor: CANVAS, justifyContent: 'center'}}>
        {blocked ? (
          <Blocked code={state.code} />
        ) : state.status === 'interrupted' ? (
          <Message title={copy.camera.paused} line={copy.camera.pausedLine} actions={[{label: copy.camera.resume, onPress: () => void cameraSessionStore.getState().open()}]} />
        ) : state.status === 'opening' || state.status === 'closed' ? (
          <Message testID="camera-starting" title={copy.camera.starting} />
        ) : newest ? (
          <View style={{flex: 1}}>
            <Image
              accessibilityLabel={copy.camera.lastPhotoLabel}
              source={{uri: newest.uri}}
              resizeMode="cover"
              style={{flex: 1}}
            />
            <Text style={{position: 'absolute', top: 12, right: 12, color: colors.text, backgroundColor: SCRIM, fontSize: 16, paddingHorizontal: 12, paddingVertical: 6, borderRadius: shape.controlRadius, overflow: 'hidden'}}>
              {copy.camera.lastPhoto}
            </Text>
          </View>
        ) : (
          <Message testID="camera-no-photos" title={copy.camera.noPhotos} />
        )}
        {libraryStatus.kind === 'offline' ? (
          <Text testID="library-offline" style={{color: colors.textMuted, fontSize: 16, textAlign: 'center', padding: 8}}>
            {`${copy.library.offlineTitle}. ${copy.codeLabel(libraryStatus.code)}`}
          </Text>
        ) : null}
      </View>

      <View style={{flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', paddingHorizontal: 16, minHeight: target, backgroundColor: colors.surfaceSunken}}>
        <View style={{flex: 1}}>
          <Text accessibilityLiveRegion="polite" style={{color: colors.text, fontSize: 18}}>
            {secondsLeft !== undefined ? copy.camera.cancelTimer(secondsLeft) : line}
          </Text>
          <CapacityLine />
        </View>
        <BarButton title={copy.camera.settings} disabled={busyWithShot} onPress={() => router.push('/settings')} />
      </View>

      <View style={{flexDirection: 'row', alignItems: 'center', justifyContent: 'space-evenly', paddingVertical: compact ? 12 : 8, backgroundColor: colors.surfaceSunken}}>
        <Pressable
          accessibilityRole="imagebutton"
          accessibilityLabel={newest ? copy.camera.lastPhotoButton(shortDateTime(newest.createdAtMs)) : copy.camera.noPhotos}
          disabled={!newest}
          onPress={() => newest && router.push(`/photo/${encodeURIComponent(newest.id)}`)}
          style={{width: side, height: side, minHeight: target, borderRadius: radius, overflow: 'hidden', backgroundColor: colors.surfaceRaised, borderWidth: 2, borderColor: colors.border}}
        >
          {newest?.thumbnailUri ? (
            <Image source={{uri: newest.thumbnailUri, width: side - 4, height: side - 4}} style={{width: side - 4, height: side - 4, borderRadius: radius - 2}} resizeMode="cover" />
          ) : null}
        </Pressable>
        <Shutter look={shutterLook(state, secondsLeft !== undefined)} secondsLeft={secondsLeft} reason={line} onPress={pressShutter} />
        <IconButton
          aria-label={facing === 'back' ? copy.camera.front : copy.camera.back}
          icon={<SwitchLens size={side} color={facing === 'front' ? colors.primary : colors.text} />}
          targetSize={side}
          variant="secondary"
          cornerRadius={side / 2}
          style={{width: side, height: side}}
          disabled={busyWithShot || blocked}
          onPress={() => void cameraSessionStore.getState().setFacing(facing === 'back' ? 'front' : 'back')}
        />
      </View>
      <NoticeLine />
    </View>
  );
}

// Two opposing arrows without an icon font dependency in the QNX bundle.
function SwitchLens({size, color}: {size: number; color: string}) {
  const span = Math.round(size * 0.46);
  const stroke = Math.max(2, Math.round(size / 24));
  const tip = Math.round(span * 0.32);
  return (
    <View pointerEvents="none" style={{width: span, height: span}}>
      {(['0deg', '180deg'] as const).map(rotate => (
        <View key={rotate} style={{position: 'absolute', width: span, height: span, transform: [{rotate}]}}>
          <View style={{
            position: 'absolute', top: span * 0.18, left: 0, width: span - stroke, height: span * 0.36,
            borderColor: color, borderTopWidth: stroke, borderLeftWidth: stroke, borderTopLeftRadius: span / 3,
          }} />
          <View style={{
            position: 'absolute', right: stroke, top: span * 0.18 - (tip - stroke) / 2, width: tip, height: tip,
            borderColor: color, borderTopWidth: stroke, borderRightWidth: stroke, transform: [{rotate: '45deg'}],
          }} />
        </View>
      ))}
    </View>
  );
}

/**
 * R1 only: how many more photos fit, in plain words and the muted colour.
 * It never turns red; the full state does that when the store refuses.
 */
function CapacityLine() {
  const status = useCapacity(s => s.status);
  const photoCount = useAssetList(LIBRARY, s => s.totalCount);
  const trashCount = useAssetList({kind: 'trash'}, s => s.totalCount);
  const {colors} = useTheme();
  if (!r1StatusIfR1() || status.kind !== 'ready') return null;
  const left = photosLeft(status.capacity, photoCount + trashCount);
  const text =
    left === 0
      ? trashCount > 0
        ? copy.camera.replacingDeleted
        : copy.camera.photosLeftLow(0)
      : left <= LOW_PHOTOS_LEFT
        ? copy.camera.photosLeftLow(left)
        : copy.camera.photosLeft(left);
  return (
    <Text testID={left <= LOW_PHOTOS_LEFT ? 'capacity-low' : 'capacity'} style={{color: colors.textMuted, fontSize: 16}}>
      {text}
    </Text>
  );
}

function Blocked({code}: {code: string}) {
  if (code === 'r1/storage-full')
    return (
      <Message
        testID="camera-full"
        title={copy.camera.fullTitle}
        line={copy.camera.fullLine}
        code={code}
        danger
        actions={[
          {label: copy.camera.openRecentlyDeleted, onPress: () => router.push('/trash')},
          {label: copy.camera.deletePhotos, onPress: () => router.push('/library')},
        ]}
      />
    );
  const {title, line} = cameraMessage(code);
  // R1 heat and cold clear by themselves; the rest can be retried.
  const waits = code === 'r1/too-hot' || code === 'r1/too-cold';
  return (
    <Message
      testID="camera-error"
      title={title}
      line={line}
      code={code}
      actions={waits ? [] : [{label: copy.tryAgain, onPress: () => void cameraSessionStore.getState().open()}]}
    />
  );
}

function Message(props: {
  title: string;
  line?: string;
  code?: string;
  testID?: string;
  danger?: boolean;
  actions?: {label: string; onPress: () => void}[];
}) {
  const {colors} = useTheme();
  return (
    <View testID={props.testID} accessibilityLiveRegion="polite" style={{alignItems: 'center', padding: 16, gap: 8}}>
      <Text style={{color: props.danger ? colors.danger : colors.text, fontSize: 22, textAlign: 'center'}}>{props.title}</Text>
      {props.line ? <Text style={{color: colors.textMuted, fontSize: 18, textAlign: 'center'}}>{props.line}</Text> : null}
      {props.code ? <Text style={{color: colors.textMuted, fontSize: 16}}>{copy.codeLabel(props.code)}</Text> : null}
      {props.actions?.map(action => <BarButton key={action.label} title={action.label} onPress={action.onPress} />)}
    </View>
  );
}
