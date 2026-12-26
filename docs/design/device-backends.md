# Unify device and SoC manifests across Linux and QNX

Proposed for review. Hardware support remains unverified.

## Scope

Keep devices/<vendor>/<codename>/device.toml as the board identity and socs/<soc>.toml as the source of shared silicon facts. Resolve support by the pair (device ID, OS). A Linux release must never imply a QNX release.

## Implementation sequence

Extend tools/devices/devices.py with optional backend selection. Treat schema 1 build entries as Linux. Validate QNX startup, image builder and qualification independently. Generate each backend’s profile from the same board record.

## Acceptance tests

Compare existing profile and carrier output byte for byte. Reject duplicate backend entries, missing SoCs and QNX requests for Linux-only boards. Check Q25 and MP01 share mt6789 while keeping different screen capabilities.
