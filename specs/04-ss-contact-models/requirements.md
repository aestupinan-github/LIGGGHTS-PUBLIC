# Spec 04 — Geometric Contact Models (Surrogate-Based)

**Status:** Approved — revised 2026-11-17 (input/output contract corrected to run_029; see Spec 00 revision note)

## Context and Objective

Define how surrogates predict geometric contact quantities (overlap, contact point, normal) and how these are integrated with physics models. The surrogate is the ONLY source of geometric contact data; no mixing with native algorithms.

## Requirements

### R04.1: Scope (Geometric vs. Physics, HARD BOUNDARY)

**Geometric Contact (Surrogate Responsibility):**
- Overlap (signed distance between shape and wall)
- Contact point (where shape touches wall)
- Contact normal (direction perpendicular to wall surface)

**Physics Contact (Unchanged):**
- Force model (Hertz, Hooke, JKR, etc.)
- Friction (Coulomb, rolling resistance, etc.)
- Damping (velocity-dependent energy dissipation)
- Cohesion (adhesive forces)

**Hard Rule:** Surrogate predicts overlap, contact point, normal TOGETHER from a single query. These three come from the SAME geometric evaluation. Do NOT mix:
- ✗ Surrogate overlap + native superquadric contact point
- ✗ Surrogate overlap + post-hoc contact point calculation
- ✗ Different models for different outputs

**Enforcement in Code:**

```cpp
#ifdef SURROGATE_ACTIVE_FLAG
if(atom->surrogate_flag) {
    // Query surrogate ONCE
    auto surrogate_output = model->forward(input_tensor);
    
    // Extract ALL geometric outputs from single call
    overlap = denormalize(surrogate_output);   // Spec 00 R00.3
    contact_point = surrogate_output.contact_point;  // future
    normal = surrogate_output.normal;                 // future
    
    // Pass to physics model
    double force = physics_model->compute_force(overlap, contact_point, normal, ...);
}
#endif
```

### R04.2: ss-wall Contact (Now - Phase 3C)

**Target:** Surrogate cube vs plane (primitive wall)

**Input to Surrogate (Spec 00 R00.11, run_031 since 2026-12-02):**
- `z_unit = centre_distance / L_actual`, where `centre_distance` = distance from the cube
  centre to the wall plane. For a primitive wall `resolveContact` returns
  `deltan = centre_distance - radius`, hence `centre_distance = deltan + radius` (radius = bounding radius r_circ·L).
- orientation in the model's wall frame: `q_wall = Q(d) ⊗ q`, canonicalized, unit norm, float64

**Output from Surrogate (Spec 00 R00.12):** signed distance `sd_unit` and contact point `cp`
(wall frame, units of L) from the same call.

**Contact Calculation Flow (batched per step and wall, R04.2f):**

1. **Prefilter:** IF `z_unit > z_prefilter` → no contact; hard-zero history; skip
2. **Prepare Input:** `d` = unit(centre → wall); `q_wall = canonical(normalize(Q(d) ⊗ q))`
3. **Query Surrogate:** `(sd, cp_x, cp_y, cp_z) = model.forward([z_unit, q_wall])`
4. **Rescale:** `sd_phys = sd · L_actual` (= `deltan`); `x_c = x + L_actual · R(Q)^T cp`
5. **Validate:** NaN/Inf → error; `sd_unit < sd_too_deep` → warning (extrapolation)
6. **Physics Integration:** IF `deltan <= 0`, pass `-deltan` (penetration), the unit wall normal
   and `x_c` to the force model (torque = (x_c − x) × F)

(Until tag `stopgap-baseline`: run_029, `sd = r_s·y_scale + y_mean − h_exact(q, d)`, contact point
from the LIGGGHTS STOPGAP.)

### R04.2b: Contact Point for Torque (MANDATORY — stopgap approved 2026-11-17)

**Status:** CLOSED 2026-12-02 — the contact point comes from run_031 (R04.2b-i); the STOPGAP is
removed. History below kept for traceability.

**Contact normal (no action needed):** for a cube against a plane the force direction is the
**wall normal** for face, edge and corner contacts alike; LIGGGHTS has it (`delta` from the
primitive wall). Only future particle–particle (ss-ss) contact can have an orientation-dependent
normal.

