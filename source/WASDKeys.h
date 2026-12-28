#ifndef WASDKeys_h__
#define WASDKeys_h__

//W, A, S and D as a second set of arrow keys.  Only decides which key press counts, App::OnRawKeyboard turns
//those into the arrow key presses the whole game already understands.  No engine code in here,
//tests/wasd_keys.cpp tests it on its own.
//
//A DMOD can put any key to its own use with a script called story/key-<number>.c.  Of 395 add-on
//downloads looked at, 31 do that with one of these four (mostly S, for a status screen), so when a DMOD has a
//script for any of them, none of the four walk: a DMOD's own key always wins, and three out of four
//directions would only be confusing.

class WASDKeys
{
public:

	enum { DIR_NONE = -1, DIR_UP, DIR_LEFT, DIR_DOWN, DIR_RIGHT, DIR_COUNT };

	WASDKeys() { Reset(); }

	//what a DMOD's script for that direction's key is numbered: always the capital letter
	static int GetKeyScriptNumber(int dir)
	{
		static const int letters[DIR_COUNT] = { 'W', 'A', 'S', 'D' };
		return letters[dir];
	}

	//Windows and Mac send capital letters for a key, the others can send small ones.  On Windows the numbers of
	//the small letters are other keys (a is 1 on the number pad), so say bSmallLettersToo = false there.
	static int GetDirection(unsigned int key, bool bSmallLettersToo)
	{
		if (bSmallLettersToo && key >= 'a' && key <= 'z') key -= 'a' - 'A';
		for (int i = 0; i < DIR_COUNT; i++)
		{
			if (key == (unsigned int)GetKeyScriptNumber(i)) return i;
		}
		return DIR_NONE;
	}

	//True if this should press (or let go of) the arrow key.  Whatever was pressed is always let go of again, also
	//when it isn't allowed anymore by then, or Dink would keep walking.
	bool OnKey(int dir, bool bDown, bool bAllowed)
	{
		if (dir < 0 || dir >= DIR_COUNT) return false;
		if (bDown)
		{
			if (!bAllowed || m_bHeld[dir]) return false;
			m_bHeld[dir] = true;
			return true;
		}
		if (!m_bHeld[dir]) return false;
		m_bHeld[dir] = false;
		return true;
	}

	//Alt+D or Cmd+S is a shortcut, not a step
	void SetShortcutKeyHeld(bool bHeld) { m_bShortcutKeyHeld = bHeld; }
	bool IsShortcutKeyHeld() const { return m_bShortcutKeyHeld; }

	bool IsHeld(int dir) const { return m_bHeld[dir]; }

	void Reset()
	{
		for (int i = 0; i < DIR_COUNT; i++) m_bHeld[i] = false;
		m_bShortcutKeyHeld = false;
	}

private:

	bool m_bHeld[DIR_COUNT];
	bool m_bShortcutKeyHeld;
};

#endif // WASDKeys_h__
