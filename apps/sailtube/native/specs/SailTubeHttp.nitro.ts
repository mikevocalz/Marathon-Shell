import { HybridObject } from 'nitro-core';

/** A completed HTTP exchange. Any status counts as completed; the caller decides what a 404 means. */
export interface HttpResponseData {
  status: number;
  /** The body decoded as UTF-8. */
  body: string;
}

/**
 * HTTPS GET for catalog data. The pinned React Native QNX host has no
 * Networking module, so `fetch` does not exist there.
 *
 * Only `https:` URLs are accepted, a redirect may not leave HTTPS, and a body
 * over 4 MiB is refused. Rejections carry `CODE: reason`, where CODE is one of
 * `INVALID_URL`, `NETWORK_UNAVAILABLE`, `TIMEOUT`, `TOO_LARGE` or `CANCELLED`.
 */
export declare class SailTubeHttp extends HybridObject {
  /** `requestId` is chosen by the caller and names the request for {@linkcode cancel}. */
  get(requestId: number, url: string, timeoutMs: number): Promise<HttpResponseData>;
  /** Rejects the request with `CANCELLED`. Does nothing when it has already settled. */
  cancel(requestId: number): void;
}
