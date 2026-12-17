// Regression test for the readers of files a DMOD ships: the script text decoder and the two string helpers
// every script and dink.ini line goes through (source/dink/misc_util.cpp), and the dir.ff sprite pack reader
// (source/dink/FFReader.cpp).  The contents of those files are input from a stranger, so each case here hands
// the reader something that doesn't hold what it says and checks that it is cut or turned down, and that
// nothing is written outside the buffer it was given.
//
// Standalone: no game build needed, tests/dmod_files_stubs stands in for the engine.  From the RTDink dir:
//   cl /nologo /EHsc /W3 /WX /I tests\dmod_files_stubs /I source\dink tests\dmod_files.cpp
//      source\dink\misc_util.cpp source\dink\FFReader.cpp
//   g++ -std=c++11 -Wall -Wextra -Werror -I tests/dmod_files_stubs -I source/dink tests/dmod_files.cpp
//      source/dink/misc_util.cpp source/dink/FFReader.cpp -o dmod_files
// then run it with the path of an empty folder it may write its dir.ff files to (it deletes nothing).
// Add /fsanitize=address (or -fsanitize=address) to have reads past a buffer reported too.
// Exits 0 on success, 1 on any failure.  Checks are explicit (not assert) so they run in NDEBUG builds.

#include "PlatformPrecomp.h"
#include "misc_util.h"
#include "FFReader.h"

static int g_failures = 0;
static int g_checks = 0;

static void Check(bool ok, const string &what)
{
	g_checks++;
	if (!ok)
	{
		printf("FAIL: %s\n", what.c_str());
		g_failures++;
	}
}

//a buffer of exactly the size asked for (so a heap checker sees a step past it), with a second copy of the
//test done on a buffer that has marked bytes after it, for builds without one
class Buffer
{
public:
	Buffer(size_t size) : m_size(size)
	{
		m_pExact = new char[size];
		memset(m_pExact, 0, size);
		m_guarded.assign(size + C_GUARD, C_MARK);
		m_guarded[0] = 0;
	}
	~Buffer() { delete [] m_pExact; }

	char * Exact() { return m_pExact; }
	char * Guarded() { return &m_guarded[0]; }
	int Size() const { return (int)m_size; }
	bool Intact() const
	{
		for (size_t i = m_size; i < m_guarded.size(); i++) if (m_guarded[i] != C_MARK) return false;
		return true;
	}

private:
	enum { C_GUARD = 256 };
	static const char C_MARK = 0x5A;
	size_t m_size;
	char *m_pExact;
	vector<char> m_guarded;
};

//runs a decode twice (see Buffer) and returns the text
static string Decode(const vector<uint8> &file, int destSize, bool bPlainText, bool *pIntactOut)
{
	Buffer out(destSize);

	//the input is a heap block of exactly the file's size too
	uint8 *pIn = new uint8[file.size() ? file.size() : 1];
	if (!file.empty()) memcpy(pIn, &file[0], file.size());

	if (bPlainText)
	{
		decompress_nocomp(pIn, (int)file.size(), out.Exact(), out.Size());
		decompress_nocomp(pIn, (int)file.size(), out.Guarded(), out.Size());
	}
	else
	{
		dink_decompress(pIn, (int)file.size(), out.Exact(), out.Size());
		dink_decompress(pIn, (int)file.size(), out.Guarded(), out.Size());
	}
	delete [] pIn;

	*pIntactOut = out.Intact();
	return string(out.Guarded());
}

static vector<uint8> Bytes(const char *pText) { return vector<uint8>(pText, pText + strlen(pText)); }

