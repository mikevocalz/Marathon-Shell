// The route files of ./app as a Metro require.context. Expo's Babel plugin
// normally generates this for `expo-router/_ctx`; bundle.cjs points that
// import here instead, as @rn-qnx/expo-router-qnx does for the qnx platform.
export const ctx = require.context(
  './app',
  true,
  /^(?:\.\/)(?!(?:(?:(?:.*\+api)|(?:\+html)|(?:\+middleware)))\.[tj]sx?$).*\.[tj]sx?$/,
  'sync'
);
