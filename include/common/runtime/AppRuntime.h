#pragma once

#include "common/runtime/CoordinatorThread.h"
#include "common/runtime/OwnerThread.h"
#include "common/runtime/WorkerDispatch.h"
#include "common/Executor.h"
#include "common/SerialExecutor.h"
#include "common/Logger.h"
#include "common/WorkerPool.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pp {

class ThreadRuntime;

struct AppRuntimeConfig {
  size_t worker_pool_threads = WorkerPool::kDefaultThreadCount;
  /** The owner threads to start (ids distinct and below kMaxOwnerThreads). */
  std::vector<OwnerThreadSpec> owners;
  /** Owner threads: Dedicated in the app, Manual in tests (drained by the caller). */
  OwnerThreadMode owner_threads = OwnerThreadMode::Dedicated;
  /** Names the calling OS thread (composition root passes platform `os::SetCurrentThreadName`). */
  std::function<void(const std::string& name)> name_thread;
};

/** Runtime config for tests: these owners in Manual mode (drained by the test). */
inline AppRuntimeConfig ManualOwnerRuntimeConfig(std::vector<OwnerThreadSpec> owners = {}) {
  AppRuntimeConfig config;
  config.owners = std::move(owners);
  config.owner_threads = OwnerThreadMode::Manual;
  return config;
}

/**
 * Process-wide application runtime: worker pool, coordinator, UI mailbox, and the owner threads the app
 * registers. Initialize once from the composition root. OS specifics (thread names) come in through
 * AppRuntimeConfig.
 */
class AppRuntime {
public:
  /** Soft process-exit budget after BeginShutdown (watchdog last resort). */
  static constexpr std::chrono::milliseconds kShutdownDeadlineBudget{3000};

  static void Initialize(const AppRuntimeConfig& config = {});
  static void Shutdown();
  static bool IsRunning();

  /**
   * Bind `Runtime.AppRuntime` (and parent `Runtime`). Idempotent.
   * Called from Initialize; also safe from tests / early BeginShutdown.
   */
  static void InitLogging();
  static logging::Logger& logger();

  /**
   * Mark app quit: bumps generation, records now+3s deadline, arms watchdog `_Exit`.
   * Idempotent. Call from the app's exit request and its shutdown.
   */
  static void BeginShutdown();
  static bool IsShuttingDown();
  static uint64_t ShutdownGeneration();
  static std::chrono::steady_clock::time_point ShutdownDeadline();

  /** Queued worker tasks across lanes (0 if runtime not running). */
  static size_t WorkerTotalQueuedCount();

  /**
   * Wait until work posted before the call has finished, so a component torn down after it is not
   * touched by that work:
   *  1. every Critical / Normal worker task posted before the call has finished (run to the end, its
   *     captures released) — not merely started: the lanes are priority lanes of one multi-threaded
   *     pool — and so has every Critical / Normal task those tasks posted while they ran, transitively;
   *  2. then each registered owner in id order has run what was queued on it before the barrier
   *     reached it (so what the workers above posted there), and the UI mailbox has run the barrier
   *     callback last (so the workers' and owners' replies to UI).
   * Work posted after the call began by anything else (other threads, timers, a worker task that is
   * not one of those above) is not waited for: a busy app cannot starve the drain. Background-lane
   * tasks (long blocking work) are not waited for. Pumps the UI mailbox and Manual owners on the
   * calling thread while it waits. Mechanism and argument: WorkerPool::CompletionBarrier.
   *
   * From a worker task: the calling task itself is not waited for (it cannot finish first), the work
   * it posted before the call is. Two worker tasks draining at once each wait for the other until
   * their budgets pass (false), and the earlier work needs a free pool thread: drain from the UI
   * thread or an owner where possible.
   * @return true if the barrier completed within budget; false once the budget passed first (earlier
   * work may still be running: do not free what it may touch).
   */
  static bool DrainWorkersThenUI(std::chrono::milliseconds budget = std::chrono::milliseconds(2000));

