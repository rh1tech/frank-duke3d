// A.ASM replacement using C
// Mainly by Ken Silverman, with things melded with my port by
// Jonathon Fowler (jf@jonof.id.au)
//
// "Build Engine & Tools" Copyright (c) 1993-1997 Ken Silverman
// Ken Silverman's official web site: "http://www.advsys.net/ken"
// See the included license file "BUILDLIC.TXT" for license info.

#include "a.h"

#ifdef USING_A_C

#include "compat.h"

int krecip(int num);	// from engine.c
#ifdef FRANK_BOARD
// frank-duke: engine.c's krecipasm inline here: slopevlin called krecip for
// every pixel (1% of a frame in the call alone)
extern int reciptable[2048];
static inline int frank_krecip(int i)
{
	float f = (float)i; i = *(int *)&f;
	return((reciptable[(i>>12)&2047]>>(((i-0x3f800000)>>23)&31))^(i>>31));
}
#define krecip frank_krecip
#endif

#define BITSOFPRECISION 3
#define BITSOFPRECISIONPOW 8

extern int asm1, asm2, asm4, fpuasm, globalx3, globaly3;
extern intptr_t asm3;
#ifndef FRANK_BOARD
extern void *reciptable;
#endif

static int bpl, transmode = 0;
static int glogx, glogy, gbxinc, gbyinc, gpinc;
static unsigned char *gbuf, *gpal, *ghlinepal, *gtrans;

	//Global variable functions
void setvlinebpl(int dabpl) { bpl = dabpl; }
void fixtransluscence(void *datransoff) { gtrans = (unsigned char *)datransoff; }
void settransnormal(void) { transmode = 0; }
void settransreverse(void) { transmode = 1; }


	//Ceiling/floor horizontal line functions
void sethlinesizes(int logx, int logy, void *bufplc)
	{ glogx = logx; glogy = logy; gbuf = (unsigned char *)bufplc; }
void setpalookupaddress(void *paladdr) { ghlinepal = (unsigned char *)paladdr; }
void setuphlineasm4(int bxinc, int byinc) { gbxinc = bxinc; gbyinc = byinc; }
// frank-blood: the inner loops keep their state in locals. A store through a
// char pointer may alias any global, so the compiler otherwise reloads every
// global it reads after each pixel. Same results, pixel for pixel.
void hlineasm4(int cnt, int skiploadincs, int paloffs, unsigned int by, unsigned int bx, void *p)
{
	const unsigned char *palptr = &ghlinepal[paloffs];
	const unsigned char *buf = gbuf;
	unsigned char *pp = (unsigned char *)p;
	const int sx = 32-glogx, ly = glogy, sy = 32-glogy;
	if (!skiploadincs) { gbxinc = asm1; gbyinc = asm2; }
	const unsigned int xinc = gbxinc, yinc = gbyinc;
	for(;cnt>=0;cnt--)
	{
		*pp = palptr[buf[((bx>>sx)<<ly)+(by>>sy)]];
		bx -= xinc;
		by -= yinc;
		pp--;
	}
}


	//Sloped ceiling/floor vertical line functions
void setupslopevlin(int logylogx, void *bufplc, int pinc)
{
	glogx = (logylogx&255); glogy = (logylogx>>8);
	gbuf = (unsigned char *)bufplc; gpinc = pinc;
}
void slopevlin(void *p, int i, void *slopaloffs, int cnt, int bx, int by)
{
	intptr_t *slopalptr;
	int bz, bzinc;
	unsigned int u, v;
	unsigned char *pp;

	bz = (int)asm3; bzinc = (asm1>>3);
	slopalptr = (intptr_t *)slopaloffs;
	pp = (unsigned char *)p;
	for(;cnt>0;cnt--)
	{
		i = krecip(bz>>6); bz += bzinc;
		u = bx+globalx3*i;
		v = by+globaly3*i;
		*pp = *(unsigned char *)(slopalptr[0]+gbuf[((u>>(32-glogx))<<glogy)+(v>>(32-glogy))]);
		slopalptr--;
		pp += gpinc;
	}
}


	//Wall,face sprite/wall sprite vertical line functions
