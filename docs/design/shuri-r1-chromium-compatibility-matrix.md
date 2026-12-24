# Rabbit R1 Chromium/QNX compatibility gate

Status: no row has been run. Every result is **Not run**, which counts as a failure. `main` has no R1 QNX image (`devices/rabbit/r1/BRINGUP.md`), so there is nothing yet to run them on.

Each row is one check with a command and a pass condition. `content_shell` is the Chromium build under test, from the tree pinned in row B1. Background and sources are in `docs/design/shuri-r1-berry-chromium-qnx-port.md`.

The on-device commands are QNX's: `pidin`, `use`, and Screen's `egl-configs`, `gles2-gears` and `screenshot` ([Screen utilities](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.screen/topic/manual/cscreen_utilities.html)). Whether the R1 image includes them is part of row T1.

## Target

| ID | Check | How | Pass when | Result |
| --- | --- | --- | --- | --- |
| T1 | The image is identified | On the device: `uname -a`, and the image's build identifier | The report names the QNX release, the image build and the R1 hardware revision | Not run |
| T2 | The CPU and ABI are known | On the device: `pidin info`. On the host: `readelf -h` on a binary from the image | Machine and ELF class are recorded, and equal those of `content_shell` (row B3) | Not run |
| T3 | Screen and the GPU driver work | On the device: `egl-configs`, then `gles2-gears` | `egl-configs` lists at least one configuration and `gles2-gears` draws on the panel | Not run |
| T4 | The GL the port needs is present | A program that prints `eglQueryString(EGL_EXTENSIONS)` and `glGetString(GL_VERSION)` and `GL_EXTENSIONS` | The output is attached, and ES 2.0 or later is reported | Not run |

## Build

| ID | Check | How | Pass when | Result |
| --- | --- | --- | --- | --- |
| B1 | The source is pinned | A manifest file in this repository | It names the `sw7ft/chromium-for-bb10` commit by full SHA, the Chromium tag it derives from, and the SHA of each local patch | Not run |
| B2 | The build repeats | `gn gen` with the recorded `args.gn`, then `ninja content_shell`, twice from clean checkouts | Both builds finish, and the report has `args.gn`, the compiler version and the sysroot version | Not run |
| B3 | The binary matches the target | `readelf -h content_shell` | Machine and class equal row T2 | Not run |
| B4 | Nothing from BB10 is reused | `readelf -d content_shell`, and a listing of the package | Every needed library comes from the R1 image or this build; the package holds no file from a Berry `.bar` | Not run |
| B5 | Notices are kept | Chromium's `tools/licenses/licenses.py credits` | The generated credits file is in the package | Not run |

## Process and IPC

| ID | Check | How | Pass when | Result |
| --- | --- | --- | --- | --- |
| P1 | It starts | On the device: `content_shell --ozone-platform=headless --headless --dump-dom 'data:text/html,<h1>ok</h1>'` | Exit status 0 and `<h1>ok</h1>` on stdout | Not run |
| P2 | The renderer is a separate process | The same without `--single-process`; `pidin` while a page is open | `pidin` shows a browser process and at least one renderer child | Not run |
| P3 | Descriptors pass between processes | A test that sends a descriptor over `socketpair(AF_UNIX, SOCK_STREAM)` with `SCM_RIGHTS` between two processes, 10,000 times with payloads up to 64 KiB. Upstream's `deploy/qnx-socket-probe.c` is a starting point. | Every descriptor arrives with the bytes it was sent with, and no `MSG_CTRUNC` | Not run |
| P4 | Shared memory crosses the boundary | A page with a 4 MiB `<canvas>` readback (`getImageData`) in the multi-process build | The pixels read back equal the pixels drawn | Not run |
| P5 | A renderer crash is contained | Open two tabs; `slay` one renderer's pid | The browser process and the other tab keep running, and the host is told which tab ended | Not run |
| P6 | A crash loop stops | A page that crashes the renderer on load, reloaded automatically | Restarts stop after the configured limit | Not run |
| P7 | Nothing leaks | Open and close a tab 100 times; `pidin fds` and `pidin mem` for the browser process before and after | Descriptor count returns to the starting value, and no child process remains | Not run |

## Graphics and input

| ID | Check | How | Pass when | Result |
| --- | --- | --- | --- | --- |
| G1 | A frame is presented by the GPU | `content_shell --ozone-platform=qnx_screen` on a page with a known colour; `screenshot` | The screenshot shows the colour, and the log shows the GL path, not the software path | Not run |
| G2 | The frame appears inside Qt Quick | The page as an item in the Qt Quick host, with a QML rectangle drawn over part of it | Both are visible in one `screenshot`, correctly stacked | Not run |
| G3 | No CPU copy on the GPU path | A counter on every readback and upload in the frame path, over 600 frames of scrolling | The counter stays at 0. If it cannot, the copy's cost per frame is measured and recorded, and this row fails. | Not run |
| G4 | Resize and sleep leave no stale frame | Rotate, then blank and wake the display, with a page that animates | The first frame after each is the current one at the new size | Not run |
| G5 | Input reaches the page | A fixture page that logs `touchstart`, `touchmove`, `wheel`, `keydown` and `input` | Each event is logged with the coordinates or text that was entered | Not run |

## Web platform and security

| ID | Check | How | Pass when | Result |
| --- | --- | --- | --- | --- |
| W1 | HTTPS loads | A fixture server with a certificate from a CA the image trusts | The page loads | Not run |
| W2 | A bad certificate is refused | The same server with an expired, a self-signed and a wrong-host certificate | All three show the interstitial and none loads | Not run |
| W3 | No bring-up flag ships | The packaged launch command | It has none of `--no-sandbox`, `--single-process`, `--ignore-certificate-errors` | Not run |
| W4 | The renderer is confined | A renderer made to `open()` a file in the user's data directory | The call fails | Not run |
| W5 | Storage persists and private storage does not | Set a cookie and a `localStorage` key; restart. Repeat in a private profile. | The normal profile has both after the restart; the private profile's directory is gone | Not run |
| W6 | Unsafe schemes are refused | Navigate to `file:///etc/passwd` and to a `javascript:` URL from the address bar | Neither runs | Not run |

## Record for each row

- Date, and the device by hardware revision (no serial number).
- The image build from T1 and the commit from B1.
- The exact command and its output, or a link to the log.
- Whether the evidence is from the R1 or from a host. Host evidence passes no row.

## Gate

Chromium is enabled for R1 builds when every row passes on one named image. A row with no evidence fails. P3, P4, P5, G3, W2, W3 and W4 are the rows upstream's working configuration does not meet today.
