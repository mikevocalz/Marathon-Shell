# Target checks

Run these from the repository root after configuring the bridge for an authorized SSH target. Each command prints its findings and returns zero only when the requested evidence is present.

## QNX Momentics

```sh
python3 tools/mdb/mdb.py user@qnx-board momentics --ide ~/qnxmomenticside/qde
```

Use a **QNX Neutrino** board for this command. Source the installed SDP environment on the development computer first. The command checks for the host compiler under `QNX_HOST`, the Neutrino header under `QNX_TARGET`, and the IDE launcher. Omit `--ide` to search PATH and the default Linux install location. On the target it checks `uname -s` and looks for a process named `qconn` using `pidin`. Restricted process visibility can leave that check inconclusive.

The bridge does not start services or inspect process arguments. A successful check still requires testing the actual connection in Momentics and compiling against the intended board kit. The Linux R1 profile cannot serve as a QNX target.

- [QNX 8 IDE launcher](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.ide.userguide/topic/starting.html)
- [QNX 8 pidin](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/p/pidin.html)

## Recovery metadata

```sh
python3 tools/mdb/mdb.py user@marathon-device recovery
```

Use a **Marathon Linux** desktop account. The check reads the running image version and groups partition labels by disk, family and version. Pi images require a boot and root pair. The UEFI layout requires a usr and verity pair. For Q25, the command checks for the fallback loader entry. An empty slot, a partial update or a matching label on a different disk is insufficient. A single-root R1 simulator should report no alternate metadata.

A second version may be a pending upgrade. A Q25 fallback can already be active. The command cannot establish image integrity or that a prior boot succeeded. It never selects a slot, changes a boot counter, restarts the target or erases data. See [Marathon update and recovery behavior](../../../docs/OTA.md).