static void TestScriptDecoder()
{
	bool bIntact = false;

	//a .d file: its first byte is 128 + the number of pairs, the pairs follow, then the text, where a byte
	//of 128 and up stands for a pair
	{
		const uint8 file[] = { 0x81, 'h', 'i', 0x80, ' ', 0x80, '\r', '\t', 'x', 0 };
		const string text = Decode(vector<uint8>(file, file + sizeof(file)), 64, false, &bIntact);
		Check(text == "hi hi\n x", "a plain .d file decodes (got \"" + text + "\")");
		Check(bIntact, "a plain .d file stays in its buffer");
	}

	{
		//a CR becomes a line end of its own and a tab a space, as they always have
		const string text = Decode(Bytes("void main( void )\r\n{\r\n\t}\r\n"), 64, true, &bIntact);
		Check(text == "void main( void )\n\n{\n\n }\n\n", "a plain .c file decodes");
	}

	//a pair that holds itself: it makes text forever
	{
		const uint8 file[] = { 0x81, 'A', 0x80, 0x80, 0 };
		const string text = Decode(vector<uint8>(file, file + sizeof(file)), 100, false, &bIntact);
		Check(bIntact, "a .d file that never ends stays in its buffer");
		Check(text.size() <= 99, "a .d file that never ends is cut to the buffer");
	}

	//pairs made of pairs, as deep as it goes
	{
		vector<uint8> file;
		file.push_back(0xFF);
		for (int i = 0; i < 127; i++) { file.push_back(uint8(0x80 + (i + 1) % 127)); file.push_back(uint8(0x80 + (i + 1) % 127)); }
		file.push_back(0x80);
		file.push_back(0);
		Decode(file, 5000, false, &bIntact);
		Check(bIntact, "a .d file of nested pairs stays in its buffer");
	}

	//pairs that don't come back to themselves, so the text they make is 2^20 bytes: more than fits
	{
		vector<uint8> file;
		file.push_back(uint8(0x80 + 20));
		for (int i = 0; i < 20; i++)
		{
			const uint8 next = (i == 19) ? uint8('z') : uint8(0x80 + i + 1);
			file.push_back(next); file.push_back(next);
		}
		file.push_back(0x80);
		file.push_back(0);
		const string text = Decode(file, 4096, false, &bIntact);
		Check(bIntact, "a .d file that unpacks to a megabyte stays in its buffer");
		Check(text.size() == 4095, "a .d file that unpacks to a megabyte is cut to the buffer");
	}

	//files that stop early: inside the pair table, right after it, and with no bytes at all
	{
		const uint8 cut[] = { 0xFF, 'a', 'b', 'c' };
		Decode(vector<uint8>(cut, cut + sizeof(cut)), 64, false, &bIntact);
		Check(bIntact, "a .d file cut inside its pair table stays in its buffer");

		const uint8 tableOnly[] = { 0x81, 'a', 'b' };
		Decode(vector<uint8>(tableOnly, tableOnly + sizeof(tableOnly)), 64, false, &bIntact);
		Check(bIntact, "a .d file that is only a pair table stays in its buffer");

		const uint8 pairAtEnd[] = { 0x81, 'a', 'b', 'x', 0x80 }; //no ending 0, and the last byte is a pair
		const string text = Decode(vector<uint8>(pairAtEnd, pairAtEnd + sizeof(pairAtEnd)), 64, false, &bIntact);
		Check(bIntact && text == "xab", "a .d file without an ending 0 stops at its last byte");

		const string none = Decode(vector<uint8>(), 64, false, &bIntact);
		Check(bIntact && none.empty(), "an empty .d file gives no text");
		const string nonePlain = Decode(vector<uint8>(), 64, true, &bIntact);
		Check(bIntact && nonePlain.empty(), "an empty .c file gives no text");
	}

	//a text file bigger than the buffer, with no ending 0
	{
		const string text = Decode(vector<uint8>(5000, 'x'), 100, true, &bIntact);
		Check(bIntact, "a .c file bigger than the buffer stays in it");
		Check(text.size() == 99, "a .c file bigger than the buffer is cut to it");
	}

	//a buffer with no room at all
	{
		Decode(Bytes("abc"), 1, true, &bIntact);
		Check(bIntact, "a one byte buffer is only given its ending 0 (.c)");
		const uint8 file[] = { 0x80, 'a', 'b', 0 };
		Decode(vector<uint8>(file, file + sizeof(file)), 1, false, &bIntact);
		Check(bIntact, "a one byte buffer is only given its ending 0 (.d)");
	}
}

static string Separate(const string &line, int num, char liney, size_t size, bool *pIntactOut)
{
	Buffer out(size);
	separate_string(line.c_str(), num, liney, out.Exact(), size);
	separate_string(line.c_str(), num, liney, out.Guarded(), size);
	*pIntactOut = out.Intact();
	return string(out.Guarded());
}

