# Reporting a vulnerability

Please don't open a public issue for a vulnerability.

Use [GitHub's private report form](https://github.com/mikevocalz/Marathon-Shell/security/advisories/new).
If it isn't offered, open an issue that only asks for a private contact: no
details, addresses or credentials.

This repository is a fork. If the bug is also in
[patrickjquinn/Marathon-Shell](https://github.com/patrickjquinn/Marathon-Shell),
say so in the report and tell upstream too, so both can be fixed before either
is public.

Send what you have of:

- the commit or image version, and the device or QEMU target
- what an attacker needs first (an installed app, the network, the phone in hand)
- steps or a small proof of concept
- logs with passwords, tokens and personal data removed

Test only on devices and accounts that are yours or that you may test.

There is no supported release and no promised response time yet. What Marathon
defends against, and what it doesn't, is in
[docs/security/THREAT_MODEL.md](docs/security/THREAT_MODEL.md).
