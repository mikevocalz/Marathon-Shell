// Answers in the shape PeerTube servers gave on 2026-12-24, cut to the fields
// the catalog reads. Sources: framatube.org /api/v1/videos and /videos/{id},
// video.blender.org /videos/{id}, sepiasearch.org /api/v1/search/videos.
const UUID = '9122bffc-9a51-428d-a3f3-d7e81d30faba';
const SPRING = '3d95fb3d-c866-42c8-9db1-fe82f48ccb95';
const HLS = 'https://skeptikon.fr/static/streaming-playlists/hls/' + UUID;

const listed = {
  uuid: UUID,
  name: 'Listed video',
  url: 'https://skeptikon.fr/videos/watch/' + UUID,
  duration: 3108,
  isLive: false,
  nsfw: false,
  thumbnailPath: '/lazy-static/thumbnails/a.jpg',
  thumbnails: [
    {width: 1920, height: 1080, fileUrl: 'https://framatube.org/lazy-static/thumbnails/large.jpg'},
    {width: 280, height: 157, fileUrl: 'https://framatube.org/lazy-static/thumbnails/small.jpg'},
  ],
  channel: {name: 'lextracteur', displayName: 'L’Extracteur', host: 'skeptikon.fr'},
};
const file = (height, hasAudio, hasVideo) => ({
  resolution: {id: height, label: height ? height + 'p' : 'Audio only'},
  height,
  hasAudio,
  hasVideo,
  fileUrl: `${HLS}/${height}-fragmented.mp4`,
  playlistUrl: `${HLS}/${height}.m3u8`,
});
/** Streaming files that each carry sound, plus one with sound only. */
const joined = {
  ...listed,
  streamingPlaylists: [
    {
      type: 1,
      playlistUrl: HLS + '/master.m3u8',
      files: [1080, 720, 480, 360, 240].map(height => file(height, true, true)).concat(file(0, true, false)),
    },
  ],
  files: [file(0, true, false)],
};
/** The same video on a server that stores the sound once, apart from every picture. */
const split = {
  ...listed,
  streamingPlaylists: [
    {
      type: 1,
      playlistUrl: HLS + '/master.m3u8',
      files: [file(720, false, true), file(360, false, true), file(0, true, false)],
    },
  ],
  files: [],
};
/** Web video files only, with a cinema aspect ratio: the resolution id is the height. */
const web = {
  ...listed,
  uuid: SPRING,
  name: 'Spring - Blender Open Movie',
  duration: 464,
  url: 'https://video.blender.org/videos/watch/' + SPRING,
  thumbnails: undefined,
  thumbnailPath: '/lazy-static/thumbnails/b.jpg',
  channel: {name: 'blender_open_movies', displayName: 'Blender Open Movies', host: 'video.blender.org'},
  streamingPlaylists: [],
  files: [804, 536, 268].map(height => ({
    resolution: {id: height, label: height + 'p'},
    height,
    hasAudio: true,
    hasVideo: true,
    fileUrl: `https://video.blender.org/object-storage/web_videos/${SPRING}-${height}.mp4`,
  })),
};
const captions = {
  total: 1,
  data: [
    {
      language: {id: 'ar', label: 'Arabic'},
      captionPath: '/lazy-static/video-captions/c-ar.vtt',
      fileUrl: 'https://framatube.org/lazy-static/video-captions/c-ar.vtt',
      m3u8Url: null,
    },
  ],
};
module.exports = {UUID, SPRING, HLS, listed, joined, split, web, captions};