static void TestSeparateString()
{
	bool bIntact = false;

	Check(Separate("say_stop(\"Hello there\", 1);", 1, '(', 100, &bIntact) == "say_stop", "the word before the bracket");
	Check(Separate("load_sequence_now graphics\\dink\\walk\\ds-w1- 71 43 38 72 -14 -9 14 9", 3, ' ', 100, &bIntact) == "71", "the third word of a dink.ini line");
	Check(Separate("one two", 5, ' ', 100, &bIntact).empty(), "a word the line doesn't have is empty");
	Check(Separate("", 1, ' ', 100, &bIntact).empty(), "an empty line has no words");

	const string longWord(700, 'w');
	const string cut = Separate("a b " + longWord + " d", 3, ' ', 100, &bIntact);
	Check(bIntact, "a 700 character word stays in a 100 byte buffer");
	Check(cut == string(99, 'w'), "a 700 character word is cut to 99 characters");

	Check(Separate("a b " + longWord + " d", 4, ' ', 100, &bIntact) == "d", "the word after a long one is still found");

	Separate(longWord, 1, ' ', 1, &bIntact);
	Check(bIntact, "a one byte buffer is only given its ending 0");
}

static string Replace(const string &line, const char *pThis, const char *pThat, size_t size, bool *pIntactOut)
{
	Buffer out(size);
	strcpy(out.Exact(), line.c_str());
	strcpy(out.Guarded(), line.c_str());
	replace(pThis, pThat, out.Exact(), size);
	replace(pThis, pThat, out.Guarded(), size);
	*pIntactOut = out.Intact();
	return string(out.Guarded());
}