void setupvlineasm(int neglogy) { glogy = neglogy; }
void vlineasm1(int vinc, void *paloffs, int cnt, unsigned int vplc, void *bufplc, void *p)
{
	const unsigned char *buf = (const unsigned char *)bufplc;
	const unsigned char *pal = (const unsigned char *)paloffs;
	unsigned char *pp = (unsigned char *)p;
	const int sh = glogy, stride = bpl;

	gbuf = (unsigned char *)bufplc;
	gpal = (unsigned char *)paloffs;
	for(;cnt>=3;cnt-=4)
	{
		pp[0] = pal[buf[vplc>>sh]]; vplc += vinc;
		pp[stride] = pal[buf[vplc>>sh]]; vplc += vinc;
		pp[2*stride] = pal[buf[vplc>>sh]]; vplc += vinc;
		pp[3*stride] = pal[buf[vplc>>sh]]; vplc += vinc;
		pp += 4*stride;
	}
	for(;cnt>=0;cnt--)
	{
		*pp = pal[buf[vplc>>sh]];
		pp += stride;
		vplc += vinc;
	}
}

void setupmvlineasm(int neglogy) { glogy = neglogy; }
void mvlineasm1(int vinc, void *paloffs, int cnt, unsigned int vplc, void *bufplc, void *p)
{
	const unsigned char *buf = (const unsigned char *)bufplc;
	const unsigned char *pal = (const unsigned char *)paloffs;
	unsigned char ch, *pp = (unsigned char *)p;
	const int sh = glogy, stride = bpl;

	gbuf = (unsigned char *)bufplc;
	gpal = (unsigned char *)paloffs;
	for(;cnt>=0;cnt--)
	{
		ch = buf[vplc>>sh]; if (ch != 255) *pp = pal[ch];
		pp += stride;
		vplc += vinc;
	}
}

void setuptvlineasm(int neglogy) { glogy = neglogy; }
void tvlineasm1(int vinc, void *paloffs, int cnt, unsigned int vplc, void *bufplc, void *p)
{
	unsigned char ch, *pp;

	gbuf = (unsigned char *)bufplc;
	gpal = (unsigned char *)paloffs;
	pp = (unsigned char *)p;
	if (transmode)
	{
		for(;cnt>=0;cnt--)
		{
			ch = gbuf[vplc>>glogy];
			if (ch != 255) *pp = gtrans[(*pp)+(gpal[ch]<<8)];
			pp += bpl;
			vplc += vinc;
		}
	}
	else
	{
		for(;cnt>=0;cnt--)
		{
			ch = gbuf[vplc>>glogy];
			if (ch != 255) *pp = gtrans[((*pp)<<8)+gpal[ch]];
			pp += bpl;
			vplc += vinc;
		}
	}
}

	//Floor sprite horizontal line functions
void msethlineshift(int logx, int logy) { glogx = logx; glogy = logy; }
void mhline(void *bufplc, unsigned int bx, int cntup16, int junk, unsigned int by, void *p)
{
	unsigned char ch, *pp;
	(void)junk;

	gbuf = (unsigned char *)bufplc;
	gpal = (unsigned char *)asm3;
	pp = (unsigned char *)p;
	for(cntup16>>=16;cntup16>0;cntup16--)
	{
		ch = gbuf[((bx>>(32-glogx))<<glogy)+(by>>(32-glogy))];
		if (ch != 255) *pp = gpal[ch];
		bx += asm1;
		by += asm2;
		pp++;
	}
}

void tsethlineshift(int logx, int logy) { glogx = logx; glogy = logy; }
void thline(void *bufplc, unsigned int bx, int cntup16, int junk, unsigned int by, void *p)
{
	unsigned char ch, *pp;
	(void)junk;

	gbuf = (unsigned char *)bufplc;
	gpal = (unsigned char *)asm3;
	pp = (unsigned char *)p;
	if (transmode)
	{
		for(cntup16>>=16;cntup16>0;cntup16--)
		{
			ch = gbuf[((bx>>(32-glogx))<<glogy)+(by>>(32-glogy))];
			if (ch != 255) *pp = gtrans[(*pp)+(gpal[ch]<<8)];
			bx += asm1;
			by += asm2;
			pp++;
		}
	}
	else
	{
		for(cntup16>>=16;cntup16>0;cntup16--)
		{
			ch = gbuf[((bx>>(32-glogx))<<glogy)+(by>>(32-glogy))];
			if (ch != 255) *pp = gtrans[((*pp)<<8)+gpal[ch]];
			bx += asm1;
			by += asm2;
			pp++;
		}
	}
}


	//Rotatesprite vertical line functions
void setupspritevline(void *paloffs, int bxinc, int byinc, int ysiz)
{
	gpal = (unsigned char *)paloffs;
	gbxinc = bxinc;
	gbyinc = byinc;
	glogy = ysiz;
}
void spritevline(int bx, int by, int cnt, void *bufplc, void *p)
{
	const unsigned char *buf = (const unsigned char *)bufplc, *pal = gpal;
	unsigned char *pp = (unsigned char *)p;
	const int ysiz = glogy, xinc = gbxinc, yinc = gbyinc, stride = bpl;

	gbuf = (unsigned char *)bufplc;
	for(;cnt>1;cnt--)
	{
		*pp = pal[buf[(bx>>16)*ysiz+(by>>16)]];
		bx += xinc;
		by += yinc;
		pp += stride;
	}
}

	//Rotatesprite vertical line functions
