# STEP samples

STEP assemblies copied from fluidx's `data/` folder (`~/coding/fluidx`, as of commit
`59a12f6` plus its uncommitted samples), for the fluid domain's tests and later for examples.
Lengths are in millimetres, as fluidx reads them. `FluidDomainTest` reads `rect_slot.step`
(`STORM_TEST_CAD_DIR`).

| File | What fluidx gives |
|---|---|
| `rect_slot.step` | A block with a 30 × 10 mm rectangular inlet slot, a chamber, and a round outlet. Only the outlet is found as an opening, so it leaks until the slot is plugged (picked on the flat face around it: a 32 × 12 mm box). The fluid is 62,765.40 mm³, its analytic volume. |
| `globe_valve.step` | 33 bodies, 18 openings. With openings 0 and 1 (the ports) plugged and the rest left open: 2,818,811.27 mm³ in about 70 s, about 12 GB at its peak. |
| `Shell and Tube Heat exchanger.step` | No bore openings are found: the four nozzle faces are plugged by hand, and two plugs close a bolt hole cut through the bottom shell nozzle. Keeping the tube side and the shell side apart from one extraction gives 6,902,645 and 6,688,937 mm³. The Shell and Tube example (`examples/shellAndTube`), built by `ShellAndTubeTest`. |
| `simpleHeatSink.step` | A 200 × 80 × 30 mm air channel over a finned copper heat sink: plugs over the channel's two ends, `port_0` and `port_1`. The Simple Heat Sink example (`examples/simpleHeatSink`). |
| `heatsink_enclosure.step` | 42 parts: a 300 × 200 × 100 mm box with two fans and nine slots, a main board, four daughter cards and their components, a CPU, and a finned heat sink. The fans are found as bores; the slots are plugged by hand, and the components left out as obstacles. The Heat Sink in an Enclosure example (`examples/heatSinkEnclosure`). |
| `620-04 Body - Part 1.step`, `tube-heat-exchanger-shell-and-tube-1.snapshot.2.step` | Not yet checked. |

Their origin and licences are not recorded here; check them before shipping any as an example.
