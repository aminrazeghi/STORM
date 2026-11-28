# STEP samples

STEP assemblies copied from fluidx's `data/` folder (`~/coding/fluidx`, as of commit
`59a12f6` plus its uncommitted samples), for the fluid domain's tests and later for examples.
Lengths are in millimetres, as fluidx reads them. `FluidDomainTest` reads `rect_slot.step`
(`STORM_TEST_CAD_DIR`).

| File | What fluidx gives |
|---|---|
| `rect_slot.step` | A block with a 30 × 10 mm rectangular inlet slot, a chamber, and a round outlet. Only the outlet is found as an opening, so it leaks until the slot is plugged (picked on the flat face around it: a 32 × 12 mm box). The fluid is 62,765.40 mm³, its analytic volume. |
| `globe_valve.step` | 33 bodies, 18 openings. With openings 0 and 1 (the ports) plugged and the rest left open: 2,818,811.27 mm³ in about 70 s, about 12 GB at its peak. |
| `sheet_die.step` | A one-piece polymer sheet die with 307 bores. Plug only opening 0 (the inlet, r 27.5) and pick the lower lip face next to the slit (1002 × 3.8 mm box plug): one region of 1,471,738 mm³. |
| `spiral_die.stp` | Leaks through 0.02–0.5 mm clearances; with opening 0 left open and Close Gaps 0.3 mm, one region of 744,871 mm³ (no independent reference). |
| `620-04 Body - Part 1.step`, `Shell and Tube Heat exchanger.step`, `tube-heat-exchanger-shell-and-tube-1.snapshot.2.step` | Not yet checked. |

Their origin and licences are not recorded here; check them before shipping any as an example.
