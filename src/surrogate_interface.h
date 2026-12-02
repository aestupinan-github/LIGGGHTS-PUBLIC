/* ----------------------------------------------------------------------
   Surrogate Interface Contract Implementation
   Spec 00: interface between the ML model (run_031) and the LIGGGHTS contact calculation
   Licensed under GPL v2 (LIGGGHTS)
------------------------------------------------------------------------- */

#ifndef LMP_SURROGATE_INTERFACE_H
#define LMP_SURROGATE_INTERFACE_H

#include <cmath>
#include <cstring>

namespace LAMMPS_NS {
namespace SurrogateInterface {

/* =====================================================================
   Quaternions and rotations (convention [qw, qx, qy, qz], body-to-world,
   same as MathExtraLiggghtsNonspherical::quat_to_mat and the model)
===================================================================== */

/**
 * @brief Rotation matrix R(q) for q = [qw, qx, qy, qz]
 *
 * @param quat Unit quaternion [qw, qx, qy, qz]
 * @param R    Output 3x3 rotation matrix (body -> world)
 */
inline void rotation_matrix(const double quat[4], double R[3][3])
{
  const double w = quat[0], x = quat[1], y = quat[2], z = quat[3];
  R[0][0] = 1 - 2*(y*y + z*z); R[0][1] = 2*(x*y - z*w);     R[0][2] = 2*(x*z + y*w);
  R[1][0] = 2*(x*y + z*w);     R[1][1] = 1 - 2*(x*x + z*z); R[1][2] = 2*(y*z - x*w);
  R[2][0] = 2*(x*z - y*w);     R[2][1] = 2*(y*z + x*w);     R[2][2] = 1 - 2*(x*x + y*y);
}

/**
 * @brief Hamilton product c = a ⊗ b (rotation b first, then a)
 *
 * @param a first quaternion [qw, qx, qy, qz]
 * @param b second quaternion [qw, qx, qy, qz]
 * @param c output a ⊗ b (may not alias a or b)
 */
inline void quat_multiply(const double a[4], const double b[4], double c[4])
{
  c[0] = a[0]*b[0] - a[1]*b[1] - a[2]*b[2] - a[3]*b[3];
  c[1] = a[0]*b[1] + a[1]*b[0] + a[2]*b[3] - a[3]*b[2];
  c[2] = a[0]*b[2] - a[1]*b[3] + a[2]*b[0] + a[3]*b[1];
  c[3] = a[0]*b[3] + a[1]*b[2] - a[2]*b[1] + a[3]*b[0];
}

/**
 * @brief Rotation from the world frame into the model's wall frame (Spec 00 RF-9)
 *
 * The model (run_031) is trained for a floor: the wall lies below the centre, i.e. the
 * direction centre -> wall is -e_z. For a wall with direction d (unit, centre -> wall) this
 * returns the quaternion Q with R(Q) d = -e_z (shortest rotation; Q = identity for the floor).
 * For d = +e_z (ceiling) the shortest rotation is not unique; Q = 180 deg about x is used.
 * Deterministic. Particle orientation in the wall frame: q_wall = Q ⊗ q; a wall-frame vector v
 * goes back to the world frame as R(Q)^T v.
 *
 * @param d unit vector from the particle centre toward the wall (world frame)
 * @param Q output unit quaternion [qw, qx, qy, qz]
 */
inline void wall_frame_rotation(const double d[3], double Q[4])
{
  // t = -e_z ; Q = normalize(1 + d.t, d x t)
  const double dot = -d[2];
  if (dot > -1.0 + 1e-12) {
    double q[4] = {1.0 + dot, -d[1], d[0], 0.0};   // d x (0,0,-1) = (-d_y, d_x, 0)
    const double n = std::sqrt(q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]);
    for (int k = 0; k < 4; k++) Q[k] = q[k] / n;
  } else {
    Q[0] = 0.0; Q[1] = 1.0; Q[2] = 0.0; Q[3] = 0.0;
  }
}

/* =====================================================================
   Per-shape constants (Spec 03 R03.9)
   With run_031 the contact geometry (signed distance, contact point) is evaluated inside the
   model. LIGGGHTS keeps only the shape constants it needs for neighbour search, mass and
   inertia. New shapes add a new entry, never cube formulas at the call site.
===================================================================== */

/**
 * @brief Shape-dependent constants (unit size L = 1)
 */
struct ShapeGeometry {
  const char *name;            ///< identifier, matches scalers.dat h_method
  double bounding_radius;      ///< circumscribed radius / L (corner reach)
  double inertia_factor;       ///< k_I in I = k_I m L^2 (isotropic shapes only)
  double volume_factor;        ///< k_V in V = k_V L^3
};

/// Cube (run_031, h_method analytical_rotation_matrix)
static const ShapeGeometry SHAPE_CUBE = {
  "analytical_rotation_matrix",
  0.86602540378443864676,      // sqrt(3)/2
  1.0 / 6.0,                   // solid cube: I = m L^2 / 6 about any centroidal axis
  1.0
};

/**
 * @brief Select the shape constants from the scalers.dat h_method field
 *
 * @param h_method value of the h_method field
 *
 * @return pointer to the shape constants, or nullptr if unknown
 */
inline const ShapeGeometry *shape_geometry_for(const char *h_method)
{
  if (h_method && std::strcmp(h_method, SHAPE_CUBE.name) == 0)
    return &SHAPE_CUBE;
  return nullptr;
}

/* =====================================================================
   Quaternion canonicalization and checks (Spec 00 R00.6, Constitution rule 10)
===================================================================== */

/**
 * @brief Canonicalize quaternion to qw >= 0 (flip all components if qw < 0)
 *
 * @param quat Quaternion [qw, qx, qy, qz], modified in place
 */
inline void canonicalize_quaternion(double quat[4])
{
  if (quat[0] < 0.0) {
    quat[0] = -quat[0];
    quat[1] = -quat[1];
    quat[2] = -quat[2];
    quat[3] = -quat[3];
  }
}

/**
 * @brief Check that all quaternion components are finite
 *
 * @param quat Quaternion [qw, qx, qy, qz]
 *
 * @return true if all components are finite
 */
inline bool is_quaternion_valid(const double quat[4])
{
  for (int i = 0; i < 4; i++)
    if (!std::isfinite(quat[i])) return false;
  return true;
}

/**
 * @brief Normalize quaternion to unit magnitude
 *
 * @param quat Quaternion [qw, qx, qy, qz], modified in place
 *
 * @return magnitude before normalization; 0 (quat unchanged) if the magnitude is < 1e-15
 */
inline double normalize_quaternion(double quat[4])
{
  const double mag = std::sqrt(quat[0]*quat[0] + quat[1]*quat[1] + quat[2]*quat[2] + quat[3]*quat[3]);
  if (mag < 1e-15) return 0.0;
  for (int k = 0; k < 4; k++) quat[k] /= mag;
  return mag;
}

/**
 * @brief Check that a value is finite
 *
 * @param value value to check
 *
 * @return true if finite (not NaN, not Inf)
 */
inline bool is_finite(double value)
{
  return std::isfinite(value);
}

/**
 * @brief Check the characteristic length: L_actual > 0 and finite
 *
 * @param L_actual characteristic length
 *
 * @return true if valid
 */
inline bool is_characteristic_length_valid(double L_actual)
{
  return (L_actual > 0.0 && std::isfinite(L_actual));
}

} // namespace SurrogateInterface
} // namespace LAMMPS_NS

#endif // LMP_SURROGATE_INTERFACE_H
