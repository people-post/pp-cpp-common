#pragma once

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <system_error>
#include <vector>

namespace pp::internal {

/** The remove of one entry: std::filesystem::remove's shape. */
using RemoveOne = std::function<void(const std::filesystem::path& path, std::error_code& ec)>;

/**
 * pp::RemoveFiles with its waits and removes given: `wait` is called in place of each sleep between rounds, and
 * `remove` (std::filesystem::remove when empty) for each entry.
 */
std::size_t RemoveFiles(const std::vector<std::filesystem::path>& paths,
                        const std::function<void(std::chrono::milliseconds)>& wait, const RemoveOne& remove = {});

} // namespace pp::internal
