# HI846 one-shot camera

A physical capture starts with a fresh board lease. The owner provides the actual loader tree, motor GPIO lease, live thermal samples, power votes, TG0 clock, I2C2, SENINF and CAMSV mappings, IRQ route and an isolated M4U DMA allocation. Keep the motor and GPIO grant together across shots. Supply `initial_io` only for a fresh, unreferenced motor. A lost reference or interrupted turn needs independent recovery before any further movement.

The worker homes the motor once, checks temperature after settling, turns to the requested side, checks again, captures a single sensor frame and parks at 90 degrees after a clean finish. A quarantined capture keeps the board grant pinned. Its pixels never go to the client. Hardware access depends on a board service that can supply and release all these resources.

The v4 channel reserves each shutter request before changing the facing direction. It carries a copied 480 × 360 RGBA preview. The raw 1632 × 1224 DMA allocation stays with the worker. The converter expects the R1 packed 10-bit Gb/B/R/Gr layout, subtracts a provisional 64-code black level and resamples in linear light. It then applies the sRGB transfer curve. A real sensor capture is required to confirm the Bayer order, exposure, black level and color calibration. This path has no continuous viewfinder.

The Qt client allows 7.5 seconds for a cold shot. The client clears the shared frame when it finishes copying or abandons a completed capture. During worker shutdown an active reader clears its own pixels. The shared state stays stopped. The MMKV Gallery is bounded to four entries. The tests exercise file reopen within a mounted volume. They cannot establish persistence across physical reboots.

From the platform directory run `bash tests/check-camera.sh "$CHECK" "$R1_DTB"` for the native register and worker tests. Run the CTest CameraClient case for the Qt channel and MMKV Gallery. See the [QNX guest checks](../../../../network/README.md#reproduce-the-checks) for ARM64 builds.
