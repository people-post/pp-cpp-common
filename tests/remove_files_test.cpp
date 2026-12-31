#include "common/RemoveFiles.h"

#include "internal/RemoveFiles.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <gtest/gtest.h>
#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <cstdlib>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;

class RemoveFilesTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = fs::temp_directory_path() /
           ("pp_remove_files_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "_" +
            std::to_string(reinterpret_cast<uintptr_t>(this)));
    fs::remove_all(dir_);
    fs::create_directories(dir_);
  }

  void TearDown() override {
    std::error_code ec;
    fs::remove_all(dir_, ec);
  }

  static void Touch(const fs::path& path, const std::string& body = "x") {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << body;
  }

  /** RemoveFiles with its waits counted, not slept. */
  std::size_t Remove(const std::vector<fs::path>& paths) {
    return pp::internal::RemoveFiles(paths, [this](const milliseconds wait) { waits_.push_back(wait); });
  }

  fs::path dir_;
  std::vector<milliseconds> waits_;
};

TEST_F(RemoveFilesTest, ATreeGoesWholeAndSoDoesEachPathOfTheCall) {
  const fs::path root = dir_ / "root";
  Touch(root / "a.txt");
  Touch(root / "sub" / "b.txt");
  Touch(root / "sub" / "deeper" / "c.txt");
  fs::create_directories(root / "empty");
  const fs::path lone = dir_ / "lone.txt";
  Touch(lone);

  EXPECT_EQ(Remove({root, lone}), 0u);
  EXPECT_FALSE(fs::exists(root));
  EXPECT_FALSE(fs::exists(lone));
  EXPECT_TRUE(waits_.empty());
}

TEST_F(RemoveFilesTest, AnEmptyOrMissingPathIsAlreadyGone) {
  EXPECT_EQ(Remove({fs::path{}, dir_ / "missing", dir_ / "missing" / "deeper"}), 0u);
  EXPECT_EQ(pp::RemoveFiles({}), 0u);
  EXPECT_TRUE(waits_.empty());
  EXPECT_TRUE(fs::exists(dir_));
}

#if !defined(_WIN32)

/** Puts a folder's rights back when the test ends, so TearDown can remove it. */
class RightsBack {
public:
  RightsBack(fs::path path, const fs::perms rights) : path_(std::move(path)), rights_(rights) {}
  ~RightsBack() {
    std::error_code ec;
    fs::permissions(path_, rights_, ec);
  }
  RightsBack(const RightsBack&) = delete;
  RightsBack& operator=(const RightsBack&) = delete;

private:
  fs::path path_;
  fs::perms rights_;
};

TEST_F(RemoveFilesTest, ALinkIsRemovedAsItselfAndItsTargetStays) {
  const fs::path outside = dir_ / "outside";
  Touch(outside / "folder" / "kept.txt");
  Touch(outside / "kept.txt");
  const fs::path root = dir_ / "root";
  fs::create_directories(root);
  fs::create_directory_symlink(outside / "folder", root / "to_folder");
  fs::create_symlink(outside / "kept.txt", root / "to_file");
  fs::create_symlink(outside / "nothing_there", root / "dangling");
  const fs::path root_link = dir_ / "root_link";
  fs::create_directory_symlink(outside / "folder", root_link);

  EXPECT_EQ(Remove({root, root_link}), 0u);
  EXPECT_FALSE(fs::exists(fs::symlink_status(root)));
  EXPECT_FALSE(fs::exists(fs::symlink_status(root_link)));
  EXPECT_TRUE(fs::exists(outside / "folder" / "kept.txt"));
  EXPECT_TRUE(fs::exists(outside / "kept.txt"));
}

