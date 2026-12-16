# Tutorial: air around a motorbike

A motorbike and its rider at 20 m/s, in a box of air over a moving road. This is OpenFOAM's own
`incompressible/simpleFoam/motorBike` tutorial, and STORM's **Motorbike** example. This tutorial builds it from
nothing in STORM:

- imports the bike's surface from an OBJ file, and makes its 67 parts one wall patch named `motorBike`;
- meshes the air around it with snappyHexMesh: refinement at the bike, a box for its wake, and boundary layers;
- sets up simpleFoam with k-ω SST and a moving road;
- measures the drag and lift as it runs;
- looks at the flow on a plane through the bike.

It takes about half an hour, about twelve minutes of it meshing and running on 4 processes.

Every step is numbered on the screenshots: an **orange** number is something to do (click, type, scroll),
a **green** one is something to look at.

## What you need

- STORM 0.2.1 or newer.
- The bike's surface, `motorBike.obj`, from STORM's sources (`examples/motorBike/geometry/motorBike.obj`, 10 MB).
  OpenFOAM ships it zipped as `tutorials/resources/geometry/motorBike.obj.gz`. Save it anywhere, for example in
  `Downloads/motorBike/`.
- A machine with 4 cores or more is best. With fewer, choose fewer processes in step 3.

## The case

| Patch | Where | Condition |
|---|---|---|
| `inlet` | x = -5 m, ahead of the bike | 20 m/s, 2% turbulence intensity, 0.5 m mixing length |
| `outlet` | x = 15 m, behind it | p = 0 |
| `lowerWall` | the road, z = 0 | a wall moving at 20 m/s with the air |
| `upperWall`, `frontAndBack` | the top and the sides | symmetry |
| `motorBike` | the bike and rider | a wall, no slip |

The air's kinematic viscosity is 1.48e-5 m²/s.


## 1. Create the project

![new-project](images/01-new-project.png)

1. On the Start screen, click New Project, then type the project's name: motorBike.
2. Tick Parallel. The mesh has about 350,000 cells, so meshing and the solver are faster on several processes.
3. Leave 4 processes for meshing and 4 for the solver (or as many cores as you have).
4. Click Create.


## 2. Import the motorbike

![import-geometry](images/02-import-geometry.png)

5. Click Import Geometry (or press Ctrl+I).

![choose-obj](images/03-choose-obj.png)

6. Find motorBike.obj (press Ctrl+L to type its path). STORM reads OBJ as well as STL and STEP; each of the OBJ's 67 groups becomes a part.
7. Click Open.

![units](images/04-units.png)

8. The file's numbers are metres: keep m. The size below shows the bike is 2.04 m long and 1.35 m tall.
9. Click OK.

![select-all](images/05-select-all.png)

10. Click the three dots (More) on motorBike's row in the project tree.
11. Choose Select All Parts.

![create-patch](images/06-create-patch.png)

12. 👁 All 67 parts are selected, painted cyan in the view.
13. Click Create Patch...

![patch-name](images/07-patch-name.png)

14. Name the patch motorBike: the drag will be measured on it.
15. Click Create.

![patch-wall](images/08-patch-wall.png)

16. The new patch's type is patch, from its name. Click its three dots in the tree,
17. then Type,
18. and Wall: the bike is a solid surface, and walls get boundary layers.


## 3. The background mesh

![meshing](images/09-meshing.png)

19. Open the Meshing tab. The method is snappyHexMesh, and its block is already drawn around the bike.
20. Click Background Mesh.

![bounds](images/10-bounds.png)

21. Type the domain's bounds: x from -5 to 15, y from -4 to 4, z from 0 to 8 metres. The bike stands on the floor (z = 0), with 5 m of air ahead and 13 m behind for its wake.

![divisions](images/11-divisions.png)

22. Scroll down, and set the divisions to 20, 8, and 8: cells of 1 m, refined later near the bike.
23. Click Advanced.

![sides](images/12-sides.png)

24. Name the block's sides: xMin inlet, xMax outlet, yMin and yMax frontAndBack, zMin lowerWall (the road), zMax upperWall. Sides of one name are one patch.


## 4. Refinement and layers

![levels](images/13-levels.png)

