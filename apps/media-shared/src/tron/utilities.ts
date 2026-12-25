// NYC-Tron components style themselves with Tailwind class names that Uniwind
// compiles on iOS, Android and the web. The Marathon bundle has no Uniwind
// compiler, so the classes the components emit are resolved here against the
// active TronTheme. Anything this file cannot resolve is recorded, and the
// mounted test fails on it, so a new component cannot render half-styled.
import type {TronTheme} from '@nyc-tron/core/theme';

export type UtilityStyle = Record<string, string | number>;

const STATIC: Record<string, UtilityStyle> = {
  'flex-row': {flexDirection: 'row'},
  'flex-wrap': {flexWrap: 'wrap'},
  'flex-1': {flex: 1},
  'shrink-0': {flexShrink: 0},
  'items-center': {alignItems: 'center'},
  'items-start': {alignItems: 'flex-start'},
  'items-end': {alignItems: 'flex-end'},
  'items-baseline': {alignItems: 'baseline'},
  'justify-center': {justifyContent: 'center'},
  'justify-between': {justifyContent: 'space-between'},
  'self-start': {alignSelf: 'flex-start'},
  'w-full': {width: '100%'},
  'h-full': {height: '100%'},
  'max-w-sm': {maxWidth: 384},
  'overflow-hidden': {overflow: 'hidden'},
  absolute: {position: 'absolute'},
  'text-center': {textAlign: 'center'},
  'text-sm': {fontSize: 14},
  'text-base': {fontSize: 16},
  'text-lg': {fontSize: 18},
  'font-semibold': {fontWeight: '600'},
  'rounded-full': {borderRadius: 9999},
  'py-px': {paddingVertical: 1},
};

const LENGTH: Record<string, string> = {
  gap: 'gap',
  p: 'padding',
  px: 'paddingHorizontal',
  py: 'paddingVertical',
  ps: 'paddingStart',
  pe: 'paddingEnd',
  pt: 'paddingTop',
  pb: 'paddingBottom',
  mt: 'marginTop',
  mb: 'marginBottom',
  h: 'height',
  w: 'width',
  'min-h': 'minHeight',
  'min-w': 'minWidth',
  leading: 'lineHeight',
};

const BORDER_SIDE: Record<string, string> = {
  b: 'borderBottomWidth',
  t: 'borderTopWidth',
  l: 'borderLeftWidth',
};

function length(value: string): number | undefined {
  const arbitrary = /^\[(\d+(?:\.\d+)?)px\]$/.exec(value);
  if (arbitrary) return Number(arbitrary[1]);
  return /^\d+(?:\.\d+)?$/.test(value) ? Number(value) * 4 : undefined;
}

function color(name: string, theme: TronTheme): string | undefined {
  const [token = '', alpha] = name.split('/');
  if (token === 'transparent') return 'transparent';
  const key = token.replace(/-([a-z])/g, (_, letter: string) => letter.toUpperCase());
  const value = (theme.colors as unknown as Record<string, string | undefined>)[key];
  if (value === undefined) return undefined;
  if (alpha === undefined) return value;
  if (!/^#[0-9a-f]{6}$/i.test(value) || !/^\d+$/.test(alpha)) return undefined;
  return value + Math.round((Number(alpha) / 100) * 255).toString(16).padStart(2, '0');
}

/** The React Native style of one class name, or undefined when it is not a known utility. */
export function resolveUtility(token: string, theme: TronTheme): UtilityStyle | undefined {
  const fixed = STATIC[token];
  if (fixed) return fixed;
  const {shape} = theme;
  if (token === 'border') return {borderWidth: shape.borderWidth};
  if (token === 'rounded-control') return {borderRadius: shape.controlRadius};
  if (token === 'rounded-card') return {borderRadius: shape.cardRadius};
  if (token === 'rounded-t-card')
    return {borderTopLeftRadius: shape.cardRadius, borderTopRightRadius: shape.cardRadius};
  const opacity = /^opacity-(\d+)$/.exec(token);
  if (opacity) return {opacity: Number(opacity[1]) / 100};
  const side = /^border-([btl])(?:-(\d+))?$/.exec(token);
  if (side) {
    const property = BORDER_SIDE[side[1] ?? ''];
    if (property) return {[property]: side[2] === undefined ? shape.borderWidth : Number(side[2])};
  }
  const cut = token.lastIndexOf('-');
  if (cut > 0) {
    const property = LENGTH[token.slice(0, cut)];
    const size = property === undefined ? undefined : length(token.slice(cut + 1));
    if (property !== undefined && size !== undefined) return {[property]: size};
  }
  for (const [prefix, property] of [
    ['bg-', 'backgroundColor'],
    ['text-', 'color'],
    ['border-', 'borderColor'],
  ] as const) {
    if (!token.startsWith(prefix)) continue;
    const value = color(token.slice(prefix.length), theme);
    if (value !== undefined) return {[property]: value};
  }
  return undefined;
}

/** Class names seen at render that resolveUtility does not know. Empty in a correct build. */
export const unresolvedUtilities = new Set<string>();

const cache = new WeakMap<TronTheme, Map<string, UtilityStyle>>();

/**
 * One merged style for a className string. Variant classes (`hover:`,
 * `focus-visible:`, `forced-colors:`) are left to the caller: only pressed
 * and focused states exist on this target, and the peer draws both.
 */
export function resolveClassName(className: string, theme: TronTheme): UtilityStyle {
  let styles = cache.get(theme);
  if (!styles) {
    styles = new Map();
    cache.set(theme, styles);
  }
  const known = styles.get(className);
  if (known) return known;
  const merged: UtilityStyle = {};
  for (const token of className.split(/\s+/)) {
    if (token === '' || token.includes(':')) continue;
    const style = resolveUtility(token, theme);
    if (style) Object.assign(merged, style);
    else unresolvedUtilities.add(token);
  }
  styles.set(className, merged);
  return merged;
}
