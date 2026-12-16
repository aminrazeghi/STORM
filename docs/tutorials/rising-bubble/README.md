# Tutorial: a bubble rising in a liquid

A circle of light liquid starts at rest near the bottom of a tank of a heavier one, and rises. As it rises it
flattens into a cap. This is test case 1 of Hysing et al.'s benchmark for two-phase solvers ("Quantitative
benchmark computations of two-dimensional bubble dynamics", Int. J. Numer. Meth. Fluids 60, 2009), and STORM's
**Rising Bubble** example. This tutorial builds it from nothing in STORM:

- imports the mesh from a blockMeshDict;
- sets up interFoam with two phases, surface tension and gravity;
- places the bubble with setFields;
- runs the case, and looks at the bubble.

It takes about fifteen minutes, three of them running.

Every step is numbered on the screenshots: an **orange** number is something to do (click, type, scroll),
a **green** one is something to look at.

## What you need

- STORM 0.2.1 or newer.
- The mesh's dictionary, `blockMeshDict`, from STORM's sources (`examples/risingBubble/case/system/blockMeshDict`).
  Save it anywhere, for example in `Downloads/risingBubble/`. It is a box 1 m wide and 2 m tall, one cell
  (12.5 mm) deep so the case is 2-D: 80 × 160 cells, h = 1/80 m.

## The case

| | Heavy liquid (`liquid`) | Light liquid (`bubble`) |
|---|---|---|
| Density ρ | 1000 kg/m³ | 100 kg/m³ |
| Viscosity μ (ν = μ/ρ) | 10 Pa·s (0.01 m²/s) | 1 Pa·s (0.01 m²/s) |

Surface tension σ is 24.5 N/m, and gravity 0.98 m/s² points down z. The bubble is a circle of radius 0.25 m
centred at (0.5, 0.5).

| Patch | Where | Condition |
|---|---|---|
| `topAndBottom` | top and bottom walls | wall, no slip |
| `sides` | left and right walls | wall, slip |
| `frontAndBack` | the two faces of the 2-D slab | empty |


## 1. Create the project

![new-project](images/01-new-project.png)

1. On the Start screen, click New Project, then type the project's name: risingBubble.
2. Leave Serial ticked: the mesh has 12,800 cells, and one process runs it in under three minutes.
3. Click Create.


## 2. Import the mesh

![import-mesh](images/02-import-mesh.png)

4. Open the Meshing tab.
5. Click Import Mesh.

![blockmeshdict-format](images/03-blockmeshdict-format.png)

6. Format: choose blockMeshDict, the first in the list. STORM copies the dictionary into the case and runs blockMesh on it.
7. Click Import blockMeshDict...

![choose-file](images/04-choose-file.png)

8. Find the blockMeshDict you saved (press Ctrl+L to type its path).
9. Click Open. blockMesh makes the mesh in a second or two.

![mesh-patches](images/05-mesh-patches.png)

10. 👁 The mesh's three patches, named in the dictionary: sides (the walls left and right), topAndBottom, and frontAndBack (the two faces of the 2-D slab).
11. Click Check Mesh.

![mesh-ok](images/06-mesh-ok.png)

12. 👁 Mesh OK: 12,800 hexahedra, 80 across and 160 up, h = 1/80 m.
13. 👁 The domain is 1 m wide (x) and 2 m tall (z), one cell of 12.5 mm deep (y).


## 3. Choose the solver

![physics](images/07-physics.png)

14. Open the Physics tab. The Solver section asks one question at a time.
15. What does the domain contain? Fluid.

![isothermal](images/08-isothermal.png)

16. Heat transfer? Isothermal.

![transient](images/09-transient.png)

17. Steady, or changing in time? Transient: the bubble rises and changes shape.

![two-phases](images/10-two-phases.png)

18. How many fluids? Two phases, free surface.

![use-interfoam](images/11-use-interfoam.png)

19. Click Use interFoam.


## 4. Set up the physics

![laminar](images/12-laminar.png)

20. Click Turbulence.
21. Model: laminar. The bubble's Reynolds number is 35.

![add-liquid](images/13-add-liquid.png)

22. Click Phases.
23. Type liquid and click Add. The first phase is the one whose fraction, alpha.liquid, interFoam solves.

![add-bubble](images/14-add-bubble.png)

24. Type bubble and click Add. Its fraction is 1 minus the liquid's.

![liquid-material](images/15-liquid-material.png)

25. The liquid's material: choose Water, then unfold Properties of Water below it.
26. Kinematic viscosity: 0.01. Leave the density at 1000 (Hysing: rho 1000 kg/m3, mu 10 Pa s). The material becomes the project's own, Water (custom).

![bubble-material](images/16-bubble-material.png)

27. The bubble's material: Water too, and unfold its properties.
28. Kinematic viscosity: 0.01.
29. Density: 100 (Hysing: rho 100 kg/m3, mu 1 Pa s). It becomes Water (custom 2).

![surface-tension](images/17-surface-tension.png)

