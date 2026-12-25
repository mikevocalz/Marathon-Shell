// The editor session: one PhotoEditor EditSession per open photo, the recipe
// being built, and the newest preview file. Saving always writes a copy
// (out/02-native.md 6.3); the original is never changed.
import {create} from 'zustand';
import {editorCode, NEUTRAL_RECIPE, photoEditor} from '../../media-shared/src/native/photo-editor';
import type {CropRect, EditRecipe, EditSession} from '../../media-shared/src/native/photo-editor';
import {allAssetListStores} from '../../media-shared/src/stores/assets';
import {useNotice} from '../../media-shared/src/stores/notice';
import {copy} from '../../media-shared/src/ui/copy';

export type EditorTool = 'crop' | 'adjust' | 'rotate';
export type Adjustment = 'exposure' | 'contrast' | 'warmth';
export type CropShape = 'original' | 'square' | 'wide' | 'tall';
export const ADJUST_STEP = 0.1;
export const PREVIEW_EDGE_PX = 960;

export type EditorStatus =
  | {kind: 'idle'}
  | {kind: 'opening'}
  | {kind: 'ready'}
  | {kind: 'saving'}
  /** The session could not open; the screen shows the error state. */
  | {kind: 'error'; code: string};

interface EditorStore {
  status: EditorStatus;
  assetId?: string;
  session?: EditSession;
  recipe: EditRecipe;
  cropShape: CropShape;
  tool: EditorTool;
  adjustment: Adjustment;
  previewUri?: string;
  previewing: boolean;
  dirty: boolean;
  open: (assetId: string) => Promise<void>;
  close: () => void;
  setTool: (tool: EditorTool) => void;
  setAdjustment: (adjustment: Adjustment) => void;
  /** Moves the selected adjustment by `steps` of ADJUST_STEP, clamped to -1..1. */
  nudge: (steps: number) => void;
  rotate: () => void;
  flip: () => void;
  setCropShape: (shape: CropShape) => void;
  reset: () => void;
  save: () => Promise<string | undefined>;
}

const clamp = (v: number) => Math.round(Math.min(1, Math.max(-1, v)) * 10) / 10;

/** A centred crop of the given shape, in 0..1 of the source, for the photo as rotated. */
export function cropFor(shape: CropShape, widthPx: number, heightPx: number, quarterTurns: number): CropRect | undefined {
  if (shape === 'original') return undefined;
  const sideways = quarterTurns % 2 === 1;
  const shownW = sideways ? heightPx : widthPx;
  const shownH = sideways ? widthPx : heightPx;
  const aspect = shape === 'square' ? 1 : shape === 'wide' ? 4 / 3 : 3 / 4;
  let w = shownW;
  let h = w / aspect;
  if (h > shownH) {
    h = shownH;
    w = h * aspect;
  }
  // Back to source axes.
  const [fw, fh] = sideways ? [h / widthPx, w / heightPx] : [w / widthPx, h / heightPx];
  return {x: (1 - fw) / 2, y: (1 - fh) / 2, width: fw, height: fh};
}

let generation = 0;
let previewRequest = 0;

export const useEditor = create<EditorStore>()((set, get) => {
  async function renderPreview() {
    const {session, recipe} = get();
    if (!session) return;
    const request = ++previewRequest;
    set({previewing: true});
    try {
      const {uri} = await session.renderPreviewToFile(recipe, PREVIEW_EDGE_PX);
      if (request === previewRequest && get().session === session) set({previewUri: uri, previewing: false});
    } catch (error) {
      if (request !== previewRequest) return;
      set({previewing: false});
      useNotice.getState().show({tone: 'error', text: copy.editor.previewFailed, code: editorCode(error, 'editor/preview-failed')});
    }
  }

  function change(recipe: Partial<EditRecipe>, extra: Partial<EditorStore> = {}) {
    set({recipe: {...get().recipe, ...recipe}, dirty: true, ...extra});
    void renderPreview();
  }

  return {
    status: {kind: 'idle'},
    recipe: NEUTRAL_RECIPE,
    cropShape: 'original',
    tool: 'adjust',
    adjustment: 'exposure',
    previewing: false,
    dirty: false,

    open: async assetId => {
      get().close();
      const g = ++generation;
      const editor = photoEditor();
      if (!editor.available) {
        set({status: {kind: 'error', code: editor.code}, assetId});
        return;
      }
      set({status: {kind: 'opening'}, assetId});
      try {
        const session = await editor.object.openSession(assetId);
        if (g !== generation) {
          session.dispose();
          return;
        }
        set({status: {kind: 'ready'}, session});
        void renderPreview();
      } catch (error) {
        if (g === generation) set({status: {kind: 'error', code: editorCode(error, 'editor/open-failed')}});
      }
    },

    close: () => {
      generation++;
      previewRequest++;
      get().session?.dispose();
      set({
        status: {kind: 'idle'},
        session: undefined,
        assetId: undefined,
        recipe: NEUTRAL_RECIPE,
        cropShape: 'original',
        tool: 'adjust',
        adjustment: 'exposure',
        previewUri: undefined,
        previewing: false,
        dirty: false,
      });
    },

    setTool: tool => set({tool}),
    setAdjustment: adjustment => set({adjustment}),
    nudge: steps => {
      const {adjustment, recipe} = get();
      const value = clamp(recipe[adjustment] + steps * ADJUST_STEP);
      if (value !== recipe[adjustment]) change({[adjustment]: value});
    },
    rotate: () => {
      const {recipe, session, cropShape} = get();
      const rotationQuarterTurns = (recipe.rotationQuarterTurns + 1) % 4;
      const crop = session ? cropFor(cropShape, session.sourceWidthPx, session.sourceHeightPx, rotationQuarterTurns) : undefined;
      change({rotationQuarterTurns, crop});
    },
    flip: () => change({flipped: !get().recipe.flipped}),
    setCropShape: cropShape => {
      const {session, recipe} = get();
      if (!session) return;
      change({crop: cropFor(cropShape, session.sourceWidthPx, session.sourceHeightPx, recipe.rotationQuarterTurns)}, {cropShape});
    },
    reset: () => change({...NEUTRAL_RECIPE, crop: undefined}, {cropShape: 'original', dirty: false}),

    save: async () => {
      const {session, recipe, status} = get();
      if (!session || status.kind !== 'ready') return undefined;
      const g = generation;
      set({status: {kind: 'saving'}});
      try {
        const result = await session.exportCopy(recipe, {quality: 0.92});
        // The editor may have closed or opened another photo meanwhile; the copy is saved either way.
        if (g === generation) set({status: {kind: 'ready'}, dirty: false});
        for (const store of allAssetListStores()) void store.getState().load();
        return result.assetId;
      } catch (error) {
        if (g === generation) set({status: {kind: 'ready'}});
        useNotice.getState().show({tone: 'error', text: copy.editor.saveFailed, code: editorCode(error, 'editor/save-failed')});
        return undefined;
      }
    },
  };
});
