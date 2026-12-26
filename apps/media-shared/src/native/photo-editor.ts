// The one module that reaches `PhotoEditor` and `EditSession`
// (out/02-native.md section 6.3). The preview is a nitro-image `Image`
// shown by nitro-image's own view; no pixels cross into JS.
import {codeOf, sharedNativeObject} from './nitro';
import {HYBRID_KEYS} from './hybrid-keys';
import type {HybridObjectLike, Native} from './nitro';

export type EditFilter = 'none' | 'mono' | 'warm' | 'cool' | 'vivid';
/** 0..1 of the source. */
export interface CropRect {
  x: number;
  y: number;
  width: number;
  height: number;
}
export interface EditRecipe {
  /** 0..3 */
  rotationQuarterTurns: number;
  flipped: boolean;
  crop?: CropRect;
  /** -1..1 */
  exposure: number;
  /** -1..1 */
  contrast: number;
  /** -1..1; "Warmth" in the interface. */
  warmth: number;
  filter: EditFilter;
}
export interface ExportOptions {
  /** 0..1 JPEG */
  quality: number;
  maxEdgePx?: number;
}
export interface ExportResult {
  assetId: string;
  uri: string;
}
/** nitro-image's Image, opaque to the apps. */
export type PreviewImage = HybridObjectLike & {readonly width: number; readonly height: number};

export interface EditSession extends HybridObjectLike {
  readonly sourceAssetId: string;
  readonly sourceWidthPx: number;
  readonly sourceHeightPx: number;
  renderPreview(recipe: EditRecipe, maxEdgePx: number): Promise<PreviewImage>;
  /**
   * The same preview written to a JPEG in the app's cache, for hosts where
   * nitro-image has no view (QNX). Each call replaces the previous file and
   * returns a new `file://` URI so React Native's Image reloads it.
   * Addition to out/02-native.md 6.3, for lane D.
   */
  renderPreviewToFile(recipe: EditRecipe, maxEdgePx: number): Promise<{uri: string}>;
  exportCopy(recipe: EditRecipe, options: ExportOptions): Promise<ExportResult>;
  dispose(): void;
}
export interface PhotoEditor {
  openSession(assetId: string): Promise<EditSession>;
}

export const NEUTRAL_RECIPE: EditRecipe = {
  rotationQuarterTurns: 0,
  flipped: false,
  exposure: 0,
  contrast: 0,
  warmth: 0,
  filter: 'none',
};

export const EDITOR_CODES = [
  'editor/open-failed',
  'editor/preview-failed',
  'editor/save-failed',
  'editor/file-missing',
  'storage/full',
] as const;
export type EditorCode = (typeof EDITOR_CODES)[number];

export function editorCode(error: unknown, fallback: EditorCode): EditorCode {
  return codeOf(error, EDITOR_CODES, fallback);
}

export function photoEditor(): Native<PhotoEditor> {
  return sharedNativeObject<PhotoEditor>('photo-editor', HYBRID_KEYS.photoEditor);
}
