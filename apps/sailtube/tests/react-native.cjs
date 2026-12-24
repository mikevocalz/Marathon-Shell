// A stand-in for `react-native` so the app, NYC-Tron's built components and
// Expo Router render under react-test-renderer in plain Node. Host components
// keep their props, so tests assert on what a native view would receive.
// Asking for a name that is not defined here throws, so a new dependency on
// React Native shows up as a test failure and not as `undefined`.
module.exports = function createReactNative(React) {
  const host = name => {
    const Component = React.forwardRef((props, ref) => React.createElement(name, {...props, ref}));
    Component.displayName = name;
    return Component;
  };
  const flatten = style =>
    Array.isArray(style) ? Object.assign({}, ...style.map(flatten)) : style || {};
  const subscription = {remove() {}};
  const strict = (label, members) =>
    new Proxy(members, {
      get(target, name) {
        if (name in target || typeof name === 'symbol' || name === '__esModule' || name === 'default') return target[name];
        throw new Error(`tests/react-native.cjs has no ${label}${String(name)}`);
      },
    });

  class Value {
    constructor(value) {
      this.value = value;
    }
    setValue(value) {
      this.value = value;
    }
    interpolate() {
      return this;
    }
  }
  // Animations settle at once, so a render sees the final state.
  const animation = {start: done => done?.({finished: true}), stop() {}, reset() {}};

  /** Every offset a list was scrolled to, in order. */
  const scrollOffsets = [];
  /** How many times any list rendered. */
  const listRenders = {count: 0};
  const FlatList = React.forwardRef(function FlatList(props, ref) {
    const {data, renderItem, keyExtractor, ListEmptyComponent, ...rest} = props;
    listRenders.count += 1;
    React.useImperativeHandle(ref, () => ({
      scrollToOffset: ({offset}) => scrollOffsets.push(offset),
    }));
    return React.createElement(
      'FlatList',
      rest,
      data.length === 0 && ListEmptyComponent
        ? ListEmptyComponent
        : data.map((item, index) =>
            React.createElement(React.Fragment, {key: keyExtractor(item, index)}, renderItem({item, index}))
          )
    );
  });

  const TextInput = React.forwardRef(function TextInput(props, ref) {
    React.useImperativeHandle(ref, () => ({blur: () => props.onBlur?.({}), focus: () => props.onFocus?.({})}));
    return React.createElement('TextInput', props);
  });

  return strict('', {
    View: host('View'),
    Text: host('Text'),
    Pressable: host('Pressable'),
    ScrollView: host('ScrollView'),
    Image: host('Image'),
    ActivityIndicator: host('ActivityIndicator'),
    FlatList,
    scrollOffsets,
    listRenders,
    TextInput,
    codegenNativeCommands: ({supportedCommands}) =>
      Object.fromEntries(supportedCommands.map(name => [name, ref => ref[name]()])),
    Modal: props => (props.visible ? React.createElement('Modal', props) : null),
    Animated: strict('Animated.', {
      Value,
      View: host('Animated.View'),
      Text: host('Animated.Text'),
      createAnimatedComponent: Component => Component,
      timing: () => animation,
      loop: () => animation,
      sequence: () => animation,
    }),
    Easing: strict('Easing.', {linear: 'linear', ease: 'ease', inOut: curve => curve, out: curve => curve}),
    StyleSheet: {create: styles => styles, flatten, hairlineWidth: 1, absoluteFill: {}, absoluteFillObject: {}},
    Platform: {OS: 'marathon', select: options => options.marathon ?? options.native ?? options.default},
    I18nManager: {isRTL: false, getConstants: () => ({isRTL: false})},
    AccessibilityInfo: {
      isReduceMotionEnabled: async () => false,
      addEventListener: () => subscription,
      announceForAccessibility() {},
    },
    Linking: {getInitialURL: async () => null, addEventListener: () => subscription},
    BackHandler: {addEventListener: () => subscription},
    AppState: {currentState: 'active', addEventListener: () => subscription},
    Dimensions: {get: () => ({width: 240, height: 240, scale: 2, fontScale: 1}), addEventListener: () => subscription},
    // Present on React Native QNX only; the safe-area shim treats undefined as no native metrics.
    __unstableQnxWindowMetrics: undefined,
    NativeComponentRegistry: {get: name => host(name)},
    codegenNativeComponent: name => host(name),
    requireNativeComponent: name => host(name),
    Keyboard: {addListener: () => subscription, dismiss() {}},
    PixelRatio: {get: () => 2, roundToNearestPixel: value => value},
    StatusBar: host('StatusBar'),
    NativeModules: {},
    TurboModuleRegistry: {get: () => null},
    UIManager: {getViewManagerConfig: () => null, hasViewManagerConfig: () => false},
    DeviceEventEmitter: {addListener: () => subscription},
    InteractionManager: {runAfterInteractions: task => task?.()},
    PanResponder: {create: () => ({panHandlers: {}})},
    Appearance: {getColorScheme: () => 'dark', addChangeListener: () => subscription},
    TouchableOpacity: host('TouchableOpacity'),
    processColor: color => color,
    findNodeHandle: () => null,
    useColorScheme: () => 'dark',
    useWindowDimensions: () => ({width: 240, height: 240, scale: 2, fontScale: 1}),
  });
};
