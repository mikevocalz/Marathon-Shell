# Define companion pairing, permissions and communication

Proposed for review. Hardware support remains unverified.

## Scope

Extend the [companion roadmap](https://github.com/mikevocalz/Marathon-Shell/pull/108) with a host service that keeps paired accessories separate from DeviceProfile. Start with a CoreS3 timer and the Waveshare 1.75C push-to-talk board.

## Implementation sequence

Require explicit enrollment on the host using a supported authenticated transport. Store per-device grants. Negotiate display, input and audio capabilities independently. Send a timer ID and revision, acknowledge dismissals once and resync current state after reconnect. Require separate microphone and camera consent with visible capture indicators. Stop capture on release, mute, disconnect or revocation.

## Acceptance tests

Test two simultaneous devices, duplicate acknowledgments, stale timer events, denied camera requests and link loss during speech. A revoked peer must re-enroll. Never replay buffered recordings after reconnect. Confirm vendor interoperability separately for Muse Charm and AIPI Lite EVO.

## Proposed application API

This public contract passed a Node TypeScript syntax check. Type checking, Nitrogen generation and QNX execution remain pending.

```ts
interface CompanionSession {
  addDisconnectListener(listener: () => void): { remove(): void }
  dismissTimer(timerId: string, revision: number): Promise<void>
  dispose(): void
}
interface Companions {
  connect(pairedDeviceId: string): Promise<CompanionSession>
}
async function dismiss(api: Companions, id: string, onLost: () => void) {
  const session = await api.connect(id)
  try {
    const subscription = session.addDisconnectListener(onLost)
    try {
      await session.dismissTimer("kitchen", 3)
    } finally {
      subscription.remove()
    }
  } finally {
    session.dispose()
  }
}
```

Resolve connect only after authentication and negotiation. Reject denial, timeout or lost transport with a JavaScript Error. The caller can retry a timer revision without causing a second dismissal. A connection grants no capture permissions.

Give each session a native generation and a single owner queue. Revocation invalidates that generation before releasing capture and rejecting pending operations. Drop late replies. Make remove and dispose idempotent. Test two listeners, one removing itself, then revoke during a pending dismissal and verify exactly one rejection and no further callbacks.

## Native review decisions

[Margelo revision d774c5108c38ecf33dd9ecef5c55ee699ce268d0](https://github.com/margelo/react-native-skills/tree/d774c5108c38ecf33dd9ecef5c55ee699ce268d0/skills)

| Guidance | Decision |
| --- | --- |
| api-design | Use an async connection factory and independently removable listeners. |
| build-nitro-modules | Verify the generated Nitro v1 C++ signatures before implementing the adapter. Keep wire types private. |
| cpp | Invalidate stale callbacks before releasing owned resources. |

## Integration and regression plan

Route to a paired accessory by opaque ID. Keep credentials, grants, session objects and audio outside route parameters. Recheck authorization on every entry, including restored links. Unsubscribe the view on blur and leave a shared connection alive for other clients.

Test a disconnect during navigation followed by a stale deep link. Bound connection attempts by a documented timeout. Reject the pending operation once, release its resources and ignore late replies. A revoked accessory must return to pairing without activating capture.

### Review sources

- [Expo Router](https://github.com/expo/skills/blob/main/plugins/expo/skills/expo-router/SKILL.md) (blob `37e6df8e7d046b2cd0ef0c29addf1ffe3e762704`)
- [QNX native API](https://github.com/mikevocalz/react-native-qnx/blob/main/.agents/skills/qnx-native-api/SKILL.md) (blob `10d3580c3554b3871deb35f1dd077f2ed8231767`)