**Contact point (lever arm):** the force must act at the touching feature (corner, edge midpoint,
face centre), not through the particle centre. Rotation itself is computed by the native contact
law (`τ = (x_c − x_centre) × F`, normal and friction) and the integrator; the geometry step must
supply `x_c` — the same pattern as superquadrics (`fix_wall_gran.cpp` stores
`sidata.contact_point`, `normal_model_hertz.h` and `tangential_model_history.h` use it).

Lever arm relative to the centre, per unit L (cube resting on a plane):

| Orientation | Touching vertices | In-plane lever arm | Normal-force torque |
|---|---|---|---|
| flat face | 4 | 0 | 0 |
| edge, exactly 45° | 2 | 0 | 0 |
| corner, body diagonal vertical | 1 | 0 | 0 |
| edge, 30° about x | 2 | 0.183 | ≠ 0 |
| corner, generic tilt q = (0.9, 0.3, 0.2, 0.1) | 1 | 0.259 | ≠ 0 |

Rigid-body estimate (1 m cube, 13.65 m/s, e = 0.9, generic tilt, no friction): rebound 12.3 m/s
without the lever arm vs 4.8 m/s with it (≈ 29 rad/s induced spin).

**Requirements:**
- RF-8: THE SYSTEM SHALL set `sidata.contact_point` and `sidata.is_non_spherical` for surrogate
  wall contacts so that the native normal and tangential models apply `τ = r × F`.
- RF-8a (STOPGAP): UNTIL the surrogate outputs a contact point, THE SYSTEM SHALL compute it in
  LIGGGHTS from the exact shape geometry of the same option4 evaluation (`h_exact`): the
  penetration-weighted mean of the shape vertices below the wall plane, projected onto the plane.
  It SHALL vary continuously with orientation (corner → edge → face). Cube only.
- RF-8b: WHEN the surrogate provides a contact point, THE SYSTEM SHALL use it and the stopgap
  SHALL be removed. Every stopgap code site carries the marker `STOPGAP (Spec 04 R04.2b)`.
  → run_031 provides it (2026-12-01); implemented by R04.2b-i.
- RF-8c: THE SYSTEM SHALL pass a unit wall normal and the effective radius to the contact law.

**Constitution rule 1 (temporary deviation, approved):** the point is computed in LIGGGHTS from
the exact geometry part (`h_exact`) of the same option4 evaluation, not output by the network.
Recorded here and in MEMORY.md; removed by RF-8b.

Request to the surrogate (training) team: `DOCUMENTATION.md/REQUEST_SURROGATE_TEAM_CONTACT_POINT_20261117.md`.

**Baseline mark (2026-12-02):** all results up to git tag `stopgap-baseline` were obtained with
this STOPGAP and run_029 and are considered OK (numerical verification):
`DOCUMENTATION.md/STOPGAP_BASELINE_20261202.md`. The surrogate team delivered run_031 (signed
distance + contact point, 2026-12-01); its integration (RF-8b) is compared against this baseline.

### R04.2b-i: Contact Point from run_031 (implements RF-8b, 2026-12-02)

**Status:** approved by user 2026-12-02 (replace run_029, v2 scalers only; go back via tag
`stopgap-baseline` if the run_031 contact point does not work).

- RF-8d: THE SYSTEM SHALL take the signed distance and the contact point of a surrogate wall
  contact from the same run_031 call (Spec 00 R00.11–R00.13) and SHALL NOT compute either in
  LIGGGHTS. All `STOPGAP (Spec 04 R04.2b)` code sites SHALL be removed.
- RF-8e: THE SYSTEM SHALL express each wall contact in the model's wall frame (Spec 00 RF-9) and
  rotate the contact point back to the world frame, so that floor, side walls and ceiling are
  treated alike.
- RF-8f: Batched evaluation (R04.2f) SHALL be kept: one model call per step and wall.
- Unchanged: unit wall normal and Hertz reff = L/2 (RF-8c), prefilter, sd_too_deep warning,
  history zeroing, `surface surrogate`.

**Acceptance against the baseline (user decision 2026-12-02, physics tolerance):** results are
expected to differ slightly from tag `stopgap-baseline` (contact point exactly on the wall plane,
side walls in the wall frame). Single-particle cases 03, 03b, 04, 05a, 05b, 05c (first impact,
per-step thermo): contact-onset step within ±1, rebound v_z and post-impact |ω| within 0.5 %;
face drops 01/02: restitution within 0.5 %; no energy gain in any case. 125 cubes: no particle
lost, no energy gain, np 2 identical to np 1. IF all are met, THEN the frozen references SHALL be
regenerated (the old ones stay at the tag); otherwise stop and report.

