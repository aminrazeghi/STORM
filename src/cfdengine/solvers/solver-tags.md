# Solver Tags and Solver Registry

Reference for the Physics panel. Defines the tag taxonomy (facets) and tags each built-in solver. It covers common solvers only; specialised solvers will be added later.

Fork note: classic solver names are ESI (openfoam.com) and Foundation ≤ v10. From Foundation v11 onward, most application solvers are replaced by `foamRun` plus a solver module, e.g. `simpleFoam` → `foamRun -solver incompressibleFluid`. There, steady vs. transient and laminar vs. turbulent are case settings, not separate executables.

---

## 1. Tag taxonomy

| Facet | Tags (id) | Type | Meaning |
|---|---|---|---|
| **Domain** | `fluid`, `solid` | single | What the region contains |
| **Compressibility** | `incompressible`, `compressible` | single | Constant density vs. ρ from an equation of state |
| **Speed regime** | `low-mach`, `subsonic`, `transonic`, `supersonic` | multi | Only for `compressible`; the Mach range the solver handles well |
| **Time** | `steady`, `transient` | single | Steady-state vs. time-accurate |
| **Phases** | `single-phase`, `vof`, `vof-multi`, `drift-flux`, `euler-euler` | single | Single fluid; 2-phase interface capturing; N-phase VoF; mixture with phase slip; interpenetrating phases |
| **Energy** | `isothermal`, `heat-transfer` | single | Whether an energy/temperature equation is solved |
| **Gravity** | `no-gravity`, `buoyant` | single | Buoyancy via `p_rgh` and `g` |
| **Turbulence** | `laminar`, `rans`, `les` | multi | Turbulence modelling the solver supports |
| **Rheology** | `newtonian`, `non-newtonian` | multi | Whether generalized-Newtonian viscosity models are available |
| **Regions** | `single-region`, `multi-region` | single | Coupled fluid/solid regions (CHT) |
| **Algorithm** | `simple`, `piso`, `pimple`, `density-based` | single | Pressure–velocity coupling. Drives the Numerics panel, not user selection. |
| **Role** | `main`, `init` | single | A main solver vs. a pre-step (e.g. flow initialization) |
| **Tier** | `tier-1`, `tier-2` | single | roadmap priority, an internal tag |

Facets above **Algorithm** are user-facing physics choices. **Algorithm, Role and Tier** are derived or internal, used for UI behavior.

---

## 2. Solver × tag matrix

Legend: ✓ supported · ◐ limited / version-dependent · — not applicable

### 2.1 Physics facets

| Solver | Domain | Compr. | Speed | Time | Phases | Energy | Gravity | Regions |
|---|---|---|---|---|---|---|---|---|
| icoFoam | fluid | incompressible | — | transient | single-phase | isothermal | no-gravity | single |
| simpleFoam | fluid | incompressible | — | steady | single-phase | isothermal | no-gravity | single |
| pisoFoam | fluid | incompressible | — | transient | single-phase | isothermal | no-gravity | single |
| pimpleFoam | fluid | incompressible | — | transient | single-phase | isothermal | no-gravity | single |
| buoyantSimpleFoam | fluid | compressible | low-mach | steady | single-phase | heat-transfer | buoyant | single |
| buoyantPimpleFoam | fluid | compressible | low-mach | transient | single-phase | heat-transfer | buoyant | single |
| rhoSimpleFoam | fluid | compressible | subsonic, transonic | steady | single-phase | heat-transfer | no-gravity | single |
| rhoPimpleFoam | fluid | compressible | subsonic, transonic | transient | single-phase | heat-transfer | no-gravity | single |
| chtMultiRegionSimpleFoam | fluid + solid | compressible | low-mach | steady | single-phase | heat-transfer | buoyant | multi |
| chtMultiRegionFoam | fluid + solid | compressible | low-mach | transient | single-phase | heat-transfer | buoyant | multi |
| laplacianFoam | solid | — | — | transient (steady via scheme) | — | heat-transfer | — | single |
| rhoCentralFoam | fluid | compressible | transonic, supersonic | transient | single-phase | heat-transfer | no-gravity | single |
| interFoam | fluid | incompressible | — | transient | vof | isothermal | buoyant | single |
| multiphaseInterFoam | fluid | incompressible | — | transient | vof-multi | isothermal | buoyant | single |
| compressibleInterFoam | fluid | compressible | low-mach | transient | vof | heat-transfer | buoyant | single |
| driftFluxFoam | fluid | incompressible | — | transient | drift-flux | isothermal | buoyant | single |
| multiphaseEulerFoam | fluid | compressible | low-mach | transient | euler-euler | heat-transfer | buoyant | single |
| potentialFoam | fluid | incompressible | — | — | single-phase | isothermal | no-gravity | single |

