//  ***************************************************************
//  AutoTesterDinkC - the DinkC regression script run by -autotest
//  ------------------------------------------------------------
//  The autotest writes this out as a throwaway DMOD (dmod.diz plus
//  story/start.c, the base game supplies everything else), plays it,
//  and collects the script's debug() lines through g_pDinkCDebugHook.
//
//  Protocol, one debug() line each:
//    "DINKC_TEST: PASS <check>"            a check passed
//    "DINKC_TEST: FAIL <check> (<detail>)" a check failed
//    "DINKC_TEST: done"                    the script reached its end
//  Every name in AUTOTEST_DINKC_CHECKS must PASS, nothing may FAIL, and
//  "done" must arrive, or the DINKC_SCRIPTS result fails.
//
//  To add a check: add its DinkC below (keep it self-contained, jump past
//  the FAIL line with a goto on success) and add its name to the list.
//  Avoid else blocks and // comments inside the script, keep it simple.
//  ***************************************************************

#ifndef AutoTesterDinkC_h__
#define AutoTesterDinkC_h__

static const char * const AUTOTEST_DINKC_DMOD_DIR = "autotest_dinkc";

static const char * const AUTOTEST_DINKC_CHECKS[] =
{
	"sound_bounds",   //out of range sound IDs/banks are ignored, not a crash
	"debug_percent",  //% in debug() text is not treated as a format string
	"math",
	"goto_bare",      //goto without ';' must not stop at a longer label with the same prefix
	"goto_semicolon",
	"nested_procs"    //20 levels of nested procedure calls (deep run_script recursion, html5 stack size)
};

static const char * const AUTOTEST_DINKC_DIZ = "DinkC autotest\r\nWritten and deleted by -autotest, safe to delete.\r\n";

static const char * const AUTOTEST_DINKC_START_C = R"DINKC(void main( void )
{
  debug("DINKC_TEST: begin");
  load_sound("SWORD2.WAV", 500);
  load_sound("SWORD2.WAV", -3);
  playsound(500, 22050, 0, 0, 0);
  playsound(-5, 22050, 0, 0, 0);
  sound_set_vol(99, 0);
  sound_set_survive(99, 1);
  sound_set_kill(99);
  debug("DINKC_TEST: PASS sound_bounds");
  debug("DINKC_TEST: PASS debug_percent %s%s%s%n");
  int &a = 5;
  &a += 3;
  &a *= 2;
  &a -= 1;
  &a / 3;
  if (&a == 5)
  {
    debug("DINKC_TEST: PASS math");
    goto math_done;
  }
  debug("DINKC_TEST: FAIL math (got &a, wanted 5)");
math_done:
  goto bare_target
  debug("DINKC_TEST: FAIL goto_bare (fell through)");
  goto bare_done;
bare_targetx:
  debug("DINKC_TEST: FAIL goto_bare (stopped at decoy label bare_targetx)");
  goto bare_done;
bare_target:
  debug("DINKC_TEST: PASS goto_bare");
bare_done:
  goto semi_target;
  debug("DINKC_TEST: FAIL goto_semicolon (fell through)");
  goto semi_done;
semi_targetx:
  debug("DINKC_TEST: FAIL goto_semicolon (stopped at decoy label semi_targetx)");
  goto semi_done;
semi_target:
  debug("DINKC_TEST: PASS goto_semicolon");
semi_done:
  depth(0);
  if (&return == 20)
  {
    debug("DINKC_TEST: PASS nested_procs");
    goto nest_done;
  }
  debug("DINKC_TEST: FAIL nested_procs (got &return, wanted 20)");
nest_done:
  debug("DINKC_TEST: done");
}

void depth( void )
{
  int &d = &arg1;
  if (&d < 20)
  {
    &d += 1;
    depth(&d);
    &d = &return;
  }
  return(&d);
}
)DINKC";

#endif // AutoTesterDinkC_h__
