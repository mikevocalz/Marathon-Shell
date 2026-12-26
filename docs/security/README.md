# Security

| To | Read |
|----|------|
| report a vulnerability | [SECURITY.md](../../SECURITY.md) |
| see how apps are confined | [SECURITY_MODEL.md](../SECURITY_MODEL.md) |
| see what can go wrong and what to fix first | [THREAT_MODEL.md](THREAT_MODEL.md) |
| look up package signing, updates or encryption | [CODE_SIGNING_GUIDE.md](../CODE_SIGNING_GUIDE.md), [OTA.md](../OTA.md), [ENCRYPTION.md](../ENCRYPTION.md) |

## Release rule

- A critical finding stops a release.
- A high finding stops it too, unless an exception names an owner, the reason,
  what limits the damage meanwhile, and the day it ends.
- Anything lower gets an owner and a date.
- An exception never turns a failed check into a passed one. A release's notes
  list the open ones.

## Checks

[`security.yml`](../../.github/workflows/security.yml) runs on every pull
request, on `main` and each Monday.

| Job | Fails when | Doesn't cover |
|-----|------------|---------------|
| Secrets (gitleaks) | a commit in the branch's history holds a key or token | secrets gitleaks has no pattern for |
| Dependencies (OSV) | a lockfile holds a version with a published advisory | the aports in `packaging/packages/`, the kernels, Alpine's own packages |
| Workflows (zizmor) | an action isn't pinned by commit, an input reaches a script as text, or a token can write where it needn't | what the scripts themselves do |
| CodeQL | never: findings go to the Security tab, and someone has to read them | QML, and code a build would generate |

The compiler, `clippy` and the tests are in `ci.yml`. No check here runs the
sandbox, boots an image or fuzzes a parser.

The same checks by hand, with the versions `security.yml` pins:

```bash
gitleaks git . --config .gitleaks.toml --log-opts=HEAD --redact
osv-scanner scan source --config=osv-scanner.toml --recursive .
zizmor --offline --min-severity medium .github
```

**When OSV fails.** Update the lockfile (`cargo update -p <crate>`) and run that
crate's tests. If no fixed version exists, add the advisory to
[`osv-scanner.toml`](../../osv-scanner.toml) with how the code uses the crate
and an `ignoreUntil` date. A new advisory can fail a pull request that didn't
cause it; fix it in a pull request of its own.

## Team

