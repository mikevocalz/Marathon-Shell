import {ProgressBar} from '@nyc-tron/ui/components/feedback/ProgressBar';
import {usePlayerStore} from '../stores/player';
import {clockText, copy} from './copy';

/** The only component that reads the playback position, so a tick renders this and nothing else. */
export function SeekRail() {
  const position = usePlayerStore(state => state.snapshot?.positionMs ?? 0);
  const duration = usePlayerStore(state => state.snapshot?.durationMs ?? 0);
  const max = Math.max(duration, 1);
  return (
    <ProgressBar
      label={copy.player.positionLabel}
      value={Math.min(position, max)}
      max={max}
      showValue
      valueText={() => `${clockText(position)} / ${clockText(duration)}`}
    />
  );
}