**Performance:** not a criterion for this step (user 2026-12-02: accuracy first). run_031 costs
about 6× more per call than run_029; measured and reported, not optimised.

### R04.2c: Surface Model `surrogate` (explicit selection)

- RF-9: THE SYSTEM SHALL provide a surface model `surface surrogate`, selected explicitly in
  `pair_style gran` / `fix wall/gran` (as `surface superquadric` is for superquadrics).
- RF-9a: It SHALL compute the relative velocity at the contact point including rotation, and the
  lever arm, for surrogate particles; IF used with a non-surrogate atom style, THEN error.
- RF-9b: It SHALL NOT depend on superquadric code (separate shape family).

### R04.2d: Corner/Edge Contact Detection

- RF-10: THE SYSTEM SHALL evaluate surrogate wall contact whenever the circumscribed sphere
  (`r_circ · L`, r_circ from scalers.dat) is within reach of the wall, for both the neighbour list
  and the contact check (a corner touches with the centre up to 0.866 L away). Resolves EC-4.
  Since 2026-11-18 this follows directly from `atom->radius = r_circ·L` (Spec 03 R03.11); the
  contact law keeps the inscribed radius `L/2` as Hertz `reff` (unchanged results).

### R04.2e: Rigid-Body Motion of Surrogate Particles

- RF-11: THE SYSTEM SHALL integrate the orientation (quaternion) of surrogate particles every step.
- RF-12: THE SYSTEM SHALL use the shape's moment of inertia, `I = k_I · m · L²`
  (cube: k_I = 1/6, isotropic), in the rotational integration and in the rotational energy.
- RF-13: THE SYSTEM SHALL provide `compute erotate/surrogate` returning Σ ½·k_I·m·L²·|ω|²
  (shape-dependent through the per-shape geometry layer).
- RF-14: `set ... quat` SHALL accept surrogate particles.
- Isotropic inertia (cube) keeps ω ∥ angular momentum, so no Euler terms are needed. Shapes with
  anisotropic inertia require a body-frame integrator (follow `fix nve/superquadric`) — recorded
  in Spec 03 multi-shape readiness.

### R04.2f: Batched Model Evaluation (2026-11-18)

- RF-15: THE SYSTEM SHALL evaluate the surrogate model once per time step and wall for all
  candidate particles (one forward pass with a batch of size n), not once per particle.
- RF-15a: Candidates = particles in the wall neighbour list, in the group, within reach of the
  bounding sphere and with z_unit ≤ z_prefilter (same gates as the contact loop).
- RF-15b: Results SHALL equal the per-particle evaluation to float32 round-off (raw output
  difference ≤ 5e-7 measured).
- Measured (2026-11-18): micro-benchmark 10.9 µs per call at batch 1 vs 0.37 µs per particle at
  batch ≥ 100. 125-cube test (Spec 06): wall fixes 17.3 s → 1.57 s (11×), loop 17.5 s → 1.72 s.
  Single-particle tests unchanged (batch of 1).

### R04.3: Input Validation (CRITICAL - Prevents Silent Failures)

**Before Surrogate Query:**
- IF z_unit is NaN or Inf, error: "Invalid z_unit (NaN/Inf) at particle <id>"
- IF quaternion contains NaN or Inf, error: "Invalid quaternion at particle <id>"
- IF characteristic_length <= 0, error: "Invalid characteristic_length at particle <id>"
- IF z_unit > z_prefilter, the model is not called (no contact possible)

**After Surrogate Query:**
- IF model output is NaN or Inf, error: "Surrogate inference produced NaN/Inf at particle <id> with z_unit=<>, quat=<>"
- IF denormalized overlap is NaN or Inf, error: "Overflow/underflow in denormalization at particle <id>"

**After Rescaling:**
- IF overlap_phys is physically impossible (positive for true penetration case, see R04.4), warn/error based on severity

### R04.4: Physical Validity Check

**Current Signed Distance Convention:**
- overlap ≤ 0: Contact (penetration)
- overlap > 0: Gap (no contact)

**Rule:** IF surrogate predicts overlap > 0 (gap), do NOT compute contact force (skip this contact).

**Special Case (Future ss-ss Contact):**
- overlap can be positive (particles far apart) or negative (overlapping)
- Surrogate determines contact; trust output

### R04.5: Model Identity Validation (Prevents Shape Mismatches)

**At Runtime (before querying model):**

