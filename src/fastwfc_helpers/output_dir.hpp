#pragma once

#include <string>

namespace fastwfc_helpers {

/**
 * Create and return output directory: <repo_root>/_output/<YYYYMMDD_HHMMSS>/
 * Repo root: REPO_ROOT compile define, or current working directory.
 * Prints absolute path to stdout.
 */
std::string make_output_dir();

} // namespace fastwfc_helpers
