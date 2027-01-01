#pragma once

#include "db.hpp"
#include <string>

std::string default_backup_path();
bool export_profile_backup(AppDatabase& db, const std::string& config_path,
                           const std::string& dest_tar_gz, std::string& out_err);
bool import_profile_backup(AppDatabase& db, const std::string& config_dir,
                           const std::string& src_tar_gz, std::string& out_err);