```cpp
// Verify shape matches model
int particle_shape_key = atom->shape_key[i];
std::string particle_shape = surrogate_shape_names[particle_shape_key];

std::string loaded_model_type = scaler_metadata["model_type"];  // "option4" or "option1"
std::string loaded_shape = scaler_metadata["run_id"];           // "run_029", "run_030", etc.

if (particle_shape != loaded_shape_inferred_from_model) {
    error->all(FLERR,
        fmt::format("Shape mismatch: particle shape_key={} ({}), model is for {}",
                   particle_shape_key, particle_shape, loaded_shape));
}
```

### R04.6: Contact History Management

**Hard-Zeroing (Replicate Superquadric Pattern):**

When contact breaks (deltan > 0) or the particle is prefiltered out:

```cpp
#ifdef SURROGATE_ACTIVE_FLAG
if(atom->surrogate_flag && deltan > 0.0) {
    if(c_history)
        vectorZeroizeN(c_history[iPart], dnum_);
    continue;  // next particle (NOT break: break would skip all remaining particles)
}
#endif
```

**Rationale:**
- Once overlap becomes positive (gap), contact is broken
- Zero historical state (friction, damping, adhesion)
- Restart fresh if particles come back into contact

**Energy/Momentum Implications:**
- Zeroing history can cause discontinuities in force
- Acceptable for contact breaking (physical behavior)
- Test for energy conservation before/after breaks

### R04.7: ss-ss Contact (Future - Phase 3D, Exploratory)

**Model Training:** Each (shape_i, shape_j) pair gets separate trained model
- Example: ss-cube vs ss-cube model
- Example: ss-cube vs ss-pyramid model (asymmetric)

**Model Selection at Runtime:**
- Lookup by both shape_keys: model = database[shape_key_i][shape_key_j]

**Output:** Same pattern as ss-wall (overlap, contact point, normal)

**Status:** Exploratory; no prior art; design deferred pending Phase 3C validation

**Current placeholder (2026-11-18, TEMPORARY):** multi-particle runs use `pair_style gran ...
surface default`, i.e. cube–cube contacts as spheres of the bounding radius. A code change in
`src/pair_gran_base.h` (marked `PLACEHOLDER (Spec 04 R04.7)`) sets the sphere contact normal for
surrogate particles; it MUST be removed when the shape-shape model exists (Spec 04 tasks).

### R04.8: Mesh Walls (Future)

**Currently:** Surrogate models only primitive walls (planes, cylinders)

**Future:** May extend to mesh walls via separate shape type (not in Phase 3C)

### R04.9: Pair Style and Cutoff Control

**Explicit Pair Style:**
- Surrogate contact uses explicit `pair_style` selection (LIGGGHTS convention)
- User specifies: `pair_style surrogate <cutoff>`
- Without this, surrogate contact is NOT active (safe: defaults to native algorithm)

**Runtime Warning:**
- IF input declares `atom_style surrogate ss-cube` BUT no matching pair_style is active, warn:
  "Surrogate particles present but no surrogate pair_style active; contact will use native algorithm"

### R04.10: Error Handling and Diagnostics

**Contact Calculation Failures:**
- IF surrogate model inference fails (exception), error with: "Model inference failed at particle <id>, step <step>, attempting shape <shape>, values <z, q>"
- IF physics model computation fails, error with: "Physics model failed after surrogate; force overflow or NaN"

**Diagnostic Output (optional logging):**
- Log surrogate queries (z_unit, quat, output) for debugging
- Log model selection (which model loaded, which particles use it)
- Log contact breaks (when zeroing history)

**Runtime Assertions (optional, Phase 3D+):**
- Assert overlap is denormalized correctly (round-trip test in debug mode)
- Assert quaternion remains canonicalized throughout simulation

---

## Definitions

| Term | Definition |
|------|-----------|
| **sd_unit** | Signed distance for the unit cube (Spec 00) |
| **sd_phys** | Physical signed distance = sd_unit · L_actual (assigned to deltan) |
| **z_unit** | Cube centre distance to the wall / L_actual |
| **deltan** | LIGGGHTS variable: normal displacement (negative for penetration) |
| **c_history** | Contact history array (friction, damping state) |
| **shape_key** | Integer index for shape identity (0 for ss-cube, 1 for ss-pyramid, etc.) |

---

## Functional Requirements

