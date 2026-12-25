// Registers Photos under the component name the Marathon host starts.
// The QML Gallery keeps the `gallery` app id until the wave 7 cutover.
import {AppRegistry} from 'react-native';
import {App} from './src/App';

AppRegistry.registerComponent('MarathonPhotos', () => App);
