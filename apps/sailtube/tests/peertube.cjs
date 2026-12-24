// The PeerTube catalog against recorded answer shapes, and the caption parser.
const assert = require('node:assert/strict');
const {app} = require('./loader.cjs');
const {UUID, SPRING, HLS, listed, joined, split, web, captions} = require('./peertube-fixtures.cjs');
const {createPeerTubeCatalog, chooseStream, parseServer} = app('src/catalog/peertube.ts');
const {parseWebVtt, captionAt} = app('src/player/captions.ts');

// A server is a public host name and nothing else.
for (const [typed, host] of [
  ['peertube.tv', 'peertube.tv'],
  [' https://Video.Blender.org/ ', 'video.blender.org'],
  ['http://peertube.tv', undefined],
  ['peertube.tv:8080', undefined],
  ['user@peertube.tv', undefined],
  ['127.0.0.1', undefined],
  ['localhost', undefined],
  ['peertube.tv/videos', undefined],
  ['-bad.example', undefined],
  ['', undefined],
]) assert.equal(parseServer(typed), host, typed);

// The tallest file within the limit that has sound; the smallest when none fits.
const url = (video, height) => chooseStream(video, 'framatube.org', height).url;
assert.equal(url(joined, 360), HLS + '/360.m3u8');
assert.equal(url(joined, 500), HLS + '/480.m3u8');
assert.equal(url(joined, 100), HLS + '/240.m3u8');
assert.deepEqual(chooseStream(joined, 'framatube.org', 360).heights, [240, 360, 480, 720, 1080]);
assert.ok(url(web, 360).endsWith('-268.mp4'));
// Sound stored apart needs the master playlist, never a silent file.
assert.deepEqual(chooseStream(split, 'framatube.org', 360), {url: HLS + '/master.m3u8', heights: [360, 720]});
assert.equal(url({...joined, isLive: true}, 360), HLS + '/master.m3u8');
const failsWith = code => error => error.name === 'CatalogError' && error.code === code;
assert.throws(() => url({...listed, streamingPlaylists: [], files: []}, 360), failsWith('unsupported-format'));
// A plain-HTTP file is not offered.
const insecure = {...web, files: [{...web.files[0], fileUrl: 'http://video.blender.org/a.mp4'}]};
assert.throws(() => url(insecure, 360), failsWith('unsupported-format'));

const vtt = parseWebVtt(
  '\uFEFFWEBVTT\r\n\r\nNOTE a --> b\r\n\r\n1\r\n00:01.000 --> 00:03.500 align:start\r\n<v Ana>Hi &amp; <i>bye</i>\r\n\r\n' +
    '01:00:00.000 --> 01:00:01.000\r\nLate\r\n\r\n00:03.000 --> 00:04.000\r\nOverlap\r\n\r\nbad --> 00:05.000\r\nSkipped\r\n'
);
assert.deepEqual(vtt.map(cue => cue.text), ['Hi & bye', 'Overlap', 'Late']);
assert.equal(captionAt(vtt, 999), '');
assert.equal(captionAt(vtt, 1000), 'Hi & bye');
assert.equal(captionAt(vtt, 3200), 'Hi & bye\nOverlap');
assert.equal(captionAt(vtt, 4000), '');
assert.equal(captionAt(vtt, 3_600_500), 'Late');

async function main() {
  const answers = new Map();
  const asked = [];
  let server = 'framatube.org';
  let everywhere = true;
  const catalog = createPeerTubeCatalog({
    get: async address => {
      asked.push(address);
      const [, answer] = [...answers].find(([part]) => address.includes(part)) ?? [];
      if (answer === undefined) return {status: 404, body: ''};
      if (answer instanceof Error) throw answer;
      return typeof answer === 'string' ? {status: 200, body: answer} : {status: 200, body: JSON.stringify(answer)};
    },
    server: () => server,
    searchEverywhere: () => everywhere,
  });
  const signal = new AbortController().signal;

  // Home comes from the chosen server. One unreadable entry does not empty it.
  answers.set('framatube.org/api/v1/videos?', {data: [listed, {uuid: 'broken'}]});
  assert.deepEqual(await catalog.getHomeFeed(signal), [
    {
      id: UUID + '@framatube.org',
      title: 'Listed video',
      channelId: 'lextracteur@skeptikon.fr',
      channelTitle: 'L’Extracteur',
      durationMs: 3_108_000,
      thumbnailUrl: 'https://framatube.org/lazy-static/thumbnails/small.jpg',
    },
  ]);
  assert.match(asked.at(-1), /sort=-trending.*nsfw=false/);

  // Everywhere asks the index, and each result plays from the server that published it.
  answers.set('sepiasearch.org/api/v1/search/videos?search=a%26b', {
    data: [web, {...web, url: 'http://insecure.example/w/1'}],
  });
  const found = await catalog.searchVideos('a&b', signal);
  assert.deepEqual(found.map(video => video.id), [SPRING + '@video.blender.org']);
  assert.equal(found[0].thumbnailUrl, 'https://video.blender.org/lazy-static/thumbnails/b.jpg');
  everywhere = false;
  server = 'peertube.tv';
  answers.set('peertube.tv/api/v1/search/videos', {data: []});
  assert.deepEqual(await catalog.searchVideos('x', signal), []);

  // A title and a stream cost one request between them.
  answers.set('video.blender.org/api/v1/videos/' + SPRING + '/captions', captions);
  answers.set('video.blender.org/api/v1/videos/' + SPRING, web);
  const before = asked.length;
  const id = SPRING + '@video.blender.org';
  const [video, stream] = await Promise.all([catalog.getVideo(id, signal), catalog.getStream(id, 600, signal)]);
  assert.equal(asked.length, before + 1);
  assert.equal(video.id, id);
  assert.ok(stream.url.endsWith('-536.mp4'));
  assert.deepEqual(await catalog.getCaptionTracks(id, signal), [
    {id: 'ar', label: 'Arabic', url: 'https://framatube.org/lazy-static/video-captions/c-ar.vtt'},
  ]);

  // The channel page of the server that owns the channel.
  answers.set('skeptikon.fr/api/v1/video-channels/lextracteur/videos', {data: [listed]});
  answers.set('skeptikon.fr/api/v1/video-channels/lextracteur', {displayName: 'L’Extracteur'});
  const channel = await catalog.getChannel('lextracteur@skeptikon.fr', signal);
  assert.equal(channel.title, 'L’Extracteur');
  assert.equal(channel.videos[0].id, UUID + '@skeptikon.fr');

  // Every failure has its own code, and a bad id never reaches the network.
  const count = asked.length;
  for (const bad of ['video-1', UUID, UUID + '@127.0.0.1', '../../x@peertube.tv'])
    await assert.rejects(catalog.getVideo(bad, signal), failsWith('invalid-media-id'));
  assert.equal(asked.length, count);
  await assert.rejects(catalog.getVideo(UUID + '@gone.example', signal), failsWith('unavailable-content'));
  const timed = UUID.replace('9', '1');
  answers.set(timed, new Error('TIMEOUT: 12 s'));
  await assert.rejects(catalog.getVideo(timed + '@slow.example', signal), failsWith('timeout'));
  answers.set(timed, '<html>');
  await assert.rejects(catalog.getVideo(timed + '@slow.example', signal), failsWith('malformed-response'));
  console.log('PASS PeerTube catalog and captions');
}
main().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