- RF-1: THE SYSTEM SHALL query surrogate model with validated input
- RF-2: THE SYSTEM SHALL denormalize and rescale output correctly
- RF-3: WHEN surrogate output is invalid (NaN/Inf), THE SYSTEM SHALL error with diagnostic
- RF-4: WHEN particle shape does not match model, THE SYSTEM SHALL error with diagnostic
- RF-5: THE SYSTEM SHALL hard-zero contact history when deltan > 0 (contact breaks)
- RF-6: THE SYSTEM SHALL ensure all geometric outputs (overlap, point, normal) come from single surrogate call
- RF-7: THE SYSTEM SHALL support explicit pair_style selection

---

## Non-Functional Requirements

- NFR-1: Contact calculation must not add >5% overhead compared to native algorithms
- NFR-2: Error messages must be diagnostic and actionable
- NFR-3: Physics boundary enforcement must be enforced at compile time and runtime

---

## Edge Cases

- EC-1: WHEN sd_unit < sd_too_deep (penetration deeper than training data), proceed but warn
- EC-2: WHEN contact between particles (ss-ss, not available yet), handle gracefully (error with suggestion)
- EC-3: WHEN z_unit > z_prefilter, the surrogate is not evaluated
- EC-4: A tilted cube can touch the wall with its centre up to r_circ·L = 0.866 L away. Resolved by R04.2d (RF-10).

---

## Completion Criteria

- CC-1: Input validation prevents NaN/Inf from reaching model
- CC-2: Model output validation prevents invalid contact forces
- CC-3: Model identity check prevents shape mismatches
- CC-4: Contact history is hard-zeroed on break
- CC-5: Physics/geometry boundary is explicitly enforced in code
- CC-6: All geometric outputs come from single surrogate evaluation

---

## Phase 3C Design Decisions (2026-11-10 Finalized)

### Wall Normal Direction (Generalized for Any Wall Orientation)

`primitiveWall_->resolveContact(x, r, delta)` returns `deltan = |centre - wall| - r` and the
vector `delta` from the centre toward the wall. The surrogate uses:
- `centre_distance = deltan + r` → `z_unit = centre_distance / L_actual`
- `d = delta / |delta|` → direction for `h_exact(q, d)` (generalizes the training floor `d = -e_z`)

> Corrected 2026-11-17: the former `s_unit = |deltan| / L_actual` definition was wrong — the
> model input is the centre distance, not the gap.

### Contact Cutoff Strategy (Follow Superquadric Pattern)

1. Call `primitiveWall_->resolveContact()` for fast sphere-based distance computation
2. If `deltan <= cutoff` (close enough), query surrogate model
3. Use surrogate overlap output directly (no analytical refinement per Spec 04 R04.1)
4. Skip the model if `z_unit > z_prefilter` (scalers.dat; 1.0 for run_029)

**Note:** `z_prefilter` is shape-specific and comes with the model.

### Shape Mismatch Detection (Phase 3C Assumption)

**Current approach:** Trust folder structure. Model shape is inferred from path: `/SS_models/{shape_name}-walls/model.pt`.

**Phase 3C Limitation:** No explicit shape metadata field in scalers.dat file. Cannot distinguish between models trained for different shapes at runtime.

**Phase 3D+ Roadmap:** Add explicit `shape_target` field to scalers.dat (ss_model_record_v2 or extended v1) to enable robust multi-shape validation.

### Input Normalization (`z_unit` Definition)

`z_unit = (deltan + radius) / L_actual` = cube centre distance to the wall / L_actual
(Spec 00 R00.1). Mapping to the model: `forward(position_z=[z_unit], quat=[[qw,qx,qy,qz]])`.

### Validation Strategy (Phase 3C - Session 4 Decision)

**Approach: Lightweight Hybrid Validation**

Phase 3C validation focuses on detecting major bugs without extensive analytical derivation. All checks are wrapped in `#ifdef SURROGATE_VALIDATION` pragma for easy toggle.

**Test Case Design:**
- Single cube: L=1.0 m (trained scale, scaling_factor=1.0)
- Free fall from z=10 m under gravity
- Wall contact at z=0 (plane, zplane primitive)
- Duration: 2 seconds (enough for contact, bounce, settle)
- Metrics: Contact force, energy conservation, z_unit / sd_unit range

**Validation Checks:**

1. **Contact Force Sanity (Covers R04.1, R04.3, R04.6)**
   - Assertion: During overlap (deltan < 0), normal_force > 0
   - Rationale: Catches sign errors, model loading failures, physics model integration bugs
   - Output: Warning if force ≤ 0 during contact

