# 0002. List folders on a dedicated worker thread, deliver results in one message

- **Status:** Accepted
- **Date:** 2026-12-02
- **Decided by:** project architect

## Context

Opening a folder means: list it (`list_directory()`), sort it, hand it to the list view. Listing is
usually 1–8 ms, but some paths are much slower:

| Situation | Typical listing time |
|---|---|
| Local SSD, warm cache | 1–8 ms |
| WSL folder, first visit | ~50 ms (measured) |
| WSL distro not yet running | 1–5 s |
| Spun-down external HDD | 1–3 s |
| Network share over VPN | 100 ms to several seconds |
| Unreachable network path | 20–60 s before Windows gives up |

If the UI thread waits for the listing, the window freezes and, after about 5 s, Windows marks it
"(Not Responding)". All Direct2D drawing happens on the UI thread
([0001](0001-custom-direct2d-file-list.md)), so the UI thread must never block on the file system.

## Options considered

**Where listing runs**

- **A. On the UI thread.** Simplest, but the window freezes on every slow path.
- **B. On a background thread, results posted to the UI thread (chosen).**

**2a. Which kind of worker** (if B)

- **(i) One dedicated worker thread with a request queue (chosen).** Full control over priority,
  naming, ordering and skipping stale requests; one thread to inspect in a debugger or profiler.
  Costs: we write the queue, wake-up and shutdown code, and one stuck request blocks the ones behind it.
- (ii) A new thread per navigation. Simplest code, but no limit on thread count and unmanaged shutdown.
- (iii) The Windows thread pool. Least code, and blocked jobs don't delay others, but less direct
  control over threads and ordering. This was the recommendation during discussion.

**2b. How results are delivered**

- **(i) One message per folder, shaped for chunking later (chosen).**
- (ii) Chunks as they are listed. First rows appear sooner on huge slow folders, but rows move under
  the cursor, the scrollbar keeps changing, and there are more states to test.
- (iii) Hybrid: one message if listing finishes within ~100 ms, otherwise chunks in arrival order and
  a single sort at the end.

## Decision

1. Folder listing runs on **one dedicated, long-lived worker thread** owned by the app.
2. The UI thread sends requests `{ path, generation }` through a queue the worker owns. The worker
   lists and sorts, then sends the result back with `PostMessage` to the main window.
3. Each navigation increments a **generation counter**. The UI discards any result whose generation
   isn't the current one, and the worker may skip queued requests that are already stale
   ("latest wins").
4. A result is **owned by whoever holds it**: once the worker posts it, the worker never touches it
   again. The UI thread frees it.
5. Each folder is delivered as **one message** carrying `{ generation, entries, is_final }`. For now
   `is_final` is always `true`; chunked delivery (option 2b-iii) can be added later without changing
   the message shape or the UI code that receives it.

## Consequences

- **The UI never blocks on the file system.** Drawing and input stay responsive on every path.
- **We own the threading code:** the request queue, the wake-up mechanism, thread naming
  (`SetThreadDescription`) and an orderly shutdown. It must be small and well tested; ASan in the
  debug build helps catch ownership mistakes.
- **Known weakness: head-of-line blocking.** While the worker is stuck on a slow or unreachable path,
  later requests wait behind it. Mitigations to design during Milestone 2:
  - skip stale queued requests (part of the decision above);
  - when a newer request arrives while the worker is busy, abort the stuck call with
    `CancelSynchronousIo` on the worker thread;
  - as a last resort, a watchdog that abandons a thread stuck past a timeout and starts a fresh one.
- **Shutdown must not hang** on a stuck listing: signal the worker to stop, wait briefly, then exit
  regardless.
- **Icon and thumbnail loading** will need concurrency of its own; how that is done (more dedicated
  threads or a pool) is a separate, later decision.
- **The UI must show a loading state** between navigation and result, and an error state if listing
  fails.
