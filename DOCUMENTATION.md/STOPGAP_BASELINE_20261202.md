# Baseline mark: cube–wall contact with the STOPGAP contact point (run_029)

**Date:** 2026-12-02. **Git tag:** `stopgap-baseline` (branch `surrogate-shape-dev`; code state of
commit `3d3885e0`, no source change after it). Everything below was obtained with this state.

## What this state is

- Overlap (signed distance) from the surrogate **run_029** (option4 residual, float32,
  `SS_models/ss-cube-walls`, model SHA256 `1342372791d3…bcd94c`).
- Contact point from the **LIGGGHTS STOPGAP** (Spec 04 R04.2b RF-8a): penetration-weighted mean of
  the cube vertices below the wall plane, computed in `SurrogateInterface::contact_point_cube`
  from the exact geometry and the surrogate's signed distance. Temporary deviation from
  Constitution rule 1, approved 2026-11-17.
- Wall normal, unit length (RF-8c); Hertz reff = L/2; cube inertia m L²/6; batched model calls.

## Results obtained with it (numerical verification only, no experiments)

| Check | Result | Source |
|---|---|---|
| Face / edge / corner drops, L = 1 m and 1 cm | restitution 0.898–0.905 (input 0.9); no spurious spin (≤ 6e-14 rad/s) | Spec 04 "Validation Results" |
| Off-centre corner, no initial spin (test_03b) | impact spins the cube: 227.5 rad/s (superquadric n = 1000: 225.2) | report §3.6 |
| Tumbling cases 05a/b/c vs superquadric n = 1000 | onset within 1 step, rebound v_z within 0.001–0.015 m/s, ω within 0.2–1.2 % | report §3.1 |
| Energy | total energy never above its initial value, in any run | report §3.5, ctest |
| 125 cubes, 6 walls (sphere placeholder for cube–cube) | no particle lost, no energy gain; np 2 identical to serial, np 4 identical until round-off growth | Spec 06 |
| Performance, 1 particle | 14.8 µs per model call (batch 1), SQ contact 1.5–2 µs | report §3.7 |
| Performance, 125 cubes | wall contact 1.58 s / 30 000 steps (SQ 0.99–2.53 s) | report §3.8 |
| Automated tests | `ctest` 11/11 | Spec 05 |

Frozen outputs of this state:
`test_cases/surrogate_contact/reference/`, `test_cases/surrogate_multi/reference/`,
`test_cases/superquadric_reference/reference/`, and the comparison report
`DOCUMENTATION.md/comparison_surrogate_vs_superquadric/` (data and figures).

## How to return to this state

```bash
git checkout stopgap-baseline      # or: git diff stopgap-baseline -- src/
```

## What comes next

The surrogate team delivered **run_031** (2026-12-01), which outputs the signed distance **and**
the contact point. It replaces the STOPGAP (Spec 04 R04.2b RF-8b). Results after the change are
compared against this baseline.