[@mikevocalz](https://github.com/mikevocalz) owns this fork, decides
exceptions and holds every role below until someone else takes one. A change
still needs a reviewer who didn't write it, and nobody is named for that yet:
the last column says what kind of person to ask.

| Role | Held by | Owns | Threats | Reviewed by |
|------|---------|------|---------|-------------|
| Sandbox engineer | @mikevocalz | `crates/marathon-shell-native/src/{sandbox,bus_proxy,gate}.rs`, `crates/marathon-app-native/src/confine.rs` | T3, T5, T8 | Compositor engineer |
| Compositor engineer | @mikevocalz | `shell/src/wayland/`, above all `securitycontextv1.cpp` | T3, T5 | Sandbox engineer |
| Input and protocol engineer | @mikevocalz | `marathon-apps`, `marathon-davd`, `marathon-maild`, `marathon-telephonyd`, `marathon-flash` | T4, T10 | Sandbox engineer |
| Boot, update and storage engineer | @mikevocalz | `packaging/ota/`, `scripts/ota/`, `packaging/packages/marathon-carrier/`, `device-*` | T1, T6 | Release engineer |
| Browser engineer | @mikevocalz | `apps/pacific/`, `packaging/packages/wpewebkit/` | T2 | Sandbox engineer |
| Release and supply-chain engineer | @mikevocalz | `.github/`, lockfiles, signing keys | T7 | Boot, update and storage engineer |
| Security UX designer | @mikevocalz | permission prompts, package install, PIN and lock screen, Remote connection | T1, T5, T9 | Someone who will use the phone, then the Sandbox engineer |

### Reference roster

The people and studios whose work sets the bar for each area. **None of them
works on Marathon, has reviewed it or endorses it.** Read the linked work before
changing the area it covers.

**Engineers**

| Who | Known for | Use it for |
|-----|-----------|------------|
| Alexander Larsson | [bubblewrap](https://github.com/containers/bubblewrap) and Flatpak | what `sandbox.rs` may bind |
| Mickaël Salaün | [Landlock](https://docs.kernel.org/userspace-api/landlock.html) | `confine.rs`, and kernels without it |
| Simon Ser | [security-context-v1](https://gitlab.freedesktop.org/wayland/wayland-protocols/-/merge_requests/68) | which Wayland globals a sandboxed app sees |
| René Mayrhofer and co-authors | [The Android Platform Security Model](https://arxiv.org/abs/1904.05572) | who has to consent to what, and what to assume of a thief |
| Frank Denis | [minisign](https://jedisct1.github.io/minisign/) | `.marathon` package signatures |
| Lennart Poettering | [Automatic Boot Assessment](https://systemd.io/AUTOMATIC_BOOT_ASSESSMENT/) | update trials and falling back |
| William Woodruff | [zizmor](https://docs.zizmor.sh/) | anything in `.github/` |
| Adam Shostack | [the Four Question Framework](https://shostack.org/files/papers/The_Four_Question_Framework.pdf) | changing the threat model |

**Designers and usable-security researchers**

| Who | Known for | Use it for |
|-----|-----------|------------|
| Adrienne Porter Felt | [How to Ask for Permission](https://escholarship.org/uc/item/0zm6t1dg) and [a study of Android's permission screens](https://www2.eecs.berkeley.edu/Pubs/TechRpts/2012/EECS-2012-26.html) | when to ask at all. 17% of the people studied looked at permissions while installing |
| Lorrie Faith Cranor | [CyLab Usable Privacy and Security Laboratory](https://cups.cs.cmu.edu/) | how privacy choices are worded and grouped |
| Ame Elliott | [Design for security](https://superbloom.design/learning/resources/design-for-security), with Simply Secure | explaining a risk to someone who isn't technical |

**Design agencies**

| Who | Use it for |
|-----|------------|
| [Superbloom](https://superbloom.design/work), formerly Simply Secure | security and privacy UX research |
| [Okthanks](https://okthanks.com/) | testing tools with people for whom a mistake is costly |

**Development and audit agencies**

| Who | Use it for |
|-----|------------|
| [Trail of Bits](https://www.trailofbits.com/services/application-security/) | code review and fuzzing. Some of its open-source audits are paid for through [OSTIF](https://ostif.org/) |
| [Cure53](https://cure53.de/) | penetration tests of apps and services |
| [Igalia](https://www.igalia.com/) | WPE WebKit; its engineers publish the [security advisories](https://wpewebkit.org/security/) |

## Skills

Instructions a coding agent can load. Read the `SKILL.md` at the pinned commit
before using one, because a skill is third-party text that steers an agent. In
the pull request, say which you used and what it changed.

| When you | Skill | It must leave behind |
|----------|-------|----------------------|
| review any change to an area above | [`differential-review`](https://github.com/trailofbits/skills/blob/c8b882174a4a67ef0ff56ea9eb1f02fd62e764e5/plugins/differential-review/skills/differential-review/SKILL.md) | callers affected, tests missing, one attack tried |
| change Rust | [`rust-review`](https://github.com/trailofbits/skills/blob/c8b882174a4a67ef0ff56ea9eb1f02fd62e764e5/plugins/rust-review/skills/rust-review/SKILL.md) | findings with file and line |
| change C++ | [`c-review`](https://github.com/trailofbits/skills/blob/c8b882174a4a67ef0ff56ea9eb1f02fd62e764e5/plugins/c-review/skills/c-review/SKILL.md) | findings with file and line |
| add an environment switch, a default or a fallback | [`insecure-defaults`](https://github.com/trailofbits/skills/tree/c8b882174a4a67ef0ff56ea9eb1f02fd62e764e5/plugins/insecure-defaults) | what happens when it's unset, wrong or fails |
| fuzz a Rust parser | [`cargo-fuzz`](https://github.com/trailofbits/skills/blob/c8b882174a4a67ef0ff56ea9eb1f02fd62e764e5/plugins/testing-handbook-skills/skills/cargo-fuzz/SKILL.md) | a target, a corpus and a regression test for each crash |
| triage CodeQL results | [`codeql`](https://github.com/trailofbits/skills/blob/c8b882174a4a67ef0ff56ea9eb1f02fd62e764e5/plugins/static-analysis/skills/codeql/SKILL.md) | true or false, with the path that shows it |
| write any of these docs | [`no-ai-slop`](https://github.com/petergyang/no-ai-slop/blob/000650b156983f5159695b441477f4e63b25dc85/skills/no-ai-slop/SKILL.md) | text a stranger can follow |

`supply-chain-risk-auditor` from the same collection isn't listed: it reads npm,
PyPI and Go, and the lockfiles here are Cargo's.

### Screens that ask for trust

A permission prompt, an unsigned-package warning or the Remote connection switch
is part of the defence. Design it before building it, in this order. These run
as Claude plugins (design and engineering), not from a repository you can pin.

| Step | Skill | Output |
|------|-------|--------|
| 1 | `user-research` | what five people think the screen will do |
| 2 | Mobbin | how shipped phones handle that same screen, with links |
| 3 | `design-system` | the MarathonUI components and tokens it uses |
| 4 | `frontend-design` | the screen at each size it ships on |
| 5 | `ux-copy` | the exact words, including what happens on "no" |
| 6 | `accessibility-review` | contrast, touch size, focus and screen-reader order |
| 7 | `design-critique` | what a person would tap by mistake |
| 8 | `design-handoff` | states, errors and timings for the engineer |
| 9 | `code-review` | proof that refusing leaves nothing granted |

## Resources

- App sandboxing: [Flatpak sandbox permissions](https://docs.flatpak.org/en/latest/sandbox-permissions.html), [Landlock](https://docs.kernel.org/userspace-api/landlock.html), [security-context-v1](https://gitlab.freedesktop.org/wayland/wayland-protocols/-/merge_requests/68)
- Advisories to follow: [RustSec](https://rustsec.org/), [WPE WebKit](https://wpewebkit.org/security/), [Alpine](https://security.alpinelinux.org/), [OSV](https://osv.dev/)
- Scanner settings: [OSV-Scanner](https://google.github.io/osv-scanner/configuration/), [zizmor's audits](https://docs.zizmor.sh/audits/), [CodeQL for compiled languages](https://docs.github.com/en/code-security/concepts/code-scanning/codeql/codeql-for-compiled-languages)
- Why actions are pinned by commit: [GHSA-69fq-xp46-6x23](https://github.com/aquasecurity/trivy/security/advisories/GHSA-69fq-xp46-6x23), where 76 of 77 `trivy-action` tags were moved to malware
- C and C++ flags: [OpenSSF hardening guide](https://best.openssf.org/Compiler-Hardening-Guides/Compiler-Options-Hardening-Guide-for-C-and-C++)
- Fuzzing Rust: [Rust Fuzz Book](https://rust-fuzz.github.io/book/)
