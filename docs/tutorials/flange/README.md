# Tutorial: heat conduction in a flange

A steel flange is bolted to a cold mounting at 0 °C while hot fluid at 300 °C starts to run through its bore.
How warm does it get in 3 seconds? This tutorial builds the case from nothing in STORM: it imports the mesh,
gives its patches names that say what they are, sets up laplacianFoam, runs it, and looks at the result.
It is STORM's **Flange** example, made by hand, and takes about ten minutes.

Every step is numbered on the screenshots: an **orange** number is something to do (click, type, drag, scroll),
a **green** one is something to look at.

## What you need

- STORM 0.2.1 or newer.
- The mesh, `flange.ans` (610 kB), from OpenFOAM's tutorials (`tutorials/resources/geometry/flange.ans`) or
  from STORM's sources (`examples/flange/case/flange.ans`). Save it anywhere, for example in Downloads.

## The patches

The mesh comes with four patches called `patch1` to `patch4`. Section 3 renames them:

| In the file | Renamed to | What it is | Temperature |
|---|---|---|---|
| `patch1` | `outerSurface` | the outer skin of the flange | insulated (zero gradient) |
| `patch2` | `mountingFace` | the flat face with the bolt holes | fixed, 273 K |
| `patch3` | `boltSeats` | the two rings at the ends of the bolt bosses | insulated (zero gradient) |
| `patch4` | `bore` | the stepped bore the hot fluid runs through | fixed, 573 K |


## 1. Create the project

![start](images/01-start.png)

1. On the Start screen, click New Project.

![new-project](images/02-new-project.png)

2. Type the project's name: flange.
3. Leave Serial ticked: this case is small (5,712 cells).
4. Click Create.


## 2. Import the mesh

![meshing-tab](images/03-meshing-tab.png)

5. Open the Meshing tab.

![import-mesh](images/04-import-mesh.png)

6. Click Import Mesh in the ribbon.

![format](images/05-format.png)

7. Open the Format list.

![ansys](images/06-ansys.png)

8. Choose ANSYS: flange.ans is an ANSYS mesh written as text.

![scale](images/07-scale.png)

9. Set Scale to 0.001: the file is in millimetres, and OpenFOAM works in metres. Clear the 1 first, so the field reads 0.001 and not 10.001.
10. Click Import ANSYS Mesh…

![file-folder](images/08-file-folder.png)

11. In the file dialog, go to the folder where you saved flange.ans (here Downloads) by double-clicking it.

![file-open](images/09-file-open.png)

12. Select flange.ans.
13. Click Open. STORM runs ansysToFoam and shows the mesh.


## 3. Give the patches proper names

![imported](images/10-imported.png)

14. 👁 The mesh: 5,712 cells. The converter named its four boundary patches patch1 to patch4, which say nothing about where they are.
15. 👁 The patches, in the project tree under Mesh, with their face counts. Next, find out which surface each one is.

![hide-patch1](images/11-hide-patch1.png)

16. Click patch1's eye to hide it. patch1 was the whole outer skin of the flange: what is left are the other three patches.

![patch2](images/12-patch2.png)

17. Hide patch3,
18. and patch4. patch2 alone is the flat face with the bolt holes: the face the flange is mounted by.

![patch3](images/13-patch3.png)

19. Hide patch2,
20. and show patch3: two rings, the seats of the bolt bosses.

![patch4](images/14-patch4.png)

21. Hide patch3,
22. and show patch4: the stepped bore, where the hot fluid runs.

![show-all](images/15-show-all.png)

23. Show patch1,
24. patch2,
25. and patch3 again, so the whole flange shows.

![rename-patch1](images/16-rename-patch1.png)

26. Double-click patch1's name: it becomes editable, and the patch is painted cyan in the view.
27. 👁 The outer skin of the flange.

![rename-patch1-typed](images/17-rename-patch1-typed.png)

28. Type outerSurface and press Enter. STORM renames the patch in the mesh's boundary file.

![rename-patch2](images/18-rename-patch2.png)

29. Double-click patch2, type mountingFace, and press Enter.

![rename-patch3](images/19-rename-patch3.png)

30. Double-click patch3, type boltSeats, and press Enter.

![rename-patch4](images/20-rename-patch4.png)

31. Double-click patch4, type bore, and press Enter.


## 4. Check the mesh

![check-mesh](images/21-check-mesh.png)

32. 👁 The four patches now have names that say what they are: outerSurface, mountingFace, boltSeats, bore.
33. Click Check Mesh.

![mesh-ok](images/22-mesh-ok.png)

34. 👁 checkMesh's verdict: Mesh OK, 5,340 hexahedra and 372 prisms.
35. Open the Physics tab.


## 5. Choose the solver

![solid-only](images/23-solid-only.png)

36. What does the domain contain? Solid only: heat conducts through steel, nothing flows.

![transient](images/24-transient.png)

37. Transient: we follow the flange warming up over 3 seconds.

![one-region](images/25-one-region.png)

38. One region: one mesh of one material.

![laplacianfoam](images/26-laplacianfoam.png)

39. STORM suggests laplacianFoam, heat conduction in a solid. Click Use laplacianFoam.


