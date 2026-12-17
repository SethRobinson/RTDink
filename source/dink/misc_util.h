#ifndef misc_util_h__
#define misc_util_h__

#include "PlatformSetup.h"


const int32 C_DINK_SCREENSIZE_X = 640;
const int32 C_DINK_SCREENSIZE_Y = 480;

void getdir(char final[]);

//script text from a .d or .c file: inSize bytes in, no more than destSize bytes out (see misc_util.cpp)
void dink_decompress (unsigned char *in, int inSize, char * destBuf, int destSize);
void decompress_nocomp (uint8 *in, int inSize, char *destBuf, int destSize);
#ifndef SAFE_RELEASE
	#define SAFE_RELEASE(p)      { if(p) { (p)->Release(); (p)=NULL; } }
#endif
void strchar(char *string, char ch) /* This acts in the same way as strcat except it combines a string and a single character, updating the null at the end. */;
//the buffers these two write to come with their size: text that doesn't fit is cut, never written past the end
bool separate_string (const char *str, int num, char liney, char *return1, size_t returnSize);
void replace(const char *this1, const char *that, char *line, size_t lineSize);
char * lmon(int money, char *dest);
void reverse(char *st);
#endif // misc_util_h__