25. Click Patches.
26. Set Surface min to 5 and Surface max to 6: cells of 3 cm on the bike, 1.6 cm where it curves sharply.
27. Tick Layers on every wall, so the bike's surface gets boundary layers.

![table](images/14-table.png)

28. Scroll down to the table of patches, and click lowerWall's layers icon: the road is a wall too, but it gets one layer.

![lowerwall-layer](images/15-lowerwall-layer.png)

29. Click + once: 1 layer on lowerWall.

![layer-settings](images/16-layer-settings.png)

30. Scroll down, and click Advanced under Surfaces.
31. Set Layers on a wall to 1, Expansion ratio to 1, Final thickness to 0.3, and Min thickness to 0.1 (relative to the cells next to the wall).

![location](images/17-location.png)

32. Click Location.
33. 👁 The point in the fluid is set automatically near the domain's corner, in the air. Leave it.

![features](images/18-features.png)

34. Click Features.
35. Set the feature edges' level to 6, so sharp edges are as fine as the finest surface.
36. 👁 Under Advanced, the included angle is 150°: edges sharper than that are kept.

![refine-box](images/19-refine-box.png)

37. Click Refine Box.
38. Tick Refinement box.
39. Set the box from (-1, -0.7, 0) to (8, 0.7, 2.5): around the bike and its wake.
40. Set its level to 4: cells of 6 cm in the box.
41. Click Generate Mesh.


## 5. Generate the mesh

![mesh-quality](images/20-mesh-quality.png)

42. 👁 About a minute later Mesh Quality opens: 349,611 cells. One check fails: 8 skewed faces out of a million, which the solver copes with.
43. 👁 The patches, with their faces: inlet, outlet, frontAndBack, lowerWall, upperWall, and motorBike.

![hide-sides](images/21-hide-sides.png)

44. Click the eyes of inlet, outlet, frontAndBack, and upperWall to hide them (keep lowerWall, the road),
45. then click Fit.

![focus](images/22-focus.png)

46. Right-click motorBike in the tree and choose Focus (or select it and press F): the camera comes to the bike, and its surface mesh shows.


## 6. Choose the solver

![physics](images/23-physics.png)

47. Open the Physics tab.
48. What does the domain contain? Fluid.

![isothermal](images/24-isothermal.png)

49. Isothermal: no heat transfer.

![steady](images/25-steady.png)

50. Steady state.

![use-simplefoam](images/26-use-simplefoam.png)

51. STORM suggests simpleFoam. Click Use simpleFoam.

![turbulence](images/27-turbulence.png)

52. Click Turbulence.
53. 👁 The model is k-ω SST, the default for simpleFoam. Keep it.

![air](images/28-air.png)

54. Click Transport Properties.
55. 👁 The fluid is air: ν = 1.48e-5 m²/s.


## 7. Boundary conditions

![bc](images/29-bc.png)

56. Open the Boundary Conditions tab. Each patch has a role from its name: inlet, outlet, walls. frontAndBack has none.
57. With frontAndBack chosen, open its Role.

![sides-symmetry](images/30-sides-symmetry.png)

58. Choose symmetry: the sides are far from the bike, and the air slides along them.

![top-symmetry](images/31-top-symmetry.png)

59. Click upperWall,
60. and set its Role to symmetry too.

![inlet](images/32-inlet.png)

61. Click inlet.
62. Set the speed into the domain to 20 m/s.

![inlet-turbulence](images/33-inlet-turbulence.png)

63. Click the Turbulence tab.
64. Intensity 0.02,
65. and mixing length 0.5 m: k = 0.24 m²/s² and ω about 1.8 1/s, as OpenFOAM's tutorial has them.

![road](images/34-road.png)

66. Click lowerWall. The road moves under the bike at its speed.
67. Click the Flow tab,
68. open U's type,
69. and choose Fixed Value.

![road-speed](images/35-road-speed.png)

70. Set U to (20, 0, 0) m/s.

![outlet](images/36-outlet.png)

71. 👁 Click outlet: p is 0 there, and U zero gradient. Leave them. motorBike keeps a wall's no slip.


## 8. Starting fields

![initial](images/37-initial.png)

72. Click Initial Conditions.
73. Set U to (20, 0, 0),
74. k to 0.24, and ω to 1.78.
75. Tick Start from potential flow: potentialFoam gives the run a starting flow around the bike.


