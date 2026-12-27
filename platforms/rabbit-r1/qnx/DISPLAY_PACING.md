# Measuring R1 frame pacing

On an instrumented R1 run, set `MARATHON_R1_FRAME_STATS=1` for the
`marathon-screen` process in board mode. Each `R1_FRAME_STATS` line summarizes
120 candidate frames: successfully published, skipped before Qt capture,
lost to a late reader, invalid, capture-and-publication p95/max, and samples
over the 16.67 ms budget. The percentiles include attempted grabs and
exclude busy-before-grab skips. This measures software work, not panel
scanout, panel refresh rate, or input-to-photon delay.

Compare repeated scroll and animation runs on the same image and workload
before trying higher panel refresh. Use external capture for input-to-photon
timing and verify no stale frame, tearing, or missed input. The changes do
not modify the current timer interval, panel mode, or DSI clocks.
[Haretic's R1 panel modes](https://github.com/haretic/android-kernel-mt6765-rabbitr1/blob/e42080cd962bd07dab4475663e35740c281505d6/drivers/gpu/drm/panel/panel-rabbit-r1.c#L318-L377)
are a reference for later board qualification, not applied here.
