# Spec 04 — Geometric Contact Models: Design

## Architecture

```
Training time:
  STL / generatrice points → training data → surrogate model (SS_models/<shape>-walls/model.pt)
                                                    ↓
Runtime:                                        scalers.dat
  atom->x, atom->quaternion, atom->shape_key
                    ↓
            surrogate model (SS_models/<shape>-walls/model.pt)
                    ↓
            overlap, contact point, normal
                    ↓
            physics model (Hertz, Hooke, etc.)
                    ↓
            force
```

## ss-wall Contact (Primitive Walls)

In `fix_wall_gran.cpp`, add surrogate branch:
```cpp
#ifdef SURROGATE_ACTIVE_FLAG
if(atom->surrogate_flag) {
    // 1. z_unit = (deltan + radius) / L ;  skip if z_unit > z_prefilter
    // 2. d = delta/|delta| ;  raw = model(z_unit, q)  (float32)
    // 3. sd_unit = raw*y_scale + y_mean - h_exact(q, d) ;  deltan = sd_unit * L
    // 4. warn if sd_unit < sd_too_deep
    // 5. Hard-zero contact history and `continue` if deltan > 0
    // 6. Otherwise native physics model with penetration -deltan
}
#endif
```

Key: overlap AND contact point/normal from SAME surrogate evaluation.

## ss-ss Contact (Future)

In `pair_gran.cpp` or new `pair_surrogate.cpp`:
- Surrogate predicts overlap + contact point + normal
- Model selected by shape key pair
- Each (shape_i, shape_j) pair has its own trained model

## Contact History

Replicate superquadric pattern:
```cpp
if(atom->surrogate_flag && deltan > 0.0) {
    if(c_history)
        vectorZeroizeN(c_history[iPart], dnum_);
    continue;   // next particle; `break` would skip the rest of the neighbour list
}
```

## Model Selection

```cpp
// At init: read shape names from input file, populate shape database
// At runtime: use shape key (int) for fast model lookup
int shape_key = atom->shape_key[ip];
SurrogateModel* model = shape_database.get_model(shape_key, object_type);
```

## Tilted / rotating cubes (R04.2b–R04.2e, 2026-11-17)

**Per-shape geometry layer** (`surrogate_interface.h`, namespace `SurrogateShape`): a struct
of shape constants + functions, selected by `h_exact_method` from scalers.dat. Only the cube
(`analytical_rotation_matrix`) exists; an unknown method is an error.

| Item | Cube |
|---|---|
| `support_height(q, d)` | `0.5 (|u_x|+|u_y|+|u_z|)`, `u = Rᵀd` |
| `contact_point(q, d, sd)` (STOPGAP R04.2b) | penetration-weighted mean of vertices below the plane, projected on the plane |
| `bounding_radius` | `r_circ` (scalers.dat) = √3/2 |
| `inertia_factor k_I` | 1/6 (I = k_I m L², isotropic) |
| `volume_factor k_V` | 1 (V = k_V L³) |

**fix_wall_gran (surrogate block):**
1. `radius_eff = r_circ·L` for the neighbour list and the `deltan` contact gate (RF-10).
2. After the model query: `sidata.contact_point = x + L·cp_unit`, `sidata.is_non_spherical = true`,
   unit normal `en = -delta/|delta|`, `deltan = sd_phys`.

**surface_model_surrogate.h** (`surface surrogate`): `checkSurfaceIntersect` sets
`is_non_spherical`; `surfacesIntersect` sets `reff = radi` and calls the generic
`MathExtraLiggghtsNonspherical::surfacesIntersectNonSpherical` (velocity at the contact point,
lever arm `cri = |x_c − x|`). No superquadric code.

**Build:** `ENABLE_SURROGATE` defines `NONSPHERICAL_ACTIVE_FLAG` (generic torque-from-contact-point
code only; verified that nothing superquadric-specific is behind it) and enables
`ENABLE_MODEL_SURFACE_SURROGATE`.

**fix nve/sphere (surrogate branch):** `I = k_I m L²`; quaternion update
`q ← Δq(ω dt) ⊗ q` each full step (same algorithm as `MathExtraLiggghtsNonspherical::integrate_quat`).

**compute erotate/surrogate:** `Σ ½ k_I m L² |ω|²`.

## Batched model evaluation (R04.2f, 2026-11-18)

`FixWallGran::post_force_primitive` calls `surrogate_batch_query(neighborList, nNeigh)` before the
contact loop: it applies the same gates (group, `deltan ≤ 0` with bounding radius, z_prefilter),
collects (z_unit, L, q, d) and calls `SurrogateContactModel::query_overlap_batch` (one
`model.forward(position_z[n], quat[n,4])`). Results are stored per local atom
(`surrogate_batch_slot_[i]` → `surrogate_batch_sd_unit_/sd_phys_`); the contact loop reads them.
`query_overlap` (single) is kept for tests and diagnostics.

## run_031 integration (R04.2b-i, 2026-12-02)

**Files.**

| File | Change |
|---|---|
| `src/scaler_parser.{h,cpp}` | read `ss_model_record_v2` only; fields of Spec 00 R00.14 (incl. `ref` rows); `h_method` replaces `h_exact_method` |
| `src/surrogate_contact.h` | `load_model` validates the v2 contract; `query_batch` feeds `[n,5]` float64, reads the 4-tensor tuple; single `query_overlap` removed (only the batch path is used) |
| `src/surrogate_interface.h` | new `quat_multiply`, `wall_frame_rotation(d, Q)`; removed `h_exact_cube`, `contact_point_cube` (STOPGAP), `denormalize_signed_distance`, `prepare_input_tensor`; `ShapeGeometry` keeps bounding radius, inertia, volume factors only |
| `src/surrogate_validator.h` | raw-output/denormalization checks replaced by `validate_model_result(sd, cp)` |
| `src/fix_wall_gran.{h,cpp}` | batch stores sd and contact-point offset (world, physical) per query; contact loop uses them; STOPGAP block removed |
| `src/atom_vec_surrogate.cpp` | shape geometry selected by `h_method` |
| `SS_models/ss-cube-walls/` | `model.pt`, `scalers.dat`, `run.json` of run_031 |
| `tests/unit/*` | model test: `ref` rows (tol 1e-6), lever-arm table, side-wall vs floor equivalence; geometry test: wall-frame rotation |

**Algorithm (per step and wall, `surrogate_batch_query`).**
```
for each candidate i (same gates as before: group, bounding-sphere reach, z_unit <= z_prefilter):
    d   = unit(delta)                         # centre -> wall, world
    Q   = wall_frame_rotation(d)              # R(Q) d = -e_z ; identity for the floor
    q_w = canonical(normalize(Q ⊗ q_i))
    row = [z_unit, q_w]
(sd, cp) = model.forward([n,5] float64)        # one call
for each i: check finite; sd_phys = sd*L; cp_off = L * R(Q)^T cp   (world)
```
Contact loop: `deltan = sd_phys`; if contact: `sidata.contact_point = x_i + cp_off`.

`wall_frame_rotation`: `t = −e_z`; if `d·t > −1 + 1e-12`, `Q = normalize(1 + d·t, d × t)` (shortest
rotation); otherwise (ceiling, d = +e_z) `Q = (0, 1, 0, 0)` (180° about x). Deterministic.

**Design decisions.** Kept the batch (R04.2f) and the existing gates, so only the model call and
its post-processing change. The single-query function is removed instead of ported, because no
code path uses it (fewer contracts to keep in sync). The analytic cube functions are removed from
LIGGGHTS: with run_031 the geometry lives inside the model (rule 1).
