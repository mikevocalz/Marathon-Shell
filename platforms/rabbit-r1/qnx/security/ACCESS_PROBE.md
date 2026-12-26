# R1 permission checks

Run `sh check-access.sh` on Linux first. This tests file access decisions only.
On the QNX SDK host set POLICY_ID to the reviewed immutable ID from the
image build and use the image's AArch64 compiler configuration.

```sh
qcc -Vgcc_ntoaarch64le -D_QNX_SOURCE -DR1_PROBE_POLICY_ID="${POLICY_ID:?}" \
    -Wall -Wextra -Werror access_probe.c -lsecpol -o r1-access-probe
```

Use a dedicated test image with synthetic data. The trusted test controller
must verify the file identities and that all five fixtures exist and can
be opened by their intended owners. Use read-only, side-effect-free test
resource managers. Avoid real device actions and production user files.

Launch the probe through the actual app launcher in place of the app
payload. Independently verify the effective process type. Pass five
distinct absolute paths in order.

1. Own data fixture (allow)
2. Another app's data fixture (deny)
3. Permitted service test endpoint (allow)
4. Restricted service test endpoint (deny)
5. Restricted device test node (deny)

Only EACCES and EPERM count as denials. Missing fixtures, unsupported
operations and unexpected success fail the run. Exit 2 blocks acceptance
for bad setup, identity or policy. Repeat with owner and peer roles swapped.
Record the image digest, device revision, approved policy, observed type,
fixture inventory, stdout and exit status for each run.

This checks opening paths. Separate service message authorization tests,
camera and gallery workflows, boot-chain verification, recovery trials
and independent sign-off remain required. Never infer device qualification
from the host fixture.