30. Surface tension between bubble and liquid: 24.5 N/m.

![gravity](images/18-gravity.png)

31. Click Gravity.
32. Its z component: -0.98 m/s2, a tenth of Earth's, as the benchmark has it.

![reference-pressure](images/19-reference-pressure.png)

33. Click Operating. The box is closed, so no patch fixes the pressure's level.
34. Tick At a point, rather than a cell.
35. Point: 0.5 0 1.95, near the top, where the liquid stays. Leave the value there at 0.


## 5. Boundary and initial conditions

![slip-sides](images/20-slip-sides.png)

36. Open the Boundary Conditions tab. Every patch already has its role from the mesh: frontAndBack empty, the others walls.
37. Choose sides.
38. U's type: Slip, as the benchmark's side walls are. topAndBottom keeps No Slip.

![initial-values](images/21-initial-values.png)

39. Click Initial Conditions.
40. alpha.liquid: 1. The tank starts full of the liquid.
41. Under Regions Set Differently, type bubble and click Add.

![bubble-region](images/22-bubble-region.png)

42. Where: Sphere. In a mesh one cell deep, it cuts a circle.
43. Centre: 0.5 0 0.5.
44. Radius: 0.25.
45. alpha.liquid: 0, so the bubble fills it.
46. 👁 The view draws the region over the faded mesh. Its arrows move and resize it too.

![preview](images/23-preview.png)

47. Scroll down and click Preview Starting Fields: STORM writes the case and runs setFields alone.

![preview-result](images/24-preview-result.png)

48. 👁 Each phase's volume: the bubble is 2.469 L, a circle of 0.25 m over 12.5 mm is 2.454 L. Its cells' staircase adds the rest.
49. 👁 Postprocessing opens on time 0, each cell in its main phase's colour, with the interface drawn.


## 6. Run

![capillary-warning](images/25-capillary-warning.png)

50. Open the Run tab. Its Controls section shows first.
51. 👁 A warning: surface tension needs steps below about 2.6 ms on these cells, and the step could reach 8.9 ms. Too long a step, and the bubble rises 10% too slowly.

![run-controls](images/26-run-controls.png)

52. End time 3, initial time step 5e-4, write every 0.05, maximum Courant number 0.5, maximum interface Courant number 0.5, largest time step 5e-4. The warning goes.

![add-probe](images/27-add-probe.png)

53. Click Monitors.
54. Click Add Monitor...
55. Choose Point probe.

![name-probe](images/28-name-probe.png)

56. Name it aboveBubble and click Add.

![probe-settings](images/29-probe-settings.png)

57. Tick alpha.liquid as well as U.
58. Point: 0.5 0 1, half a metre above the bubble's centre, on its path.

![phase-volumes](images/30-phase-volumes.png)

59. Click Add Monitor... again and scroll down to Over the domain.
60. Choose Phase volumes. It is added at once, as phaseVolume.

![run](images/31-run.png)

61. Click Run in the ribbon.
62. 👁 The steps: each patch's type from its role, the starting fields copied from 0.orig, setFields, then interFoam.
63. Click Run.

![running](images/32-running.png)

64. 👁 The residuals of each time step, and on the right the time reached.
65. 👁 The probe above the bubble: the liquid there speeds up as the bubble comes.

![finished](images/33-finished.png)

66. 👁 Ran to the end time, 3 s, in about 140 s.
67. 👁 The liquid's volume, 0.02253 m3, the same as at the start: interFoam conserves each phase.


## 7. Look at the results

![results](images/34-results.png)

68. Open the Postprocessing tab.
69. Go to the last time, 3 s.
70. Colour by: Phases.

![interface](images/35-interface.png)

71. Click Isosurfaces.
72. Tick Show the free surface: alpha.liquid = 0.5, the interface.
73. 👁 The bubble at 3 s: risen from 0.5 m to about 1.07 m (Hysing: 1.08), and flattened into a cap.

## What you have made

- `risingBubble/case` is an ordinary OpenFOAM case. It has `system/setFieldsDict` with the sphere,
  `constant/transportProperties` with both phases and σ, `0.orig/` with the starting fields as written, and the
  saved times 0.05 to 3. To run it again outside STORM, start from `0.orig`: `cp -r 0.orig 0 && setFields && interFoam`.
- STORM's own run of this case puts the bubble's centroid at 1.067 m at 3 s (Hysing: 1.081). Its fastest rise is
  0.237 m/s near 0.9 s (Hysing: 0.2417). The liquid's volume stays the same to 1 part in 10⁸.
- To see the bubble rise, press ▶ in the time controls at the top of the view. Their last button exports the
  saved times as frames and an MP4.
- Try the step the warning in step 51 was about: set Largest time step to 0.01 and run again. The bubble rises
  about 10% too slowly, because surface tension's capillary waves need short steps on fine cells.

Screenshots: STORM 0.2.1 on Linux, OpenFOAM v2606. The file dialog in steps 8 and 9 is your system's own and
will look different.
