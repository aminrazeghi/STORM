# Tutorial: cooling a CPU in an electronics enclosure

Two fans blow air through a 300 × 200 × 100 mm box, over a main board, four daughter cards and their components,
and over a CPU under a finned aluminium heat sink. The CPU gives off 100 W, released evenly in its volume. This is conjugate heat transfer: the air,
the heat sink, and the CPU are three regions of one mesh, solved together, so heat flows from the CPU into the
heat sink and from there into the air. It is STORM's **Heat Sink in an Enclosure** example, built here from the CAD
file:

- imports the assembly from a STEP file and extracts the air inside it, plugging the two fans and, with one click,
  the nine slots in the back wall;
- takes the CPU and the heat sink from the assembly as solid parts;
- names the air's patches `inlet` and `outlet` instead of the `port_0` to `port_10` the extraction gives;
- meshes the three regions with snappyHexMesh and looks inside the mesh with a slice;
- sets up chtMultiRegionSimpleFoam with k-ω SST, a silicon CPU with a volumetric heat source, and an aluminium heat
  sink;
- monitors the CPU's hottest point and the air leaving, and looks at the temperature on a plane through the fins.

It takes about three quarters of an hour; meshing takes a few minutes and the run about ten on 8 processes.

Every step is numbered on the screenshots: an **orange** number is something to do (click, type, scroll),
a **green** one is something to look at.

## What you need

- STORM newer than 0.2.1 (0.2.1 has no heat sources), built with fluidx (the release packages are).
- The assembly, `heatsink_enclosure.step`, from STORM's sources (`data/cad/heatsink_enclosure.step`). Save it
  anywhere, for example in `Downloads/`.
- 8 cores or more is best; the mesh has 1.9 million cells. With fewer, choose fewer processes in step 1.

## The case

| Region | Material | Patch | Condition |
|---|---|---|---|
| `air` | air, a perfect gas | `inlet` (the two fans) | 3 m/s into the box, 25 °C |
| | | `outlet` (the nine slots) | 1 bar |
| | | `walls` (the box, the boards, the components) | no slip, insulated |
| `HeatSink` | aluminium (200 W/m/K) | | coupled to the air and the CPU |
| `CPU` | silicon (148 W/m/K) | | 100 W released in its volume |
| | | `CPU` (its face on the board) | insulated |
| | | | coupled to the air and the heat sink |

Gravity points down (−z). The case is steady: 300 iterations of SIMPLE.


## 1. Create the project

![new-project](images/01-new-project.png)

1. On the Start screen, click New Project, then type the project's name: heatSinkEnclosure.
2. Tick Parallel. The mesh will have about 1.9 million cells.
3. Set the solver's processes to 8 (or as many cores as you have), and the meshing's too.
4. Click Create.


## 2. Import the assembly

![choose-step](images/02-choose-step.png)

5. After Import Geometry (Ctrl+I), find heatsink_enclosure.step. STORM keeps a STEP file as CAD: its bodies, names, and faces stay exact.
6. Click Open.


## 3. Extract the air

![fluid-domain](images/03-fluid-domain.png)

7. The enclosure, its boards, fans, and heat sink are 70 bodies. The air is the space between them: click Fluid Domain.

![openings-found](images/04-openings-found.png)

8. 👁 STORM looked for openings that lead out of the assembly, and found the two fan bores (orange plugs in the view).
9. 👁 Each plugged opening becomes a patch of the air. The nine slots in the back wall are not round bores, so they were not found.

![pick-face](images/05-pick-face.png)

10. 👁 Both fan openings are ticked: they will be plugged.
11. Click Pick Face (All Openings): one click on a wall plugs every opening cut in it.

![view-x](images/06-view-x.png)

12. 👁 The button now says Picking. Turn the view so the back wall faces you:
13. click the gizmo's X, then click anywhere on the slotted wall.

![slot-plugs](images/07-slot-plugs.png)

14. 👁 Plugs 2 to 10, one 52 x 8 mm box in each slot.
15. 👁 They are drawn in the view.

![name-air](images/08-name-air.png)

16. Name the fluid air: it becomes the region's name.
17. Click Extract Fluid.

![extracted](images/09-extracted.png)

