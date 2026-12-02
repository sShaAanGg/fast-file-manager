#include "app/app.h"

#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>

#include <memory>
#include <string>

#include "app/loader.h"
#include "app/pins_file.h"
#include "core/format.h"
#include "fs/path.h"
#include "model/folder_model.h"
#include "model/sidebar.h"
#include "platform/wsl.h"
#include "ui/main_window.h"

namespace {

constexpr UINT_PTR kLoadingTimer = 1;
constexpr UINT kLoadingDelayMs = 200;   // only show "Loading…" for navigations slower than this

struct App final : MainWindowListener {
    HWND main = nullptr;
    FolderModel model;
    History history;
    PinnedFolders pins;                 // saved in %APPDATA%\ffm\pinned.txt (decision 0006)
    std::vector<SidebarDistro> distros; // from the registry; home folders filled in lazily
    SidebarModel sidebar;
    Loader* loader = nullptr;

    uint64_t generation = 0;            // incremented by every navigation (decision 0002)
    NavKind pending_kind = NavKind::New;

    void navigate(const std::wstring& raw_path, NavKind kind);
    void navigate_wsl_home(size_t distro);
    void begin_navigation(NavKind kind);
    void apply_result(LoadResult* r);
    void update_chrome(bool update_address);
    void reload_distros();
    void rebuild_sidebar();
    void save_pins();

