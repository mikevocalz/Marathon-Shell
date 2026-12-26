# Extend DeviceProfile for 1 GB hosts and adaptive layouts

Proposed for review. Hardware support remains unverified.

## Scope

Keep resource tier independent of form factor. A 1 GB Cronos candidate would combine ultra-light and smart-display. Preserve existing defaults for all unannotated manifests. Accessories have separate capabilities and cannot lower host limits.

## Implementation sequence

Resolve display shape, DPI, orientation, input, power and connectivity separately. Reserve system memory first, then cap app processes, workers and decoded caches within the measured remainder. Suspend idle work before trimming foreground assets. Start optional services on demand. Require measured headroom for local AI and verified GPU features for effects. Preserve text scale, reduced motion and security policy.

## Acceptance tests

Exercise identical layouts under two budgets and one budget across round and rectangular layouts. On a 1 GB host measure peak memory, audio underruns and frame times during repeated app switches. Require recovery after pressure without losing active input or killing the shell.
