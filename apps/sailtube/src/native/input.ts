import type {SailTubeInput} from '../../native/specs/SailTubeInput.nitro';
import type {HardwareEvent} from '../input/dispatcher';
import {createNativeObject, oneOf, subscription} from './nitro';
import type {ListenerSubscription, Native} from './nitro';

const KINDS = ['wheel', 'action', 'action-long', 'back'] as const;

/** Subscribes to the R1's wheel, side button and Back, or reports why this host sends none. */
export function listenToHardwareInput(
  listener: (event: HardwareEvent) => void
): Native<ListenerSubscription> {
  const created = createNativeObject<SailTubeInput>('SailTubeInput');
  if (!created.available) return created;
  const native = created.object;
  const id = native.addOnInputListener((kind, steps) => {
    const known = oneOf(KINDS, kind, 'input kind');
    listener(known === 'wheel' ? {kind: 'wheel', steps} : {kind: known});
  });
  return {available: true, object: subscription(listenerId => native.removeListener(listenerId), id)};
}
