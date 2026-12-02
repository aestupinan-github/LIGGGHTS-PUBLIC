/**
 * @file test_surrogate_model.cpp
 * @brief Unit test: run_031 through LibTorch and SurrogateContactModel::query_batch
 *        (Spec 05 RF-18, Spec 00 R00.11–R00.15, Spec 04 R04.2b-i).
 *
 * 1. Model record (scalers.dat v2) parses and has the contract values.
 * 2. The 11 reference rows of scalers.dat (training-team values, one row per call) are
 *    reproduced by the raw model (tol 1e-6; observed 3.1e-8 on this machine).
 * 3. query_batch (the path LIGGGHTS uses): lever-arm table of Spec 04 R04.2b, contact point on
 *    the wall plane, scaling by L, and the same contact seen from a side wall / the ceiling as
 *    from the floor (wall-frame rotation, Spec 00 RF-9).
 * argv[1] = path to SS_models/ss-cube-walls (model.pt, scalers.dat).
 */
#include <torch/script.h>
#include <string>
#include "surrogate_contact.h"
#include "test_check.h"

using namespace LAMMPS_NS;
using namespace LAMMPS_NS::SurrogateInterface;

static void normalized(double q[4], double w, double x, double y, double z)
{
  const double n = std::sqrt(w*w + x*x + y*y + z*z);
  q[0] = w/n; q[1] = x/n; q[2] = y/n; q[3] = z/n;
}