### 2.2 Modelling and internal facets

| Solver | Turbulence | Rheology | Algorithm | Role | Tier | Foundation v11+ equivalent |
|---|---|---|---|---|---|---|
| icoFoam | laminar | newtonian | piso | main | tier-1 | incompressibleFluid (laminar) |
| simpleFoam | laminar, rans | newtonian, non-newtonian | simple | main | tier-1 | incompressibleFluid |
| pisoFoam | laminar, rans, les | newtonian, non-newtonian | piso | main | tier-1¹ | incompressibleFluid |
| pimpleFoam | laminar, rans, les | newtonian, non-newtonian | pimple | main | tier-1 | incompressibleFluid |
| buoyantSimpleFoam | laminar, rans | newtonian, ◐ non-newtonian² | simple | main | tier-1 | fluid |
| buoyantPimpleFoam | laminar, rans, les | newtonian, ◐ non-newtonian² | pimple | main | tier-1 | fluid |
| rhoSimpleFoam | laminar, rans | newtonian, ◐ non-newtonian² | simple | main | tier-1 | fluid |
| rhoPimpleFoam | laminar, rans, les | newtonian, ◐ non-newtonian² | pimple | main | tier-1 | fluid |
| chtMultiRegionSimpleFoam | laminar, rans | newtonian | simple | main | tier-1 | foamMultiRun: fluid + solid |
| chtMultiRegionFoam | laminar, rans, les | newtonian | pimple | main | tier-1 | foamMultiRun: fluid + solid |
| laplacianFoam | — | — | — | main | tier-2 | laplacianFoam (legacy in 12) |
| rhoCentralFoam | laminar, rans, les | newtonian | density-based | main | tier-2 | shockFluid |
| interFoam | laminar, rans, les | newtonian, ◐ non-newtonian (per phase)³ | pimple | main | tier-1 | incompressibleVoF |
| multiphaseInterFoam | laminar, rans, les | newtonian, ◐ non-newtonian | pimple | main | tier-2 | incompressibleMultiphaseVoF |
| compressibleInterFoam | laminar, rans, les | newtonian | pimple | main | tier-2 | compressibleVoF |
| driftFluxFoam | laminar, rans | non-newtonian (mixture: plastic, Bingham, slurry) | pimple | main | tier-2 | incompressibleDriftFlux |
| multiphaseEulerFoam | laminar, rans, les (per phase) | newtonian | pimple | main | tier-2 | multiphaseEuler |
| potentialFoam | — | — | — | init | tier-1 | potentialFoam |

