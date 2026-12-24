import { HybridObject } from 'nitro-core';

/**
 * Marathon's secure credential backend, as far as JS may see it. JS can only
 * delete a credential. There is no read or write here:
 * {@linkcode SailTubeGoogleAuth} stores and reads the refresh credential
 * natively, so token values never reach the JS heap.
 */
export declare class SailTubeSecureStore extends HybridObject {
  /** Resolves whether or not the credential existed. */
  remove(name: string): Promise<void>;
}
