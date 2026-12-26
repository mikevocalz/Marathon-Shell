# Share validated MediaTek QNX startup code

Proposed for review. Hardware support remains unverified.

## Scope

Marathon owns production startup. Share device-tree bounds checking, RAM and reservation handling, serial diagnostics and test fixtures only where the silicon behaves identically.

## Implementation sequence

Separate board identity from reusable parsers. Select an explicit SoC descriptor for interrupt controller, timer, UART layout and clocks before touching registers. Keep MT6765 checks intact. Require independent MT6789 and MT8163 evidence and license records for each imported source.

## Acceptance tests

Replay the R1 fixtures. Reject truncated trees, overlapping reserved memory, unknown boards and mismatched controller versions before any register access. Require serial startup and stable timer evidence per board.
