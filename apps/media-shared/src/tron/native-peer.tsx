// What NYC-Tron's built components get when they import `react-native` in the
// Marathon bundle: the real primitives, with `className` resolved against the
// theme of the nearest TronThemeProvider. NYC-Tron still owns the controls,
// their layout recipes and their accessibility.
import {useRef} from 'react';
import type {ComponentProps} from 'react';
import {
  FlatList as NativeFlatList,
  Pressable as NativePressable,
  ScrollView as NativeScrollView,
  Text as NativeText,
  TextInput as NativeTextInput,
  View as NativeView,
} from 'react-native';
import {createStore, useStore} from 'zustand';
import {useTronTheme} from '@nyc-tron/ui/components/theme/TronThemeProvider';
import {resolveClassName} from './utilities';

export {
  AccessibilityInfo,
  ActivityIndicator,
  Animated,
  Easing,
  I18nManager,
  Modal,
  Platform,
  StyleSheet,
  useColorScheme,
  useWindowDimensions,
} from 'react-native';

type Classed<P> = P & {className?: string};

export function View({className, style, ...rest}: Classed<ComponentProps<typeof NativeView>>) {
  const tron = useTronTheme();
  const base = tron && className ? resolveClassName(className, tron.theme) : undefined;
  return <NativeView {...rest} style={[base, style]} />;
}

export function Text({className, style, ...rest}: Classed<ComponentProps<typeof NativeText>>) {
  const tron = useTronTheme();
  const base = tron && className ? resolveClassName(className, tron.theme) : undefined;
  return <NativeText {...rest} style={[base, style]} />;
}

export function TextInput({
  className,
  style,
  ...rest
}: Classed<ComponentProps<typeof NativeTextInput>>) {
  const tron = useTronTheme();
  const base = tron && className ? resolveClassName(className, tron.theme) : undefined;
  return (
    <NativeTextInput
      placeholderTextColor={tron?.theme.colors.textMuted}
      {...rest}
      style={[base, style]}
    />
  );
}

export function ScrollView({
  className,
  contentContainerClassName,
  style,
  contentContainerStyle,
  ...rest
}: Classed<ComponentProps<typeof NativeScrollView>> & {contentContainerClassName?: string}) {
  const tron = useTronTheme();
  const base = tron && className ? resolveClassName(className, tron.theme) : undefined;
  const content =
    tron && contentContainerClassName
      ? resolveClassName(contentContainerClassName, tron.theme)
      : undefined;
  return (
    <NativeScrollView
      {...rest}
      style={[base, style]}
      contentContainerStyle={[content, contentContainerStyle]}
    />
  );
}

export function FlatList<Item>({
  className,
  style,
  ...rest
}: Classed<ComponentProps<typeof NativeFlatList<Item>>>) {
  const tron = useTronTheme();
  const base = tron && className ? resolveClassName(className, tron.theme) : undefined;
  return <NativeFlatList<Item> {...rest} style={[base, style]} />;
}

type PressableProps = Classed<ComponentProps<typeof NativePressable>>;

export function Pressable({className = '', style, onFocus, onBlur, ...rest}: PressableProps) {
  const tron = useTronTheme();
  // Focus is per control and drives one outline, so it is a store per mounted
  // control and not app state. SailTube keeps all component state in Zustand.
  const focus = useRef<ReturnType<typeof createFocusStore>>(null);
  if (focus.current === null) focus.current = createFocusStore();
  const store = focus.current;
  const focused = useStore(store, state => state.focused);
  if (!tron) return <NativePressable {...rest} style={style} onFocus={onFocus} onBlur={onBlur} />;
  const {theme} = tron;
  const base = resolveClassName(className, theme);
  const pressedOpacity = /\bactive:opacity-(\d+)\b/.exec(className);
  const ring =
    focused && className.includes('focus-visible:ring-2')
      ? {outlineWidth: 2, outlineColor: theme.colors.focus, outlineOffset: -2}
      : undefined;
  return (
    <NativePressable
      {...rest}
      onFocus={event => {
        store.setState({focused: true});
        onFocus?.(event);
      }}
      onBlur={event => {
        store.setState({focused: false});
        onBlur?.(event);
      }}
      style={state => [
        base,
        state.pressed && pressedOpacity ? {opacity: Number(pressedOpacity[1]) / 100} : undefined,
        ring,
        typeof style === 'function' ? style(state) : style,
      ]}
    />
  );
}

function createFocusStore() {
  return createStore(() => ({focused: false}));
}