2. **Gap Behavior (Covers R04.6)**
   - Assertion: When gap opens (deltan > 0), contact history is hard-zeroed
   - Rationale: Validates hard-zeroing logic, prevents stale friction state
   - Output: Warning if history non-zero after contact break

3. **Energy Conservation (Covers R04.5)**
   - Metric: ΔE_step / E_total < 5% per timestep
   - Metric: ΔE_total / E_initial < 5% over full simulation
   - Rationale: Detects dissipation bugs, integration errors, force sign errors
   - Output: Step-by-step energy log; warning if loss exceeds threshold

4. **Numerical Safety (Covers R04.3)**
   - Assertion: No NaN/Inf in sd, force, z_unit, quaternion
   - Rationale: Catches denormalization formula errors, model failures
   - Output: Hard error if NaN/Inf detected

5. **Training Range Check (Covers R04.4, EC-1)** — implemented unconditionally (not behind the pragma)
   - z_unit > z_prefilter → model skipped; sd_unit < sd_too_deep (-0.1) → warning

**Success Criteria:**
- All contact forces > 0 during overlap
- Total energy loss < 5% over full simulation
- History properly zeroed on gap
- No NaN/Inf values
- sd_unit stays above sd_too_deep (or logged as extrapolation)

**Output Diagnostics (one line per contact timestep):**
```
Step | PID | Overlap(m) | Force(N) | z_unit | KE(J)  | PE(J)  | ΔE(J)  | Checks
 100 | 1   | 0.0150    | 2534    | 0.0150 | 45.23  | 120.34 | -0.12  | OK✓
 200 | 1   | 0.0089    | 1342    | 0.0089 | 32.15  | 105.67 | 0.08   | OK✓
 300 | 1   | 0.0000    | 0       | 0.0000 | 18.92  | 95.23  | -0.05  | GAP (history cleared)
```

**NOT Included (Deferred to Spec 05 Phase 3D+):**
- Superquadric comparison (requires validating superquadric as reference)
- Analytical Hertz solution (cube-plane contact is non-trivial)
- Multi-scale testing (different L_actual)
- Multi-shape validation (cube-cube, cube-cylinder)
- Advanced physics (friction, rolling, cohesion in contact)

**Pragmas (Implementation Pattern):**
```cpp
#ifdef SURROGATE_VALIDATION
  // Check 1: Force sanity
  if(deltan < 0.0 && normal_force <= 0.0) {
    char msg[256];
    snprintf(msg, 256, "Contact force sanity check FAILED at step %d, particle %d", step, id);
    error->warning(FLERR, msg);
  }
  
  // Check 2: Energy conservation
  double dE = (KE_new + PE_new) - (KE_old + PE_old);
  if(fabs(dE / E_total) > 0.05) {
    // Log warning + diagnostic
  }
  
  // ... remaining checks
#endif
```

**Transition Path:**
1. Implement all 5 checks with pragmas
2. Run test_01 (L=1.0 m cube falling)
3. Verify all checks pass
4. Document results in session report
5. Remove pragmas in final production build (or keep for debugging)
6. Spec 05 will extend to multi-scale, multi-shape, analytical validation

---

## Validation Results (2026-11-17, after contract correction)

Face-down cube dropped on a `zplane` wall; Hertz + tangential history, E = 1e9 Pa, ν = 0.25,
e = 0.9, μ = 0.2; mass set to ρL³ (ρ = 1000 kg/m³). Data from the VTK dumps (`post/`).

| Case | L | dt | Particle kept | e (measured) | max penetration / L | contact time |
|---|---|---|---|---|---|---|
| test_01c | 1 m | 1e-4 | yes | 0.899 | 0.0444 | ≈ 9.1 ms |
| test_02 (dense dump) | 0.01 m | 1e-5 | yes | 0.900 | 0.0070 | ≈ 0.160 ms |

Undamped Hertz sphere–plane estimate (R = L/2, Y* = E/(2(1-ν²))): penetration/L = 0.0464 and
0.0074, contact time 10.0 ms and 0.159 ms. Measured penetrations are slightly below the
undamped values, as expected with damping. No `sd_too_deep` warnings. test_01 and test_01b
(L = 1 m) also keep the particle and rebound.

Numerical verification only. The force law is the native Hertz model acting on the
surrogate overlap; for a face-down cube the surrogate overlap equals the exact geometric
overlap to ~1e-4 L. No physical/experimental validation has been performed.

## Validation Results — tilted / rotating cubes (2026-11-17, R04.2b–e)

