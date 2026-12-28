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
//  After "done" the script puts Dink on a normal screen, WASD_KEYS presses its keys there.
//  AUTOTEST_DINKC_VERSION_TOKEN in the script is replaced with the app's version
//  number (V2.09 -> 209) when the autotest writes the file.
//  ***************************************************************

#ifndef AutoTesterDinkC_h__
#define AutoTesterDinkC_h__

static const char * const AUTOTEST_DINKC_DMOD_DIR = "autotest_dinkc";

static const char * const AUTOTEST_DINKC_VERSION_TOKEN = "@CLIENT_VERSION@";

static const char * const AUTOTEST_DINKC_CHECKS[] =
{
	"sound_bounds",   //out of range sound IDs/banks are ignored, not a crash
	"debug_percent",  //% in debug() text is not treated as a format string
	"math",
	"client_version", //get_client_version() matches the version string (V2.09 is 209, not 208)
	"goto_bare",      //goto without ';' must not stop at a longer label with the same prefix
	"goto_semicolon",
	"nested_procs",   //20 levels of nested procedure calls (deep run_script recursion, html5 stack size)
	"long_line",      //a 700 character line is cut to fit, the script goes on
	"long_word",      //so is a 400 character word, the 14th on its line
	"long_text",      //and text that is longer than a sprite holds, also once its variables are filled in
	"bad_numbers",    //sprite, script, button, tile screen and sequence numbers that don't exist are ignored
	"ini_numbers",    //the same for dink.ini lines (init() runs one)
	"sprite_numbers", //sprites that move, walk, target and shadow with impossible numbers, a tile picture that is missing
	"short_anim",     //an animation that uses set_frame_frame is replaced by one without pictures
	"endless_scripts" //a script that starts itself and a loop of procedure calls are ended before the stack is full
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
  int &ver = get_client_version();
  if (&ver == @CLIENT_VERSION@)
  {
    debug("DINKC_TEST: PASS client_version");
    goto version_done;
  }
  debug("DINKC_TEST: FAIL client_version (got &ver, wanted @CLIENT_VERSION@)");
version_done:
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
  debug("xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
  debug("DINKC_TEST: PASS long_line");
  debug("a b c d e f g h i j k l wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww");
  debug("DINKC_TEST: PASS long_word");
  int &grow = 1234567890;
  say_xy("tttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttt", 10, 10);
  say_xy("&grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow", 10, 40);
  set_save_game_info("&grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow");
  debug("&grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow &grow");
  if (&grow == 1234567890)
  {
    debug("DINKC_TEST: PASS long_text");
    goto text_done;
  }
  debug("DINKC_TEST: FAIL long_text (the variable changed to &grow)");
text_done:
  set_button(-100000, 5);
  set_button(77, 5);
  load_tile("tiles\nothing.bmp", 9000);
  load_tile("tiles\nothing.bmp", -5);
  sp_freeze(300, 1);
  sp_freeze(-3, 1);
  sp_move_x(-20000, 5);
  sp_move_x(20000, 5);
  sp_script(-20000, "nothing");
  sp_script(20000, "nothing");
  run_script_by_number(20000, "main");
  run_script_by_number(-7, "main");
  preload_seq(-5);
  preload_seq(99999);
  int &crap = sp_pseq(1, -1);
  sp_pseq(1, 99999999);
  sp_seq(1, -700000);
  sp_pframe(1, 5000000);
  create_sprite(10, 10, 0, 99999999, 5000000);
  add_exp(5, 9000000);
  draw_hard_sprite(8000000);
  &crap = get_next_sprite_with_this_brain(9, 0, -9000000);
  fill_screen(70000000);
  script_attach(123456);
  script_attach(-123456);
  script_attach(0);
  if (&grow == 1234567890)
  {
    debug("DINKC_TEST: PASS bad_numbers");
    goto numbers_done;
  }
  debug("DINKC_TEST: FAIL bad_numbers (a variable changed to &grow)");
numbers_done:
  init("load_sequence_now graphics\nothing\x- 99999 75");
  init("load_sequence_now graphics\nothing\x- -4 75");
  init("load_sequence graphics\nothing\x- 123456789 75");
  init("load_sequence_now graphics\pppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppp- 1990 75");
  init("set_frame_delay 10 5000 75");
  init("set_frame_delay 10 -5000 75");
  init("set_frame_special 10 -40 1");
  init("set_frame_special 10 100 1");
  init("set_sprite_info 10 300 1 1 1 1 1 1");
  init("set_sprite_info 10 -300 1 1 1 1 1 1");
  init("set_frame_frame 10 2 99999 1");
  init("set_frame_frame 10 2 11 -700");
  init("set_frame_frame 10 4000 11 1");
  if (&grow == 1234567890)
  {
    debug("DINKC_TEST: PASS ini_numbers");
    goto ini_done;
  }
  debug("DINKC_TEST: FAIL ini_numbers (a variable changed to &grow)");
ini_done:
  int &h1 = create_sprite(100, 250, 11, 341, 1);
  sp_nohard(&h1, 1);
  sp_mx(&h1, 90000);
  int &h2 = create_sprite(100, 200, 9, 341, 1);
  sp_speed(&h2, 150);
  sp_base_walk(&h2, 340);
  sp_target(&h2, 1);
  int &h3 = create_sprite(100, 150, 9, 341, 1);
  sp_target(&h3, 100000000);
  int &h4 = create_sprite(100, 100, 9, 341, 1);
  sp_base_walk(&h4, 100000000);
  sp_dir(&h4, 1);
  sp_base_walk(&h4, -5);
  sp_dir(&h4, 4);
  int &h5 = create_sprite(200, 100, 15, 341, 1);
  sp_brain_parm(&h5, 100000000);
  int &h6 = create_sprite(200, 150, 0, 341, 1);
  sp_blood_seq(&h6, 100000000);
  sp_blood_num(&h6, 1);
  hurt(&h6, 1);
  playsound(1, 22050, 0, 2000000000, 1);
  say_xy("`", 10, 10);
  &h6 = -2147483648;
  &h6 / -1;
  &h6 = math_mod(-2147483648, -1);
  wait(400);
  sp_active(&h1, 0);
  sp_active(&h2, 0);
  sp_active(&h3, 0);
  sp_active(&h4, 0);
  sp_active(&h5, 0);
  if (&grow == 1234567890)
  {
    debug("DINKC_TEST: PASS sprite_numbers");
    goto sprites_done;
  }
  debug("DINKC_TEST: FAIL sprite_numbers (a variable changed to &grow)");
sprites_done:
  init("set_frame_frame 14 3 14 1");
  init("load_sequence_now graphics\nothing\x- 14 250");
  sp_seq(1, 14);
  wait(100);
  init("load_sequence_now graphics\dink\idle\ds-i4- 14 250 30 78 -10 -8 12 9");
  debug("DINKC_TEST: PASS short_anim");
  &h1 = create_sprite(200, 200, 0, 341, 1);
  sp_script(&h1, "endless1");
  spawn("endless2");
  wait(100);
  sp_active(&h1, 0);
  debug("DINKC_TEST: PASS endless_scripts");
  debug("DINKC_TEST: done");
  wait(1);
  &player_map = 440;
  sp_x(1, 300);
  sp_y(1, 250);
  sp_brain(1, 1);
  sp_base_walk(1, 70);
  sp_base_attack(1, 100);
  set_dink_speed(3);
  set_mode(2);
  reset_timer();
  load_screen(440);
  draw_screen();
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

static const char * const AUTOTEST_DINKC_ENDLESS1_C = R"DINKC(void main( void )
{
  sp_script(&current_sprite, "endless1");
}
)DINKC";

static const char * const AUTOTEST_DINKC_ENDLESS2_C = R"DINKC(void main( void )
{
  int &i = 0;
again:
  &i += 1;
  nothing();
  if (&i < 1000) goto again;
}

void nothing( void )
{
  int &q = 1;
}
)DINKC";

#endif // AutoTesterDinkC_h__
