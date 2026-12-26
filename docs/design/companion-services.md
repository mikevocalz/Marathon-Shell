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