18. 👁 The air is sealed: 4,763,109.3 mm³, touching all eleven plugs.
19. 👁 Its STL will have a patch per plugged opening, port_0 to port_10, and walls for the rest. Step 6 renames them.
20. Click Add air to Project.

![added](images/10-added.png)

21. 👁 air is in the project tree as a fluid.


## 4. The CPU and the heat sink

![bodies-as-part](images/11-bodies-as-part.png)

22. Choose the enclosure's row. It is suppressed now: the air stands in for it in the mesh.
23. 👁 Suppressed is ticked.
24. The CPU and the heat sink conduct heat, so they are meshed too. Click Bodies as a Part...

![cpu-heatsink](images/12-cpu-heatsink.png)

25. Type in the filter to find CPU and HeatSink, and tick both.
26. 👁 Ticked bodies are painted in the view.
27. Choose A part each,
28. and the region Solid.
29. Click Add 2 Bodies as Parts.

![parts-added](images/13-parts-added.png)

30. 👁 CPU and HeatSink are parts of their own, each a solid region.

![air-region](images/14-air-region.png)

31. Choose air in the tree,
32. and set its region to Fluid.


## 5. Turn the CAD into STL

![convert](images/15-convert.png)

33. Open the Meshing tab. snappyHexMesh reads STL, so STORM offers to convert the three CAD items.
34. 👁 Medium is fine here.
35. Click Convert Now.

![converted](images/16-converted.png)

36. 👁 Each item now has its STL: as STL.
37. 👁 Readiness is green for the geometry and the background block. The block is fitted around everything.


## 6. Name the inlet and the outlet

![select-fans](images/17-select-fans.png)

38. Back in the Geometry tab, unfold air and its STL. Click port_0, then Ctrl+click port_1: the two fans.
39. Ctrl+click adds a patch to the selection.
40. Click Create Patch...

![name-inlet](images/18-name-inlet.png)

41. Name it inlet. Its type follows from the name.
42. Click Create.

![select-slots](images/19-select-slots.png)

43. Click port_2, and Ctrl+click port_3 to port_10: the nine slots. Then Create Patch, and name it outlet.
44. 👁 The slots are selected in the view.

![patches](images/20-patches.png)

45. 👁 air has three patches: walls, inlet (red), and outlet (green).


## 7. Mesh the three regions

![background](images/21-background.png)

46. In the Meshing tab, click Background Mesh.
47. Set the divisions to 90, 58, and 28: cells of about 4 mm.

![levels](images/22-levels.png)

48. Click Patches.
49. 👁 The default levels refine twice at the surfaces: 1 mm cells there. Leave layers off.

![regions](images/23-regions.png)

50. Click Location.
51. 👁 Each region has its point inside it, found from its geometry: CPU, HeatSink, and air.
52. 👁 The default region's point is inside air, so it is not meshed.

![generate](images/24-generate.png)

53. Click Generate Mesh. It takes a few minutes; the Console follows each step.

![meshed](images/25-meshed.png)

54. 👁 Meshed and split into regions: air 1,760,975 cells, HeatSink 97,200, CPU 3,072.
55. 👁 1,861,247 in all, none in no region.

![slice](images/26-slice.png)

56. Scroll Mesh Quality down and tick Show a slice through the cells.
57. Choose Across Z,
58. and drag the slider to about z = 0.03 m.
59. 👁 The cells are finer at every surface: fins, board, components.


## 8. Choose the solver

![coupled](images/27-coupled.png)

60. Open the Physics tab. Answer the questions: Fluid, Heat transfer, Low speed, Steady state.
61. Then choose Coupled regions: fluid and solid exchanging heat.

![use-solver](images/28-use-solver.png)

62. Click Use chtMultiRegionSimpleFoam.

![turbulence](images/29-turbulence.png)

63. Each region has its own settings: choose air.
64. Turbulence: keep k-omega SST.


## 9. Materials

![silicon](images/30-silicon.png)

65. Click Transport Properties, choose CPU, then From Database.
66. Choose Silicon.

![cpu-values](images/31-cpu-values.png)

67. 👁 Silicon: 2330 kg/m³, 712 J/kg/K, 148 W/m/K.

![heatsink](images/32-heatsink.png)

68. Choose HeatSink: it starts as aluminium, which suits a heat sink.
69. 👁 2700 kg/m³, 900 J/kg/K, 200 W/m/K.

![air](images/33-air.png)