    // MainWindowListener
    void on_navigate_typed(const std::wstring& text) override;
    void on_back() override;
    void on_forward() override;
    void on_up() override;
    void on_refresh() override;
    void on_toggle_pin() override;
    void on_sidebar_activate(size_t item) override;
    void on_sidebar_unpin(size_t item) override;
    void on_activate_row(size_t index) override;
    void on_app_message(UINT msg, WPARAM wp, LPARAM lp) override;
    void on_timer(UINT_PTR id) override;
    void on_closing() override;
};

void App::navigate(const std::wstring& raw_path, NavKind kind) {
    std::wstring path;
    if (!path_normalize(raw_path, path)) {
        main_window_set_status(main, L"Not a valid path: " + raw_path);
        MessageBeep(MB_ICONWARNING);
        return;
    }
    begin_navigation(kind);
    loader_request(loader, path, generation);
}

// Opens a distro's home folder. The first time, the loader finds it in /etc/passwd, which boots
// the distro if it isn't running; the "Loading…" indicator covers that wait (decision 0006).
void App::navigate_wsl_home(size_t i) {
    if (i >= distros.size()) return;
    const SidebarDistro& d = distros[i];
    if (!d.home.empty()) {
        navigate(d.home, NavKind::New);
        return;
    }
    begin_navigation(NavKind::New);
    loader_request_wsl_home(loader, d.root, d.name, d.default_uid, generation);
    main_window_set_status(main, L"Finding the home folder of " + d.name + L"…");
}

void App::begin_navigation(NavKind kind) {
    generation++;
    pending_kind = kind;
    model.loading = true;
    SetTimer(main, kLoadingTimer, kLoadingDelayMs, nullptr);
}

void App::reload_distros() {
    std::vector<SidebarDistro> fresh;
    for (const WslDistro& w : wsl_list_distros()) {
        SidebarDistro d;
        d.name = w.name;
        d.default_uid = w.default_uid;
        d.root = wsl_root_path(w.name);
        for (const SidebarDistro& old : distros)   // keep homes already resolved this session
            if (old.name == d.name && old.default_uid == d.default_uid) d.home = old.home;
        fresh.push_back(d);
    }
    distros.swap(fresh);
}

void App::rebuild_sidebar() {
    sidebar_build(sidebar, pins, distros, model.path);
    main_window_sidebar_changed(main);
}

void App::save_pins() {
    if (!pins_save(pins)) main_window_set_status(main, L"Couldn't save the pinned folders.");
}

void App::apply_result(LoadResult* r) {
    std::unique_ptr<LoadResult> owned(r);   // we own every result we receive
    if (r->generation != generation) return;   // stale: the user has navigated elsewhere since

    KillTimer(main, kLoadingTimer);
    const bool was_showing_loading = model.show_loading;
    model.loading = false;
    model.show_loading = false;

    if (r->error == ERROR_SUCCESS) {
        if (!r->wsl_home_distro.empty()) {   // remember the resolved home for this session
            for (SidebarDistro& d : distros)
                if (d.name == r->wsl_home_distro) d.home = r->path;
            sidebar_build(sidebar, pins, distros, model.path);
        }
        history_commit(history, model.path, r->path, pending_kind);
        const bool new_folder = pending_kind != NavKind::Refresh || r->path != model.path;
        model.path = r->path;
        model.entries.swap(r->entries);
        model.state = FolderState::Loaded;
        model.error = 0;
        main_window_model_changed(main, new_folder);

        wchar_t timing[96];
        swprintf(timing, 96, L"    listed in %.1f ms, sorted in %.1f ms", r->list_ms, r->sort_ms);
        size_t n = model.entries.size();
        main_window_set_status(main, format_count(n) + (n == 1 ? L" item" : L" items") + timing);
        update_chrome(true);
        return;
    }

    const std::wstring reason = format_win32_error(r->error) + L" (" + std::to_wstring(r->error) + L")";
    const std::wstring message = r->wsl_home_distro.empty()
        ? L"Can't open \u201C" + r->path + L"\u201D: " + reason
        : L"Can't find the home folder of " + r->wsl_home_distro + L": " + reason;
    if (model.state == FolderState::Loaded) {
        // Keep showing the current folder; report the failure in the status line.
        // The address bar keeps what the user typed, so it can be corrected.
        MessageBeep(MB_ICONWARNING);
        if (was_showing_loading) main_window_model_changed(main, false);
    } else {
        model.state = FolderState::Error;
        model.error = r->error;
        model.error_path = r->path;
        model.entries.clear();
        main_window_model_changed(main, true);
    }
    main_window_set_status(main, message);
    update_chrome(false);
}

void App::update_chrome(bool update_address) {
    if (update_address) main_window_set_address(main, model.path);
    main_window_set_title(main, model.path.empty() ? std::wstring() : path_display_name(model.path));
    std::wstring parent;
    main_window_set_nav_state(main, !history.back.empty(), !history.forward.empty(),
                              !model.path.empty() && path_parent(model.path, parent));
    main_window_set_pin_state(main, model.state == FolderState::Loaded, pins_contains(pins, model.path));
    sidebar_set_current(sidebar, model.path);   // highlight the matching sidebar item
    main_window_sidebar_changed(main);
}

void App::on_navigate_typed(const std::wstring& text) {
    // Allow %USERPROFILE% and friends, like Explorer's address bar.
    DWORD need = ExpandEnvironmentStringsW(text.c_str(), nullptr, 0);
    std::wstring expanded(need ? need : 1, L'\0');
    if (need && ExpandEnvironmentStringsW(text.c_str(), &expanded[0], need)) expanded.resize(need - 1);
    else expanded = text;
    navigate(expanded, NavKind::New);
}

void App::on_back() {
    if (!history.back.empty()) navigate(history.back.back(), NavKind::Back);
}

void App::on_forward() {
    if (!history.forward.empty()) navigate(history.forward.back(), NavKind::Forward);
}

void App::on_up() {
    std::wstring parent;
    if (!model.path.empty() && path_parent(model.path, parent)) navigate(parent, NavKind::New);
}

void App::on_refresh() {
    reload_distros();   // distros installed/removed since startup appear on refresh (decision 0006)
    rebuild_sidebar();
    if (!model.path.empty()) navigate(model.path, NavKind::Refresh);
}

void App::on_toggle_pin() {
    if (model.state != FolderState::Loaded) return;
    const bool pinned = pins_toggle(pins, model.path);
    main_window_set_pin_state(main, true, pinned);
    main_window_set_status(main, (pinned ? L"Pinned " : L"Unpinned ") + model.path);
    save_pins();
    rebuild_sidebar();
}

void App::on_sidebar_activate(size_t item) {
    if (item >= sidebar.items.size()) return;
    const SidebarItem& it = sidebar.items[item];
    switch (it.kind) {
    case SidebarItemKind::Pinned:
    case SidebarItemKind::WslRoot: navigate(it.path, NavKind::New); break;
    case SidebarItemKind::WslHome: navigate_wsl_home(it.index); break;
    case SidebarItemKind::Heading: break;
    }
}

void App::on_sidebar_unpin(size_t item) {
    if (item >= sidebar.items.size() || sidebar.items[item].kind != SidebarItemKind::Pinned) return;
    const size_t i = sidebar.items[item].index;
    if (i >= pins.paths.size()) return;
    const std::wstring path = pins.paths[i];
    pins.paths.erase(pins.paths.begin() + i);
    save_pins();
    rebuild_sidebar();
    main_window_set_pin_state(main, model.state == FolderState::Loaded, pins_contains(pins, model.path));
    main_window_set_status(main, L"Unpinned " + path);
}

void App::on_activate_row(size_t index) {
    if (model.state != FolderState::Loaded || index >= model.entries.size()) return;
    const FileEntry& e = model.entries[index];
    if (entry_is_dir(e)) navigate(path_join(model.path, e.name), NavKind::New);
    else main_window_set_status(main, L"Opening files comes in a later milestone.");
}

void App::on_app_message(UINT msg, WPARAM, LPARAM lp) {
    if (msg == WM_APP_LOAD_RESULT) apply_result((LoadResult*)lp);
}

void App::on_timer(UINT_PTR id) {
    if (id != kLoadingTimer) return;
    KillTimer(main, kLoadingTimer);
    if (model.loading) {
        model.show_loading = true;
        main_window_model_changed(main, false);
        main_window_set_status(main, L"Loading\u2026");
    }
}

void App::on_closing() {
    loader_stop(loader);
    loader = nullptr;
}

std::wstring start_folder() {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring folder;
    if (argv && argc > 1) folder = argv[1];
    if (argv) LocalFree(argv);
    if (folder.empty()) {
        wchar_t profile[MAX_PATH];
        DWORD n = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
        folder = (n > 0 && n < MAX_PATH) ? profile : L"C:\\";
    }
    return folder;
}

}  // namespace

int app_run(HINSTANCE inst, int show) {
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);   // themed (v6) buttons and edit box, via the manifest

    App app;
    pins_load(app.pins);
    app.reload_distros();   // registry only: no distro is booted at startup (decision 0006)
    sidebar_build(app.sidebar, app.pins, app.distros, std::wstring());
    app.main = main_window_create(inst, &app, &app.model, &app.sidebar, show);
    if (!app.main) return 1;
    app.loader = loader_start(app.main);
    if (!app.loader) {
        DestroyWindow(app.main);
        return 1;
    }
    app.update_chrome(false);
    app.navigate(start_folder(), NavKind::New);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!main_window_pretranslate(app.main, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return (int)msg.wParam;
}