TEST_F(RemoveFilesTest, AFolderWithoutTheRightToWriteKeepsWhatIsInIt) {
  if (::geteuid() == 0) {
    GTEST_SKIP() << "a user who may remove anything: the premise cannot hold";
  }
  const fs::path root = dir_ / "root";
  const fs::path locked = root / "locked";
  Touch(locked / "one.txt");
  Touch(locked / "two.txt");
  fs::create_directories(locked / "empty");
  Touch(root / "free.txt");
  fs::permissions(locked, fs::perms::owner_read | fs::perms::owner_exec);
  const RightsBack back(locked, fs::perms::owner_all);
  // The premise: nothing in the folder can be removed.
  std::error_code premise;
  fs::remove(locked / "one.txt", premise);
  ASSERT_EQ(premise, std::errc::permission_denied);

  // The two files; the empty folder and the folders kept by what is in them are not counted.
  EXPECT_EQ(Remove({root}), 2u);
  EXPECT_TRUE(waits_.empty());
  EXPECT_FALSE(fs::exists(root / "free.txt"));
  EXPECT_TRUE(fs::exists(locked / "one.txt"));
  EXPECT_TRUE(fs::exists(locked / "two.txt"));
  EXPECT_TRUE(fs::exists(locked / "empty"));
}

TEST_F(RemoveFilesTest, AFolderThatCannotBeListedCountsAsOne) {
  if (::geteuid() == 0) {
    GTEST_SKIP() << "a user who may remove anything: the premise cannot hold";
  }
  const fs::path root = dir_ / "root";
  const fs::path hidden = root / "hidden";
  Touch(hidden / "one.txt");
  Touch(hidden / "two.txt");
  Touch(root / "free.txt");
  fs::permissions(hidden, fs::perms::owner_write | fs::perms::owner_exec);
  const RightsBack back(hidden, fs::perms::owner_all);
  // The premise: the folder cannot be listed.
  std::error_code premise;
  fs::directory_iterator listing(hidden, premise);
  ASSERT_EQ(premise, std::errc::permission_denied);

  EXPECT_EQ(Remove({root}), 1u);
  EXPECT_TRUE(waits_.empty());
  EXPECT_FALSE(fs::exists(root / "free.txt"));
  EXPECT_TRUE(fs::exists(hidden));
}

TEST_F(RemoveFilesTest, AFolderThatCannotBeListedAgainCountsAsOne) {
  if (::geteuid() == 0) {
    GTEST_SKIP() << "a user who may remove anything: the premise cannot hold";
  }
  const fs::path root = dir_ / "root";
  const fs::path sub = root / "sub";
  Touch(sub / "a.txt");
  const RightsBack back(sub, fs::perms::owner_all);
  // After sub was listed, an entry comes in and sub loses the right to be read.
  const auto remove = [&](const fs::path& path, std::error_code& ec) {
    if (path == sub / "a.txt") {
      Touch(sub / "late.txt");
      fs::permissions(sub, fs::perms::owner_write | fs::perms::owner_exec);
    }
    fs::remove(path, ec);
  };

  EXPECT_EQ(pp::internal::RemoveFiles({root}, [this](const milliseconds wait) { waits_.push_back(wait); }, remove), 1u);
  EXPECT_TRUE(waits_.empty());
  EXPECT_TRUE(fs::exists(sub));
  EXPECT_FALSE(fs::exists(sub / "a.txt"));
}

#endif

TEST_F(RemoveFilesTest, AFolderWithNewEntriesSinceItWasListedIsListedAgain) {
  const fs::path root = dir_ / "root";
  const fs::path sub = root / "sub";
  Touch(sub / "a.txt");
  // Entries come into sub after it was listed: as its one listed file is removed.
  const auto remove = [&](const fs::path& path, std::error_code& ec) {
    if (path == sub / "a.txt") {
      Touch(sub / "late.txt");
      Touch(sub / "later" / "b.txt");
    }
    fs::remove(path, ec);
  };

  EXPECT_EQ(pp::internal::RemoveFiles({root}, [this](const milliseconds wait) { waits_.push_back(wait); }, remove), 0u);
  EXPECT_EQ(waits_, std::vector<milliseconds>{milliseconds(2)});
  EXPECT_FALSE(fs::exists(root));
}

#if defined(_WIN32)

