/* ----------------------------------------------------------------------
   Surrogate Contact Model Manager
   Loads the surrogate model (run_031) and evaluates signed distance + contact point
   Licensed under GPL v2 (LIGGGHTS)
------------------------------------------------------------------------- */

#ifndef LMP_SURROGATE_CONTACT_H
#define LMP_SURROGATE_CONTACT_H

#include <memory>
#include <vector>
#include <torch/torch.h>
#include <torch/script.h>

#include "surrogate_interface.h"
#include "surrogate_validator.h"
#include "surrogate_path_resolver.h"
#include "scaler_parser.h"
#include "error.h"

namespace LAMMPS_NS {

/**
 * @brief Manages surrogate model loading and inference for wall contacts
 *
 * **Model contract (run_031, geometric_baseline; Spec 00 R00.11–R00.15, verified 2026-12-02):**
 * - Input  x[B,5] float64 = [position_z, qw, qx, qy, qz]: cube centre distance to the wall / L,
 *   orientation in the model's wall frame (wall below the centre, centre -> wall = -e_z).
 * - Output tuple (sd[B], cp_x[B], cp_y[B], cp_z[B]) float64, units of L:
 *   sd > 0 gap, < 0 penetration; cp = contact point relative to the centre in the wall frame,
 *   on the wall plane (cp_z = -position_z), zero when sd >= 0.
 * - Signed distance and contact point come from the same call (Constitution rule 1).
 *
 * Read-only after load_model(); model loaded once at init (Constitution rule 3).
 */
class SurrogateContactModel {
public:
  Error *error;

  torch::jit::script::Module model;   ///< loaded TorchScript model
  ScalerRecord scaler_record;         ///< parsed scalers.dat (ss_model_record_v2)
  std::string loaded_shape_name;      ///< shape this model is trained for
  std::string model_file_path;        ///< for diagnostics
  std::string scaler_file_path;       ///< for diagnostics
  bool model_loaded_;                 ///< model successfully loaded?

  SurrogateValidator validator;

  /**
   * @brief Constructor
   *
   * @param error_ptr LIGGGHTS error handler
   */
  explicit SurrogateContactModel(Error *error_ptr)
    : error(error_ptr), model_loaded_(false), validator(error_ptr) {}

  ~SurrogateContactModel() = default;

  /**
   * @brief Load the surrogate model and its record for a shape
   *
   * Resolves SS_models/<shape>-walls, loads model.pt with torch::jit::load and parses and
   * validates scalers.dat (format v2 only, Spec 00 R00.14 / RF-11).
   *
   * @param shape_name shape identifier (e.g. "ss-cube")
   *
   * @throws FLERR if the model is not found, cannot be loaded, or its record is invalid
   */
  void load_model(const char *shape_name)
  {
#ifdef SURROGATE_ACTIVE_FLAG
    if (!shape_name || strlen(shape_name) == 0)
      error->one(FLERR, "Surrogate model: shape_name is empty");
    loaded_shape_name = std::string(shape_name);

    SurrogatePathResolver path_resolver;
    model_file_path = path_resolver.resolve_model_path(shape_name);
    scaler_file_path = path_resolver.resolve_scaler_path(shape_name);

    std::string parse_error;
    if (!ScalerParser::parse_file(scaler_file_path, scaler_record, parse_error)) {
      char msg[1024];
      snprintf(msg, 1024, "Invalid surrogate model record for shape '%s':\n  File: %s\n  Error: %s",
               shape_name, scaler_file_path.c_str(), parse_error.c_str());
      error->one(FLERR, msg);
    }
    try {
      model = torch::jit::load(model_file_path);
      model.eval();
    }
    catch (const std::exception &e) {
      char msg[1024];
      snprintf(msg, 1024, "Failed to load surrogate model for shape '%s':\n  Model: %s\n  Error: %s",
               shape_name, model_file_path.c_str(), e.what());
      error->one(FLERR, msg);
    }
    model_loaded_ = true;
#endif
  }

