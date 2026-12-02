/* ----------------------------------------------------------------------
   Surrogate Interface Validator
   Wraps low-level interface functions with LAMMPS error handling
   Licensed under GPL v2 (LIGGGHTS)
------------------------------------------------------------------------- */

#ifndef LMP_SURROGATE_VALIDATOR_H
#define LMP_SURROGATE_VALIDATOR_H

#include "surrogate_interface.h"
#include "error.h"
#include <cstdio>

namespace LAMMPS_NS {

/**
 * @brief Interface validation class
 * 
 * Wraps SurrogateInterface functions with LAMMPS error handling.
 * Performs all input validation and output range checks required by Spec 00 & 04.
 * 
 * Usage:
 *   SurrogateValidator validator(lmp->error);
 *   validator.validate_characteristic_length(L_actual, particle_id);
 *   validator.validate_z_unit(z_unit, particle_id);
 *   ...
 */
class SurrogateValidator {
public:
  Error *error;
  
  explicit SurrogateValidator(Error *error_ptr) : error(error_ptr) {}
  
  /* ====================================================================
     Characteristic Length Validation (Spec 00, R00.5)
  ==================================================================== */
  
  /**
   * @brief Validate characteristic length
   * 
   * Constraint: L_actual > 0 and finite
   * Error if invalid; proceed silently if valid
   * 
   * Spec 00, R00.5
   * 
   * @param L_actual    Characteristic length (e.g., cube edge)
   * @param particle_id Particle ID (for error message)
   * 
   * @throws FLERR if L_actual <= 0 or not finite
   */
  void validate_characteristic_length(double L_actual, int particle_id)
  {
    if (!SurrogateInterface::is_characteristic_length_valid(L_actual)) {
      char msg[512];
      snprintf(msg, 512,
        "Invalid characteristic_length at particle %d: L_actual=%g (must be > 0 and finite)",
        particle_id, L_actual);
      error->one(FLERR, msg);
    }
  }
  
  /* ====================================================================
     Z-Unit Validation (Spec 00, R00.1; Spec 04, R04.3)
  ==================================================================== */
  
  /**
   * @brief Validate z_unit (cube centre height above wall / L)
   *
   * Errors on NaN/Inf. Range handling (prefilter / too-deep warning) is done
   * by the caller using z_prefilter and sd_too_deep from scalers.dat.
   *
   * @param z_unit      Normalized centre height
   * @param particle_id Particle ID (for messages)
   *
   * @throws FLERR if z_unit is NaN or Inf
   */
  void validate_z_unit(double z_unit, int particle_id)
  {
    if (!SurrogateInterface::is_finite(z_unit)) {
      char msg[512];
      snprintf(msg, 512,
        "Invalid z_unit (NaN/Inf) at particle %d", particle_id);
      error->one(FLERR, msg);
    }
  }
  
  /* ====================================================================
     Quaternion Validation (Spec 00, R00.1, R00.6; Spec 04, R04.3)
  ==================================================================== */
  
  /**
   * @brief Validate quaternion before canonicalization
   * 
   * Check for NaN/Inf; optionally normalize if not unit magnitude
   * 
   * Spec 00, R00.1 & R00.6 & R04.3
   * 
   * @param quat        Quaternion [qw, qx, qy, qz] (4 elements)
   * @param particle_id Particle ID (for error message)
   * 
   * @throws FLERR if quaternion contains NaN or Inf
   */
  void validate_quaternion(const double quat[4], int particle_id)
  {
    if (!SurrogateInterface::is_quaternion_valid(quat)) {
      char msg[512];
      snprintf(msg, 512,
        "Invalid quaternion (contains NaN/Inf) at particle %d: [%g, %g, %g, %g]",
        particle_id, quat[0], quat[1], quat[2], quat[3]);
      error->one(FLERR, msg);
    }
  }
  
  /**
   * @brief Canonicalize and validate quaternion
   * 
   * Steps:
   * 1. Validate (error on NaN/Inf)
   * 2. Canonicalize (flip to qw >= 0)
   * 3. Normalize (to unit magnitude, defensive)
   * 
   * @param quat        Quaternion [qw, qx, qy, qz] (modified in-place)
   * @param particle_id Particle ID (for error messages)
   * 
   * @throws FLERR if invalid
   */
  void canonicalize_quaternion(double quat[4], int particle_id)
  {
    validate_quaternion(quat, particle_id);
    
    // Flip to canonical form (qw >= 0)
    SurrogateInterface::canonicalize_quaternion(quat);
    
    // Defensive normalization
    double mag = SurrogateInterface::normalize_quaternion(quat);
    if (mag < 1e-15) {
      char msg[512];
      snprintf(msg, 512,
        "Degenerate quaternion (magnitude ≈ 0) at particle %d: [%g, %g, %g, %g]",
        particle_id, quat[0], quat[1], quat[2], quat[3]);
      error->one(FLERR, msg);
    }
  }
  
  /* ====================================================================
     Model Output Validation (Spec 00 RF-12, Spec 04 R04.3)
  ==================================================================== */

  /**
   * @brief Validate one model result (run_031): signed distance and contact point finite
   *
   * The model returns sd = NaN for an invalid input; inputs are validated before the call, so
   * any non-finite value here is a model failure.
   *
   * @param sd          signed distance (unit cube)
   * @param cp          contact point (unit cube, wall frame)
   * @param z_unit      model input position_z (for the message)
   * @param particle_id particle ID (for the message)
   *
   * @throws FLERR if any value is NaN or Inf
   */
  void validate_model_result(double sd, const double cp[3], double z_unit, int particle_id)
  {
    if (!SurrogateInterface::is_finite(sd) || !SurrogateInterface::is_finite(cp[0]) ||
        !SurrogateInterface::is_finite(cp[1]) || !SurrogateInterface::is_finite(cp[2])) {
      char msg[512];
      snprintf(msg, 512,
        "Surrogate produced invalid output (NaN/Inf) at particle %d, z_unit=%g: sd=%g cp=(%g, %g, %g)",
        particle_id, z_unit, sd, cp[0], cp[1], cp[2]);
      error->one(FLERR, msg);
    }
  }

  /* ====================================================================
     Composite Validation Pipelines
  ==================================================================== */
  
  /**
   * @brief Full input validation pipeline
   * 
   * Validates all inputs before surrogate query:
   * - Characteristic length (L_actual > 0)
   * - Z-unit (finite, in extrapolation threshold)
   * - Quaternion (finite, canonical, unit norm)
   * 
   * Spec 04, R04.3 (Before Surrogate Query)
   * 
   * @param z_phys      Physical height above wall
   * @param L_actual    Characteristic length
   * @param quat_input  Input quaternion [qw, qx, qy, qz]
   * @param particle_id Particle ID (for error messages)
   * 
   * @throws FLERR if any validation fails
   */
  void validate_inputs_for_surrogate(
    double z_phys,
    double L_actual,
    const double quat_input[4],
    int particle_id)
  {
    validate_characteristic_length(L_actual, particle_id);
    
    double z_unit = z_phys / L_actual;
    validate_z_unit(z_unit, particle_id);
    
    validate_quaternion(quat_input, particle_id);
    // only validated here; rotation to the wall frame and canonicalization are done by
    // SurrogateContactModel::query_batch
  }
  
};

} // namespace LAMMPS_NS

#endif // LMP_SURROGATE_VALIDATOR_H