static void TestReplace()
{
	bool bIntact = false;

	Check(Replace("Gold: &gold and &GOLD", "&gold", "12345", 40, &bIntact) == "Gold: 12345 and 12345", "every match is replaced, whatever its case");
	Check(Replace("a;b;c;", ";", "", 40, &bIntact) == "abc", "replacing with nothing removes");
	Check(Replace("nothing here", "&x", "1", 40, &bIntact) == "nothing here", "no match leaves the line alone");

	//growing: 18 names of 2 characters become 10 each, in a buffer of 40
	const string grown = Replace("&a&a&a&a&a&a&a&a&a&a&a&a&a&a&a&a&a&a", "&a", "1234567890", 40, &bIntact);
	Check(bIntact, "text that grows stays in its buffer");
	Check(grown.size() < 40, "text that grows still has its ending 0 in the buffer");

	//a value that holds the name it replaces
	Replace("x &a x", "&a", "&a", 40, &bIntact);
	Check(bIntact, "a value equal to its name stops");
	Replace("x &a x", "&a", "<&a>", 40, &bIntact);
	Check(bIntact, "a value holding its name stops, in its buffer");
	Replace("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "a", "aa", 40, &bIntact);
	Check(bIntact, "a line that is full already stays in its buffer");

	const string longLine(600, 'q');
	Check(Replace(longLine + "\n", "\n", "", 700, &bIntact) == longLine, "a 600 character line keeps its length");
	Check(bIntact, "a 600 character line stays in its buffer");

	Replace("&a", "&a", string(5000, 'v').c_str(), 40, &bIntact);
	Check(bIntact, "a value bigger than the buffer stays out of it");
}

struct FFEntry
{
	int offset; //-1 = where the data really is, -2 = where it really ends
	const char *pName;
};

static const char * const C_FF_PAYLOAD = "these are the bytes of a.bmp";

static string WriteDirFF(const string &dir, const char *pCaseName, int count, const FFEntry *pEntries, int entryCount, int extraBytes = 0)
{
	const int payloadSize = (int)strlen(C_FF_PAYLOAD);
	const int dataStart = 4 + entryCount * 17;

	vector<uint8> file(dataStart, 0);
	const int countInFile = (count == -1000) ? entryCount : count;
	memcpy(&file[0], &countInFile, 4);
	for (int i = 0; i < entryCount; i++)
	{
		int offset = pEntries[i].offset;
		if (offset == -1) offset = dataStart;
		if (offset == -2) offset = dataStart + payloadSize;
		memcpy(&file[4 + i * 17], &offset, 4);
		const size_t nameLen = strlen(pEntries[i].pName);
		memcpy(&file[8 + i * 17], pEntries[i].pName, nameLen < 13 ? nameLen : 13); //13 characters leave no ending 0
	}
	file.insert(file.end(), C_FF_PAYLOAD, C_FF_PAYLOAD + payloadSize);
	file.resize(file.size() + extraBytes, 0);

	//each case in a base path of its own (the reader looks for <path>dir.ff)
	const string basePath = dir + "/" + pCaseName + "_";
	FILE *fp = fopen((basePath + "dir.ff").c_str(), "wb");
	if (!fp) return "";
	fwrite(&file[0], 1, file.size(), fp);
	fclose(fp);
	return basePath;
}

static void TestDirFF(const string &dir)
{
	struct FFCase
	{
		const char *pName;
		int count; //-1000 = the real count
		FFEntry entries[4];
		int entryCount;
		bool bShouldLoad;
	};

	const FFCase cases[] =
	{
		{ "good", -1000, { { -1, "a.bmp" }, { -2, "" } }, 2, true },
		{ "name_in_capitals", -1000, { { -1, "A.BMP" }, { -2, "" } }, 2, true },
		{ "count_huge", 0x7fffffff, { { -1, "a.bmp" }, { -2, "" } }, 2, true },
		{ "count_negative", -5, { { -1, "a.bmp" }, { -2, "" } }, 2, true },
		{ "count_one_too_many", 3, { { -1, "a.bmp" }, { -2, "" } }, 2, true },
		{ "count_zero", 0, { { -1, "a.bmp" }, { -2, "" } }, 2, false },
		{ "end_before_start", -1000, { { -1, "a.bmp" }, { 3, "" } }, 2, false },
		{ "end_past_the_file", -1000, { { -1, "a.bmp" }, { 0x7ffffff0, "" } }, 2, false },
		{ "end_negative", -1000, { { -1, "a.bmp" }, { -2000000000, "" } }, 2, false },
		{ "start_negative", -1000, { { -50, "a.bmp" }, { -2, "" } }, 2, false },
		{ "start_past_the_file", -1000, { { 0x7ffffff0, "a.bmp" }, { 0x7ffffff8, "" } }, 2, false },
		{ "no_end_entry", -1000, { { -1, "a.bmp" } }, 1, false },
		{ "name_without_end", -1000, { { -1, "a.bmpXXXXXXXX" }, { -2, "" } }, 2, false },
		//an empty slot (offset 0) between an entry and its end is stepped over, as the original packer leaves them
		{ "empty_slot", -1000, { { -1, "a.bmp" }, { 0, "" }, { -2, "" } }, 3, true },
		{ "empty_slot_then_nothing", -1000, { { -1, "a.bmp" }, { 0, "" } }, 2, false },
	};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		const FFCase &tc = cases[i];
		const string basePath = WriteDirFF(dir, tc.pName, tc.count, tc.entries, tc.entryCount);
		Check(!basePath.empty(), string("can write the dir.ff for ") + tc.pName);
		if (basePath.empty()) continue;

		FFReader reader;
		reader.Init("", "", basePath, false);

		int size = -1;
		uint8 *pData = reader.LoadFileIntoMemory("a.bmp", &size, "a.bmp");
		const bool bLoaded = pData != NULL;
		const bool bRight = bLoaded && size == (int)strlen(C_FF_PAYLOAD) && memcmp(pData, C_FF_PAYLOAD, size) == 0 && pData[size] == 0;
		delete [] pData;

		if (tc.bShouldLoad)
		{
			Check(bLoaded, string("dir.ff ") + tc.pName + ": the file in it loads");
			if (bLoaded) Check(bRight, string("dir.ff ") + tc.pName + ": the right bytes come back");
		}
		else
		{
			Check(!bLoaded, string("dir.ff ") + tc.pName + ": nothing is loaded");
		}

		Check(!reader.DoesFileExist("zzz.bmp", "zzz.bmp"), string("dir.ff ") + tc.pName + ": a name that isn't in it isn't found");
	}

	//files too short to hold an index at all
	{
		const char *shortNames[] = { "empty", "two_bytes" };
		for (int i = 0; i < 2; i++)
		{
			const string basePath = dir + "/" + shortNames[i] + "_";
			FILE *fp = fopen((basePath + "dir.ff").c_str(), "wb");
			if (fp)
			{
				if (i == 1) fwrite("\x05\x00", 1, 2, fp);
				fclose(fp);
			}
			FFReader reader;
			reader.Init("", "", basePath, false);
			int size = -1;
			uint8 *pData = reader.LoadFileIntoMemory("a.bmp", &size, "a.bmp");
			Check(pData == NULL, string("dir.ff ") + shortNames[i] + ": nothing is loaded");
			delete [] pData;
		}
	}
}

int main(int argc, char *argv[])
{
	if (argc < 2)
	{
		printf("Usage: dmod_files <empty folder to write test files to>\n");
		return 1;
	}

	TestScriptDecoder();
	TestSeparateString();
	TestReplace();
	TestDirFF(argv[1]);

	if (g_failures)
	{
		printf("dmod_files: %d of %d check(s) failed\n", g_failures, g_checks);
		return 1;
	}

	printf("dmod_files: all %d checks passed\n", g_checks);
	return 0;
}
