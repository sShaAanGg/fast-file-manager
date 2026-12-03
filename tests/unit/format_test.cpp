// core/format: counts and Explorer-style sizes.

#include "core/format.h"

#include "test.h"

TEST(format_count_groups_thousands) {
    CHECK_EQ(format_count(0), L"0");
    CHECK_EQ(format_count(999), L"999");
    CHECK_EQ(format_count(1000), L"1,000");
    CHECK_EQ(format_count(19327), L"19,327");
    CHECK_EQ(format_count(1234567), L"1,234,567");
    CHECK_EQ(format_count(18446744073709551615ull), L"18,446,744,073,709,551,615");
}

TEST(format_size_kb_rounds_up_like_explorer) {
    CHECK_EQ(format_size_kb(0), L"0 KB");
    CHECK_EQ(format_size_kb(1), L"1 KB");
    CHECK_EQ(format_size_kb(1024), L"1 KB");
    CHECK_EQ(format_size_kb(1025), L"2 KB");
    CHECK_EQ(format_size_kb(4ull * 1024 * 1024), L"4,096 KB");
}

TEST(format_filetime_of_zero_is_empty) {
    CHECK_EQ(format_filetime(0), L"");
    CHECK(!format_filetime(133000000000000000ull).empty());   // 2022: some date in the user's locale
}

TEST(format_win32_error_has_no_trailing_newline) {
    const std::wstring msg = format_win32_error(ERROR_FILE_NOT_FOUND);
    CHECK(!msg.empty());
    CHECK(msg.back() != L'\n' && msg.back() != L'\r' && msg.back() != L' ');
}
