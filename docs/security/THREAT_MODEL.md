# Threat model

Who might attack a Marathon phone, how they'd get in, what stops them today and
what doesn't. Checked against the tree at `28fbc775` on 2026-12-23, and again
at `830e53c7` (`main` after #50, #51 and #52) on 2026-12-24, by reading the code
and docs it links; nothing here was tested on a device. How each layer
works is in [SECURITY_MODEL.md](../SECURITY_MODEL.md).

It follows [Shostack's four questions](https://github.com/adamshostack/4QuestionFrame):
what are we working on, what can go wrong, what are we doing about it, and did
we do a good job.

## What we protect

- The owner's data: messages, mail, contacts, photos, location, account tokens.
- What the phone can do: calls, texts, camera, microphone.
- The OS image and the keys that sign it. The update and release keys are worth
  more than any one phone.

## Who is trusted

The shell, root's services and anything installed through `apk` are trusted
alike. Apps from `.marathon` packages and Flatpaks are not. Neither is the
network, a paired or plugged-in device, or a file someone sent. Native and most
Sailfish apps run unconfined and count as trusted, so a malicious one is
outside this model.

## What can go wrong

Ordered by what to fix first: how easily it's reached, then how much it gives.

| # | Attack | What stops it today | What doesn't |
|---|--------|---------------------|--------------|
| T1 | A stolen phone's storage is copied and the PIN guessed on a PC | LUKS2, with argon2id once a PIN is set, on every image that updates in place ([ENCRYPTION.md](../ENCRYPTION.md)) | No hardware keystore, so guesses aren't limited: a 4-digit PIN falls in minutes. The Librem 5, PinePhone and OnePlus 6 images aren't encrypted at all |
| T2 | A web page or an HTML mail exploits WebKit | WebKit's own sandbox inside the runner's. `wpewebkit` is 2.54.4, the fixed version in [WSA-2026-0008](https://wpewebkit.org/security/WSA-2026-0008.html) | WebKit apps run without the runner's namespace rules or Landlock's file rules. Nothing in CI watches the versions in `packaging/packages/` |
| T3 | An app gets out of its sandbox | `bwrap`, seccomp, Landlock and a filtered bus, one per app. No `bwrap`, no launch (`sandbox.rs`). No seccomp filter, no start: the runner exits with status 77 (`confine.rs`, since #51) | If Landlock fails, `confine.rs` logs it and the app still starts. The Librem 5 and PinePhone kernels have no Landlock |
| T4 | A crafted file or message breaks a parser: `.marathon` archives, iCal and vCard, IMAP, texts, firmware images | The parsers are Rust. Archives refuse symlinks and `..` (`archive.rs` tests), and the signature is checked before unpacking | There isn't one fuzz target in the repository |
| T5 | An app uses a permission it wasn't given, or poses as another app | The D-Bus gate names the caller by process; the compositor names its windows by socket (`gate.rs`, `securitycontextv1.cpp`) | dconf takes any key from any app, so an app can change another's settings or the shell's |
| T6 | A bad or older OS image is installed | `SHA256SUMS` is GPG-signed and checked before a slot is written; publishing refuses an older version ([OTA.md](../OTA.md)) | Whether a phone refuses an older image that is validly signed isn't recorded. No target has a verified boot chain on record, so someone holding the phone can replace the OS |
| T7 | A signing key or the build is taken over | The OTA key stays on the build host. Actions are pinned by commit and write access is per job | Images carry no SBOM or build provenance. How to replace the OTA key is written down; what to do the day it leaks isn't |
| T8 | A switch meant for developers weakens a phone in use | `MARATHON_DISABLE_SANDBOX` and `MARATHON_ALLOW_UNSIGNED` are off, and log when used. A release image refuses a developer SSH key | Both are compiled into release builds, and so is `MARATHON_TEST_TRUSTED`, which lets unidentified callers through the D-Bus gate. Setting one takes control of the shell's environment, which no sandboxed app has |
| T9 | Someone on the network logs in while Remote connection is on | Off by default; needs the PIN; `MaxAuthTries 3` and per-source penalties | It listens on mobile data too, and its password is also the lock screen's and `sudo`'s |
| T10 | A mail account set to no encryption sends its password in the clear | Implicit TLS and STARTTLS verify certificates | Any other setting uses `builder_dangerous` with the login attached (`marathon-maild/src/smtp.rs`) |

## By device

Protection differs by phone, so a claim about "Marathon" has to name one.

| Device | Data encrypted | Landlock in its kernel config | Rolls back a bad update |
|--------|----------------|-------------------------------|-------------------------|
| HackberryPi CM5, Raspberry Pi 5 (A/B image) | yes | named in `CONFIG_LSM`; `CONFIG_SECURITY_LANDLOCK` itself comes from the Raspberry Pi defconfig, not from the tree | yes, checked on the HackberryPi |
| Zinwa Q25 | `/home` | yes | built, not yet checked on the phone |
| Jolla Phone (2026) | `/home` (`marathon-carrier-home-crypt`) | yes | built |
| Minimal Phone MP01 | `/home` (`marathon-carrier-home-crypt`) | not found in the tree | built |
| Librem 5, PinePhone | no | no | no |
| OnePlus 6 | no | yes | untested |
| QEMU (A/B image) | yes | not checked | yes |
| Rabbit R1, Surface Duo | not assessed | not assessed | not assessed |

These come from kernel configs, packages and [OTA.md](../OTA.md), not from
running phones. A device test beats the table: when one disagrees, change the
table and link the run.

## What to do next

Each is its own pull request, and needs a test that fails without the fix.

1. **T3:** where a kernel has no Landlock, show it in Settings instead of only
   in the journal. (#51 already stops an app whose seccomp filter fails.)
2. **T4:** `cargo-fuzz` targets for `marathon_apps::archive::extract`, the
   package manifest, `marathon-davd`'s events and contacts, and
   `marathon-flash`'s image reader. Run them nightly.
3. **T8:** compile `MARATHON_TEST_TRUSTED` out of release builds. The end-to-end
   tests and the QEMU image set it, so they need a test build.
4. **T10:** refuse a login over an unencrypted connection unless the owner
   accepts it for that account.
5. **T1:** a startup passphrase of its own, apart from the quick PIN.
6. **T2, T7:** an SBOM for each image, matched against advisories, so the
   packages in `packaging/packages/` are watched like the lockfiles are.
7. **T6:** a test that a phone refuses an older signed image.

## When to update this

In the same pull request as any change to the sandbox, the permission gate,
package or update signing, encryption, or remote login; and whenever a device
is added. Remove a row's gap only with a link to the test that closed it.
