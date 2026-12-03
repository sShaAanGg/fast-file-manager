#pragma once
// Minimal unit-test support (decision 0008). No framework:
//
//   TEST(path_parent_of_drive_root) {
//       std::wstring parent;
//       CHECK(!path_parent(L"C:\\", parent));
//       CHECK_EQ(path_display_name(L"C:\\Windows"), L"Windows");
//   }
//
// Each TEST registers itself before main() runs; test_main.cpp runs them in file order.
// A failed CHECK prints file:line and the values, then the test carries on, so one run
// reports every failure. The program exits non-zero if any check failed.

#include <windows.h>
#include <stdint.h>

#include <string>
#include <type_traits>

struct TestCase {
    const char* name;
    const char* file;
    void (*fn)();
    TestCase* next;
};

// Linked list of all tests, in registration order. Function-local statics, so registration
// from any file's static initializers is safe whatever order the files are initialized in.
inline TestCase*& test_head() { static TestCase* head = nullptr; return head; }
inline TestCase*& test_tail() { static TestCase* tail = nullptr; return tail; }
inline int& test_failed_checks() { static int n = 0; return n; }

struct TestRegistrar {
    explicit TestRegistrar(TestCase* t) {
        if (test_tail()) test_tail()->next = t; else test_head() = t;
        test_tail() = t;
    }
};

#define TEST(name)                                                              \
    static void test_fn_##name();                                               \
    static TestCase test_case_##name = { #name, __FILE__, test_fn_##name, nullptr }; \
    static TestRegistrar test_registrar_##name(&test_case_##name);              \
    static void test_fn_##name()

// --- Printing values in failure messages (UTF-8) ---------------------------------
inline std::string test_utf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
inline std::string test_show(const std::wstring& v) { return "L\"" + test_utf8(v) + "\""; }
inline std::string test_show(const wchar_t* v) { return v ? test_show(std::wstring(v)) : "nullptr"; }
inline std::string test_show(const std::string& v) { return "\"" + v + "\""; }
inline std::string test_show(const char* v) { return v ? test_show(std::string(v)) : "nullptr"; }
inline std::string test_show(bool v) { return v ? "true" : "false"; }
template <typename T>
std::string test_show(const T& v) {
    if constexpr (std::is_enum_v<T>) return std::to_string((long long)v);
    else if constexpr (std::is_signed_v<T>) return std::to_string((long long)v);
    else return std::to_string((unsigned long long)v);
}

void test_report_failure(const char* file, int line, const std::string& message);   // test_main.cpp

#define CHECK(expr)                                                             \
    do {                                                                        \
        if (!(expr)) test_report_failure(__FILE__, __LINE__, "CHECK(" #expr ")"); \
    } while (0)

#define CHECK_EQ(a, b)                                                          \
    do {                                                                        \
        const auto& test_a_ = (a);                                              \
        const auto& test_b_ = (b);                                              \
        if (!(test_a_ == test_b_))                                              \
            test_report_failure(__FILE__, __LINE__, "CHECK_EQ(" #a ", " #b ")\n      left:  " + \
                                test_show(test_a_) + "\n      right: " + test_show(test_b_)); \
    } while (0)
