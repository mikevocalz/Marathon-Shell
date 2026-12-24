import {ExpoRoot} from 'expo-router';
import {QnxRouterProvider} from '@rn-qnx/expo-router-qnx';
import {ctx} from '../app-ctx';

export function SailTubeApp() {
  return (
    <QnxRouterProvider>
      <ExpoRoot context={ctx} />
    </QnxRouterProvider>
  );
}
