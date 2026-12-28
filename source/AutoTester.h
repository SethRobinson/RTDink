//  ***************************************************************
//  AutoTester - Self-driving smoke test, activated with -autotest
//  ------------------------------------------------------------
//  Runs a scripted sequence in one app session:  screenshot the main
//  menu, install a DMOD through the live browser pipeline, install a
//  DMOD from a URL, start a new game and screenshot it, play a
//  throwaway DMOD whose DinkC script checks engine behavior (see
//  AutoTesterDinkC.h), clean up all residue, write
//  autotest/autotest_results.txt and quit.
//  Two extra parms for the install tests: -keepdmod leaves the DMOD
//  from the URL installed, -playdmod <dir> is a short run that plays
//  and saves an installed DMOD instead of the sequence above.
//  See AGENTS.md for how the per-platform Test*.bat scripts use this.
//  ***************************************************************

#ifndef AutoTester_h__
#define AutoTester_h__

bool AutoTesterIsActive();
void AutoTesterInit();       //call once, right before the first MainMenuCreate
void AutoTesterUpdate();     //call every frame from App::Update
void AutoTesterOnPostDraw(); //call at the end of App::Draw (GL context current)

void AutoTesterTakePicture(const string &fileName); //a png of the next frame, also works without -autotest

#endif // AutoTester_h__
