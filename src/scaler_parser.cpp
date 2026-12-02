/* ----------------------------------------------------------------------
   Implementation of the ss_model_record_v2 parser (Spec 00 R00.14)
   Licensed under GPL v2 (LIGGGHTS)
------------------------------------------------------------------------- */

#include "scaler_parser.h"
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <cmath>

using namespace LAMMPS_NS;

bool ScalerParser::string_to_double(const std::string& str, double& out_value) {
  try {
    size_t pos;
    out_value = std::stod(str, &pos);
    return pos == str.length();  // entire string must be consumed (stod also accepts "nan")
  } catch (...) {
    return false;
  }
}

bool ScalerParser::parse_line(const std::string& line,
                              std::string& key,
                              std::string& value) {
  size_t start = 0;
  while (start < line.length() && std::isspace((unsigned char)line[start])) start++;
  if (start >= line.length() || line[start] == '#') return false;

  size_t sep = start;
  while (sep < line.length() && !std::isspace((unsigned char)line[sep])) sep++;
  if (sep >= line.length()) return false;
  key = line.substr(start, sep - start);

  size_t val_start = sep;
  while (val_start < line.length() && std::isspace((unsigned char)line[val_start])) val_start++;
  if (val_start >= line.length()) return false;
  size_t val_end = line.length() - 1;
  while (val_end > val_start && std::isspace((unsigned char)line[val_end])) val_end--;
  value = line.substr(val_start, val_end - val_start + 1);
  return true;
}

bool ScalerParser::parse_file(const std::string& filepath,
                              ScalerRecord& rec,
                              std::string& error_message) {
  std::ifstream file(filepath);
  if (!file.is_open()) {
    error_message = std::string("Cannot open scalers file: ") + filepath;
    return false;
  }

  rec = ScalerRecord();
  rec.r_circ = rec.z_prefilter = rec.sd_too_deep = NAN;
  std::map<std::string, std::string> f;   // single-valued fields as read

  std::string line, key, value;
  while (std::getline(file, line)) {
    if (!parse_line(line, key, value)) continue;
    if (key == "ref") {
      std::istringstream is(value);
      std::array<double, 9> r;
      std::string tok;
      int k = 0;
      while (is >> tok && k < 9) {
        if (!string_to_double(tok, r[k])) { k = -1; break; }
        k++;
      }
      if (k != 9 || (is >> tok)) {
        error_message = "Invalid ref row (expected 9 numbers): " + value;
        return false;
      }
      rec.ref.push_back(r);
    } else {
      f[key] = value;
    }
  }

  // format first: a v1 (run_029) record is rejected explicitly
  if (!f.count("format")) { error_message = "Missing mandatory field: format"; return false; }
  rec.format = f["format"];
  if (rec.format != "ss_model_record_v2") {
    error_message = "Unknown format '" + rec.format +
      "' (expected 'ss_model_record_v2': a model returning sd and contact point, e.g. run_031;"
      " run_029 / v1 is supported only at git tag stopgap-baseline)";
    return false;
  }

  // string fields: presence + fixed contract values (Spec 00 R00.14, RF-11)
  struct S { const char *key; std::string *dst; const char *must; };
  const S strs[] = {
    {"run_id", &rec.run_id, nullptr},
    {"model_family", &rec.model_family, "geometric_baseline"},
    {"inputs", &rec.inputs, "position_z qw qx qy qz"},
    {"input_dtype", &rec.input_dtype, "float64"},
    {"outputs", &rec.outputs, "sd cp_x cp_y cp_z"},
    {"contact_point_frame", &rec.contact_point_frame, "wall_frame_relative_to_center"},
    {"contact_point_actual_conversion", &rec.contact_point_conversion, "cp_canonical_times_L_actual"},
    {"h_method", &rec.h_method, nullptr},
    {"model_sha256", &rec.model_sha256, nullptr},
  };
  for (const S &s : strs) {
    if (!f.count(s.key)) { error_message = std::string("Missing mandatory field: ") + s.key; return false; }
    *s.dst = f[s.key];
    if (s.must && *s.dst != s.must) {
      error_message = std::string("Field '") + s.key + "' is '" + *s.dst + "', the contract requires '" + s.must + "'";
      return false;
    }
    f.erase(s.key);
  }

  struct D { const char *key; double *dst; };
  const D dbls[] = {{"r_circ", &rec.r_circ}, {"z_prefilter", &rec.z_prefilter}, {"sd_too_deep", &rec.sd_too_deep}};
  for (const D &d : dbls) {
    if (!f.count(d.key)) { error_message = std::string("Missing mandatory field: ") + d.key; return false; }
    if (!string_to_double(f[d.key], *d.dst) || !std::isfinite(*d.dst)) {
      error_message = std::string("Invalid value of '") + d.key + "': " + f[d.key];
      return false;
    }
    f.erase(d.key);
  }

  f.erase("format");
  rec.optional_fields = f;
  return true;
}
