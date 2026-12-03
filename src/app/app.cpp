#include "app/app.h"

#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>

#include <memory>
#include <string>
#include <utility>

#include "app/loader.h"
#include "app/pins_file.h"
#include "core/format.h"
#include "fs/path.h"
#include "model/navigator.h"
#include "model/places.h"
#include "platform/wsl.h"
#include "ui/main_window.h"

// The coordinator (decision 0009). Navigation (model/navigator) and places (model/places) never
// call each other or the window; every event follows the same steps here:
//
//   window event -> call navigator_* / places_* -> act on what they return (send the load
//   request, save the pins, tell the other module) -> sync_screen()

namespace {

constexpr UINT_PTR kLoadingTimer = 1;
constexpr UINT kLoadingDelayMs = 200;   // only show "Loading…" for navigations slower than this

struct App final : MainWindowListener {
    HWND main = nullptr;
    Navigator nav;
    Places places;
    Loader* loader = nullptr;
    std::wstring status;   // the status line; sync_screen() shows it

    void load(const LoadRequest& request);
    void navigate(const std::wstring& raw_path, NavKind kind);
    void apply(FolderLoad* load);
    void reload_distros();
    void save_pins();
    void sync_screen(bool update_address);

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

// Sends a request from the navigator to the loader thread; "Loading…" appears if it's slow.
void App::load(const LoadRequest& request) {
    loader_request(loader, request);
    SetTimer(main, kLoadingTimer, kLoadingDelayMs, nullptr);
}

void App::navigate(const std::wstring& raw_path, NavKind kind) {
    LoadRequest request;
    if (navigator_go(nav, raw_path, kind, request)) {
        load(request);
        return;
    }
    status = L"Not a valid path: " + raw_path;
    MessageBeep(MB_ICONWARNING);
    sync_screen(false);
}

void App::apply(FolderLoad* raw) {
    std::unique_ptr<FolderLoad> load(raw);   // we own every result we receive
    const NavOutcome o = navigator_apply(nav, *load);
    if (o.kind == NavOutcome::Stale) return;
    KillTimer(main, kLoadingTimer);

    if (!o.resolved_wsl_home_distro.empty())   // remember the home folder for this session
        places_wsl_home_resolved(places, o.resolved_wsl_home_distro, nav.model.path);
    if (o.list_changed) main_window_model_changed(main, o.new_folder);

    if (o.kind == NavOutcome::Loaded) {
        wchar_t timing[96];
        swprintf(timing, 96, L"    listed in %.1f ms, sorted in %.1f ms", load->list_ms, load->sort_ms);
        const size_t n = nav.model.entries.size();
        status = format_count(n) + (n == 1 ? L" item" : L" items") + timing;
        sync_screen(true);
        return;
    }

    const std::wstring reason = format_win32_error(load->error) + L" (" + std::to_wstring(load->error) + L")";
    status = load->wsl_home_distro.empty() ? L"Can't open \u201C" + load->path + L"\u201D: " + reason
                                           : L"Can't find the home folder of " + load->wsl_home_distro + L": " + reason;
    if (o.kept_folder) MessageBeep(MB_ICONWARNING);
    // The address bar keeps what the user typed, so it can be corrected.
    sync_screen(false);
}

// Reads the distro list from the registry (no distro is booted, decision 0006).
void App::reload_distros() {
    std::vector<SidebarDistro> fresh;
    for (const WslDistro& w : wsl_list_distros()) {
        SidebarDistro d;
        d.name = w.name;
        d.default_uid = w.default_uid;
        d.root = wsl_root_path(w.name);
        fresh.push_back(d);
    }
    places_set_distros(places, std::move(fresh));
}

void App::save_pins() {
    if (!pins_save(places.pins)) status = L"Couldn't save the pinned folders.";
}

// Makes the window show the current state. The only code that sets the title, buttons,
// sidebar highlight and status line, so no event can forget one (decision 0009).
void App::sync_screen(bool update_address) {
    const FolderModel& m = nav.model;
    if (update_address) main_window_set_address(main, m.path);
    main_window_set_title(main, m.path.empty() ? std::wstring() : path_display_name(m.path));
    std::wstring parent;
    main_window_set_nav_state(main, !nav.history.back.empty(), !nav.history.forward.empty(),
                              !m.path.empty() && path_parent(m.path, parent));
    main_window_set_pin_state(main, m.state == FolderState::Loaded, places_is_pinned(places, m.path));
    main_window_set_status(main, status);
    places_set_current(places, m.path);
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
    LoadRequest request;
    if (navigator_back(nav, request)) load(request);
}

void App::on_forward() {
    LoadRequest request;
    if (navigator_forward(nav, request)) load(request);
}

void App::on_up() {
    LoadRequest request;
    if (navigator_up(nav, request)) load(request);
}

void App::on_refresh() {
    reload_distros();   // distros installed/removed since startup appear on refresh (decision 0006)
    LoadRequest request;
    if (navigator_refresh(nav, request)) load(request);
    sync_screen(false);
}

void App::on_toggle_pin() {
    if (nav.model.state != FolderState::Loaded) return;
    const bool pinned = places_toggle_pin(places, nav.model.path);
    status = (pinned ? L"Pinned " : L"Unpinned ") + nav.model.path;
    save_pins();
    sync_screen(false);
}

void App::on_sidebar_activate(size_t item) {
    PlaceTarget target;
    if (!places_target(places, item, target)) return;
    if (!target.wsl_home) {
        navigate(target.path, NavKind::New);
        return;
    }
    // The first visit to a distro's home: the loader finds it in /etc/passwd, which boots the
    // distro if it isn't running; the "Loading…" indicator covers that wait (decision 0006).
    LoadRequest request;
    navigator_go_wsl_home(nav, target.path, target.distro, target.uid, request);
    load(request);
    status = L"Finding the home folder of " + target.distro + L"…";
    sync_screen(false);
}

void App::on_sidebar_unpin(size_t item) {
    std::wstring unpinned;
    if (!places_unpin_item(places, item, unpinned)) return;
    status = L"Unpinned " + unpinned;
    save_pins();
    sync_screen(false);
}

void App::on_activate_row(size_t index) {
    const FileEntry* e = navigator_entry(nav, index);
    if (!e) return;
    if (entry_is_dir(*e)) {
        navigate(path_join(nav.model.path, e->name), NavKind::New);
        return;
    }
    status = L"Opening files comes in a later milestone.";
    sync_screen(false);
}

void App::on_app_message(UINT msg, WPARAM, LPARAM lp) {
    if (msg == WM_APP_LOAD_RESULT) apply((FolderLoad*)lp);
}

void App::on_timer(UINT_PTR id) {
    if (id != kLoadingTimer) return;
    KillTimer(main, kLoadingTimer);
    if (navigator_loading_timeout(nav)) {
        main_window_model_changed(main, false);
        status = L"Loading\u2026";
        sync_screen(false);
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
    pins_load(app.places.pins);
    app.reload_distros();   // registry only: no distro is booted at startup (decision 0006)
    app.main = main_window_create(inst, &app, &app.nav.model, &app.places.sidebar, show);
    if (!app.main) return 1;
    app.loader = loader_start(app.main);
    if (!app.loader) {
        DestroyWindow(app.main);
        return 1;
    }
    app.sync_screen(false);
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
