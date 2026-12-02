/* ----------------------------------------------------------------------
   Parser for the ss_model_record_v2 model record (scalers.dat)
   Licensed under GPL v2 (LIGGGHTS)
------------------------------------------------------------------------- */

#ifndef LMP_SCALER_PARSER_H
#define LMP_SCALER_PARSER_H

#include <string>
#include <vector>
#include <map>
#include <array>

namespace LAMMPS_NS {

/**
 * @brief Parsed representation of scalers.dat, format ss_model_record_v2 (Spec 00 R00.14)
 *
 * Model record of a surrogate that returns the signed distance and the contact point from
 * one call (run_031, family geometric_baseline). Only v2 is accepted.
 */
struct ScalerRecord {
  std::string format;                    ///< must be "ss_model_record_v2"
  std::string run_id;                    ///< training run identifier (e.g. run_031)
  std::string model_family;              ///< must be "geometric_baseline"
  std::string inputs;                    ///< must be "position_z qw qx qy qz"
  std::string input_dtype;               ///< must be "float64"
  std::string outputs;                   ///< must be "sd cp_x cp_y cp_z"
  std::string contact_point_frame;       ///< must be "wall_frame_relative_to_center"
  std::string contact_point_conversion;  ///< must be "cp_canonical_times_L_actual"
  std::string h_method;                  ///< shape geometry identifier (cube: analytical_rotation_matrix)
  std::string model_sha256;              ///< checksum of model.pt (printed at load)
  double r_circ;                         ///< circumradius / L
  double z_prefilter;                    ///< position_z above which no contact is possible
  double sd_too_deep;                    ///< sd below which the model extrapolates (warning)
  /// reference rows: position_z qw qx qy qz sd cp_x cp_y cp_z (unit test)
  std::vector<std::array<double, 9> > ref;

  /// all other fields, kept for diagnostics / forward compatibility
  std::map<std::string, std::string> optional_fields;
};

/**
 * @brief Parser for ss_model_record_v2 files
 *
 * ASCII, one "key value" pair per line, '#' starts a comment. Repeated "ref" lines are
 * collected in ScalerRecord::ref.
 */
class ScalerParser {
 public:
  /**
   * @brief Parse and validate scalers.dat
   *
   * Every field of Spec 00 R00.14 must be present and, where the contract fixes it, have the
   * contract value (Spec 00 RF-11).
   *
   * @param filepath      full path to scalers.dat
   * @param out_record    output structure with parsed values
   * @param error_message if parsing fails: diagnostic naming the field
   * @return true if parse and validation succeeded, false otherwise
   */
  static bool parse_file(const std::string& filepath,
                         ScalerRecord& out_record,
                         std::string& error_message);

 private:
  /**
   * @brief Split one line into key and value
   *
   * @param line  input line
   * @param key   output: first token
   * @param value output: rest of the line, trimmed
   * @return false for empty/comment lines or lines without value
   */
  static bool parse_line(const std::string& line,
                         std::string& key,
                         std::string& value);

  /**
   * @brief Strict string to double conversion (whole string must be consumed; "nan" allowed)
   *
   * @param str       input string
   * @param out_value output value
   * @return true on success
   */
  static bool string_to_double(const std::string& str, double& out_value);
};

}  // namespace LAMMPS_NS

#endif  // LMP_SCALER_PARSER_H
