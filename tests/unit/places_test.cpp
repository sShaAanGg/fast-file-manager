// model/places: what sidebar items open, distro reloads, WSL homes, pinning and unpinning.

#include "model/places.h"

#include "test.h"

using Paths = std::vector<std::wstring>;

static SidebarDistro distro(const wchar_t* name, uint32_t uid, const wchar_t* home = L"") {
    SidebarDistro d;
    d.name = name;
    d.default_uid = uid;
    d.root = std::wstring(L"\\\\wsl.localhost\\") + name;
    d.home = home;
    return d;
}

// Pinned: C:\Windows, C:\Users. WSL: Ubuntu (home not found yet).
// Items: 0 Pinned, 1 Windows, 2 Users, 3 WSL, 4 Ubuntu, 5 Home.
static Places sample() {
    Places p;
    p.pins.paths = { L"C:\\Windows", L"C:\\Users" };
    places_set_distros(p, { distro(L"Ubuntu", 1000) });
    return p;
}

TEST(places_target_of_pins_and_distro_roots) {
    Places p = sample();
    PlaceTarget t;
    CHECK(places_target(p, 2, t));
    CHECK_EQ(t.path, L"C:\\Users");
    CHECK(!t.wsl_home);
    CHECK(places_target(p, 4, t));
    CHECK_EQ(t.path, L"\\\\wsl.localhost\\Ubuntu");
    CHECK(!t.wsl_home);
}

TEST(places_target_of_headings_and_out_of_range_is_none) {
    Places p = sample();
    PlaceTarget t;
    CHECK(!places_target(p, 0, t));
    CHECK(!places_target(p, 3, t));
    CHECK(!places_target(p, 99, t));
}

TEST(places_unresolved_home_asks_for_a_lookup_then_opens_directly) {
    Places p = sample();
    PlaceTarget t;
    CHECK(places_target(p, 5, t));
    CHECK(t.wsl_home);
    CHECK_EQ(t.distro, L"Ubuntu");
    CHECK_EQ(t.uid, (uint32_t)1000);
    CHECK_EQ(t.path, L"\\\\wsl.localhost\\Ubuntu");

    places_wsl_home_resolved(p, L"Ubuntu", L"\\\\wsl.localhost\\Ubuntu\\home\\me");
    CHECK(places_target(p, 5, t));
    CHECK(!t.wsl_home);
    CHECK_EQ(t.path, L"\\\\wsl.localhost\\Ubuntu\\home\\me");
    CHECK_EQ(p.sidebar.items[5].path, L"\\\\wsl.localhost\\Ubuntu\\home\\me");   // sidebar rebuilt
}

TEST(places_reloading_distros_keeps_homes_only_for_the_same_user) {
    Places p = sample();
    places_set_distros(p, { distro(L"Ubuntu", 1000), distro(L"Debian", 1000) });
    places_wsl_home_resolved(p, L"Ubuntu", L"\\\\wsl.localhost\\Ubuntu\\home\\me");
    places_wsl_home_resolved(p, L"Debian", L"\\\\wsl.localhost\\Debian\\home\\me");

    // F5: Ubuntu unchanged, Debian's default user changed, Alpine installed.
    places_set_distros(p, { distro(L"Ubuntu", 1000), distro(L"Debian", 1001), distro(L"Alpine", 1000) });
    CHECK_EQ(p.distros.size(), (size_t)3);
    CHECK_EQ(p.distros[0].home, L"\\\\wsl.localhost\\Ubuntu\\home\\me");
    CHECK_EQ(p.distros[1].home, L"");   // a different user has a different home
    CHECK_EQ(p.distros[2].home, L"");
    CHECK_EQ(p.sidebar.items.size(), (size_t)(1 + 2 + 1 + 3 * 2));
}

TEST(places_toggle_pin_rebuilds_the_sidebar) {
    Places p = sample();
    CHECK(places_toggle_pin(p, L"D:\\Work"));
    CHECK(places_is_pinned(p, L"d:\\work"));
    CHECK_EQ(p.sidebar.items[3].path, L"D:\\Work");   // after the two existing pins
    CHECK(!places_toggle_pin(p, L"D:\\Work"));
    CHECK(!places_is_pinned(p, L"D:\\Work"));
    CHECK(p.pins.paths == (Paths{ L"C:\\Windows", L"C:\\Users" }));
}

TEST(places_unpin_item_only_unpins_pins) {
    Places p = sample();
    std::wstring unpinned;
    CHECK(!places_unpin_item(p, 0, unpinned));   // heading
    CHECK(!places_unpin_item(p, 4, unpinned));   // distro root
    CHECK(!places_unpin_item(p, 99, unpinned));
    CHECK(places_unpin_item(p, 1, unpinned));
    CHECK_EQ(unpinned, L"C:\\Windows");
    CHECK(p.pins.paths == Paths{ L"C:\\Users" });
    CHECK_EQ(p.sidebar.items[1].path, L"C:\\Users");
}

TEST(places_set_current_highlights_the_matching_item) {
    Places p = sample();
    places_set_current(p, L"c:\\users");
    CHECK_EQ(p.sidebar.current, 2);
    places_toggle_pin(p, L"D:\\Work");   // a rebuild clears it until the next sync
    CHECK_EQ(p.sidebar.current, -1);
    places_set_current(p, L"");
    CHECK_EQ(p.sidebar.current, -1);
}