L = 0.01 m, ρ = 1000 kg/m³, E = 1e9 Pa, ν = 0.25, e = 0.9, μ = 0.2, dt = 1e-5 s,
`surface surrogate`. Contact phase re-run with VTK every step.

| Case | Orientation | ω₀ (rad/s) | Contact onset | e | |ω| after | max(E_tot)/E₀ |
|---|---|---|---|---|---|---|
| test_03 | corner (body diagonal vertical) | 0 | at z_c = 0.866 L (corner) | 0.905 | 4e-14 | 1.0 |
| test_03b | corner, tilted 25° about x (lever arm 0.366 L) | 0 | at z_c = 0.785 L | — | 227.5 (spin induced) | 1.0 |
| test_04 | edge (45° about x) | 0 | at z_c = 0.707 L (edge) | 0.898 | 6e-14 | 1.0 |
| test_05a | generic tilt | (50, 30, 0) | h₀ = 0.02 m | — | up to 89 | 1.0 |
| test_05b | generic tilt | (50, 30, 0) | h₀ = 0.05 m | — | up to 186 | 1.0 |
| test_05c | generic tilt | (50, 30, 0) | h₀ = 0.10 m | — | up to 253 | 1.0 |

- E_tot = KE + E_rot (compute erotate/surrogate, I = mL²/6) + m g z. It never exceeds its initial
  value; it only drops during contacts (damping, friction).
- Symmetric cases (test_03/04): no spin induced (lever arm 0), as required by R04.2b.
- test_05c: torque appears exactly while the corner penetrates (steps 13721–13733) and is not
  parallel to the normal-force lever arm only (friction contributes), as expected.
- Regression: test_01/01b/01c/02 still keep the particle and rebound; `cohesion` tutorial
  (spheres) gives identical thermo output to the previous build.

**Change found and fixed (RF-8c):** before, the normal passed to the contact law had length
(L/2 − p)/(L/2 + p) (< 1), so surrogate normal forces were under-estimated (by 16 % at p = 0.044 L).
With the unit normal, test_01c gives e = 0.900 (was 0.899) and max penetration 0.0422 L (was 0.0444 L).

Numerical verification only. The dynamics of the tumbling cases are not compared with an
independent reference yet.

## Validation against superquadric reference (2026-11-18)

Independent reference: native LIGGGHTS superquadric (half-axes L/2, blockiness n) with the same
setup (`test_cases/superquadric_reference/`, separate SQ build). Contact phase re-run with VTK
every step.

**Edge down, no spin (test_04 vs sq_04):**

| | contact steps | vz in → out (m/s) | vz ratio | spin after |
|---|---|---|---|---|
| surrogate | 17 | −1.350 → +1.213 | 0.898 | 0 |
| SQ n = 10 | 16 | −1.354 → +1.217 | 0.899 | 0 |
| SQ n = 50 | 16 | −1.351 → +1.217 | 0.901 | 0 |

Trajectory over 20 000 steps (3 bounces): centre height agrees within 0.2 mm (0.02 L).

**Generic tilt, ω₀ = (50, 30, 0) rad/s, first impact (test_05c vs sq_05c):**

| | corner rounding / L | contact steps | rebound vz (m/s) | ω after (rad/s) | ‖ω‖ |
|---|---|---|---|---|---|
| SQ n = 10 | 0.090 | 15 | +0.355 | (217.3, −76.4, −15.5) | 230.8 |
| SQ n = 20 | 0.046 | 15 | +0.180 | (225.6, −88.1, −16.7) | 242.7 |
| SQ n = 50 | 0.019 | 14 | +0.079 | (228.5, −94.5, −17.3) | 247.9 |
| SQ → sharp (linear fit of n = 10/20/50; **post-processing, not a run** — superseded, see below) | 0 | — | +0.004 | — | 253.0 |
| surrogate (sharp cube) | 0 | 14 | +0.006 | (232.3, −99.2, −17.5) | 253.2 |

The superquadric converges to the surrogate as its corners sharpen.

**Superseded by real runs (2026-11-18):** blockiness 10…1000 for all five tilted cases
(03, 04, 05a/b/c) + case 03b (n = 1000). At n = 1000 (corner rounding 0.001 L): contact onset
within 1 step, rebound v_z within 0.001–0.015 m/s, post-impact ω within 0.2–1.2 %. Case 03b
(off-centre corner, no initial spin): ω after impact 227.5 (surrogate) vs 225.2 rad/s (SQ). Full report with figures and data:
`DOCUMENTATION.md/comparison_surrogate_vs_superquadric/REPORT.md`. Total energy never exceeds E₀
in any run. After the first impact the trajectories diverge (chaotic tumbling: small
differences in post-impact state grow), e.g. centre height at step 20 000: 3.04 cm (surrogate)
vs 2.74 cm (SQ n = 50); this is expected and not a discrepancy of the contact model.

