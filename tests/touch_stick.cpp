//Tests source/TouchStick.h, the math of the on-screen joypad.  Doesn't need the engine:
//  cl /EHsc /W3 /WX tests\touch_stick.cpp      (VS dev prompt, from the RTDink dir)
//  g++ -std=c++11 -Wall -Wextra -Werror tests/touch_stick.cpp -o touch_stick
//Exit code 0 = pass.

#include <stdio.h>
#include "../source/TouchStick.h"

static int g_failed = 0;

static void Check(bool bOK, const char *pName)
{
	printf("%s %s\n", bOK ? "PASS" : "FAIL", pName);
	if (!bOK) g_failed++;
}

static bool Near(float a, float b) { return fabs(a - b) < 0.1f; }

static TouchStick MakeStick()
{
	TouchStick s;
	s.SetHome(200, 500, 100);
	s.SetLimits(50, 50, 950, 700);
	return s;
}

static void MoveAtAngle(TouchStick &s, float degrees, float distance)
{
	double rad = degrees*3.14159265358979 / 180.0;
	s.Move(s.GetBaseX() + (float)sin(rad)*distance, s.GetBaseY() - (float)cos(rad)*distance);
}

int main()
{
	{
		TouchStick s = MakeStick();
		s.Press(270, 500);
		Check(s.GetDir() == TouchStick::DIR_RIGHT && Near(s.GetBaseX(), 200), "an arrow works at once and the pad stays");
		s.Release();
		s.Press(200, 430);
		Check(s.GetDir() == TouchStick::DIR_UP, "the up arrow");
		s.Release();
		s.Press(150, 550);
		Check(s.GetDir() == TouchStick::DIR_DOWN_LEFT, "a diagonal arrow");
	}
	{
		TouchStick s = MakeStick();
		s.Press(230, 510);
		Check(s.GetDir() == TouchStick::DIR_NONE && Near(s.GetBaseX(), 230) && Near(s.GetBaseY(), 510), "a thumb in the middle doesn't move Dink");
		s.Release();
		s.Press(500, 300);
		Check(s.GetDir() == TouchStick::DIR_NONE && Near(s.GetBaseX(), 500) && Near(s.GetBaseY(), 300), "the pad comes to the thumb");
		s.Move(475, 300);
		Check(s.GetDir() == TouchStick::DIR_LEFT, "and steers from there");
		s.Release();
		Check(!s.IsActive() && s.GetDir() == TouchStick::DIR_NONE && Near(s.GetBaseX(), 200) && Near(s.GetBaseY(), 500), "letting go stops and sends it home");
		s.Move(700, 300);
		Check(s.GetDir() == TouchStick::DIR_NONE, "a move without a press does nothing");
	}
	{
		TouchStick s = MakeStick();
		s.Press(500, 300);
		bool bOK = true;
		for (int i = 0; i < 8; i++)
		{
			s.Move(s.GetBaseX(), s.GetBaseY());
			MoveAtAngle(s, i*45.0f, 60);
			if (s.GetDir() != i) bOK = false;
		}
		Check(bOK, "all eight directions");

		//every angle must give a direction
		bOK = true;
		for (int a = 0; a < 3600; a++)
		{
			s.Move(s.GetBaseX(), s.GetBaseY());
			MoveAtAngle(s, a / 10.0f, 60);
			if (s.GetDir() == TouchStick::DIR_NONE) bOK = false;
		}
		Check(bOK, "no angle is dead");
	}
	{
		TouchStick s = MakeStick();
		s.Press(500, 300);
		MoveAtAngle(s, 0, 60);
		int changes = 0, last = s.GetDir();
		for (int i = 0; i < 100; i++)
		{
			MoveAtAngle(s, (i % 2) ? 23.0f : 28.0f, 60); //a thumb shaking on the border
			if (s.GetDir() != last) { changes++; last = s.GetDir(); }
		}
		Check(changes == 0, "no flicker between two directions");
		MoveAtAngle(s, 40, 60);
		Check(s.GetDir() == TouchStick::DIR_UP_RIGHT, "a real turn still turns");

		changes = 0;
		MoveAtAngle(s, 90, 30);
		last = s.GetDir();
		for (int i = 0; i < 100; i++)
		{
			MoveAtAngle(s, 90, (i % 2) ? 17.0f : 21.0f); //shaking on the edge of the dead zone
			if (s.GetDir() != last) { changes++; last = s.GetDir(); }
		}
		Check(changes == 0, "no flicker at the dead zone");
		MoveAtAngle(s, 90, 5);
		Check(s.GetDir() == TouchStick::DIR_NONE, "back to the middle stops");
	}
	{
		TouchStick s = MakeStick();
		s.Press(500, 300);
		s.Move(800, 300);
		Check(s.GetDir() == TouchStick::DIR_RIGHT && Near(s.GetBaseX(), 720), "the pad follows a thumb that slides away");
		s.Move(695, 300);
		Check(s.GetDir() == TouchStick::DIR_LEFT, "so turning around is a short move");
		s.Move(5000, 300);
		Check(Near(s.GetBaseX(), 950) && s.GetDir() == TouchStick::DIR_RIGHT, "the pad stays on the screen");
		float x, y;
		s.GetKnobOffset(&x, &y);
		Check(Near(x, 80) && Near(y, 0), "the knob stays on the pad");
	}
	{
		TouchStick s = MakeStick();
		s.PressAround(600, 400, 600, 350);
		Check(s.GetDir() == TouchStick::DIR_UP && Near(s.GetBaseX(), 600), "a thumb that keeps steering through a rebuild");
	}

	printf("%s\n", g_failed ? "FAILED" : "ALL PASSED");
	return g_failed ? 1 : 0;
}
