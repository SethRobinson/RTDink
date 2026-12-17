#include "PlatformPrecomp.h"
#include "misc_util.h"
#include "util/MiscUtils.h"
void strchar(char *string, char ch)
/* This acts in the same way as strcat except it combines a string and
a single character, updating the null at the end. */
{
	int last;
	last=(int)strlen(string);
	string[last]=ch;
	string[last+1]=0;
}


//Both of these turn a script file into text.  pIn holds inSize bytes (a 0 ends it sooner), and no more than
//destSize bytes are written, the ending 0 included: a script that would be longer is cut there.
void dink_decompress( unsigned char *in, int inSize, char * destBuf, int destSize )
{
	if (destSize < 2) return;

	const int stackSize = 2*1024;
	unsigned char stack[stackSize], pair[128][2];
	int c, top = 0;
	memset(stack, 0, stackSize);
	memset(pair, 0, 128*2);

	const unsigned char *pEnd = in + (inSize > 0 ? inSize : 0);
	int outputSize = 0;

	destBuf[0] = 0;
	if (in >= pEnd) return;

	c = *in; in++;

	if (c > 127)
	{
		//read optional pair count and pair table
		int readCount = (c-128)*2;
		if (readCount > (int)(pEnd - in)) readCount = (int)(pEnd - in); //the file ends inside its table
		memcpy(&pair,in, readCount );
		in += readCount;
	}
	else
	{
		if (c == '\r') c = '\n';
		if (c == 9) c = ' ';

		strchar(destBuf,c);
	}
	//    putc(c,out);

	for (;;)
	{

		/* Pop byte from stack or read byte from file */
		if (top)
			c = stack[--top];
		else
		{
			if (in >= pEnd || (c = *in) == 0) break;
			in++;
		}
		
		/* Push pair on stack or output byte to file */
		if (c > 127)
		{
			if (top > stackSize-2 ) //two bytes are pushed
			{
#ifdef _DEBUG
				LogMsg("Malformed .d file, can't read it.  Would overwrite random memory on the old Dink versions.");
				LogMsg("Decompressed to %d bytes", outputSize);
#endif
				destBuf[outputSize] = 0;
				return;
			}
			stack[top++] = pair[c-128][1];
			stack[top++] = pair[c-128][0];
		}
		else
		{
			if (c == '\r') c = '\n';
			if (c == 9) c = ' ';

			if (outputSize >= destSize-1)
			{
				LogMsg("Script is too big, only the first %d bytes of it are used", outputSize);
				break;
			}

			destBuf[outputSize] = c;
			outputSize++;
			}
	}

	destBuf[outputSize] = 0;
#ifdef _DEBUG
//LogMsg("Decompressed to %d bytes", outputSize);
#endif
}

void decompress_nocomp (uint8 *in, int inSize, char *destBuf, int destSize)
{
	if (destSize < 1) return;

	int c;
	const uint8 *pEnd = in + (inSize > 0 ? inSize : 0);

	int outputSize = 0;

	for (;;)
	{
			if (in >= pEnd || (c = *in) == 0) break;
			in++;
		
			if (c == '\r') c = '\n';
			if (c == 9) c = ' ';

			if (outputSize >= destSize-1)
			{
				LogMsg("Script is too big, only the first %d bytes of it are used", outputSize);
				break;
			}

			destBuf[outputSize] = c;
			outputSize++;
		
	}

	destBuf[outputSize] = 0;
#ifdef _DEBUG
	//LogMsg("Decompressed to %d bytes", outputSize);
#endif
}