void msetupspritevline(void *paloffs, int bxinc, int byinc, int ysiz)
{
	gpal = (unsigned char *)paloffs;
	gbxinc = bxinc;
	gbyinc = byinc;
	glogy = ysiz;
}
void mspritevline(int bx, int by, int cnt, void *bufplc, void *p)
{
	const unsigned char *buf = (const unsigned char *)bufplc, *pal = gpal;
	unsigned char ch, *pp = (unsigned char *)p;
	const int ysiz = glogy, xinc = gbxinc, yinc = gbyinc, stride = bpl;

	gbuf = (unsigned char *)bufplc;
	for(;cnt>1;cnt--)
	{
		ch = buf[(bx>>16)*ysiz+(by>>16)];
		if (ch != 255) *pp = pal[ch];
		bx += xinc;
		by += yinc;
		pp += stride;
	}
}

void tsetupspritevline(void *paloffs, int bxinc, int byinc, int ysiz)
{
	gpal = (unsigned char *)paloffs;
	gbxinc = bxinc;
	gbyinc = byinc;
	glogy = ysiz;
}
void tspritevline(int bx, int by, int cnt, void *bufplc, void *p)
{
	unsigned char ch, *pp;

	gbuf = (unsigned char *)bufplc;
	pp = (unsigned char *)p;
	if (transmode)
	{
		for(;cnt>1;cnt--)
		{
			ch = gbuf[(bx>>16)*glogy+(by>>16)];
			if (ch != 255) *pp = gtrans[(*pp)+(gpal[ch]<<8)];
			bx += gbxinc;
			by += gbyinc;
			pp += bpl;
		}
	}
	else
	{
		for(;cnt>1;cnt--)
		{
			ch = gbuf[(bx>>16)*glogy+(by>>16)];
			if (ch != 255) *pp = gtrans[((*pp)<<8)+gpal[ch]];
			bx += gbxinc;
			by += gbyinc;
			pp += bpl;
		}
	}
}

void setupdrawslab (int dabpl, void *pal)
	{ bpl = dabpl; gpal = (unsigned char *)pal; }

void drawslab (int dx, int v, int dy, int vi, void *vptr, void *p)
{
	int x;
	unsigned char *pp, *vpptr;
	
	pp = (unsigned char *)p;
	vpptr = (unsigned char *)vptr;
	while (dy > 0)
	{
		for(x=0;x<dx;x++) *(pp+x) = gpal[(int)(*(vpptr+(v>>16)))];
		pp += bpl; v += vi; dy--;
	}
}

void stretchhline (void *p0, int u, int cnt, int uinc, void *rptr, void *p)
{
	unsigned char *pp, *rpptr, *np;
	(void)p0;

	rpptr = (unsigned char *)rptr;
	pp = (unsigned char *)p;
	np = (unsigned char *)((intptr_t)p-(cnt<<2));
	do
	{
		pp--;
		*pp = *(rpptr+(u>>16)); u -= uinc;
	} while (pp > np);
}


void mmxoverlay() { }

#endif

#ifdef __AMIGA__
static int bpl;
static unsigned char *gpal;

void setupdrawslab (int dabpl, void *pal)
	{ bpl = dabpl; gpal = (unsigned char *)pal; }

void drawslab(REG(d0,int dx), REG(d1, unsigned int v), REG(d2, unsigned short dy), REG(d3, int vi), REG(a0, void *vptr), REG(a1, void *p))
{
	short int x;
	unsigned char *pp, *vpptr;
	int stride;

	pp = (unsigned char *)p;
	vpptr = (unsigned char *)vptr;
	stride = bpl - dx;
	switch (dx)
	{
		case 1:
			while (dy > 0)
			{
				*pp++ = gpal[(int)(*(vpptr+(v>>16)))];
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 2:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 3:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 4:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 5:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 6:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 7:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 8:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 9:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 10:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 11:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 12:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 13:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 14:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 15:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		case 16:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
		default:
			while (dy > 0)
			{
				unsigned char col = gpal[(int)(*(vpptr+(v>>16)))];
				for(x=0;x<dx;x++)
					*pp++ = col;
				pp += stride;
				v += vi;
				dy--;
			}
			break;
	}
}
#endif
/*
 * vim:ts=4:
 */