³ interFoam and multiphaseInterFoam take a viscosity model per phase on ESI (each phase's `transportModel`, read by `viscosityModel::New` in `incompressibleTwoPhaseMixture` and `multiphaseMixture/phase`, v2606); Foundation 12's VoF modules have one momentum transport for the mixture, so a phase's own model is not offered there.

### 2.3 Use cases and required fields

| Solver | Typical use | Fields in `0/` |
|---|---|---|
| icoFoam | Laminar, low-Re; validation/teaching | U, p |
| simpleFoam | Steady internal/external aero and hydraulics, RANS | U, p, (k, ε/ω, nut) |
| pisoFoam | Transient, small time steps (Co < 1), LES/DES | U, p, (turb.) |
| pimpleFoam | General transient, larger time steps | U, p, (turb.) |
| buoyantSimpleFoam | Natural/mixed convection, HVAC | U, p, p_rgh, T, alphat, (turb.) |
| buoyantPimpleFoam | Transient buoyant flows | U, p, p_rgh, T, alphat, (turb.) |
| rhoSimpleFoam | Steady compressible, heated flows without gravity | U, p, T, alphat, (turb.) |
| rhoPimpleFoam | Transient compressible | U, p, T, alphat, (turb.) |
| chtMultiRegionSimpleFoam | Steady conjugate heat transfer (heat sinks, electronics, exchangers) | per region |
| chtMultiRegionFoam | Transient conjugate heat transfer | per region |
| laplacianFoam | Pure conduction in a solid | T |
| rhoCentralFoam | Supersonic flows, shocks | U, p, T |
| interFoam | Free surface: tanks, sloshing, jets, filling | U, p_rgh, alpha.water |
| multiphaseInterFoam | N immiscible phases | U, p_rgh, alpha.* |
| compressibleInterFoam | VoF with compressibility and heat transfer | U, p_rgh, T, alpha.* |
| driftFluxFoam | Settling suspensions, slurries, sludge | U, p_rgh, alpha.* |
| multiphaseEulerFoam | Dispersed flows: bubble columns, fluidized beds | per phase |
| potentialFoam | Initializes U and p from potential flow before the main solver | U, p |

### 2.4 Notes

1. **icoFoam and pisoFoam:** offered beside pimpleFoam (they were internal mappings at first). A transient incompressible flow suggests all three: icoFoam is laminar and Newtonian with a fixed time step, pisoFoam takes any turbulence model with a fixed time step, and pimpleFoam adjusts its time step by the Courant number (`timeStep` in solvers.json).
2. **Compressible non-Newtonian:** possible through the `generalisedNewtonian` laminar model in recent versions, but availability differs by fork and version. Fork detection must verify it per installation before showing the option.
3. **Buoyancy:**
   - CHT and multiphase solvers always solve with `p_rgh`. Setting g = 0 turns gravity off without changing the solver.
   - The `buoyant` tag means "gravity supported", not "required".
4. **Energy:** for the isothermal solvers, a passive temperature or scalar can still be added via the `scalarTransport` function object. That's an add-on, not an energy facet.

---

## 3. Tiers

- **Tier 1 (MVP):**
  - simpleFoam, pimpleFoam, pisoFoam, icoFoam
  - buoyantSimpleFoam / buoyantPimpleFoam
  - rhoSimpleFoam / rhoPimpleFoam
  - chtMultiRegionSimpleFoam / chtMultiRegionFoam
  - interFoam
  - potentialFoam as an optional "Initialize flow" step
- **Tier 2:** rhoCentralFoam, multiphaseInterFoam, compressibleInterFoam, driftFluxFoam, laplacianFoam, multiphaseEulerFoam.
- **Later:**

  | Area | Classic solver(s) | Foundation module |
  |---|---|---|
  | Reacting | `reactingFoam` | `multicomponentFluid` |
  | Particles | `DPMFoam` / `MPPICFoam` | `incompressibleDenseParticleFluid` |
  | Solid mechanics | `solidDisplacementFoam` | `solidDisplacement` |

  Phase change and cavitation also come later.

---

## 4. Options, not solvers

Expose these in the Physics panel as options, not as solver-list entries:

- **Turbulence** (laminar, k-ε, k-ω SST, Spalart–Allmaras, LES): runtime-selected for every solver above.
- **Non-Newtonian viscosity** (power law, Cross, Bird–Carreau, Herschel–Bulkley, Casson): a material/viscosity-model option.
  - ESI: in `transportProperties`.
  - Foundation: `generalisedNewtonian` in `momentumTransport`.
  - `nonNewtonianIcoFoam` isn't needed.
- **Boussinesq buoyancy:** an equation-of-state choice in the buoyant solvers.
- **MRF (rotating zones), porous media, heat sources:** `MRFProperties` / `fvModels` / `fvOptions`, set per case.
- **PISO vs. PIMPLE:** an algorithm setting chosen from the time step / Courant settings, not a separate solver.

---

## 5. How tags drive the Physics panel

1. Each user-facing facet (Domain → Regions) becomes one control: a radio group for `single` facets, checkboxes for `multi`.
2. After each selection, the remaining options in the other facets are filtered to combinations that match at least one solver. Picking `vof`, for example, disables `steady`.
3. When exactly one `main` solver matches, it's shown as the derived read-only line (e.g. `Solver: simpleFoam — steady, incompressible`). The advanced layer allows a manual override.
4. Turbulence and Rheology don't narrow the solver choice. They're validated against it, and they decide which model sub-panels appear (k-ε coefficients, Carreau parameters, …).
5. Algorithm sets the Numerics panel layout (SIMPLE / PISO / PIMPLE controls, or density-based settings).
6. Role `init` solvers show up as optional pre-steps in the Run pipeline, not in the solver choice.

---

## 6. Next step

Turn this into a `solvers.json` registry keyed per fork and version, containing for each solver:
- its tags
- the required `0/` fields
- the dictionaries to generate
- the valid BC types per field
