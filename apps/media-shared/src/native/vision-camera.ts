// The one module that reaches VisionCamera's `camera.CameraFactory` (lane A:
// the Nitro v1 port's own specs, built as C++ for QNX and Marathon; see
// out/02-native.md sections 2 and 3). Only the members the camera session
// uses are declared, with the names and shapes of the VisionCamera v5 specs.
// When lane A's package is in the bundle, replace these declarations with
// `import type` from `react-native-vision-camera` and keep the exports.
import {HYBRID_KEYS} from './hybrid-keys';
import {codeOf, sharedNativeObject} from './nitro';
import type {HybridObjectLike, Native} from './nitro';

// Checked against VisionCamera's v5 specs at the Nitro v1 port commit that
// react-native-qnx pins (native/vision-camera-qnx/upstream.json, bdd57f58),
// and the C++ react-native-qnx #334 generates from them.

export type PermissionStatus = 'not-determined' | 'authorized' | 'denied' | 'restricted';
/** A position the caller can ask for (`common-types/CameraPosition.ts`). */
export type TargetCameraPosition = 'front' | 'back' | 'external';
/** The position a device reports. */
export type CameraPosition = TargetCameraPosition | 'unspecified';
export type CameraOrientation = 'up' | 'right' | 'down' | 'left';
export type PhotoContainerFormat = 'jpeg' | 'heic' | 'dng' | 'tiff' | 'dcm' | 'unknown';
export type TargetPhotoContainerFormat = 'jpeg' | 'heic' | 'dng' | 'native';
export type QualityPrioritization = 'speed' | 'balanced' | 'quality';
export type MirrorMode = 'on' | 'off' | 'auto';
export interface Size {
  readonly width: number;
  readonly height: number;
}

export interface CameraDevice extends HybridObjectLike {
  readonly id: string;
  readonly position: CameraPosition;
}
export interface CameraDeviceFactory extends HybridObjectLike {
  readonly cameraDevices: CameraDevice[];
  getDefaultCamera(position: TargetCameraPosition): CameraDevice | undefined;
}
export interface PhotoOutputOptions {
  targetResolution: Size;
  containerFormat: TargetPhotoContainerFormat;
  /** 0..1, ignored for RAW formats. */
  quality: number;
  qualityPrioritization: QualityPrioritization;
  previewImageTargetSize?: Size;
}
/** Every field is optional upstream; the apps pass none. */
export type CapturePhotoSettings = Record<string, never>;
/** Every callback is optional upstream; the apps pass none. */
export type CapturePhotoCallbacks = Record<string, never>;
/** What `capturePhotoToFile` resolves with once the file is written. */
export interface PhotoFile {
  filePath: string;
  width: number;
  height: number;
  /** Applied through the file's EXIF metadata, not to the pixels. */
  orientation: CameraOrientation;
  isMirrored: boolean;
  /** Host clock, in seconds. */
  timestamp: number;
  isRawPhoto: boolean;
  containerFormat: PhotoContainerFormat;
}
export interface CameraPhotoOutput extends HybridObjectLike {
  capturePhotoToFile(settings: CapturePhotoSettings, callbacks: CapturePhotoCallbacks): Promise<PhotoFile>;
}
export interface CameraOutputConfiguration {
  output: CameraPhotoOutput;
  mirrorMode: MirrorMode;
}
export interface CameraSessionConnection {
  input: CameraDevice | TargetCameraPosition;
  outputs: CameraOutputConfiguration[];
  constraints: never[];
}
export interface CameraSession extends HybridObjectLike {
  configure(connections: CameraSessionConnection[]): Promise<unknown[]>;
  start(): Promise<void>;
  stop(): Promise<void>;
}
export interface CameraFactory extends HybridObjectLike {
  readonly cameraPermissionStatus: PermissionStatus;
  requestCameraPermission(): Promise<boolean>;
  createDeviceFactory(): Promise<CameraDeviceFactory>;
  createCameraSession(enableMultiCam: boolean): Promise<CameraSession>;
  createPhotoOutput(options: PhotoOutputOptions): CameraPhotoOutput;
}

/**
 * The photo output the Camera app asks for: the R1 storage decision (PHASE0
 * section 6a, "R1 storage revisit"), 360 x 480 JPEG at quality 85. That is
 * the R1 capture size, so nothing is upscaled. The resolution is a target the
 * session negotiates; `balanced` because `speed` throws on devices without it.
 */
export const PHOTO_OUTPUT_OPTIONS: PhotoOutputOptions = {
  targetResolution: {width: 360, height: 480},
  containerFormat: 'jpeg',
  quality: 0.85,
  qualityPrioritization: 'balanced',
};

/** The stable failure codes of the camera session (out/02-native.md section 6.5). */
export const CAMERA_CODES = [
  'permission/denied',
  'device/none',
  'device/busy',
  'r1/too-hot',
  'r1/too-cold',
  'r1/quarantined',
  'r1/timeout',
  'r1/sensor',
  'session/start-failed',
  'session/disposed',
  'capture/failed',
  'storage/full',
  'storage/write-failed',
  /** The R1 store refused the photo; kept photos are never evicted to make room. */
  'r1/storage-full',
  /** This build links no camera source (react-native-qnx `VisionCameraQnxErrors.hpp`). */
  'camera/backend-unavailable',
  /** Frame processors do not run on QNX. */
  'camera/frame-processors-unsupported',
] as const;
export type CameraCode = (typeof CAMERA_CODES)[number];

/** The session code a rejected camera call carries at the front of its message. */
export function cameraCode(error: unknown, fallback: CameraCode): CameraCode {
  return codeOf(error, CAMERA_CODES, fallback);
}

/** VisionCamera's factory, or why there is none (code `vision-camera/...`). */
export function visionCamera(): Native<CameraFactory> {
  return sharedNativeObject<CameraFactory>('vision-camera', HYBRID_KEYS.cameraFactory);
}