Conclusion: the contact-point stopgap (R04.2b), unit normal, corner detection and rigid-body
integration reproduce the native superquadric contact dynamics for a sharp cube. Still a
numerical comparison; no experimental validation.

## Validation Results — run_031 (2026-12-02, R04.2b-i)

Same inputs, per-step thermo, first impact; **baseline** = tag `stopgap-baseline` (run_029 +
LIGGGHTS STOPGAP contact point), **new** = run_031 (signed distance + contact point from the model).

| Case | onset base / new | contact steps | v_z after base / new (m/s) | Δ | ‖ω‖ after base / new (rad/s) | Δ | max E/E₀ |
|---|---|---|---|---|---|---|---|
| test_01 face, L = 1 m | 13917 / 13917 | 97 / 97 | 12.302825 / 12.302825 | 0 | 0 / 0 | – | 1.0 |
| test_02 face, L = 1 cm | 13917 / 13917 | 17 / 17 | 1.228282 / 1.228282 | 0 | 0 / 0 | – | 1.0 |
| test_03 corner | 13647 / 13647 | 16 / 16 | 1.210754 / 1.210754 | 0 | 0 / 0 | – | 1.0 |
| test_03b corner tilted | 13707 / 13707 | 15 / 15 | 0.285441 / 0.285515 | 0.026 % | 227.493 / 227.471 | 0.010 % | 1.0 |
| test_04 edge | 13765 / 13765 | 17 / 17 | 1.212723 / 1.212723 | 0 | 0 / 0 | – | 1.0 |
| test_05a spin 2 cm | 4990 / 4990 | 16 / 16 | 0.158170 / 0.158173 | 0.002 % | 89.009 / 89.008 | 0.002 % | 1.0 |
| test_05b spin 5 cm | 9512 / 9512 | 12 / 12 | −0.512690 / −0.512688 | 0.000 % | 175.198 / 175.197 | 0.001 % | 1.0 |
| test_05c spin 10 cm | 13721 / 13721 | 14 / 14 | 0.006493 / 0.006514 | 0.32 % (Δ 2e-5 m/s) | 253.159 / 253.153 | 0.002 % | 1.0 |

- Restitution of the face drops identical to 6 digits (0.901265 at 1 m, 0.899800 at 1 cm):
  the signed distance is unchanged (same run_029 network inside run_031, float64 input now);
  only the contact point moved onto the exact wall plane (was off by ~1e-4 L).
- 125 cubes (Spec 06): 125 particles kept, no energy gain, np 2 identical to np 1, np 4 identical
  until step 11 000 (round-off growth as before). Final E_tot 0.023837 J vs 0.024398 J (chaotic
  many-body dynamics after the first collisions; not a model discrepancy). No `sd_too_deep` warning.
- All acceptance criteria met → references regenerated (old ones at the tag). ctest 11/11.
- **Contact-point check against the superquadric (SQ n = 1000, independent reference):** spin
  after the first impact, run_031 vs SQ: 03b 227.47 vs 225.23 rad/s (1.00 %), 05a 89.01 vs 88.26
  (0.89 %), 05b 175.20 vs 174.88 (0.23 %), 05c 253.15 vs 250.06 (1.25 %); direction of ω within
  0.15°; symmetric cases 03/04 no spin in either. Same agreement as the STOPGAP (difference
  run_031 − STOPGAP ≤ 0.022 rad/s). Report §3.9, Fig. 8.

**Cost (performance not a criterion, user 2026-12-02).** Warm wall-contact time, 20 000 steps,
1 particle: corner 3.7 → 12.9 ms, edge 6.9 → 37.3 ms, spin 8.2 → 46.7 ms, long contact (03b)
17.5 → 114.5 ms. 125 cubes, 30 000 steps: wall contact 1.59 → 9.63 s, loop 1.73 → 9.80 s.
Cause: run_031 evaluates the cube geometry in TorchScript (≈ 92 µs per call vs 15 µs for run_029;
the network alone 13 µs). Data: `DOCUMENTATION.md/comparison_surrogate_vs_superquadric/data/timing_raw_run031_*.dat`.

Numerical verification only; no experimental validation.
