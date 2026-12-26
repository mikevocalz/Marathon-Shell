# Define companion pairing, permissions and communication

Proposed for review. Hardware support remains unverified.

## Scope

Extend the [companion roadmap](https://github.com/mikevocalz/Marathon-Shell/pull/108) with a host service that keeps paired accessories separate from DeviceProfile. Start with a CoreS3 timer and the Waveshare 1.75C push-to-talk board.

## Implementation sequence

Require explicit enrollment on the host using a supported authenticated transport. Store per-device grants. Negotiate display, input and audio capabilities independently. Send a timer ID and revision, acknowledge dismissals once and resync current state after reconnect. Require separate microphone and camera consent with visible capture indicators. Stop capture on release, mute, disconnect or revocation.

## Acceptance tests

Test two simultaneous devices, duplicate acknowledgments, stale timer events, denied camera requests and link loss during speech. A revoked peer must re-enroll. Never replay buffered recordings after reconnect. Confirm vendor interoperability separately for Muse Charm and AIPI Lite EVO.