/** A file held open without FILE_SHARE_DELETE, as a reader or a scanner may hold it; closed when it goes. */
class Held {
public:
  explicit Held(const fs::path& path)
      : handle_(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr)) {}
  ~Held() { Close(); }
  Held(const Held&) = delete;
  Held& operator=(const Held&) = delete;
  bool Open() const { return handle_ != INVALID_HANDLE_VALUE; }
  void Close() {
    if (handle_ != INVALID_HANDLE_VALUE) {
      CloseHandle(handle_);
      handle_ = INVALID_HANDLE_VALUE;
    }
  }

private:
  HANDLE handle_;
};

const std::vector<milliseconds> kOneRoundOfWaits{milliseconds(2),  milliseconds(4),  milliseconds(8),
                                                 milliseconds(16), milliseconds(32), milliseconds(64)};

TEST_F(RemoveFilesTest, AHeldFileStaysAfterOneRoundOfWaitsAndGoesOnceLetGo) {
  const fs::path root = dir_ / "root";
  Touch(root / "held.txt");
  Touch(root / "free.txt");
  Touch(root / "sub" / "x.txt");
  Held held(root / "held.txt");
  ASSERT_TRUE(held.Open());

  EXPECT_EQ(Remove({root}), 1u);
  EXPECT_EQ(waits_, kOneRoundOfWaits);
  EXPECT_TRUE(fs::exists(root / "held.txt"));
  EXPECT_FALSE(fs::exists(root / "free.txt"));
  EXPECT_FALSE(fs::exists(root / "sub"));

  held.Close();
  waits_.clear();
  EXPECT_EQ(Remove({root}), 0u);
  EXPECT_TRUE(waits_.empty());
  EXPECT_FALSE(fs::exists(root));
}

TEST_F(RemoveFilesTest, AFileLetGoDuringTheWaitsGoes) {
  const fs::path root = dir_ / "root";
  Touch(root / "held.txt");
  Held held(root / "held.txt");
  ASSERT_TRUE(held.Open());

  const std::size_t stayed = pp::internal::RemoveFiles({root}, [&](const milliseconds wait) {
    waits_.push_back(wait);
    held.Close();
  });
  EXPECT_EQ(stayed, 0u);
  EXPECT_EQ(waits_, std::vector<milliseconds>{milliseconds(2)});
  EXPECT_FALSE(fs::exists(root));
}

TEST_F(RemoveFilesTest, TwentyHeldFilesShareOneRoundOfWaits) {
  const fs::path root = dir_ / "root";
  std::vector<std::unique_ptr<Held>> held;
  for (int i = 0; i < 20; ++i) {
    const fs::path file = root / ("held" + std::to_string(i) + ".txt");
    Touch(file);
    held.push_back(std::make_unique<Held>(file));
    ASSERT_TRUE(held.back()->Open());
  }

  // Six waits for the call, not six for each file (120).
  EXPECT_EQ(Remove({root}), 20u);
  EXPECT_EQ(waits_, kOneRoundOfWaits);
}

TEST_F(RemoveFilesTest, AReadOnlyFileGoesWithoutAWait) {
  const fs::path root = dir_ / "root";
  const fs::path file = root / "read_only.txt";
  Touch(file);
  ASSERT_TRUE(SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_READONLY));

  EXPECT_EQ(Remove({root}), 0u);
  EXPECT_TRUE(waits_.empty());
  EXPECT_FALSE(fs::exists(root));
}

TEST_F(RemoveFilesTest, AJunctionIsRemovedAsItselfAndItsTargetStays) {
  const fs::path outside = dir_ / "outside";
  Touch(outside / "kept.txt");
  const fs::path root = dir_ / "root";
  fs::create_directories(root);
  const fs::path junction = root / "junction";
  const std::string command = "mklink /J \"" + junction.string() + "\" \"" + outside.string() + "\" >nul";
  ASSERT_EQ(std::system(command.c_str()), 0);
  // The premise: the junction leads to the folder.
  ASSERT_TRUE(fs::exists(junction / "kept.txt"));

  EXPECT_EQ(Remove({root}), 0u);
  EXPECT_FALSE(fs::exists(fs::symlink_status(root)));
  EXPECT_TRUE(fs::exists(outside / "kept.txt"));
}

#endif

} // namespace
