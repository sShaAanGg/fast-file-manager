// ffm-tests.exe entry point (decision 0008): runs every TEST, prints failures, exits 1 if any.
//
//   ffm-tests.exe            run all tests
//   ffm-tests.exe path_      run only tests whose name contains "path_"

#include <stdio.h>
#include <string.h>

#include "test.h"

static const char* g_current_test = nullptr;
static const char* g_reported_test = nullptr;

void test_report_failure(const char* file, int line, const std::string& message) {
    if (g_reported_test != g_current_test) {   // print the test's name once, before its first failure
        printf("FAIL %s\n", g_current_test);
        g_reported_test = g_current_test;
    }
    const char* slash = strrchr(file, '\\');
    if (!slash) slash = strrchr(file, '/');
    printf("  %s:%d: %s\n", slash ? slash + 1 : file, line, message.c_str());
    test_failed_checks()++;
}

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);   // failure messages show paths as UTF-8
    const std::string filter = argc > 1 ? test_utf8(argv[1]) : std::string();

    int run = 0, failed_tests = 0;
    for (TestCase* t = test_head(); t; t = t->next) {
        if (!filter.empty() && strstr(t->name, filter.c_str()) == nullptr) continue;
        const int before = test_failed_checks();
        g_current_test = t->name;
        t->fn();
        run++;
        if (test_failed_checks() != before) failed_tests++;
    }

    if (run == 0) {
        printf("no tests match \"%s\"\n", filter.c_str());
        return 1;
    }
    if (failed_tests) printf("\n%d of %d tests FAILED (%d failed checks)\n", failed_tests, run, test_failed_checks());
    else printf("all %d tests passed\n", run);
    return failed_tests ? 1 : 0;
}