  /**
   * @brief Batched query: signed distance and contact point for n wall contacts, ONE model call
   *
   * For each query the orientation is rotated into the model's wall frame (Spec 00 RF-9),
   * canonicalized and normalized (RF-10); the contact point is rotated back to the world frame
   * and both results are scaled by L (Spec 00 R00.13). Batched per step and wall (R04.2f).
   *
   * @param n           number of queries
   * @param z_unit      [n] centre distance to the wall / L
   * @param L_actual    [n] characteristic length (cube edge)
   * @param quat        [n][4] particle orientation [qw, qx, qy, qz], world frame (any sign, any norm)
   * @param dir_wall    [n][3] unit vectors centre -> wall (world frame)
   * @param particle_id [n] particle IDs (error messages)
   * @param step        time step (error messages)
   * @param sd_unit_out [n] output: signed distance, units of L (> 0 gap, < 0 penetration)
   * @param sd_phys_out [n] output: physical signed distance (LIGGGHTS deltan)
   * @param cp_off_out  [n][3] output: contact point minus particle centre, world frame, physical
   *                    units (zero when sd >= 0)
   *
   * @throws FLERR on invalid inputs, non-finite results or inference failure
   */
  void query_batch(int n, const double *z_unit, const double *L_actual,
                   const double (*quat)[4], const double (*dir_wall)[3],
                   const int *particle_id, int step,
                   double *sd_unit_out, double *sd_phys_out, double (*cp_off_out)[3])
  {
#ifdef SURROGATE_ACTIVE_FLAG
    if (n <= 0) return;
    std::vector<double> x(5 * (size_t)n);
    std::vector<double> Qs(4 * (size_t)n);
    for (int i = 0; i < n; i++) {
      validator.validate_inputs_for_surrogate(z_unit[i] * L_actual[i], L_actual[i], quat[i], particle_id[i]);
      double *Q = &Qs[4*i];
      SurrogateInterface::wall_frame_rotation(dir_wall[i], Q);
      double qw[4];
      SurrogateInterface::quat_multiply(Q, quat[i], qw);
      SurrogateInterface::canonicalize_quaternion(qw);
      SurrogateInterface::normalize_quaternion(qw);
      x[5*i] = z_unit[i];
      for (int k = 0; k < 4; k++) x[5*i + 1 + k] = qw[k];
    }
    try {
      torch::Tensor in = torch::from_blob(x.data(), {n, 5}, torch::kFloat64);
      std::vector<torch::jit::IValue> args{in};
      c10::intrusive_ptr<c10::ivalue::Tuple> out;
      {
        torch::NoGradGuard no_grad;
        out = model.forward(args).toTuple();
      }
      const auto &el = out->elements();
      if (el.size() != 4)
        error->one(FLERR, "Surrogate model returned a tuple of wrong size (expected sd, cp_x, cp_y, cp_z)");
      torch::Tensor t[4];
      for (int k = 0; k < 4; k++) t[k] = el[k].toTensor().to(torch::kFloat64).reshape({-1}).contiguous();
      const double *sd = t[0].data_ptr<double>(), *cx = t[1].data_ptr<double>(),
                   *cy = t[2].data_ptr<double>(), *cz = t[3].data_ptr<double>();
      for (int i = 0; i < n; i++) {
        const double cp[3] = {cx[i], cy[i], cz[i]};
        validator.validate_model_result(sd[i], cp, z_unit[i], particle_id[i]);
        sd_unit_out[i] = sd[i];
        sd_phys_out[i] = sd[i] * L_actual[i];
        // wall frame -> world: v_world = R(Q)^T v_wall
        double R[3][3];
        SurrogateInterface::rotation_matrix(&Qs[4*i], R);
        for (int r = 0; r < 3; r++)
          cp_off_out[i][r] = L_actual[i] * (R[0][r]*cp[0] + R[1][r]*cp[1] + R[2][r]*cp[2]);
      }
    }
    catch (const std::exception &e) {
      char msg[1024];
      snprintf(msg, 1024, "Surrogate batched inference failed (%d queries) at step %d, shape '%s':\n  Error: %s",
               n, step, loaded_shape_name.c_str(), e.what());
      error->one(FLERR, msg);
    }
#else
    error->one(FLERR, "Surrogate contact requires ENABLE_SURROGATE=ON at compile time");
#endif
  }

  /**
   * @brief Check if the model is loaded and ready
   *
   * @return true if successfully loaded
   */
  bool is_loaded() const
  {
    return model_loaded_;
  }

  /**
   * @brief Shape name this model is trained for (from the folder SS_models/<shape>-walls)
   *
   * @return shape name
   */
  const std::string& get_shape_name() const
  {
    return loaded_shape_name;
  }
};

} // namespace LAMMPS_NS

#endif // LMP_SURROGATE_CONTACT_H
