// Tokens the media apps read in their own components. Colours come from the
// nearest TronThemeProvider (dark Tron in both apps). The two additions are
// the ones out/04-design.md section 3.5 (T7) asks Tron for: a black canvas
// behind photos and a scrim for text over a photo.
import {useWindowDimensions} from 'react-native';
import {tronDarkTheme} from '@nyc-tron/core/presets/tron';
import type {TronTheme} from '@nyc-tron/core/theme';
import {hardwareHints} from '../native/media-input';
import {useTronTheme} from '@nyc-tron/ui/components/theme/TronThemeProvider';

export const CANVAS = '#000000';
export const SCRIM = 'rgba(0, 0, 0, 0.6)';

export function useTheme(): TronTheme {
  return useTronTheme()?.theme ?? tronDarkTheme;
}

export interface MediaLayout {
  /**
   * The R1 layout (out/04-design.md 4.4): a portrait window at most 520 wide
   * with a wheel. Until MediaInput reports the wheel, a portrait window at
   * most 700 tall also counts; phones are taller than that.
   */
  compact: boolean;
  width: number;
  height: number;
  /** Minimum touch target: 80 px on the R1 (4.5 mm per 44 units there), 44 elsewhere. */
  target: number;
  /** Grid columns: 2 on the R1, 3 on a phone, 4 from 400 wide, 6 on a tablet. */
  columns: number;
}

export function layoutFor(width: number, height: number, hasWheel: boolean): MediaLayout {
  const compact = width <= 520 && height >= width && (hasWheel || height <= 700);
  const columns = compact ? 2 : width >= 900 ? 6 : width >= 400 ? 4 : 3;
  return {compact, width, height, target: compact ? 80 : 44, columns};
}

export function useMediaLayout(): MediaLayout {
  const {width, height} = useWindowDimensions();
  return layoutFor(width, height, hardwareHints().hasWheel);
}
