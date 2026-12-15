// Regression test for DinkC goto label lookup (source/dink/DinkCGotoLabel.h).
// Standalone: no game build needed. Exits 0 on success, 1 on any failure.
// Checks are explicit (not assert) so they still run in NDEBUG builds.

#include "../source/dink/DinkCGotoLabel.h"
#include <cstdio>

static int g_failures = 0;

static void Check(bool ok, const char *what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

int main()
{
    const std::string bare = DinkC::GotoLabel("loop");
    Check(bare == "loop:", "bare target gets a colon");
    Check(DinkC::GotoLabel("loop;") == bare, "semicolon target matches bare");
    Check(DinkC::GotoLabel("loop\r") == bare, "trailing CR is ignored");
    Check(DinkC::GotoLabel("loop;\r\n") == bare, "trailing semicolon and CRLF are ignored");
    Check(DinkC::GotoLabel("loop\t") == bare, "trailing tab is ignored");
    Check(DinkC::GotoLabel("").empty(), "empty target gives no label");
    Check(DinkC::GotoLabel(";").empty(), "lone semicolon gives no label");

    Check(!DinkC::MatchesGotoLabel("loopcounter = 1\n", bare), "command with same prefix does not match");
    Check(!DinkC::MatchesGotoLabel("loop_again:\n", bare), "longer label does not match");
    Check(!DinkC::MatchesGotoLabel("loop\n", bare), "line without colon does not match");
    Check(!DinkC::MatchesGotoLabel("lo", bare), "short line does not match");
    Check(!DinkC::MatchesGotoLabel(":", DinkC::GotoLabel("")), "empty label never matches");
    Check(DinkC::MatchesGotoLabel("loop:\n", bare), "exact label matches");
    Check(DinkC::MatchesGotoLabel("LOOP: // comment\r", bare), "match is case-insensitive and allows trailing text");

    if (g_failures)
    {
        std::printf("dinkc_goto: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("dinkc_goto: all checks passed\n");
    return 0;
}
