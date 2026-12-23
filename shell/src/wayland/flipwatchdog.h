#ifndef FLIPWATCHDOG_H
#define FLIPWATCHDOG_H

#include <cstdint>

class QObject;
class QQuickWindow;

// eglfs_kms waits in the swap for the last page flip with no timeout. While
// the window's is stuck, re-commit its CRTC each second: the kernel takes it
// only if the flip completed and lost its event, and the new event, keyed to
// eglfs_kms's screen, ends the wait. At 5 s stop the shell, releasing DRM
// master, and greetd starts a fresh one.
void watchFlips(QQuickWindow *window, int fd, uint32_t crtc, uint32_t activeProperty,
                QObject *parent);

#endif