int main(int argc, char **argv)
{
  if (argc < 2) { std::printf("usage: %s <SS_models/ss-cube-walls>\n", argv[0]); return 2; }
  const std::string dir = argv[1];

  // --- 1. model record
  ScalerRecord rec; std::string err;
  if (!ScalerParser::parse_file(dir + "/scalers.dat", rec, err)) {
    std::printf("FAIL cannot parse scalers.dat: %s\n", err.c_str()); return 1;
  }
  CHECK_TRUE(rec.run_id == "run_031", "run_id run_031");
  CHECK_TRUE(rec.model_sha256 == "a15655591c1cec19c9eb96bb44f3e106427cb6d66fcf897a73b2101861123320", "model_sha256");
  CHECK_NEAR(rec.r_circ, std::sqrt(3.0)/2, 1e-15, "r_circ");
  CHECK_TRUE(rec.ref.size() == 11, "11 reference rows");

  // --- 2. raw model vs reference rows (one row per call, float64)
  torch::jit::script::Module m = torch::jit::load(dir + "/model.pt");
  m.eval();
  for (size_t i = 0; i < rec.ref.size(); i++) {
    const auto &r = rec.ref[i];
    torch::NoGradGuard g;
    torch::Tensor x = torch::tensor({r[0], r[1], r[2], r[3], r[4]}, torch::kFloat64).reshape({1, 5});
    auto el = m.forward({x}).toTuple()->elements();
    char name[64];
    for (int k = 0; k < 4; k++) {
      const double v = el[k].toTensor().item<double>();
      snprintf(name, 64, "ref row %zu output %d", i, k);
      if (std::isnan(r[5 + k])) CHECK_TRUE(std::isnan(v), name);
      else CHECK_NEAR(v, r[5 + k], 1e-6, name);
    }
  }

  // --- 3. query_batch (LIGGGHTS path): floor, L = 1
  SurrogateContactModel scm(nullptr);
  scm.model = m;
  scm.scaler_record = rec;
  scm.model_loaded_ = true;

  struct Case { const char *name; double w, x, y, z, lever; };
  const double t = std::acos(1/std::sqrt(3.0));
  const Case cases[] = {   // Spec 04 R04.2b lever-arm table
    {"face",          1, 0, 0, 0, 0.0},
    {"edge 45",       std::cos(M_PI/8), std::sin(M_PI/8), 0, 0, 0.0},
    {"corner diag",   std::cos(t/2), std::sin(t/2)/std::sqrt(2.0), -std::sin(t/2)/std::sqrt(2.0), 0, 0.0},
    {"edge 30",       std::cos(M_PI/12), std::sin(M_PI/12), 0, 0, 0.18301},
    {"generic tilt",  0.9, 0.3, 0.2, 0.1, 0.25918},
  };
  const int n = 5;
  double z[n], L[n], q[n][4], d[n][3], sdu[n], sdp[n], cp[n][3];
  int id[n];
  const double h_lowest[n] = {0.5, std::sqrt(2.0)/2, std::sqrt(3.0)/2, 0.68301, 0.82632};
  for (int i = 0; i < n; i++) {
    normalized(q[i], cases[i].w, cases[i].x, cases[i].y, cases[i].z);
    z[i] = h_lowest[i] - 0.005;        // ~0.005 L penetration
    L[i] = 1.0; d[i][0] = 0; d[i][1] = 0; d[i][2] = -1; id[i] = i + 1;
  }
  scm.query_batch(n, z, L, q, d, id, 0, sdu, sdp, cp);
  for (int i = 0; i < n; i++) {
    CHECK_NEAR(sdu[i], -0.005, 2e-4, cases[i].name);                       // model accuracy ~1e-4
    CHECK_NEAR(std::hypot(cp[i][0], cp[i][1]), cases[i].lever, 2e-4, cases[i].name);
    CHECK_NEAR(cp[i][2], -z[i], 1e-12, "contact point on the wall plane");
  }

  // gap: no contact point
  {
    double zz = 0.6, LL = 1.0, qq[1][4] = {{1, 0, 0, 0}}, dd[1][3] = {{0, 0, -1}}, s1, s2, c[1][3];
    int ii = 1;
    scm.query_batch(1, &zz, &LL, qq, dd, &ii, 0, &s1, &s2, c);
    CHECK_TRUE(s1 > 0.0, "gap: sd > 0");
    CHECK_NEAR(std::fabs(c[0][0]) + std::fabs(c[0][1]) + std::fabs(c[0][2]), 0.0, 0.0, "gap: contact point zero");
  }

  // scaling by L (Constitution rule 9): L = 0.01 -> sd and cp scale by 0.01. Compared with a
  // one-row call at L = 1: the float32 network gives batch-size dependent round-off (~4e-8),
  // so the same batch size is used for both.
  {
    double zz = z[4], L1 = 1.0, L2 = 0.01, a1, a2, b1, b2, ca[1][3], cb[1][3];
    int ii = 1;
    scm.query_batch(1, &zz, &L1, &q[4], &d[4], &ii, 0, &a1, &a2, ca);
    scm.query_batch(1, &zz, &L2, &q[4], &d[4], &ii, 0, &b1, &b2, cb);
    CHECK_NEAR(b1, a1, 0.0, "sd_unit independent of L");
    CHECK_NEAR(b2, a1 * 0.01, 1e-18, "sd_phys = sd_unit * L");
    for (int k = 0; k < 3; k++) CHECK_NEAR(cb[0][k], ca[0][k] * 0.01, 1e-18, "cp scales with L");
    CHECK_NEAR(a1, sdu[4], 1e-7, "one-row vs batched call (float32 round-off)");
  }

  // same contact seen from other walls (wall-frame rotation, Spec 00 RF-9): for a wall with
  // direction d2, rotate the floor configuration by G = Q(d2)^-1. The model then receives
  // exactly the floor input, so the signed distance must be identical and the contact point
  // must be the floor contact point rotated by G (checks frame and sign conventions exactly).
  {
    const double s3 = 1.0 / std::sqrt(3.0);
    const double walls[][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {s3, -s3, s3}};
    const char *names[] = {"+x wall", "-x wall", "+y wall", "-y wall", "ceiling", "generic wall"};
    for (int w = 0; w < 6; w++) {
      double Q[4], G[4], RG[3][3];
      wall_frame_rotation(walls[w], Q);
      G[0] = Q[0]; G[1] = -Q[1]; G[2] = -Q[2]; G[3] = -Q[3];
      rotation_matrix(G, RG);
      double q2[n][4], d2[n][3], s1[n], s2[n], c2[n][3];
      for (int i = 0; i < n; i++) {
        quat_multiply(G, q[i], q2[i]);
        for (int r = 0; r < 3; r++) d2[i][r] = walls[w][r];
      }
      scm.query_batch(n, z, L, q2, d2, id, 0, s1, s2, c2);
      for (int i = 0; i < n; i++) {
        CHECK_NEAR(s1[i], sdu[i], 1e-12, names[w]);
        for (int r = 0; r < 3; r++) {
          const double expect = RG[r][0]*cp[i][0] + RG[r][1]*cp[i][1] + RG[r][2]*cp[i][2];
          CHECK_NEAR(c2[i][r], expect, 1e-12, names[w]);
        }
        // contact point lies on the wall plane: (cp . d2) = distance centre -> wall
        const double along = c2[i][0]*walls[w][0] + c2[i][1]*walls[w][1] + c2[i][2]*walls[w][2];
        CHECK_NEAR(along, z[i], 1e-12, "contact point on that wall plane");
      }
    }
  }
  return TEST_RESULT();
}
