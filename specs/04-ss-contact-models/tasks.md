# Spec 04 — Geometric Contact Models: Tasks

- [x] Implement ss-wall contact in fix_wall_gran.cpp (overlap only; contact point/normal deferred) — corrected to run_029 contract and verified at L=1 m and L=0.01 m (2026-11-17)
- [x] Implement contact history hard-zeroing for surrogate (`continue`, not `break`)
- [ ] Add runtime warning if surrogate particles present but no surrogate pair style active
- [ ] (FUTURE) Implement ss-ss contact in pair_gran.cpp
- [ ] (FUTURE) Implement mesh-wall contact
- [x] Prefilter (z_prefilter) and too-deep warning (sd_too_deep) from scalers.dat
- [x] R04.2d: corner/edge detection with r_circ·L (EC-4) — test_03 contact starts at z_c = 0.866 L
- [x] R04.2b STOPGAP: contact point from h_exact geometry in LIGGGHTS (RF-8, RF-8a, RF-8c) — verified 2026-11-17
- [x] R04.2b RF-8b: stopgap replaced by the run_031 contact-point output; all `STOPGAP (Spec 04 R04.2b)` sites removed (2026-12-02, R04.2b-i)
- [x] Contact point from the surrogate team: delivered as run_031 (2026-12-01); request draft obsolete
- [x] R04.2c: surface model `surface surrogate` (new file `surface_model_surrogate.h`, explicit selection)
- [x] R04.2e: quaternion integration + cube inertia in fix nve/sphere; `set quat`/`quat_direct`/`quat/random`; `compute erotate/surrogate`
- [x] Test cases (L = 1 cm): test_03 corner, test_04 edge, test_05a/b/c spinning at 3 heights; regression test_01/02 — reference/ updated
- [x] test_03b: off-centre corner impact without initial spin (25° tilt) — spin induced, matches SQ n = 1000 within 1 %
- [x] R04.2f: batched model evaluation per step and wall (`query_overlap_batch`, `surrogate_batch_query`) — 11× faster on 125 cubes, ctest unchanged
- [ ] **REMOVE WITH R04.7 (placeholder):** when a surrogate shape-shape contact model replaces the
  sphere placeholder for cube–cube contact, (a) remove the `|| atom->surrogate_flag` branch in
  `src/pair_gran_base.h` (marked `PLACEHOLDER (Spec 04 R04.7)`, sets the sphere contact normal),
  (b) switch `test_cases/surrogate_multi/in.pour_125_cubes` from `surface default` to the new
  model and regenerate its reference, (c) re-run ctest. Not to be confused with the permanent
  `AtomVecSurrogate::grow()` fix.

### R04.2b-i: run_031 contact point (2026-12-02)

- [x] **T1. Baseline mark.** Tag `stopgap-baseline`, `DOCUMENTATION.md/STOPGAP_BASELINE_20261202.md`.
- [x] **T2. Install run_031** in `SS_models/ss-cube-walls` (model.pt, scalers.dat, run.json; SHA256 checked).
- [x] **T3. v2 scaler parser + contract check at load** (Spec 00 R00.14, RF-11).
  - Done when: run_031 loads; a v1 file or a wrong field stops with an error naming the field.
- [x] **T4. Wall-frame rotation + batch call + contact point in the contact loop; STOPGAP removed** (RF-8d/e/f).
  - Done when: builds; `grep "STOPGAP (Spec 04 R04.2b)" src` is empty.
- [x] **T5. Unit tests** (ref rows 1e-6, lever arms, side wall = floor, wall-frame rotation).
- [x] **T6. Acceptance vs baseline** (per-step first-impact metrics, 01/02 restitution, 125 cubes, MPI).
  - Done when: all criteria of R04.2b-i met (or stopped and reported).
  - Result: all met, see Spec 04 "Validation Results — run_031". A v1 (run_029) record stops with
    "Unknown format 'ss_model_record_v1' ... supported only at git tag stopgap-baseline".
- [x] **T7. Regenerate references, ctest green; docs** (Spec 00/04/05/06, MEMORY, LOG, report note, team note).
