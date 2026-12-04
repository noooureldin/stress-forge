#pragma once

#include <string>
#include <vector>

namespace stressforge {
namespace paths {

std::string join(const std::string& left, const std::string& right);
std::string filename(const std::string& path);
std::string extension(const std::string& path);
std::string stem(const std::string& path);
std::string absolute(const std::string& path);
bool exists(const std::string& path);
bool is_directory(const std::string& path);
void create_directories(const std::string& path);
std::vector<std::string> files_with_extension(const std::string& directory,
                                              const std::string& suffix);
std::string make_temp_directory();
void remove_tree(const std::string& path);

}  // namespace paths
}  // namespace stressforge