  // --- Teardown gate ---
  /**
   * Call before freeing objects that runtime tasks may reference (quit, profile reset).
   * Draining: queued work still runs and running tasks may post continuations, but new work
   * from outside (timer fires, mesh threads, fresh posts) is dropped; pumps the UI mailbox when
   * called on the UI thread; waits until no gated work is pending or running (bounded).
   * Then Closed: every queued/new post, UI task and one-shot timer no-ops.
   * @return false if work was still running at the budget — do not free what it may touch.
   */
  static bool QuiesceForTeardown(std::chrono::milliseconds budget);
  /** After teardown that keeps the process (profile reset): accept work again. Work posted
   * before the quiesce stays dead (epoch); repeating timers resume. */
  static void ReopenAfterTeardown();
  /** True between QuiesceForTeardown and ReopenAfterTeardown. */
  static bool IsTeardownQuiesced();
  /**
   * The gate's epoch: moves at ReopenAfterTeardown, and only there. A post accepted (or a
   * one-shot timer set) in epoch E that has not run by the time the epoch moves never runs.
   * A waiter reads it before posting and keeps it with what it waits for: a later read that
   * differs means the post is dead, for certain. Read before, not after: a reset in between
   * then makes a live post look dead (done again, harmlessly), never the other way round.
   * Quit does not move it (nothing waits then).
   */
  static uint64_t TeardownEpoch();

  // --- Main/UI mailbox (runtime_core; GUI drains each frame, headless lazy-inits) ---
  static void InitializeUI();
  static void ShutdownUI();
  /**
   * Every Post* below returns false when the task is refused: the gate Closed, or Draining and
   * posted from outside a gated task; for workers, the coordinator and owners also the runtime
   * down, and an owner unknown or stopped. It never runs. True: accepted; it runs unless a
   * teardown comes first (TeardownEpoch then moves).
   */
  static bool PostUI(std::function<void()> task);
  static bool PostUIFront(std::function<void()> task);
  static void RunUITasks();
  /** True when the UI mailbox has work — ProcessEvents must not power-save-wait. */
  static bool HasPendingUITasks();
  static bool CurrentlyOnUI();
  // Prefer Backend::RequestForceFrame (force_next_frame + WakeEventLoop) — not WakeEventLoop alone.
  static void SetUIWakeCallback(std::function<void()> callback);

  // --- Worker pool ---
  static bool PostWorker(WorkerLane lane, std::function<void()> task);
  static bool PostWorkerCritical(std::function<void()> task);
  static bool PostWorkerNormal(std::function<void()> task);
  static bool PostWorkerBackground(std::function<void()> task);

  template <typename Result>
  static void PostWorkerAndReply(WorkerLane lane, std::function<Result()> work, std::function<void(Result)> on_done) {
    // Through PostWorker so the teardown gate applies.
    PostWorker(lane, [work = std::move(work), on_done = std::move(on_done)]() mutable {
      Result result = work();
      if (on_done) {
        on_done(std::move(result));
      }
    });
  }

  template <typename Result>
  static void PostWorkerAndReplyOnUI(WorkerLane lane, std::function<Result()> work, std::function<void(Result)> reply) {
    PostWorker(lane, [work = std::move(work), reply = std::move(reply)]() mutable {
      Result result = work();
      PostUI([reply = std::move(reply), result = std::move(result)]() mutable { reply(std::move(result)); });
    });
  }

  /**
   * One worker lane as an executor, for libraries that take theirs from the host (a `work` or
   * `blocking` executor). Posts go through PostWorker: teardown-gated, dropped when not running.
   */
  static std::shared_ptr<pp::Executor> WorkerExecutor(WorkerLane lane);

  static void PauseWorkers();
  static void ResumeWorkers();
  static void PauseCoordinator();
  static void ResumeCoordinator();
  /** Pauses coordinator + worker pool (background / low-power). */
  static void PauseBackgroundWork();
  /** Resumes coordinator + worker pool. */
  static void ResumeBackgroundWork();

