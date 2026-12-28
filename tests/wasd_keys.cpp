//Tests source/WASDKeys.h without the game.  From the RTDink dir:
//  cl /EHsc /W3 /WX tests\wasd_keys.cpp      or      g++ -std=c++11 -Wall -Wextra -Werror tests/wasd_keys.cpp -o wasd_keys
//Exit code 0 = pass.
#include "../source/WASDKeys.h"
#include <stdio.h>

static int g_failed = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); g_failed++; } } while (0)

int main()
{
	CHECK(WASDKeys::GetDirection('W', false) == WASDKeys::DIR_UP);
	CHECK(WASDKeys::GetDirection('A', false) == WASDKeys::DIR_LEFT);
	CHECK(WASDKeys::GetDirection('S', false) == WASDKeys::DIR_DOWN);
	CHECK(WASDKeys::GetDirection('D', false) == WASDKeys::DIR_RIGHT);
	CHECK(WASDKeys::GetDirection('w', true) == WASDKeys::DIR_UP);
	CHECK(WASDKeys::GetDirection('d', true) == WASDKeys::DIR_RIGHT);

	//on Windows these are the number pad and F4
	CHECK(WASDKeys::GetDirection('a', false) == WASDKeys::DIR_NONE);
	CHECK(WASDKeys::GetDirection('d', false) == WASDKeys::DIR_NONE);
	CHECK(WASDKeys::GetDirection('s', false) == WASDKeys::DIR_NONE);

	int count = 0;
	for (unsigned int key = 0; key < 600000; key++) if (WASDKeys::GetDirection(key, true) != WASDKeys::DIR_NONE) count++;
	CHECK(count == 8);

	CHECK(WASDKeys::GetKeyScriptNumber(WASDKeys::DIR_UP) == 87);
	CHECK(WASDKeys::GetKeyScriptNumber(WASDKeys::DIR_LEFT) == 65);
	CHECK(WASDKeys::GetKeyScriptNumber(WASDKeys::DIR_DOWN) == 83);
	CHECK(WASDKeys::GetKeyScriptNumber(WASDKeys::DIR_RIGHT) == 68);

	WASDKeys keys;
	CHECK(!keys.OnKey(WASDKeys::DIR_UP, false, true));  //let go of without a press (Alt+D gives that)
	CHECK(!keys.OnKey(WASDKeys::DIR_UP, true, false));  //not allowed
	CHECK(!keys.OnKey(WASDKeys::DIR_UP, false, true));  //so there's nothing to let go of
	CHECK(keys.OnKey(WASDKeys::DIR_UP, true, true));
	CHECK(!keys.OnKey(WASDKeys::DIR_UP, true, true));   //a repeat
	CHECK(keys.OnKey(WASDKeys::DIR_RIGHT, true, true)); //two at once, for a diagonal
	CHECK(keys.IsHeld(WASDKeys::DIR_UP) && keys.IsHeld(WASDKeys::DIR_RIGHT));
	CHECK(keys.OnKey(WASDKeys::DIR_UP, false, false));  //always let go of
	CHECK(!keys.IsHeld(WASDKeys::DIR_UP) && keys.IsHeld(WASDKeys::DIR_RIGHT));
	keys.SetShortcutKeyHeld(true);
	keys.Reset();
	CHECK(!keys.IsHeld(WASDKeys::DIR_RIGHT) && !keys.IsShortcutKeyHeld());
	CHECK(!keys.OnKey(WASDKeys::DIR_NONE, true, true));

	printf(g_failed ? "%d checks FAILED\n" : "all passed\n", g_failed);
	return g_failed ? 1 : 0;
}
