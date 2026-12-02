#include "app/loader.h"

#include "core/timer.h"
#include "model/folder_model.h"
#include "platform/wsl.h"

struct Loader {
    HWND notify = nullptr;
    HANDLE thread = nullptr;

    // Everything below is protected by `lock`.
    SRWLOCK lock = SRWLOCK_INIT;
    CONDITION_VARIABLE wake = CONDITION_VARIABLE_INIT;
    bool has_request = false;
    std::wstring request_path;      // the single request slot ("latest wins")
    std::wstring request_distro;    // non-empty: resolve this distro's home first, then list it
    uint32_t request_uid = 0;
    uint64_t request_generation = 0;
    bool busy = false;              // worker is listing/sorting `busy_generation`
    uint64_t busy_generation = 0;
    bool stop = false;
};

// True if the worker's current job is no longer wanted. Caller must hold the lock.
static bool superseded_locked(const Loader* l) { return l->has_request || l->stop; }

static DWORD WINAPI loader_main(void* arg) {
    Loader* l = (Loader*)arg;
    SetThreadDescription(GetCurrentThread(), L"ffm loader");

    for (;;) {
        AcquireSRWLockExclusive(&l->lock);
        while (!l->has_request && !l->stop) SleepConditionVariableSRW(&l->wake, &l->lock, INFINITE, 0);
        if (l->stop) {
            ReleaseSRWLockExclusive(&l->lock);
            break;
        }
        LoadResult* r = new LoadResult();
        r->path.swap(l->request_path);
        r->wsl_home_distro.swap(l->request_distro);
        const uint32_t uid = l->request_uid;
        r->generation = l->request_generation;
        l->has_request = false;
        l->busy = true;
        l->busy_generation = r->generation;
        ReleaseSRWLockExclusive(&l->lock);

        int64_t t0 = timer_now();
        // A WSL home first needs its path: reading /etc/passwd boots the distro if it's stopped.
        if (!r->wsl_home_distro.empty()) r->error = wsl_resolve_home(r->wsl_home_distro, uid, r->path);
        if (r->error == ERROR_SUCCESS) r->error = list_directory(r->path, r->entries);
        r->list_ms = timer_ms_since(t0);

        AcquireSRWLockExclusive(&l->lock);
        bool superseded = superseded_locked(l);
        ReleaseSRWLockExclusive(&l->lock);

        if (!superseded && r->error == ERROR_SUCCESS) {   // don't sort a result nobody wants
            int64_t t1 = timer_now();
            sort_entries(r->entries);
            r->sort_ms = timer_ms_since(t1);
        }

        AcquireSRWLockExclusive(&l->lock);
        l->busy = false;
        superseded = superseded_locked(l);
        ReleaseSRWLockExclusive(&l->lock);

        // After a successful post the UI thread owns `r`; we never touch it again.
        if (superseded || !PostMessageW(l->notify, WM_APP_LOAD_RESULT, 0, (LPARAM)r)) delete r;
    }
    return 0;
}

Loader* loader_start(HWND notify) {
    Loader* l = new Loader();
    l->notify = notify;
    l->thread = CreateThread(nullptr, 0, loader_main, l, 0, nullptr);
    if (!l->thread) {
        delete l;
        return nullptr;
    }
    return l;
}

void loader_request(Loader* l, const std::wstring& path, uint64_t generation) {
    loader_request_wsl_home(l, path, std::wstring(), 0, generation);
}

void loader_request_wsl_home(Loader* l, const std::wstring& root, const std::wstring& distro, uint32_t uid,
                             uint64_t generation) {
    AcquireSRWLockExclusive(&l->lock);
    l->request_path = root;   // replaced by the resolved home when `distro` is set
    l->request_distro = distro;
    l->request_uid = uid;
    l->request_generation = generation;
    l->has_request = true;
    // Abort the older job's blocking I/O. Safe to do under the lock: the worker can only
    // start a *new* job after taking the lock, so the I/O cancelled here belongs to the old one.
    if (l->busy && l->busy_generation < generation) CancelSynchronousIo(l->thread);
    ReleaseSRWLockExclusive(&l->lock);
    WakeConditionVariable(&l->wake);
}

void loader_stop(Loader* l) {
    if (!l) return;
    AcquireSRWLockExclusive(&l->lock);
    l->stop = true;
    if (l->busy) CancelSynchronousIo(l->thread);
    ReleaseSRWLockExclusive(&l->lock);
    WakeConditionVariable(&l->wake);

    if (WaitForSingleObject(l->thread, 500) == WAIT_OBJECT_0) {
        CloseHandle(l->thread);
        delete l;
    }
    // Otherwise the worker is stuck in a call that ignored cancellation. Leave it and
    // `l` alone (freeing `l` would crash it); process exit will end the thread.
}
