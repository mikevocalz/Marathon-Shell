// The one module that reaches VisionCamera's `camera.CameraFactory` (lane A:
// the Nitro v1 port's own specs, built as C++ for QNX and Marathon; see
// out/02-native.md sections 2 and 3). Only the members the camera session
// uses are declared, with the names and shapes of the VisionCamera v5 specs.
// When lane A's package is in the bundle, replace these declarations with
// `import type` from `react-native-vision-camera` and keep the exports.
import {codeOf, sharedNativeObject} from './nitro';
import type {HybridObjectLike, Native} from './nitro';

export type PermissionStatus = 'not-determined' | 'authorized' | 'denied' | 'restricted';
export type CameraPosition = 'front' | 'back' | 'external' | 'unknown';

export interface CameraDevice extends HybridObjectLike {
  readonly id: string;
  readonly position: CameraPosition;
}
export interface CameraDeviceFactory extends HybridObjectLike {
  readonly cameraDevices: CameraDevice[];
  getDefaultCamera(position: CameraPosition): CameraDevice | undefined;
}
export interface CapturedFile {
  filePath: string;
}
export interface CameraPhotoOutput extends HybridObjectLike {
  /** Captures one photo and writes it where the backend stores photos. */
  capturePhotoToFile(settings: Record<string, never>, callbacks: Record<string, never>): Promise<CapturedFile>;
}
export interface CameraOutputConfiguration {
  output: CameraPhotoOutput;
  mirrorMode: 'auto' | 'on' | 'off';
}
export interface CameraSessionConnection {
  input: CameraDevice;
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
  createCameraSession(enableMultiCam: boolean): CameraSession;
  createPhotoOutput(options: Record<string, never>): CameraPhotoOutput;
}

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
] as const;
export type CameraCode = (typeof CAMERA_CODES)[number];

/** The session code a rejected camera call carries at the front of its message. */
export function cameraCode(error: unknown, fallback: CameraCode): CameraCode {
  return codeOf(error, CAMERA_CODES, fallback);
}

/** VisionCamera's factory, or why there is none (code `vision-camera/...`). */
export function visionCamera(): Native<CameraFactory> {
  return sharedNativeObject<CameraFactory>('vision-camera', 'camera.CameraFactory');
}
