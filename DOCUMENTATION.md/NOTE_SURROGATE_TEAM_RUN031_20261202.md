# Note for the surrogate team: run_031 integration in LIGGGHTS (2026-12-02)

**Status:** draft, not sent. Written by the LIGGGHTS side after integrating run_031.

## Summary

run_031 is integrated in LIGGGHTS (branch `surrogate-shape-dev`): the signed distance and the
contact point now both come from your model, one call per time step and wall. Accuracy is as
expected: against our previous version (run_029 + our own contact point) the dynamics agree
within 0.32 % (rebound velocity) and 0.01 % (spin) in all test cases. Thank you.

While integrating we found that the **integration guide and quick reference disagree with the
model code** in several places. We followed the model code (`model.pt` TorchScript and the `ref`
rows in `scalers.dat`), which reproduce each other to 3e-8. Please correct the documents so the
next user does not get stuck.

## Differences between the guide and the model

| # | Guide says | Model does (verified) |
|---|---|---|
| 1 | `position_z`: "Z > 0 gap, Z < 0 penetration"; examples `position_z = -0.05`, `-0.1`, `0.0` = touching | `position_z` is the **cube-centre height** above the wall / L (same as run_029). Contact needs position_z ≤ √3/2; `position_z = 0` means the centre is on the wall. Training rows 0.400–0.966 |
| 2 | Output "4 float64", C++ example `model.forward(...).toTensor()`, `output[0][1]` | Output is a **tuple of 4 tensors** `(sd[B], cp_x[B], cp_y[B], cp_z[B])`; `.toTensor()` throws. Use `.toTuple()->elements()` |
| 3 | `cp_z ≥ 0`; flat-face example `cp = (0, 0, 0.5)` | `cp_z = -position_z` (≤ 0; the wall is below the centre). Flat face at position_z 0.4: `cp = (0, 0, -0.4)` (your own `ref` row) |
| 4 | Example input `[1,5]` plus `unsqueeze(0)` | Input must be `[B,5]`; the extra `unsqueeze` gives `[1,1,5]` |
| 5 | Wall frame not described beyond "wall plane at Z = 0" | The model assumes the wall **below** the cube (direction centre → wall = −z). For other walls the user must rotate the orientation into this frame and rotate cp back. Worth stating explicitly |
| 6 | Speed "~1–2 ms single query, ~1 ms/query at 1000" | Measured (LibTorch C++, 1 thread, i9-14900K): **92 µs** per call at batch 1, 4.4 µs/row at batch 25, 0.6 µs/row at batch 1000. Of the 92 µs only 13 µs are the network |
| 7 | "Contact normal: future work" | For a cube on a plane the force direction is the wall normal; LIGGGHTS already has it. A predicted normal is only needed for cube–cube contact |

## Requests (not urgent)

1. **Cost.** run_031 is ~6× slower per call than run_029 (92 vs 15 µs at batch 1). Most of the
   time is the geometry part written as many small TorchScript tensor operations. Not critical for
   us now (accuracy first), but if you re-export: fewer, larger tensor operations (or the analytic
   cube geometry as one matrix product) would help.
2. **ref_sd_tol 1e-14** in `scalers.dat` is not reproducible on another machine/LibTorch version
   (we get 3.1e-8, float32 network). A tolerance of ~1e-6 would be realistic.
3. **Next model:** cube–cube contact (signed distance, contact point, contact normal) — this is
   the next step on our side.

## Where to find our side

- Contract we implemented: `specs/00-surrogate-interface-contract/requirements.md` R00.11–R00.15.
- Integration and acceptance: `specs/04-ss-contact-models/requirements.md` R04.2b-i.
- Previous state (run_029 + our contact point): git tag `stopgap-baseline`.
