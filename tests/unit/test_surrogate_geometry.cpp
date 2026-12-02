/**
 * @file test_surrogate_geometry.cpp
 * @brief Unit tests of the surrogate interface layer (Spec 05 RF-15, Spec 00 RF-9/RF-10).
 *
 * Covers: quaternion canonicalization, Hamilton product, the world -> wall-frame rotation
 * used to feed the run_031 model (floor, side walls, ceiling, generic direction) and the
 * shape-constant registry. The contact geometry itself (signed distance, contact point) is
 * evaluated inside the model and tested in test_surrogate_model.cpp.
 * No LibTorch needed (header-only functions).
 */
#include "surrogate_interface.h"
#include "test_check.h"

using namespace LAMMPS_NS::SurrogateInterface;

static void normalized(double q[4], double w, double x, double y, double z)
{
  const double n = std::sqrt(w*w + x*x + y*y + z*z);
  q[0] = w/n; q[1] = x/n; q[2] = y/n; q[3] = z/n;
}

static void rotate(const double q[4], const double v[3], double out[3])
{
  double R[3][3];
  rotation_matrix(q, R);
  for (int r = 0; r < 3; r++) out[r] = R[r][0]*v[0] + R[r][1]*v[1] + R[r][2]*v[2];
}

int main()
{
  const double tol = 1e-12;

  // --- canonicalization (RF-15): q and -q give the same canonical quaternion
  {
    double a[4], b[4];
    normalized(a, 0.9, 0.3, 0.2, 0.1);
    for (int k = 0; k < 4; k++) b[k] = -a[k];
    canonicalize_quaternion(a); canonicalize_quaternion(b);
    for (int k = 0; k < 4; k++) CHECK_NEAR(b[k], a[k], 0.0, "canonical(q) == canonical(-q)");
    CHECK_TRUE(a[0] >= 0.0, "canonical qw >= 0");
  }

  // --- Hamilton product: R(a ⊗ b) = R(a) R(b)
  {
    double a[4], b[4], c[4];
    normalized(a, 0.9, 0.3, 0.2, 0.1);
    normalized(b, 0.2, -0.5, 0.7, 0.4);
    quat_multiply(a, b, c);
    const double v[3] = {0.3, -1.2, 0.7};
    double t[3], u[3], w[3];
    rotate(b, v, t); rotate(a, t, u); rotate(c, v, w);
    for (int k = 0; k < 3; k++) CHECK_NEAR(w[k], u[k], tol, "R(a*b) v = R(a) R(b) v");
  }

  // --- wall-frame rotation (Spec 00 RF-9): R(Q) d = -e_z for every wall direction
  {
    const double s = 1.0 / std::sqrt(3.0);
    const double dirs[][3] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0},
                              {0, 1, 0}, {0, -1, 0}, {s, -s, s}, {0.6, 0.0, -0.8}};
    const char *names[] = {"floor", "ceiling", "+x wall", "-x wall", "+y wall", "-y wall",
                           "generic d", "tilted floor"};
    for (int i = 0; i < 8; i++) {
      double Q[4], m[3];
      wall_frame_rotation(dirs[i], Q);
      CHECK_NEAR(Q[0]*Q[0] + Q[1]*Q[1] + Q[2]*Q[2] + Q[3]*Q[3], 1.0, tol, "Q is a unit quaternion");
      rotate(Q, dirs[i], m);
      CHECK_NEAR(m[0], 0.0, tol, names[i]);
      CHECK_NEAR(m[1], 0.0, tol, names[i]);
      CHECK_NEAR(m[2], -1.0, tol, names[i]);
    }
    double Q[4];
    const double floor_d[3] = {0, 0, -1};
    wall_frame_rotation(floor_d, Q);
    CHECK_NEAR(Q[0], 1.0, 0.0, "floor: Q = identity (model input unchanged)");
  }

  // --- shape registry
  const ShapeGeometry *g = shape_geometry_for("analytical_rotation_matrix");
  CHECK_TRUE(g != nullptr, "cube geometry registered");
  if (g) {
    CHECK_NEAR(g->bounding_radius, std::sqrt(3.0)/2, 1e-15, "cube bounding radius");
    CHECK_NEAR(g->inertia_factor, 1.0/6.0, 1e-15, "cube inertia factor");
    CHECK_NEAR(g->volume_factor, 1.0, 0.0, "cube volume factor");
  }
  CHECK_TRUE(shape_geometry_for("unknown_method") == nullptr, "unknown h_method rejected");

  return TEST_RESULT();
}
