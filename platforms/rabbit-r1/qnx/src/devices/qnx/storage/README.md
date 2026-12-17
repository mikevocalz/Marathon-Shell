# R1 storage

Marathon uses a Qt Quick platform port of react-native-mmkv 4.3.2. Its createMMKV factory and listener modules are sourced from the npm release at commit 388b4d8b3d34ed6880d38b9c828ae025c730516f. From rn/, run python3 vendor.py /path/to/react-native-mmkv-4.3.2.tgz to reproduce the JS modules. The importer checks npm's SHA-512. Qt provides the factory and lifecycle signals in place of a Nitro host. This subset supports the shell's bounded string record. Use the normal Nitro binding in a full React Native app.

The C++ engine in core/ is Tencent MMKV 2.4.0 at 23d652c17e8c2023bb50f1c92e862a2304eaa2a2. The QNX port selects POSIX, checks directory entries with lstat, selects the portable AES implementation and validates modern files using the length in the metadata. Keep LICENSE.TXT and rn/LICENSE with distributed builds.

The application owns one writer. The shell record contains versioned JSON. Gallery uses a second instance with four binary records. Each record includes dimensions, source, timestamp, serial and pixels. No device secrets belong in these files. The shell keeps completed frames only, and rejects unrecognized application schemas.

The shell first looks for a private directory at `/marathon-data` owned by the shell user, without group or world access. The default fallback is `/dev/shmem`. That storage is volatile.

An ARM64 board build with `MARATHON_INTERNAL=ON` can persist records through the dedicated userdata journal while keeping live MMKV files in RAM. This path requires exclusive MSDC0 access, the slot B handoff, a supported idle controller and card, mirrored GPT entries, exact userdata geometry, both volume markers and a recoverable journal. Only the admitted volume permits raw writes. There is no on-device formatter. Keep other storage probes out of this build. A failed write disables further journal saves for the session.

The journal is unencrypted. A valid CRC detects corruption but provides no authentication. The alternate bank can retain deleted content. Do not store credentials. The record limit is 128 KiB and the gallery holds four images. The sparse image initializes the first 22 MiB. It does not erase the remaining blocks. The two OS slots share userdata. Switching slots cannot restore Rabbit files after a wipe.

Run the ScreenSession and StorageReopen CTest targets in the desktop build. Only the isolated VM recipe includes mmkv-probe and mmkv-reopen. Never package the VM launcher in a device build. The guest uses fresh volatile storage and runs write, read and deleted in separate processes before allowing the shell to start.

QNX shared memory cannot provide the advisory file locks used during an MMKV reload. The QNX port passes the configured process mode to both mappings. Single-process instances keep their thread lock and skip the redundant interprocess locks on reload. Multi-process instances retain their file locking requirements. Never use separate, simultaneous shell writers against the same directory.
