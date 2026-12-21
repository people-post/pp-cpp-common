// The replay a fuzz target builds into where libFuzzer is not used (cmake/PpFuzz.cmake; pp-specs cpp-source-layout
// CS027): each file named, or under a directory named, goes to the target once, in path order.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

namespace {

bool ReadAll(const std::filesystem::path& path, std::vector<uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return false;
  }
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return !in.bad();
}

} // namespace

int main(int argc, char** argv) {
  std::vector<std::filesystem::path> files;
  for (int i = 1; i < argc; ++i) {
    const std::filesystem::path root(argv[i]);
    std::error_code error;
    if (std::filesystem::is_directory(root, error)) {
      for (const auto& entry : std::filesystem::recursive_directory_iterator(root, error)) {
        if (entry.is_regular_file(error)) {
          files.push_back(entry.path());
        }
      }
    } else {
      files.push_back(root);
    }
    if (error) {
      std::fprintf(stderr, "cannot list %s: %s\n", argv[i], error.message().c_str());
      return 2;
    }
  }
  std::sort(files.begin(), files.end());

  // The empty input first, as libFuzzer does.
  static const uint8_t kNone = 0;
  LLVMFuzzerTestOneInput(&kNone, 0);

  std::vector<uint8_t> bytes;
  for (const auto& file : files) {
    // Named before it runs: a fault ends the process, and the last name shown is the input.
    std::fprintf(stderr, "%s\n", file.string().c_str());
    std::fflush(stderr);
    if (!ReadAll(file, bytes)) {
      std::fprintf(stderr, "cannot read %s\n", file.string().c_str());
      return 2;
    }
    // An empty vector's data() may be null; a target is handed a valid pointer.
    LLVMFuzzerTestOneInput(bytes.empty() ? &kNone : bytes.data(), bytes.size());
  }
  std::fprintf(stderr, "%zu inputs replayed\n", files.size());
  return 0;
}