  // --- Coordinator (orchestration mailbox + timer wheel) ---
  static bool PostCoordinator(CoordinatorPriority priority, std::function<void()> task);
  static bool PostCoordinatorCritical(std::function<void()> task);
  static bool PostCoordinatorNormal(std::function<void()> task);
  static bool PostCoordinatorBackground(std::function<void()> task);
  static uint64_t ScheduleCoordinatorRepeating(std::chrono::milliseconds interval, std::function<void()> fn);
  static uint64_t ScheduleCoordinatorOneShot(std::chrono::milliseconds delay, std::function<void()> fn);
  static void CancelCoordinatorTimer(uint64_t timer_id);

  /** Override worker dispatch for unit tests (does not start a full runtime). */
  // --- Owner threads ---------------------------------------------------------------------------
  /** Post onto an owner (teardown-gated like every mailbox); dropped when the runtime is down. */
  static bool PostTo(OwnerThreadId owner, std::function<void()> task);
  /** Ahead of the owner's queued tasks. */
  static bool PostToFront(OwnerThreadId owner, std::function<void()> task);
  /** The owner exists (registered, runtime initialized and not shut down). */
  static bool HasOwner(OwnerThreadId owner);
  /**
   * Post onto the owner, or run inline when no owner exists (runtime not initialized — unit tests
   * without AppRuntime). For code migrating onto owners; prefer PostTo once the owner is certain.
   */
  static void PostToOwnerOrRun(OwnerThreadId owner, std::function<void()> task);
  /**
   * True inside the owner's tasks (Manual mode: while the driving thread drains it), and while a
   * RunAndWait caller stands in for the owner.
   */
  static bool CurrentlyOn(OwnerThreadId owner);
  /**
   * Run `task` on the owner and wait for it — for a component's lifecycle edges (build, rewire,
   * teardown) driven from another owner. Inline when already on the owner; when there is no owner
   * or the teardown gate drops the post, inline with the caller standing in for the owner
   * (`CurrentlyOn` is true for the task's duration). Manual mode drains the owner on the caller.
   * The owner must never wait on the caller (owners never block), so this cannot deadlock.
   */
  static void RunAndWait(OwnerThreadId owner, const std::function<void()>& task);
  /** Coordinator timer that posts `task` onto the owner. Cancel with CancelCoordinatorTimer. */
  static uint64_t ScheduleOn(OwnerThreadId owner, std::chrono::milliseconds delay, std::function<void()> task);
  /** Manual mode: run the owner's queue until empty (tests / harnesses). Returns tasks run. */
  static size_t RunOwnerTasks(OwnerThreadId owner);
  /** Manual mode: drain every owner until all are empty. */
  static size_t RunAllOwnerTasks();
  static bool OwnerThreadsManual();
  /**
   * Tests / harnesses on the UI thread: drain the UI mailbox and every Manual owner until both are
   * quiet (owner work posts UI replies and UI posts owner work).
   */
  static void RunUIAndOwnerTasks();
  /** Debug builds: abort with `where` when called off `owner` while owners run. Use PP_ASSERT_ON_OWNER. */
  static void AssertOn(OwnerThreadId owner, const char* where);
  /** The registered owner's name ("" when it is not registered). */
  static std::string OwnerName(OwnerThreadId owner);

  /**
   * Tests / harnesses without a transport: a serial lane standing in for a mesh's io lane (fake dial
   * registries), apart from the owners as the real lane is. In Manual mode it has no thread and is
   * drained with the owners (RunOwnerTasks / RunAllOwnerTasks / RunUIAndOwnerTasks); Dedicated, it
   * has its own. Timers fire on the coordinator (wall clock). Never used by the app.
   */
  static std::shared_ptr<pp::SerialExecutor> MakeLaneForTesting();

  static void InstallWorkerPoolForTesting(WorkerPool* pool);
  static void ClearWorkerPoolForTesting();
};

} // namespace pp

#ifdef NDEBUG
#define PP_ASSERT_ON_OWNER(owner) ((void)0)
#else
/** Owner-thread affinity check; no-op in release builds. */
#define PP_ASSERT_ON_OWNER(owner) ::pp::AppRuntime::AssertOn((owner), __func__)
#endif