## 9. Monitor the forces

![iterations](images/38-iterations.png)

76. Open the Run tab. Controls shows.
77. Set Iterations to 500. Write every 100 stays.

![add-monitor](images/39-add-monitor.png)

78. Click Monitors.
79. Click Add Monitor...

![force-coeffs](images/40-force-coeffs.png)

80. Scroll down the list,
81. and choose Lift, drag, and moment coefficients.

![monitor-name](images/41-monitor-name.png)

82. Name it bikeForces,
83. and click Add.

![monitor-patch](images/42-monitor-patch.png)

84. Tick motorBike: the forces on its patch are measured.

![monitor-values](images/43-monitor-values.png)

85. Free-stream speed 20 m/s,
86. reference area 0.75 m² (the bike and rider seen from the front),
87. reference length 1.42 m (its wheelbase),
88. moment centre (0.72, 0, 0).
89. 👁 Drag along x, lift along z, pitch about y: keep them. The density stays 1, as simpleFoam's pressure is per unit density.


## 10. Run

![run](images/44-run.png)

90. Click Run.
91. Click Run. STORM sets the patch types, runs potentialFoam, splits the case on 4 processes, then simpleFoam.

![running](images/45-running.png)

92. 👁 The residuals fall, then level off: the flow around a bike is never quite steady.
93. 👁 bikeForces' graph: the drag coefficient Cd (blue) and lift Cl (red) settle after a hundred iterations.


## 11. A second-order scheme

![numerics](images/46-numerics.png)

94. When the run ends, open the Numerics tab. Convection is upwind: first order, robust, and too diffusive for a drag.

![divU](images/47-divU.png)

95. Open div(φ,U), U's convection,
96. and choose Linear upwind (second order).

![divU-set](images/48-divU-set.png)

97. 👁 The arrow beside the choice marks an override of STORM's default; clicking it puts the default back.

![run-again](images/49-run-again.png)

98. 👁 With upwind, Cd came out at 0.48.
99. Open the Run tab, click Run again, and then Delete and Run.

![result](images/50-result.png)

100. 👁 About 8 minutes later: Cd 0.393 and Cl 0.071. OpenFOAM's own tutorial, with its schemes and mesh, gives 0.418 and 0.069.


## 12. Look at the flow

![contour](images/51-contour.png)

101. Open the Postprocessing tab, and click Contour.
102. Tick Show the contour plane,
103. click Y for a plane at y = 0 through the bike,
104. and colour it by U.

![side-view](images/52-side-view.png)

105. Click Fields,
106. untick Show the patches,
107. and click the green ring of the gizmo to look from -y.

![focus-bike](images/53-focus-bike.png)

108. Right-click motorBike in the tree and choose Focus.

![legend](images/54-legend.png)

109. Zoom out a little, then in Colours & Legend
110. set the legend Horizontal
111. at the Bottom.

![velocity](images/55-velocity.png)

112. 👁 The air slows to rest at the front of the bike and the rider's helmet, speeds up over them, and leaves a slow wake behind and below.

## What you have made

- `motorBike/case` is an ordinary OpenFOAM case: `constant/triSurface/motorBike.stl`, `system/blockMeshDict`,
  `snappyHexMeshDict`, `fvSchemes` with linear upwind for U, and the saved times 100 to 500. `postProcessing/bikeForces/0/`
  holds the coefficients at every iteration.
- With linear upwind for U, STORM's run gives Cd 0.393 and Cl 0.071. OpenFOAM's tutorial, run with its own
  dictionaries on v2412, gives 0.418 and 0.069. Its mesh has 353,724 cells to this one's 349,611, and it uses
  cell-limited gradients and other solver settings. With first-order upwind the drag came out at 0.48: a
  diffusive scheme thickens the wake. Falling residuals and a settled Cd do not by themselves show the answer is
  right. A finer mesh would show how much the drag still depends on the cells.
- Show the patches again (Fields, Show the patches) and colour them by p, to see the pressure on the bike.
  Streamlines start from a line you place in the view.
- STORM's **Motorbike** example on the Start screen is this same case, set up with the tutorial's numerics.

Screenshots: STORM 0.2.1 on Linux, OpenFOAM v2606. The file dialog in steps 6 and 7 is your system's own and
will look different.
