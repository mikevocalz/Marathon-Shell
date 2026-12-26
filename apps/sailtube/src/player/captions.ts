/** One line or block of a caption track. */
export interface Cue {
  readonly startMs: number;
  readonly endMs: number;
  readonly text: string;
}

function timestamp(value: string): number | undefined {
  const match = /^(?:(\d+):)?([0-5]\d):([0-5]\d)[.,](\d{3})$/.exec(value);
  if (!match) return undefined;
  const [, hours = '0', minutes, seconds, millis] = match;
  return ((Number(hours) * 60 + Number(minutes)) * 60 + Number(seconds)) * 1000 + Number(millis);
}

const ENTITIES: Readonly<Record<string, string>> = {
  '&amp;': '&',
  '&lt;': '<',
  '&gt;': '>',
  '&nbsp;': '\u00a0',
  '&lrm;': '\u200e',
  '&rlm;': '\u200f',
};

/**
 * Reads the cues of a WebVTT file (https://www.w3.org/TR/webvtt1/), in start
 * order. Styling, regions, notes and cue settings are ignored, and a cue whose
 * timing cannot be read is skipped.
 */
export function parseWebVtt(source: string): Cue[] {
  const cues: Cue[] = [];
  for (const block of source.replace(/^\uFEFF/, '').replace(/\r\n?/g, '\n').split(/\n{2,}/)) {
    const lines = block.split('\n');
    const timing = lines.findIndex(line => line.includes('-->'));
    if (timing < 0) continue;
    const [start = '', rest = ''] = (lines[timing] ?? '').split('-->');
    const startMs = timestamp(start.trim());
    const endMs = timestamp(rest.trim().split(/\s+/)[0] ?? '');
    if (startMs === undefined || endMs === undefined || endMs <= startMs) continue;
    const text = lines
      .slice(timing + 1)
      .join('\n')
      .replace(/<[^>]*>/g, '')
      .replace(/&(?:amp|lt|gt|nbsp|lrm|rlm);/g, entity => ENTITIES[entity] ?? entity)
      .trim();
    if (text !== '') cues.push({startMs, endMs, text});
  }
  return cues.sort((a, b) => a.startMs - b.startMs);
}

/** What to show at `positionMs`: every cue that covers it, or an empty string. */
export function captionAt(cues: readonly Cue[], positionMs: number): string {
  // The first cue that starts after the position ends the search.
  let low = 0;
  let high = cues.length;
  while (low < high) {
    const middle = (low + high) >> 1;
    if ((cues[middle]?.startMs ?? Infinity) <= positionMs) low = middle + 1;
    else high = middle;
  }
  return cues
    .slice(0, low)
    .filter(cue => cue.endMs > positionMs)
    .map(cue => cue.text)
    .join('\n');
}
