// Registers the Expo Router app under the name the Marathon host starts.
// Components live in src/ so Fast Refresh can swap a route without
// repeating registration.
import {AppRegistry} from 'react-native';
import {SailTubeApp} from './src/SailTubeApp';

AppRegistry.registerComponent('SailTube', () => SailTubeApp);
