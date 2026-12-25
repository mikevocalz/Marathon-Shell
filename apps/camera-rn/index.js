// Registers Camera under the component name the Marathon host starts.
// The QML Camera keeps the `camera` app id until the wave 7 cutover.
import {AppRegistry} from 'react-native';
import {App} from './src/App';

AppRegistry.registerComponent('MarathonCamera', () => App);
