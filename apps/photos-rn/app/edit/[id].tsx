/*
 * The editor: Crop (shape presets), Adjust (exposure, contrast, warmth) and
 * Rotate (quarter turns, flip). Save copy writes a new photo; the original
 * stays. The preview is the native renderer's JPEG, so what you see is what
 * gets saved.
 *
 * Mobbin references (structure only, nothing copied):
 * - VSCO https://mobbin.com/screens/d1c1cb70-54ff-4025-99ba-fb8bb03f7101
 *   (one adjustment at a time, value shown beside its name)
 * - Canva https://mobbin.com/screens/7c27899a-7b1e-4178-92c6-7c985ed42764
 *   (tool tabs along the bottom, preview above)
 * - WhatsApp crop https://mobbin.com/screens/45d3e6e1-a7d7-4ba4-99d6-3d0a66730ad9
 *   (rotate and shape presets in one row)
 * - WhatsApp adjust https://mobbin.com/screens/aa534d3b-6834-4682-b6f8-1ffd1e893f98
 * - Instagram https://mobbin.com/screens/fd1d5a5f-12ea-483c-9065-0e4145568c68
 *   (Cancel left, the save action right)
 *
 * States: default (preview and tools), loading (opening the photo), error
 * (editor missing from this build or the photo would not open, with code),
 * empty (the photo is gone: library/file-missing from openSession),
 * offline (library service unreachable), success ("Saved as a copy" with
 * View). Steppers replace sliders: QNX has no slider and the R1 wheel
 * steps the selected value.
 */
import {useEffect} from 'react';
import {Image, Text, View} from 'react-native';
import {router, useLocalSearchParams} from 'expo-router';
import {listenToMediaInput} from '../../../media-shared/src/native/media-input';
import {useConfirm} from '../../../media-shared/src/stores/confirm';
import {useNotice} from '../../../media-shared/src/stores/notice';
import {dismissConfirmation} from '../../../media-shared/src/ui/ConfirmLayer';
import {copy} from '../../../media-shared/src/ui/copy';
import {BarButton, Frame} from '../../../media-shared/src/ui/Frame';
import {StateView} from '../../../media-shared/src/ui/StateView';
import {CANVAS, useMediaLayout, useTheme} from '../../../media-shared/src/ui/theme';
import {useEditor} from '../../src/editor';
import type {Adjustment, CropShape} from '../../src/editor';
import {firstParam, photoHref} from '../../src/scope';

const ADJUSTMENTS: {key: Adjustment; label: string}[] = [
  {key: 'exposure', label: copy.editor.exposure},
  {key: 'contrast', label: copy.editor.contrast},
  {key: 'warmth', label: copy.editor.warmth},
];
const SHAPES: {key: CropShape; label: string}[] = [
  {key: 'original', label: copy.editor.shapeOriginal},
  {key: 'square', label: copy.editor.shapeSquare},
  {key: 'wide', label: copy.editor.shapeWide},
  {key: 'tall', label: copy.editor.shapeTall},
];

const leave = () => (router.canGoBack() ? router.back() : router.replace('/'));

function cancel() {
  if (!useEditor.getState().dirty) return leave();
  useConfirm.getState().ask({
    title: copy.editor.discardTitle,
    body: copy.editor.discardBody,
    confirmLabel: copy.editor.discard,
    cancelLabel: copy.editor.keepEditing,
    destructive: true,
    onConfirm: leave,
  });
}

async function save() {
  const assetId = await useEditor.getState().save();
  if (!assetId) return;
  useNotice.getState().show({
    tone: 'success',
    text: copy.editor.saved,
    action: {label: copy.editor.view, run: () => router.replace(photoHref({kind: 'library'}, assetId))},
  });
}

