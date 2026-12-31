#include "common/RemoveFiles.h"

#include "internal/FileRetry.h"
#include "internal/RemoveFiles.h"

#include <system_error>
#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace pp {
namespace internal {
namespace {

constexpr std::size_t kNoParent = static_cast<std::size_t>(-1);

struct Entry {
  std::filesystem::path path;
  std::size_t parent = kNoParent;
  bool folder = false;
  /** A folder whose entries could not all be listed: what is in it is not known. */
  bool unlisted = false;
  /** Entries in this folder not yet removed or given up on. */
  std::size_t open_children = 0;
  /** Neither removed nor given up on yet. */
  bool open = true;
  /** Given up on: still there. */
  bool stayed = false;
  bool child_stayed = false;
};

/** The entries folder `i` holds now, appended; false when the folder could not be listed (whole). */
bool ListFolder(std::vector<Entry>& entries, const std::size_t i) {
  std::error_code ec;
  std::filesystem::directory_iterator it(entries[i].path, ec);
  for (const std::filesystem::directory_iterator end; !ec && it != end; it.increment(ec)) {
    std::error_code child_ec;
    const std::filesystem::file_status child = it->symlink_status(child_ec);
    // A link, a junction and anything that could not be looked at are removed as themselves, never entered.
    entries.push_back(Entry{it->path(), i, !child_ec && std::filesystem::is_directory(child)});
    ++entries[i].open_children;
  }
  return !ec;
}

/** Folder `i`'s entries, and theirs, each folder before its entries (a parent's index is below its children's). */
void ListUnder(std::vector<Entry>& entries, const std::size_t first) {
  for (std::size_t i = first; i < entries.size(); ++i) {
    if (entries[i].folder && !ListFolder(entries, i)) {
      entries[i].unlisted = true;
    }
  }
}

void ListRoot(const std::filesystem::path& root, std::vector<Entry>& entries) {
  if (root.empty()) {
    return;
  }
  std::error_code ec;
  const std::filesystem::file_status status = std::filesystem::symlink_status(root, ec);
  if (status.type() == std::filesystem::file_type::not_found) {
    return;
  }
  entries.push_back(Entry{root, kNoParent, std::filesystem::is_directory(status)});
  ListUnder(entries, entries.size() - 1);
}

/** A folder refused for what is still in it. */
bool NotEmpty(const std::error_code& ec) {
#if defined(_WIN32)
  if (ec.category() == std::system_category() && static_cast<unsigned long>(ec.value()) == ERROR_DIR_NOT_EMPTY) {
    return true;
  }
#endif
  return ec == std::errc::directory_not_empty || ec == std::errc::file_exists;
}

/** The remove of `entry` was refused for a handle another program has open, which a wait can cure. */
bool Held(const Entry& entry, const std::error_code& ec) {
#if defined(_WIN32)
  if (ec.category() != std::system_category()) {
    return false;
  }
  const auto error = static_cast<unsigned long>(ec.value());
  if (error == ERROR_ACCESS_DENIED) {
    // A read-only file is removed as any other; should a library refuse it, no wait would cure that.
    const DWORD attributes = GetFileAttributesW(entry.path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY) != 0) {
      return false;
    }
  }
  return TransientFileError(error);
#else
  (void)entry;
  (void)ec;
  return false;
#endif
}

void Close(std::vector<Entry>& entries, Entry& entry, const bool stayed) {
  entry.open = false;
  entry.stayed = stayed;
  if (entry.parent != kNoParent) {
    Entry& parent = entries[entry.parent];
    --parent.open_children;
    parent.child_stayed = parent.child_stayed || stayed;
  }
}

} // namespace

std::size_t RemoveFiles(const std::vector<std::filesystem::path>& paths,
                        const std::function<void(std::chrono::milliseconds)>& wait, const RemoveOne& remove) {
  std::vector<Entry> entries;
  for (const std::filesystem::path& path : paths) {
    ListRoot(path, entries);
  }
  for (int retry = 0;; ++retry) {
    bool held = false;
    // Children before their folder: every child's index is above its folder's.
    for (std::size_t i = entries.size(); i-- > 0;) {
      Entry& entry = entries[i];
      if (!entry.open || entry.open_children > 0) {
        continue;
      }
      std::error_code ec;
      if (remove) {
        remove(entry.path, ec);
      } else {
        std::filesystem::remove(entry.path, ec);
      }
      if (ec && Held(entry, ec)) {
        held = true;
        continue;
      }
      if (ec && entry.folder && !entry.child_stayed && NotEmpty(ec)) {
        // Something came into the folder after it was listed, or (on Windows) a file removed while another handle had
        // it open keeps its name until that handle closes: list it again, and try its new entries next round.
        const std::size_t first_new = entries.size();
        const bool listed = ListFolder(entries, i);
        ListUnder(entries, first_new);
        if (!listed) {
          entries[i].unlisted = true;
        }
        // What the listing found, even part of the folder before it failed, gets its round.
        if (listed || entries.size() > first_new) {
          held = true;
          continue;
        }
      }
      Close(entries, entries[i], static_cast<bool>(ec));
    }
    if (!held || retry >= kFileRetries) {
      break;
    }
    wait(FileRetryWait(retry));
  }
  for (std::size_t i = entries.size(); i-- > 0;) {
    if (entries[i].open) {
      Close(entries, entries[i], true);
    }
  }
  std::size_t stayed = 0;
  for (const Entry& entry : entries) {
    if (entry.stayed && (!entry.folder || entry.unlisted)) {
      ++stayed;
    }
  }
  return stayed;
}

} // namespace internal

std::size_t RemoveFiles(const std::vector<std::filesystem::path>& paths) {
  return internal::RemoveFiles(paths, [](const std::chrono::milliseconds wait) { std::this_thread::sleep_for(wait); });
}

} // namespace pp
