# R1 production policy preflight

This read-only utility checks that the running board has the expected, immutable
policy loaded. It neither loads nor modifies a policy. It checks ID and
immutability only, not policy contents, boot trust, or per-app permissions.

1. With the licensed QNX SDK, configure the existing R1 build with
   `-DR1_POLICY_PREFLIGHT=ON` and build the `r1-policy-preflight` target.
2. Run it on the approved test image, passing the eight-hex-digit immutable
   policy ID recorded by the trusted image build, prefixed with `0x`.
   Do not copy the queried value from the running target as its own expected ID.
3. Retain the output with the image digest and effective policy receipt. Exit
   with no active policy, a mutable policy, another policy, or an unavailable
   policy query must block security acceptance.
4. Separately verify denied access and allowed workflows with the exact same
   image and policy. A matching ID is not proof of caller isolation.

The tool uses QNX's documented
[secpol_get_policy_id](https://qnx.com/developers/docs/8.0/com.qnx.doc.security.system/topic/secpol_get_policy_id.html)
and the [immutability bit](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/s/secpol.html).
The `R1PolicyPreflight` host test is a decision-logic fixture, not a QNX SDK
compile or board check. The tool is opt-in and is not run during boot.
