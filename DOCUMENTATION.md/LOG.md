# LOG.md — Project Bitácora

Session-by-session log of the surrogate shape (ss) project. Comprehensive records of discussions appended only when requested.

---

## Session 2026-10-01 — Investigation & Scaffolding

### Discussion Summary

**Project scope**: Add a new particle shape family "surrogate" (`atom_style surrogate`) whose wall/particle overlap is predicted by a trained ML surrogate (LibTorch), analogous to superquadrics. The surrogate replaces the geometric contact calculation (overlap, contact point, normal); physics models (Hertz, Hooke, etc.) remain unchanged.

**Key discussions**:

1. **SQ build issue**: CMake compiles fine with `-DENABLE_SQ=ON` but runtime fails with "unknown atom style". Root cause: stale `style_*.h` files or `SUPERQUADRIC_ACTIVE_FLAG` not reaching compiler. Fix: wipe `build/` and reconfigure from scratch.

2. **Surrogate design**: 
   - Input features: `[z_unit, qw, qx, qy, qz]` (from discarded code)
   - Output: overlap (scalar now; extendable to contact point + normal later)
   - Nondimensionalization: train at L=1, rescale by particle's characteristic length
   - Quaternion canonicalization: qw >= 0
   - Hard constraint: overlap + contact point + normal must come from same geometric evaluation (mixing sources caused energy-gain bugs in prior work)

3. **Shape representation**: Free-form family (cubes now, STL in future). Shape geometry baked into model at training time. Wrapper generates points for postprocessing.

4. **Shape identifier**: `<int key, string name>` — parallel vectors (not maps) for speed. Global database (follows LIGGGHTS convention).

5. **Model storage**: `SS_models/<shape>-<object>/overlap_model.pt` + `scalers.dat`. Model loading at `init()`.

6. **Contact models**: Geometric (surrogate) vs. physics (Hertz, etc.) are separate concerns. ss-wall now, ss-ss and mesh walls future work.

7. **Pair style**: Explicit `pair_style` selection + cutoff control (LIGGGHTS convention). Runtime warning if surrogate particles present but no surrogate pair style active.

8. **Doxygen**: All new code must be Doxygen documented. Modifications to existing code must update/add Doxygen descriptions. Add `Doxyfile`.

### Decisions Taken

- Branch `surrogate-shape-dev` cut from `master` (not ML_implementation)
- One atom style: `atom_style surrogate`
- Model folder: `SS_models/<shape>-<object>/overlap_model.pt` + `scalers.dat`
- Shape identifier: parallel vectors (int key + string name), global database
- Shape geometry baked into model at training; wrapper for postprocessing
- Model loading at `init()`
- Scaler format: single-output (1 value/line); revisit when model frozen
- Dual-guard: `#ifdef SURROGATE_ACTIVE_FLAG` + `if(atom->surrogate_flag)`
- Doxygen: add `Doxyfile`, document only files we touch
- Geometric vs. physics: surrogate = geometric; physics unchanged
- Pair style: explicit selection + cutoff control

### Implemented Today

- Created branch `surrogate-shape-dev` from `master`
- Extended `AGENTS.md` with project purpose, branch policy, working style, Doxygen requirement
- Created `MEMORY.md` (this file's companion)
- Created `LOG.md` (this file)
- Created `specs/` directory with 5 subfolders (00–04)
- Added `Doxyfile`
- **Fixed SQ CMake build**: Root cause was `ADD_DEFINITIONS` called after target creation. Changed to `TARGET_COMPILE_DEFINITIONS`. Verified with superquadric test case.
- Created `CONSTITUTION.md` with non-negotiable rules (automatically interpreted at session start)
- Updated `AGENTS.md` to point to `CONSTITUTION.md` for non-negotiable rules

### Open Questions / Carry-over

- Scaler format: single-output or multi-output? (model not frozen yet)
- Training data coverage for L-rescaling: sufficient? (unknown, hoped sufficient)
- Multi-material support: future work at physics model level
- Mesh-wall contact: future work
- ss-ss contact: exploratory, future work


---

## Sessions 8–10 (2026-11-17 / 18)

- **S8:** surrogate contract corrected to run_029 (input = centre height / L, output
  sd = out·y_scale + y_mean − h_exact); scalers fixed; L = diameter; VTK output; reference results.
- **S9:** tilted/spinning cubes — contact-point STOPGAP (Spec 04 R04.2b), `surface surrogate`,
  corner detection (r_circ·L), unit wall normal (force was under-estimated ≤ 16 %), quaternion
  integration + cube inertia, `set quat`, `compute erotate/surrogate`, ghost-comm fix; tests 03–05.
- **S9b:** superquadric reference (sq_04, sq_05c); fixed non-surrogate build (unguarded
  atom_vec_surrogate.cpp). Commits d41396b6, 505a6e18.
- **S10:** surrogate vs superquadric comparison, 5 cases × (surrogate + SQ n = 10…1000), report
  with gnuplot figures + .dat data: `DOCUMENTATION.md/comparison_surrogate_vs_superquadric/REPORT.md`.
- Resume point and open items: `MEMORY.md` → "RESUME HERE".
- **S11 (2026-11-18):** (1) CTest suite (Spec 05): unit, regression vs reference, error tests,
  default-build check, CI `--output-on-failure`. (2a) surrogate radius = bounding radius
  (Spec 03 R03.11). (2b) batched model calls (Spec 04 R04.2f, 11× on 125 cubes). (3) multi-particle
  test, 125 cubes, serial + MPI (Spec 06); fixed `grow()` segfault and uninitialised pair normal.
- **S12 (2026-12-02):** baseline mark (tag `stopgap-baseline`, run_029 + STOPGAP). Integrated
  run_031 (surrogate team, 2026-12-01): signed distance + contact point from one call, wall-frame
  rotation for any primitive wall, v2 model record, STOPGAP removed (Spec 00 R00.11–15, Spec 04
  R04.2b-i). Acceptance vs baseline met (v_z ≤ 0.32 %, ω ≤ 0.01 %); references regenerated;
  ctest 11/11. run_031 ≈ 6× slower per call (report §3.9). Draft note to the team on guide errors.