## 6. Set the material

![transport](images/27-transport.png)

40. 👁 The Boundary Conditions, Numerics, Run and Postprocessing tabs open, and the patches are listed as walls under Boundary Conditions.
41. Click Transport Properties.

![material](images/28-material.png)

42. Density: 8000 kg/m³. The first change makes the material the project's own, Aluminium (custom), and the fields move up a line.
43. Specific heat: 500 J/kg/K.
44. Thermal conductivity: 160 W/m/K.
45. 👁 Check the thermal diffusivity κ/(ρ Cp): 4.000e-5 m²/s, the value OpenFOAM's flange tutorial uses.
46. Open the Boundary Conditions tab.


## 7. Boundary conditions

![boltseats](images/29-boltseats.png)

47. 👁 boltSeats is chosen first (shown lime in the view). Its T is Zero Gradient: insulated. Leave it.
48. Click bore.

![bore-type](images/30-bore-type.png)

49. Open the Type list of T.

![bore-fixed](images/31-bore-fixed.png)

50. Choose Fixed Value: the bore is held at one temperature.

![bore-573](images/32-bore-573.png)

51. Value: 573 K (300 °C), the hot fluid in the bore. Press Enter.
52. Click mountingFace.

![mounting-273](images/33-mounting-273.png)

53. Type: Fixed Value (as for the bore).
54. Value: 273 K (0 °C), where the flange is cooled by what it is bolted to. Press Enter.
55. Click outerSurface.

![outer](images/34-outer.png)

56. 👁 outerSurface stays Zero Gradient: insulated, as in the tutorial.
57. Click Initial Conditions.


## 8. Starting temperature

![initial](images/35-initial.png)

58. T: 273 K, the whole flange at 0 °C when the hot fluid starts flowing. Press Enter.
59. Open the Run tab.


## 9. Run settings

![controls](images/36-controls.png)

60. End time: 3 s.
61. Time step: 0.005 s (laplacianFoam keeps it fixed).
62. Write every: 0.1 s, 30 saved times to look at afterwards (already the default).
63. Click Monitors.


## 10. A monitor of the mean temperature

![add-monitor](images/37-add-monitor.png)

64. Click Add Monitor…

![monitor-scroll](images/38-monitor-scroll.png)

65. Scroll down the list with the mouse wheel. Greyed kinds say why laplacianFoam cannot record them.

![volume-value](images/39-volume-value.png)

66. Under Over the domain, choose Volume field value.

![monitor-name](images/40-monitor-name.png)

67. Type its name, meanT, over the one suggested.
68. Click Add.

![monitor-field](images/41-monitor-field.png)

69. 👁 It starts on p, which a solid has not: the card says so in red.
70. Open the Field list.

![monitor-t](images/42-monitor-t.png)

71. Choose T. Value stays Volume average.


## 11. Run

![run-section](images/43-run-section.png)

72. Click Run in the ribbon.

![run](images/44-run.png)

73. 👁 The steps: each patch's type set to wall in the mesh, then laplacianFoam.
74. Click Run.

![run-done](images/45-run-done.png)

75. 👁 A few seconds later every step is done and T's residual has fallen with each step.
76. 👁 meanT rose from 273 K to 370.8 K at 3 s (370.801 K in the Console), as in OpenFOAM's own run of this tutorial.
77. Open the Postprocessing tab.


## 12. Look at the results

![post](images/46-post.png)

78. 👁 T at the last time, 3 s, from 273 K (blue) to 573 K (red) on the patches.
79. Drag in the view with the left button to turn the flange round.

![zoom](images/47-zoom.png)

80. Scroll the mouse wheel up over the view to zoom in.

![home](images/48-home.png)

81. Too close: click Home in the tray to go back to the first view.

![contour](images/49-contour.png)

82. Click Contour, to cut the flange open.

![contour-on](images/50-contour-on.png)

83. Tick Show the contour plane.
84. Click X: a plane across x through the middle of the flange. The patches turn see-through.

![view-x](images/51-view-x.png)

85. Click the gizmo's X to look along x, straight at the plane.

![pan](images/52-pan.png)

86. Choose Pan in the tray, so a left drag moves the view.
87. Drag the section right, clear of the legend.

![zoom-section](images/53-zoom-section.png)

88. Scroll up to zoom in on the section.

![result](images/54-result.png)

89. 👁 Heat flows from the bore (red) through the body to the mounting face (blue).
90. Click Rotate in the tray to turn the view by dragging again.


## What you have made

- `flange/case` is an ordinary OpenFOAM case: `system/`, `constant/transportProperties` with
  DT = κ/(ρ Cp) = 4e-05 m²/s, `0/T` with the four named patches, and the saved times 0.1 to 3.
- The mean temperature at 3 s is 370.8 K, the same as OpenFOAM's own run of `basic/laplacianFoam/flange`.
- Try other values: change the bore to 473 K in Boundary Conditions, or the material in Physics → Transport
  Properties (From Database has steels, aluminium, copper and more), then Run again.

Screenshots: STORM 0.2.1 on Linux, OpenFOAM v2606. The file dialog in steps 11 to 13 is your system's own and
will look different.