/*


void decompress (FILE *in, char destBuf[])
{
const int stackSize = 512*1024;
unsigned char stack[stackSize], pair[128][2];
int c, top = 0;

int outputSize = 0;


if ((c = getc(in)) > 127)
fread(pair,2,c-128,in);
else
{
	if (c == '\r') c = '\n';
	if (c == 9) c = ' ';

	strchar(destBuf,c);
}
//    putc(c,out);

for (;;) {


	if (top)
		c = stack[--top];
	else if ((c = getc(in)) == EOF)
		break;

	
	if (c > 127)
	{
		if (top >= stackSize )
		{
			LogMsg("Malformed .d file, can't read it.  Would overwrite random memory on the old Dink versions.");
			destBuf[outputSize] = 0;
			return;
		}
		stack[top++] = pair[c-128][1];
		stack[top++] = pair[c-128][0];
	}
	else
	{
		if (c == '\r') c = '\n';
		if (c == 9) c = ' ';

		strchar(destBuf,c);//     putc(c,out);
		outputSize++;
	}
}

destBuf[outputSize] = 0;
#ifdef _DEBUG
//LogMsg("Decompressed to %d bytes", outputSize);
#endif
}


void decompress_nocomp (FILE *in, char destBuf[])
{
	//let's do it, only this time decompile OUR style

	unsigned char stack[16], pair[128][2];
	short c, top = 0;

	if ((c = getc(in)) > 255)
		fread(pair,2,c-128,in);
	else
	{
		if (c == '\r') c = '\n';
		if (c == 9) c = ' ';

		strchar(destBuf,c);
	}
	//    putc(c,out);

	for (;;) {

	if (top)
			c = stack[--top];
		else if ((c = getc(in)) == EOF)
			break;

		if (c > 255) {
			stack[top++] = pair[c-128][1];
			stack[top++] = pair[c-128][0];
		}
		else
		{
			if (c == '\r') c = '\n';
			if (c == 9) c = ' ';

			strchar(destBuf,c);//     putc(c,out);
		}
	}
}

*/

//Replaces every this1 in line with that (case doesn't matter).  line is a buffer of lineSize bytes: a
//replacement that would make the text longer than that is not made, and nothing after it is either.
void replace(const char *this1, const char *that, char *line, size_t lineSize)
{
	const size_t thisLen = strlen(this1);
	const size_t thatLen = strlen(that);
	if (thisLen == 0) return;

	string hold;
	string thisup(this1);
	ToUpperCase(&thisup[0]);

	size_t u;
	int checker;

	//'that' can hold this1 again (a script can name a variable so its own value brings it back), which used to
	//replace forever: this many rounds is more than any line has room for
	int roundsLeft = (int)lineSize + 16;

start:

	if (roundsLeft-- <= 0) return;

	{
		string lineup(line);
		ToUpperCase(&lineup[0]);
		if (strstr(lineup.c_str(),thisup.c_str()) == NULL) return;
	}

	const size_t lineLen = strlen(line);

	checker = -1;
	for (u = 0; u < lineLen; u++)
	{
		if (checker > -1)
		{
			if (toupper((unsigned char)line[u]) == toupper((unsigned char)this1[checker]))
			{
				if ((size_t)checker+1 == thisLen)
				{
doit:
					u = u - thisLen;
					u++;

					if (lineLen - thisLen + thatLen + 1 > lineSize)
					{
						LogMsg("Text is too long to put a value in: %s", line);
						return;
					}

					hold.assign(line, u);
					hold.append(that, thatLen);
					hold.append(line + u + thisLen, lineLen - u - thisLen);
					memcpy(line, hold.c_str(), hold.length()+1);
					goto start;
				}
				checker++;
			} else { checker = -1;    }
		}
		if( checker == -1)
		{
			if (toupper((unsigned char)line[u]) == toupper((unsigned char)this1[0]))
			{
				checker = 1;
				if (thisLen == 1) goto doit;
			}
		}
	}
}

//OPTIMIZE - this function is dumb, especially the way it tries to remove the last /n
//return1 is a buffer of returnSize bytes; a piece that is longer is cut to fit
bool separate_string (const char *str, int num, char liney, char *return1, size_t returnSize) 
{
	if (returnSize == 0) return false;

	int l;
	size_t k;
	l = 1;

	size_t outLen = 0;
	return1[0] = 0;

	const size_t strLength = strlen(str);

	for (k = 0; k <= strLength; k++)
	{
		if (str[k] == liney)
		{
			l++;
			if (l == num+1)
				goto done;

			if (k < strLength)
			{
				outLen = 0;
				return1[0] = 0;
			}
		}
		if (str[k] != liney && str[k] != 0)
		{
			if (outLen < returnSize-1)
			{
				return1[outLen++] = str[k];
				return1[outLen] = 0;
			}
		}
	}

	if (l < num)  return1[0] = 0;

	replace("\n","",return1, returnSize); //Take the /n off it.

	return(false);

done:

	if (l < num)  return1[0] = 0;

	replace("\n","",return1, returnSize); //Take the /n off it.

	return(true);
}
