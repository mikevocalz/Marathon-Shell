# Move Rabbit R1 production board support into Marathon

Proposed for review. Hardware support remains unverified.

## Scope

Use react-native-qnx/tools/rabbit-r1 at revision 274c26a as the migration reference. Keep the existing Marathon R1 shell and app host independent of the startup build.

## Implementation sequence

Record file provenance and licenses, port the memory, platform, marker and startup sources with their tests, and retain MT6765 identity checks. Compare the stock v0.8.293 inspection output before switching image assembly. Keep the previous build selectable until parity.

## Acceptance tests

Run both fixture suites on identical inputs. Require a physical R1 serial log reaching QNX process startup, then verify panel orientation, touch, wheel and suspend. Host captures alone qualify only layout.
