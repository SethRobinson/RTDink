#ifndef TouchStick_h__
#define TouchStick_h__

#include <math.h>

//The math of the on-screen joypad: turns a thumb on the glass into one of Dink's eight directions.
//No engine code in here, tests/touch_stick.cpp tests it on its own.
//
//How it works:
// - A thumb that lands on the arrows presses them, like on a real d-pad: Dink walks at once.
// - A thumb that lands anywhere else gets the pad moved under it, and steers by moving from there.  You
//   can't feel the middle of a pad on glass, so it has to come to the thumb.
// - The pad follows a thumb that slides off it, so turning around never takes more than a short move.
// - Leaving a direction takes a few degrees more than getting into it, so a thumb that rests between two
//   of them doesn't make Dink flicker.  Same for the dead zone in the middle.

class TouchStick
{
public:

	enum
	{
		DIR_NONE = -1, DIR_UP, DIR_UP_RIGHT, DIR_RIGHT, DIR_DOWN_RIGHT, DIR_DOWN, DIR_DOWN_LEFT, DIR_LEFT, DIR_UP_LEFT
	};

	TouchStick()
	{
		m_radius = 100;
		m_homeX = m_homeY = m_baseX = m_baseY = m_fingerX = m_fingerY = 0;
		m_minX = m_minY = -1000000;
		m_maxX = m_maxY = 1000000;
		m_dir = DIR_NONE;
		m_bActive = false;
	}

	//where the pad rests, and how far it is from its middle to the tip of an arrow
	void SetHome(float x, float y, float radius)
	{
		m_homeX = x;
		m_homeY = y;
		m_radius = radius;
		if (!m_bActive) { m_baseX = x; m_baseY = y; }
	}

	//the middle of the pad never leaves this area
	void SetLimits(float minX, float minY, float maxX, float maxY)
	{
		m_minX = minX;
		m_minY = minY;
		m_maxX = maxX;
		m_maxY = maxY;
	}

	void Press(float x, float y)
	{
		float distance = Length(x - m_homeX, y - m_homeY);
		if (distance >= m_radius*0.45f && distance <= m_radius*1.2f)
		{
			PressAround(m_homeX, m_homeY, x, y); //on an arrow
		}
		else
		{
			PressAround(x, y, x, y);
		}
	}

	//for a thumb that was already steering, the middle is known
	void PressAround(float baseX, float baseY, float x, float y)
	{
		m_bActive = true;
		m_dir = DIR_NONE;
		m_baseX = Clamp(baseX, m_minX, m_maxX);
		m_baseY = Clamp(baseY, m_minY, m_maxY);
		Move(x, y);
	}

	void Move(float x, float y)
	{
		if (!m_bActive) return;

		m_fingerX = x;
		m_fingerY = y;
		float offX = x - m_baseX;
		float offY = y - m_baseY;
		float distance = Length(offX, offY);
		float leash = GetLeash();

		if (distance > leash)
		{
			//let it pull the pad along
			m_baseX = Clamp(x - offX*leash / distance, m_minX, m_maxX);
			m_baseY = Clamp(y - offY*leash / distance, m_minY, m_maxY);
			offX = x - m_baseX;
			offY = y - m_baseY;
			distance = Length(offX, offY);
		}

		if (distance < m_radius*(m_dir == DIR_NONE ? 0.20f : 0.14f))
		{
			m_dir = DIR_NONE;
			return;
		}

		//degrees clockwise from up
		float angle = (float)(atan2(offX, -offY)*180.0 / 3.14159265358979);
		if (angle < 0) angle += 360;

		if (m_dir != DIR_NONE && AngleBetween(angle, m_dir*45.0f) <= GetHalfWidth(m_dir) + 6) return; //still in it

		for (int i = 0; i < 8; i++)
		{
			if (AngleBetween(angle, i*45.0f) <= GetHalfWidth(i))
			{
				m_dir = i;
				return;
			}
		}
	}

	void Release()
	{
		m_bActive = false;
		m_dir = DIR_NONE;
		m_baseX = m_homeX;
		m_baseY = m_homeY;
	}

	bool IsActive() const { return m_bActive; }
	int GetDir() const { return m_dir; }
	float GetBaseX() const { return m_baseX; }
	float GetBaseY() const { return m_baseY; }
	float GetLeash() const { return m_radius*0.8f; }

	//where to draw the knob, seen from the middle of the pad
	void GetKnobOffset(float *pX, float *pY) const
	{
		*pX = *pY = 0;
		if (!m_bActive) return;

		*pX = m_fingerX - m_baseX;
		*pY = m_fingerY - m_baseY;
		float distance = Length(*pX, *pY);
		if (distance > GetLeash())
		{
			*pX *= GetLeash() / distance;
			*pY *= GetLeash() / distance;
		}
	}

private:

	static float Length(float x, float y) { return (float)sqrt(x*x + y*y); }
	static float Clamp(float v, float low, float high) { return v < low ? low : (v > high ? high : v); }

	static float AngleBetween(float a, float b)
	{
		float d = (float)fabs(a - b);
		return d > 180 ? 360 - d : d;
	}

	//straight lines are what you want most of the time, so they get a bit more room than the diagonals
	static float GetHalfWidth(int dir) { return (dir % 2) == 0 ? 25.0f : 20.001f; }

	float m_radius;
	float m_homeX, m_homeY;
	float m_baseX, m_baseY;
	float m_fingerX, m_fingerY;
	float m_minX, m_minY, m_maxX, m_maxY;
	int m_dir;
	bool m_bActive;
};

#endif // TouchStick_h__
