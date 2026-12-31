#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

namespace pp {

/**
 * Removes each of `paths` and everything under it, entry by entry: a folder's entries are listed first and removed
 * before the folder, and a link (a Windows junction too) is removed as itself, its target never touched. An empty or
 * missing path is already gone.
 *
 * What a wait can cure is tried again: on Windows a remove refused for a handle another program has open, and a folder
 * that has new entries since it was listed (they are listed and removed too). Every such entry of the call is tried
 * again together, in rounds 2, 4 … 64 ms apart as AtomicFileWrite's rename is: about 0.13 s at most for the whole
 * call, however many entries are held. A read-only file goes as any other; a refusal no wait can cure (no right to
 * remove) is not waited for.
 *
 * Returns how many files stayed: each file or link not removed, and one for each folder that could not be listed (what
 * is in it is not known). A folder that stayed is not counted otherwise, an empty one included.
 *
 * For trees that only this user's programs write: the entries are listed before they are removed, so another writer
 * swapping a folder for a link in between could turn a remove elsewhere. Logs nothing and throws nothing but
 * std::bad_alloc.
 */
std::size_t RemoveFiles(const std::vector<std::filesystem::path>& paths);

} // namespace pp
