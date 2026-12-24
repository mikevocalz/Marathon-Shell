// The PeerTube catalog. PeerTube is a network of independent servers with one
// public REST API (https://docs.joinpeertube.org/api-rest-reference.html), so
// an id names its server: `<uuid>@<host>` for a video, `<name>@<host>` for a
// channel. Nothing here needs an account.
import {CatalogError} from './catalog';
import type {CaptionTrack, CatalogProvider, MediaStream, Video} from './catalog';
import type {HttpGet} from '../native/http';

/** Framasoft's index of public PeerTube servers. It answers with the same video shape as a server does. */
const SEARCH_INDEX = 'sepiasearch.org';
const PAGE = 24;

export interface PeerTubeOptions {
  readonly get: HttpGet;
  /** The server the home feed comes from. Read on every call, so a change applies to the next one. */
  readonly server: () => string;
  /** Search every indexed server instead of only {@linkcode server}. */
  readonly searchEverywhere: () => boolean;
}

/**
 * The host name in what a person typed for a server, such as `peertube.tv` or
 * `https://peertube.tv/`, or `undefined` when it is not one. Ports, IP
 * addresses, credentials and other schemes are refused.
 */
export function parseServer(text: string): string | undefined {
  const match = /^(?:https:\/\/)?([^/?#]+)\/?$/i.exec(text.trim());
  const host = match?.[1]?.toLowerCase();
  if (host === undefined || host.length > 253) return undefined;
  const labels = host.split('.');
  if (labels.length < 2 || !/[a-z]/.test(labels.at(-1) ?? '')) return undefined;
  return labels.every(label => /^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$/.test(label)) ? host : undefined;
}

interface Id {
  readonly name: string;
  readonly host: string;
}

function parseId(id: string, name: RegExp): Id {
  const at = id.lastIndexOf('@');
  const host = parseServer(id.slice(at + 1));
  if (at < 1 || host === undefined || !name.test(id.slice(0, at))) {
    throw new CatalogError('invalid-media-id', id);
  }
  return {name: id.slice(0, at), host};
}

const videoId = (id: string) => parseId(id, /^[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$/i);
const channelId = (id: string) => parseId(id, /^[\w.:-]{1,128}$/);

// The response comes from a server a person can choose, so every field is
// checked before it is used and a missing one names itself.
type Json = {readonly [key: string]: unknown};

function object(value: unknown, field: string): Json {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) {
    throw new CatalogError('malformed-response', `${field} is not an object`);
  }
  return value as Json;
}
function text(value: unknown, field: string): string {
  if (typeof value !== 'string' || value === '') {
    throw new CatalogError('malformed-response', `${field} is not text`);
  }
  return value;
}
const list = (value: unknown): readonly unknown[] => (Array.isArray(value) ? value : []);
const count = (value: unknown) =>
  typeof value === 'number' && Number.isFinite(value) && value > 0 ? value : undefined;
/** An `https:` URL, or `undefined`. A server path resolves against `host`. */
function link(value: unknown, host: string): string | undefined {
  if (typeof value !== 'string') return undefined;
  if (/^https:\/\/[^/\s]+\/\S*$/i.test(value)) return value;
  return /^\/(?!\/)\S*$/.test(value) ? `https://${host}${value}` : undefined;
}

/** The smallest picture that still fills a row on a 2x screen, falling back to the server's own thumbnail. */
function thumbnail(video: Json, host: string): string | undefined {
  const sized = list(video.thumbnails)
    .map(entry => object(entry, 'thumbnail'))
    .map(entry => ({width: count(entry.width) ?? 0, url: link(entry.fileUrl, host)}))
    .filter(entry => entry.url !== undefined && entry.width >= 160)
    .sort((a, b) => a.width - b.width);
  return sized[0]?.url ?? link(video.thumbnailUrl, host) ?? link(video.thumbnailPath, host);
}

/** `host` is the server that answers for this video. */
function toVideo(value: unknown, host: string): Video {
  const video = object(value, 'video');
  const channel = object(video.channel, 'channel');
  const name = text(channel.name, 'channel.name');
  const durationMs = video.isLive === true ? undefined : count(video.duration);
  const thumbnailUrl = thumbnail(video, host);
  return {
    id: `${text(video.uuid, 'uuid')}@${host}`,
    title: text(video.name, 'name'),
    channelId: `${name}@${text(channel.host, 'channel.host')}`,
    channelTitle: typeof channel.displayName === 'string' && channel.displayName !== '' ? channel.displayName : name,
    ...(durationMs === undefined ? {} : {durationMs: durationMs * 1000}),
    ...(thumbnailUrl === undefined ? {} : {thumbnailUrl}),
  };
}

interface MediaFile {
  readonly height: number;
  readonly url: string;
}

/** Files that carry picture and sound together, tallest first. */
function playable(files: unknown, host: string, streaming: boolean): MediaFile[] {
  return list(files)
    .map(entry => object(entry, 'file'))
    .filter(file => file.hasVideo !== false && file.hasAudio !== false)
    .flatMap(file => {
      const resolution = object(file.resolution, 'file.resolution');
      const height = count(file.height) ?? count(resolution.id);
      // A streaming file has a playlist of its own, which seeks by segment.
      const url = (streaming ? link(file.playlistUrl, host) : undefined) ?? link(file.fileUrl, host);
      return height === undefined || url === undefined ? [] : [{height, url}];
    })
    .sort((a, b) => b.height - a.height);
}

export function chooseStream(value: unknown, host: string, maxHeight: number): MediaStream {
  const video = object(value, 'video');
  const [first] = list(video.streamingPlaylists);
  const playlist = first === undefined ? undefined : object(first, 'streamingPlaylist');
  const streaming = playable(playlist?.files, host, true);
  const files = streaming.length > 0 ? streaming : playable(video.files, host, false);
  const master = link(playlist?.playlistUrl, host);

  // Servers that store sound apart from the picture have no single file with
  // both. Their master playlist joins them, and the player picks the height.
  if (files.length === 0 || video.isLive === true) {
    if (master === undefined) throw new CatalogError('unsupported-format', 'no playable file');
    const heights = list(playlist?.files)
      .map(file => count(object(file, 'file').height))
      .filter(height => height !== undefined);
    return {url: master, heights: heights.length > 1 ? [...new Set(heights)].sort((a, b) => a - b) : []};
  }
  const best = files.find(file => file.height <= maxHeight) ?? files[files.length - 1];
  if (best === undefined) throw new CatalogError('unsupported-format', 'no playable file');
  const heights = [...new Set(files.map(file => file.height))].sort((a, b) => a - b);
  return {url: best.url, heights: heights.length > 1 ? heights : []};
}

function requestError(error: unknown): unknown {
  if (error instanceof Error && error.name === 'AbortError') return error;
  const message = error instanceof Error ? error.message : String(error);
  return new CatalogError(message.startsWith('TIMEOUT') ? 'timeout' : 'network-unavailable', message);
}

export function createPeerTubeCatalog({get, server, searchEverywhere}: PeerTubeOptions): CatalogProvider {
  async function read(url: string, signal: AbortSignal): Promise<string> {
    const {status, body} = await get(url, signal).catch((error: unknown) => {
      throw requestError(error);
    });
    if (status === 401 || status === 403) throw new CatalogError('auth-required', `${status} ${url}`);
    if (status === 404 || status === 410) throw new CatalogError('unavailable-content', `${status} ${url}`);
    if (status < 200 || status > 299) throw new CatalogError('network-unavailable', `${status} ${url}`);
    return body;
  }
  async function call(host: string, path: string, signal: AbortSignal): Promise<unknown> {
    const body = await read(`https://${host}/api/v1/${path}`, signal);
    try {
      return JSON.parse(body);
    } catch {
      throw new CatalogError('malformed-response', `${host} did not answer with JSON`);
    }
  }
  /** One unreadable entry is dropped, so a single odd video cannot empty the page. */
  function videos(page: unknown, hostOf: (video: Json) => string | undefined): Video[] {
    return list(object(page, 'page').data).flatMap(entry => {
      try {
        const host = hostOf(object(entry, 'video'));
        return host === undefined ? [] : [toVideo(entry, host)];
      } catch (error) {
        if (error instanceof CatalogError) return [];
        throw error;
      }
    });
  }
  // A video page is asked for twice per playback, once for its title and once
  // for its stream. The last answer is kept so that costs one request.
  let last: {readonly id: string; readonly value: Promise<unknown>} | undefined;
  function details(id: string, signal: AbortSignal): Promise<unknown> {
    if (last?.id === id) return last.value;
    const {name, host} = videoId(id);
    const value = call(host, `videos/${name}`, signal);
    const entry = {id, value};
    last = entry;
    value.catch(() => {
      if (last === entry) last = undefined;
    });
    return value;
  }

  const filter = 'nsfw=false&skipCount=true';
  return {
    async getHomeFeed(signal) {
      const host = server();
      const page = await call(host, `videos?sort=-trending&count=${PAGE}&${filter}`, signal);
      return videos(page, () => host);
    },
    async searchVideos(query, signal) {
      const everywhere = searchEverywhere();
      const host = everywhere ? SEARCH_INDEX : server();
      const page = await call(
        host,
        `search/videos?search=${encodeURIComponent(query)}&count=${PAGE}&${filter}`,
        signal
      );
      // The index only describes videos. The server that publishes one plays it.
      return videos(page, video =>
        everywhere ? parseServer(/^https:\/\/([^/]+)\//.exec(String(video.url))?.[1] ?? '') : host
      );
    },
    async getChannel(id, signal) {
      const {name, host} = channelId(id);
      const path = `video-channels/${encodeURIComponent(name)}`;
      const [channel, page] = await Promise.all([
        call(host, path, signal),
        call(host, `${path}/videos?sort=-publishedAt&count=${PAGE}&${filter}`, signal),
      ]);
      const title = object(channel, 'channel').displayName;
      return {
        id,
        title: typeof title === 'string' && title !== '' ? title : name,
        videos: videos(page, () => host),
      };
    },
    getVideo: async (id, signal) => ({...toVideo(await details(id, signal), videoId(id).host), id}),
    getStream: async (id, maxHeight, signal) =>
      chooseStream(await details(id, signal), videoId(id).host, maxHeight),
    async getCaptionTracks(id, signal) {
      const {name, host} = videoId(id);
      const page = object(await call(host, `videos/${name}/captions`, signal), 'captions');
      return list(page.data).flatMap((entry): CaptionTrack[] => {
        const caption = object(entry, 'caption');
        const language = object(caption.language, 'caption.language');
        const url = link(caption.fileUrl, host) ?? link(caption.captionPath, host);
        if (url === undefined || typeof language.id !== 'string') return [];
        return [{id: language.id, label: typeof language.label === 'string' ? language.label : language.id, url}];
      });
    },
    getCaptionText: (track, signal) => read(track.url, signal),
  };
}
