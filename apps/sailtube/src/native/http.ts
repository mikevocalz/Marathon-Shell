import type {SailTubeHttp} from '../../native/specs/SailTubeHttp.nitro';
import {createNativeObject} from './nitro';
import type {Native} from './nitro';

export interface HttpResponse {
  readonly status: number;
  readonly body: string;
}

/** Rejects with an `AbortError` when `signal` aborts, and otherwise with the native `CODE: reason`. */
export type HttpGet = (url: string, signal: AbortSignal) => Promise<HttpResponse>;

/** The native default in Qt is 30 s, which is too long to look at a spinner. */
const TIMEOUT_MS = 12_000;

function abortError(): Error {
  const error = new Error('The request was aborted');
  error.name = 'AbortError';
  return error;
}

/** Opens the native HTTPS client, or reports why this host has none. */
export function openHttp(): Native<HttpGet> {
  const created = createNativeObject<SailTubeHttp>('SailTubeHttp');
  if (!created.available) return created;
  const native = created.object;
  let lastId = 0;
  return {
    available: true,
    object: (url, signal) => {
      if (signal.aborted) return Promise.reject(abortError());
      const id = ++lastId;
      const cancel = () => native.cancel(id);
      signal.addEventListener('abort', cancel);
      return native.get(id, url, TIMEOUT_MS).then(
        response => {
          signal.removeEventListener('abort', cancel);
          return response;
        },
        (error: unknown) => {
          signal.removeEventListener('abort', cancel);
          throw signal.aborted ? abortError() : error;
        }
      );
    },
  };
}
