import {ExpoRoot} from 'expo-router';
import {QnxRouterProvider} from '@rn-qnx/expo-router-qnx';
import {ctx} from '../app-ctx';
import {installPeerTube} from './catalog/install';

// Before the first render, so the home route finds the catalog when it asks for its feed.
installPeerTube();

export function SailTubeApp() {
  return (
    <QnxRouterProvider>
      <ExpoRoot context={ctx} />
    </QnxRouterProvider>
  );
}
