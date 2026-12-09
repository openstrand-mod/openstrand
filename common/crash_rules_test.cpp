// Host test of the rules the crash recorders share (crash_rules.h): the name of an unfinished dump and the exit rule.
// Mutants: CRASH_PARTIAL_PLAIN, CRASH_EXIT_RECORDS.
#include "crash_rules.h"
#include <cstdio>
#include <cwchar>
#define TEST_LABEL "crash rules"
#include "test_support.h"

using namespace crashrules;

int main() {
    wchar_t out[64];
    check_msg(partialName(L"crash-1.dmp", out, 64) && !std::wcscmp(out, L"crash-1.dmp.partial"), "the unfinished name is the final name plus .partial");
    check_msg(!std::wcscmp(out, L"crash-1.dmp.partial") && std::wcscmp(out, L"crash-1.dmp"), "the unfinished name is not the final name");
    // The edge of the buffer: name + 8 + the terminator must fit.
    const size_t n = std::wcslen(L"a.dmp");
    wchar_t exact[5 + 8 + 1], tight[5 + 8];
    check_msg(partialName(L"a.dmp", exact, sizeof exact / sizeof exact[0]) && std::wcslen(exact) == n + 8, "a buffer of exactly the size takes it");
    tight[0] = L'x';
    check_msg(!partialName(L"a.dmp", tight, sizeof tight / sizeof tight[0]) && tight[0] == 0, "one character short is refused and leaves an empty name");
    check_msg(!partialName(L"", out, 64) && out[0] == 0, "an empty name is refused");
    check_msg(!partialName(nullptr, out, 64) && !partialName(L"a", nullptr, 64) && !partialName(L"a", out, 0), "missing arguments are refused");
    // The way back: only a name that ends in .partial is unfinished.
    check_msg(isPartial(L"crash-1.dmp.partial") && isPartial(L"x.partial"), "a .partial name is unfinished");
    check_msg(!isPartial(L"crash-1.dmp") && !isPartial(L".partial") && !isPartial(L"crash.partial.dmp") && !isPartial(L"") && !isPartial(nullptr),
              "a finished dump, a bare suffix, a suffix in the middle and nothing are not");
    partialName(L"crash-2.dmp", out, 64);
    check_msg(isPartial(out), "what partialName writes is recognised as unfinished");
    // The exit rule.
    check_msg(recordsFault(false), "a fault of a running process is recorded");
    check_msg(!recordsFault(true), "a fault while the process exits is not recorded");
    if (failures) return 1;
    std::puts("crash rules tests passed");
    return 0;
}
