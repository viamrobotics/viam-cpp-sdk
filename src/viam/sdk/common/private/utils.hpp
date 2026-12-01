#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace viam {
namespace sdk {
namespace impl {

const char debug_map_key[] = "com.viam.debug_key_internal";

/// @brief Wrap a name in double quotes for an error message.
std::string in_quotes(const std::string& s);

/// @brief Read a whole file as bytes.
/// @return The contents, or nothing if the path cannot be opened or read, which includes a path
/// that names a directory.
std::optional<std::string> read_file(const std::filesystem::path& path);

}  // namespace impl
}  // namespace sdk
}  // namespace viam
