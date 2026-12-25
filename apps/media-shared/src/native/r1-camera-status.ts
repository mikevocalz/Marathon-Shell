// The one module that reaches `R1CameraStatus` (out/02-native.md section 6.1,
// with the PHASE0 section 7 corrections). Every board except the R1 either
// registers no class or reports `isR1 = false`.
import {sharedNativeObject} from './nitro';
import {HYBRID_KEYS} from './hybrid-keys';
import type {ListenerSubscription, Native} from './nitro';

export type R1CameraState =
  | 'ready'
  | 'busy'
  | 'too-hot'
  | 'too-cold'
  | 'quarantined'
  | 'disabled'
  | 'unavailable';
export type R1CameraFacing = 'front' | 'back' | 'parked' | 'unknown';
export type R1CaptureFailure =
  | 'invalid'
  | 'busy'
  | 'sensor'
  | 'receiver'
  | 'reset'
  | 'queue'
  | 'irq'
  | 'timeout'
  | 'sync'
  | 'quarantined'
  | 'disabled';
export interface R1CameraStatusSnapshot {
  state: R1CameraState;
  facing: R1CameraFacing;
  /** Board temperature in milli-degrees C, absent when the sample is older than 2000 ms. */
  boardTemperatureMilliC?: number;
  lastFailure?: R1CaptureFailure;
  /** Counts up each time the worker publishes a new channel. */
  channelGeneration: number;
}
export interface R1CameraStatus {
  readonly isR1: boolean;
  getSnapshot(): R1CameraStatusSnapshot;
  addOnChangedListener(onChanged: (snapshot: R1CameraStatusSnapshot) => void): ListenerSubscription;
}

export function r1CameraStatus(): Native<R1CameraStatus> {
  return sharedNativeObject<R1CameraStatus>('r1-camera-status', HYBRID_KEYS.r1CameraStatus);
}

/** The R1 status object when this is an R1, else undefined. Other boards need no R1 status. */
export function r1StatusIfR1(): R1CameraStatus | undefined {
  const status = r1CameraStatus();
  return status.available && status.object.isR1 ? status.object : undefined;
}