70. 👁 air: a perfect gas of Air's values. Leave it.


## 10. The CPU's heat

![add-heat-source](images/34-add-heat-source.png)

71. Click Heat Sources and choose CPU.
72. Click Add Heat Source.

![heat-source](images/35-heat-source.png)

73. Set the power to 100 W.
74. 👁 The whole region: the 100 W are spread evenly over the CPU's volume.


## 11. Boundary conditions

![cpu-wall](images/36-cpu-wall.png)

75. Open Boundary Conditions, and choose CPU and its patch CPU, the face on the board.
76. 👁 Zero Gradient: no heat passes into the board. Leave it. The other two patches are interfaces, coupled by STORM.

![inlet](images/37-inlet.png)

77. Choose air,
78. then inlet, and Preset... by its name below. Its preset is Velocity Inlet:
79. type 3 m/s,
80. and click Apply preset.

![inlet-t](images/38-inlet-t.png)

81. In the Energy tab,
82. set T to 298.15 K (25 °C).

![outlet](images/39-outlet.png)

83. Choose outlet. Pressure Outlet is its preset:
84. set the static pressure to 100000 Pa (1 bar),
85. and click Apply preset.


## 12. Starting temperature and iterations

![initial](images/40-initial.png)

86. Click Initial Conditions, and set T to 298.15 K in each region.
87. The starting T.

![controls](images/41-controls.png)

88. Open the Run tab.
89. In Controls, set the iterations to 300.


## 13. Monitor the temperatures

![add-monitor](images/42-add-monitor.png)

90. Click Monitors. Each monitor belongs to a region: choose CPU.
91. Click Add Monitor...
92. and choose Patch field value. Name it cpuMaxT.

![cpu-max-t](images/43-cpu-max-t.png)

93. Patch CPU, field T, value Maximum: the CPU's hottest point.

![outlet-t](images/44-outlet-t.png)

94. Choose air and add another, outletT: patch outlet, field T, area average.


## 14. Run

![run](images/45-run.png)

95. Click Run,
96. then the Run button. STORM writes the case and runs it on 8 processes.

![done](images/46-done.png)

97. 👁 After 300 iterations the CPU is at 370.2 K at its hottest, and still warming.
98. 👁 The air leaves 2.7 K warmer than it came in.


## 15. Look at the temperature

![contour](images/47-contour.png)

99. Open Postprocessing and click Contour.
100. Tick Show the contour plane,
101. colour it by T,
102. and put its point at 0.19 0.08 0.03, normal along z: through the fins.

![top](images/48-top.png)

103. In Fields, untick Show the patches.
104. Click the gizmo's Z to look from above.

![legend](images/49-legend.png)

105. Click Colours & Legend.
106. Put the legend horizontal,
107. at the bottom.

![result](images/50-result.png)

108. 👁 The plane cuts the heat sink's fins, the hottest part at this height (the CPU is below them, at z = 12 to 15 mm). The fans' air flows between the fins and carries their heat on towards the slots.

## What you have made

- `heatSinkEnclosure/case` is an ordinary OpenFOAM case of three regions: `constant/air`, `constant/HeatSink`, and
  `constant/CPU`, each with its own mesh and properties, and `system/<region>/` with each region's numerics.
  `constant/CPU/fvOptions` is the heat source: 100 W over the whole region (`volumeMode absolute`).
  `postProcessing/CPU/cpuMaxT/0/` and `postProcessing/air/outletT/0/` hold the monitors at every iteration.
- After 300 iterations the CPU is at 370.2 K (97 °C) at its hottest, and still warming. The air leaves 2.7 K
  warmer than it came in. At steady state 100 W would warm it by about 7.8 K, so the run is not converged yet:
  Continue runs it on from iteration 300. Falling residuals do not by themselves show the answer is right, and
  the CPU's temperature also depends on the mesh: a finer mesh at the CPU and the fins would show how much.
- For a real design, the next steps are to take other components from the assembly as solid parts with heat
  sources of their own, and to let the enclosure's walls lose heat to the room (the Convection preset, with h and
  the room's temperature).
- STORM's **Heat Sink in an Enclosure** example on the Start screen is this same case.

Screenshots: STORM 0.2.1 (from step 60 on, the version after it) on Linux, OpenFOAM v2606. The file dialog in step 5 is your system's own and will look
different.
