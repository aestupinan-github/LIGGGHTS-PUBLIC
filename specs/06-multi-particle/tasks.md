# Tasks: Multi-Particle Surrogate Test

## Status

Completed (2026-11-18)

- [x] **T1. Input with 125 cubes, 6 walls, placeholder pair contact documented.** RF-1, RF-4
- [x] **T2. Fix bugs exposed by the test** (grow(), pair normal, initial overlaps). RF-1, RF-2
- [x] **T3. Serial run: 125 particles kept, E_tot never above E₀, no sd_too_deep warning.** RF-1, RF-2
  - Result: E_tot 0.1227 → 0.0244 J (monotone at thermo resolution), 1.76 s for 30 000 steps.
- [x] **T4. MPI 2 and 4 ranks.** RF-3
  - np2 identical to np1 at every thermo row; np4 identical up to step 10 230, then round-off
    (~1e-11) growth from a different reduction order, max |Δz_c| 1.9e-6 m, |ΔE| 1.1e-5 J at
    30 000 steps (chaotic many-body dynamics). Same seen with pair contacts switched off.
- [x] **T5. CTest regression `surrogate_regression_pour_125_cubes`.** RF-5
- [x] **T5b. Performance vs superquadric (report §3.8, Fig. 7).** Superquadric twin input
  `test_cases/superquadric_reference/sq_pour_125_cubes.in`; serial: surrogate 1.73 s, SQ 20.51 s
  (85 % SQ cube–cube contact), SQ + sphere pair 1.52 s; wall contact 1.58 vs 0.99–2.53 s.
- [x] **T5c. Re-run with run_031 (2026-12-02).** 125 kept, no energy gain, np2 = np1, np4 identical
  until step 11 000; references np1/np2/np4 regenerated; wall contact 1.59 → 9.63 s (run_031 cost).
- [ ] **T6. (future)** Replace the placeholder pair contact by a surrogate cube–cube model (Spec 04 R04.7)
  and remove the temporary normal fix in `src/pair_gran_base.h` (`PLACEHOLDER (Spec 04 R04.7)`).