export default function Edit() {
  const params = useLocalSearchParams<{id: string}>();
  const assetId = firstParam(params.id);
  const status = useEditor(s => s.status);
  const open = useEditor(s => s.open);

  useEffect(() => {
    void open(assetId);
    return () => useEditor.getState().close();
  }, [assetId, open]);

  useEffect(
    () =>
      listenToMediaInput({
        onWheel: steps => useEditor.getState().tool === 'adjust' && useEditor.getState().nudge(steps),
        onCommand: command => command === 'back' && !dismissConfirmation() && cancel(),
      }),
    []
  );

  const frame = (children: React.ReactNode, ready = false) => (
    <Frame
      title={copy.editor.title}
      onBack={cancel}
      backLabel={copy.editor.cancel}
      actions={ready ? <SaveButton /> : undefined}
      bottomBar={ready ? <ToolTabs /> : undefined}
    >
      {children}
    </Frame>
  );

  if (status.kind === 'idle' || status.kind === 'opening') return frame(<StateView kind="loading" line={copy.editor.openingTitle} />);
  if (status.kind === 'error') {
    const retry = {label: copy.tryAgain, onPress: () => void open(assetId)};
    if (status.code === 'library/unreachable')
      return frame(<StateView kind="offline" title={copy.library.offlineTitle} line={copy.library.offlineLine} code={status.code} action={retry} />);
    if (status.code === 'editor/file-missing' || status.code === 'library/file-missing')
      return frame(<StateView kind="empty" title={copy.viewer.missingTitle} line={copy.viewer.missingLine} code={status.code} action={{label: copy.viewer.backToLibrary, onPress: () => router.replace('/')}} />);
    const missing = status.code.startsWith('photo-editor/');
    return frame(
      <StateView
        kind="error"
        title={missing ? copy.editor.unavailableTitle : copy.editor.openFailedTitle}
        line={missing ? copy.editor.unavailableLine : copy.editor.openFailedLine}
        code={status.code}
        action={retry}
      />
    );
  }
  return frame(
    <View style={{flex: 1}}>
      <Preview />
      <ToolControls />
    </View>,
    true
  );
}

function SaveButton() {
  const saving = useEditor(s => s.status.kind === 'saving');
  return <BarButton title={saving ? copy.editor.saving : copy.editor.saveCopy} disabled={saving} onPress={() => void save()} />;
}

function Preview() {
  const uri = useEditor(s => s.previewUri);
  const {width} = useMediaLayout();
  if (!uri) return <StateView kind="loading" line={copy.editor.rendering} />;
  return (
    <View style={{flex: 1, backgroundColor: CANVAS, justifyContent: 'center'}}>
      <Image accessibilityLabel={copy.editor.previewLabel} source={{uri}} resizeMode="contain" style={{width, flex: 1, alignSelf: 'center'}} />
    </View>
  );
}

function ToolTabs() {
  const tool = useEditor(s => s.tool);
  const setTool = useEditor(s => s.setTool);
  const tabs = [
    {key: 'crop', label: copy.editor.crop},
    {key: 'adjust', label: copy.editor.adjust},
    {key: 'rotate', label: copy.editor.rotate},
  ] as const;
  return (
    <>
      {tabs.map(tab => (
        <BarButton key={tab.key} title={tab.label} selected={tool === tab.key} onPress={() => setTool(tab.key)} />
      ))}
    </>
  );
}

function ToolControls() {
  const tool = useEditor(s => s.tool);
  const recipe = useEditor(s => s.recipe);
  const adjustment = useEditor(s => s.adjustment);
  const cropShape = useEditor(s => s.cropShape);
  const {colors} = useTheme();
  const row = {flexDirection: 'row', flexWrap: 'wrap', justifyContent: 'center', gap: 4, padding: 8} as const;
  const editor = useEditor.getState();

  if (tool === 'rotate')
    return (
      <View style={row}>
        <BarButton title={copy.editor.rotate} onPress={editor.rotate} />
        <BarButton title={copy.editor.flip} onPress={editor.flip} />
        <BarButton title={copy.editor.reset} onPress={editor.reset} />
      </View>
    );
  if (tool === 'crop')
    return (
      <View style={row}>
        {SHAPES.map(shape => (
          <BarButton
            key={shape.key}
            title={shape.label}
            selected={cropShape === shape.key}
            onPress={() => editor.setCropShape(shape.key)}
          />
        ))}
      </View>
    );
  const current = ADJUSTMENTS.find(a => a.key === adjustment) ?? ADJUSTMENTS[0]!;
  return (
    <View>
      <View style={row}>
        {ADJUSTMENTS.map(a => (
          <BarButton key={a.key} title={a.label} selected={adjustment === a.key} onPress={() => editor.setAdjustment(a.key)} />
        ))}
      </View>
      <View style={{...row, alignItems: 'center'}}>
        <BarButton title={copy.editor.less(current.label)} onPress={() => editor.nudge(-1)} />
        <Text accessibilityLiveRegion="polite" style={{color: colors.text, fontSize: 20, minWidth: 64, textAlign: 'center'}}>
          {copy.editor.value(recipe[current.key])}
        </Text>
        <BarButton title={copy.editor.more(current.label)} onPress={() => editor.nudge(1)} />
      </View>
    </View>
  );
}
