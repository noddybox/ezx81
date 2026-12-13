/*

    ezx81 - ZX81 emulator

    Copyright (C) 2003  Ian Cowburn (ianc@noddybox.demon.co.uk)

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

    -------------------------------------------------------------------------

    Provides the memory menu

*/
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "memmenu.h"
#include "zx81.h"
#include "gfx.h"
#include "gui.h"
#include "expr.h"
#include "file.h"
#include "util.h"

#include <SDL.h>

#define WHITE		GFXRGB(255,255,255)
#define BLACK		GFXRGB(0,0,0)
#define RED		GFXRGB(255,100,100)
#define GREEN		GFXRGB(100,255,100)
#define BLUE		GFXRGB(100,100,255)

#define TRACE		"trace"
#define TRACEMEM_WIN	6

#define HI(w)		(((w)&0xff00)>>8)
#define LO(w)		((w)&0xff)



/* ---------------------------------------- TYPES
*/
typedef struct
{
    int		no;
    int		*active;
    char	**expr;
} Breakpoint;


typedef struct
{
    Z80Word	addr;
    Z80Word	val;
} MemTrace;


typedef struct
{
    Z80State	s;
    Z80Val	c;
    MemTrace	hl[TRACEMEM_WIN];
    MemTrace	de[TRACEMEM_WIN];
    MemTrace	sp[TRACEMEM_WIN];
} Trace;


/* ---------------------------------------- STATIC DATA
*/
static FILE		*trace=NULL;
static Breakpoint	bpoint={0,NULL,NULL};
static const char	*raised=NULL;
static int		lodged=FALSE;

static char		bpoint_file[MAX_PATH_BUFF] = ".";
static const char	*bpoint_ext = "brk";
static const char	*bpoint_magic = "!BRKPT";


/* ---------------------------------------- PROTOS
*/
static int		Instruction(Z80 *z80, Z80Val data);
static int		Expand(void *client, const char *p, long *res);


/* ---------------------------------------- PRIVATE FUNCTIONS
*/
static int StrEq(const char *a, const char *b)
{
    while(*a && *b && tolower(*a)==tolower(*b))
    {
        a++;
        b++;
    }

    if (*a || *b)
        return FALSE;
    else
        return TRUE;
}


static int GetLabel(const char *label, Z80Word *result)
{
    const Z80Label *labels = ZX81GetLabels();

    for(int f = 0; labels[f].label; f++)
    {
    	if (StrEq(label, labels[f].label))
	{
	    *result = labels[f].address;
	    return TRUE;
	}
    }

    return FALSE;
}


static int Expand(void *client, const char *p, long *res)
{
    Z80State state;
    Z80 *cpu;
    int ok=TRUE;

    cpu=client;

    Z80GetState(cpu, &state);

    if (StrEq(p,"AF"))
    	*res=state.AF;
    else if (StrEq(p,"BC"))
    	*res=state.BC;
    else if (StrEq(p,"DE"))
    	*res=state.DE;
    else if (StrEq(p,"HL"))
    	*res=state.HL;
    else if (StrEq(p,"IX"))
    	*res=state.IX;
    else if (StrEq(p,"IY"))
    	*res=state.IY;
    else if (StrEq(p,"SP"))
    	*res=state.SP;
    else if (StrEq(p,"PC"))
    	*res=state.PC;
    else if (StrEq(p,"A"))
    	*res=HI(state.AF);
    else if (StrEq(p,"F"))
    	*res=LO(state.AF);
    else if (StrEq(p,"B"))
    	*res=HI(state.BC);
    else if (StrEq(p,"C"))
    	*res=LO(state.BC);
    else if (StrEq(p,"D"))
    	*res=HI(state.DE);
    else if (StrEq(p,"E"))
    	*res=LO(state.DE);
    else if (StrEq(p,"H"))
    	*res=HI(state.HL);
    else if (StrEq(p,"L"))
    	*res=LO(state.HL);
    else if (StrEq(p,"AF_"))
    	*res=state.AF_;
    else if (StrEq(p,"BC_"))
    	*res=state.BC_;
    else if (StrEq(p,"DE_"))
    	*res=state.DE_;
    else if (StrEq(p,"HL_"))
    	*res=state.HL_;
    else if (StrEq(p,"A_"))
    	*res=HI(state.AF_);
    else if (StrEq(p,"F_"))
    	*res=LO(state.AF_);
    else if (StrEq(p,"B_"))
    	*res=HI(state.BC_);
    else if (StrEq(p,"C_"))
    	*res=LO(state.BC_);
    else if (StrEq(p,"D_"))
    	*res=HI(state.DE_);
    else if (StrEq(p,"E_"))
    	*res=LO(state.DE_);
    else if (StrEq(p,"H_"))
    	*res=HI(state.HL_);
    else if (StrEq(p,"L_"))
	*res=LO(state.HL_);
    else if (StrEq(p,"IM"))
	*res=state.IM;
    else if (StrEq(p,"R"))
	*res=state.R;
    else if (StrEq(p,"IFF1"))
	*res=state.IFF1;
    else if (StrEq(p,"IFF2"))
	*res=state.IFF2;
    else if (StrEq(p,"IRQ"))
	*res=state.irq;
    else if (StrEq(p,"NMI"))
	*res=state.nmi;
    else if (*p == '#')
    {
	long n;

	if (ExprEval(p + 1, &n, Expand, client))
	{
	    *res = ZX81ReadForDisassem(cpu, n);
	}
	else
	{
	    ok = FALSE;
	}
    }
    else if (*p == '@')
    {
	long n;

	if (ExprEval(p + 1, &n, Expand, client))
	{
	    *res = (Z80Word)ZX81ReadForDisassem(cpu, n)|
		   (Z80Word)ZX81ReadForDisassem(cpu, n+1)<<8;
	}
	else
	{
	    ok = FALSE;
	}
    }
    else
    {
	Z80Word n;

	if (GetLabel(p, &n))
	{
	    *res = n;
	}
	else
	{
	    ok = FALSE;
	}
    }

    return ok;
}


static int BreaksActive(void)
{
    int f;
    int ret=FALSE;

    for(f=0;f<bpoint.no;f++)
    	ret|=bpoint.active[f];

    return ret;
}


static void SetCallback(Z80 *z80)
{
    if ((trace || BreaksActive()) && !lodged)
    {
	Z80LodgeCallback(z80,eZ80_Instruction,Instruction);
	lodged=TRUE;
    }
}


static void ClearCallback(Z80 *z80)
{
    if (!trace && !BreaksActive() && lodged)
    {
	Z80RemoveCallback(z80,eZ80_Instruction,Instruction);
	lodged=FALSE;
    }
}


static void Centre(const char *p, int y, Uint32 col)
{
    GFXPrint((GFX_WIDTH-strlen(p)*8)/2,y,col,"%s",p);
}


static void CentrePaper(const char *p, int y, Uint32 pen, Uint32 paper)
{
    GFXPrintPaper((GFX_WIDTH-strlen(p)*8)/2,y,pen,paper,"%s",p);
}


static void DisplayMenu(void)
{
    static const char *menu[]=
    {
    	"1   - Disassemble/Hex dump  ",
    	"2   - Disassemble to file   ",
	"3   - Start/Stop trace log  ",
	"4   - Playback trace log    ",
	"5   - Add a new breakpoint  ",
	"6   - Set active breakpoints",
	"7   - Remove a breakpoint   ",
	"8   - Clear all breakpoints ",
	"9   - Monitor               ",
	"L   - Display defined labels",
	"R   - Reset                 ",
	"S   - Show current CPU state",
	"B   - Save breakpoints      ",
	"O   - Load breakpoints      ",
	"X   - Exit (without confirm)",
    	"ESC - Return                ",
	NULL
    };

    int f;

    GFXClear(BLACK);

    Centre("MEMORY MENU",0,WHITE);
    Centre("Select an option",10,RED);

    f=0;

    while(menu[f])
    {
    	Centre(menu[f],25+f*10,WHITE);
	f++;
    }
}


static const char *FlagString(Z80Byte flag)
{
    static char s[]="76543210";
    static char c[]="SZ5H3PNC";
    int f;

    for(f=0;f<8;f++)
        if (flag&(1<<(7-f)))
            s[f]=c[f];
        else
            s[f]='-';

    return s;
}


int DisplayZ80State(Z80State s, Z80Val cycle, int y, Uint32 col)
{
    GFXPrintPaper(0,y,col,BLACK,
		  "PC=%4.4x  A=%2.2x     F=%s",
		  s.PC,s.AF>>8,FlagString(s.AF&0xff));
    y+=8;
    GFXPrintPaper(0,y,col,BLACK,
    		  "BC=%4.4x  DE=%4.4x  HL=%4.4x",
		  s.BC,s.DE,s.HL);
    y+=8;
    GFXPrintPaper(0,y,col,BLACK,
    		  "IX=%4.4x  IY=%4.4x  SP=%4.4x",
		  s.IX,s.IY,s.SP);
    y+=8;
    GFXPrintPaper(0,y,col,BLACK,
    		  "AF'=%4.4x BC'=%4.4x DE'=%4.4x HL'=%4.4x",
		  s.AF_,s.BC_,s.DE_,s.HL_);
    y+=8;
    GFXPrintPaper(0,y,col,BLACK,
    		  "I=%2.2x     IM=%2.2x    R=%2.2x",
		  s.I,s.IM,s.R);
    y+=8;
    GFXPrintPaper(0,y,col,BLACK,
    		  "IFF1=%2.2x  IFF2=%2.2x  CY=%8.8lx",
		  s.IFF1,s.IFF2,cycle);
    y+=8;
    GFXPrintPaper(0,y,col,BLACK,
    		  "IRQ:%c NMI:%c",s.irq ? FONT_TICK : ' ',
		  		  s.nmi ? FONT_TICK : ' ' );

    return y+8;
}

void DisplayState(Z80 *z80)
{
    Z80State state;
    int y;

    Z80GetState(z80, &state);
    y = DisplayZ80State(state, Z80Cycles(z80), GFX_HEIGHT/2, RED);
    GFXPrintPaper(0, y + 8, GREEN, BLACK, "%s", ZX81Info(z80));
}

static int EnterAddress(const char *prompt, Z80 *z80, Z80Word *w, int seed)
{
    const char *p;
    long l;
    char buff[80] = {0};

    if (seed)
    {
    	snprintf(buff, sizeof buff, "0x%4.4x", *w);
    }

    p=GUIInputString(prompt ? prompt : "Address?", buff);

    if (p && *p)
    {
	if (ExprEval(p,&l,Expand,z80))
	{
	    *w=(Z80Word)l;
	    return TRUE;
	}
	else
	{
	    GUIMessage(eMessageBox,"ERROR","%s",ExprError());
	}
    }

    return FALSE;
}


static int EnterLong(const char *prompt, long *l)
{
    const char *p;

    p=GUIInputString(prompt ? prompt : "Value?","");

    if (p && *p)
    {
    	*l=strtol(p,NULL,0);
	return TRUE;
    }

    return FALSE;
}


static void DoDisassem(Z80 *z80)
{
    static int hexmode=FALSE;
    Z80Word pc=Z80GetPC(z80);
    int quit=FALSE;

    while(!quit)
    {
	SDL_Event *e;
	int is_text;
	Z80Word curr;
	Z80Word next;
	int f;

	GFXClear(BLACK);

    	Centre("DISASSEMBLY",0,WHITE);
    	Centre("Press F1 for help",9,RED);

	curr=pc;

	for(f=0;f<GFX_HEIGHT/8-8;f++)
	{
	    char s[80];
	    char *p;
	    int y;

	    y=24+f*8;

	    GFXPrint(0,y,GREEN,"%4.4x",curr);

	    if (hexmode)
	    {
		int n;
		unsigned char asc[8] = {0};

	    	for(n=0;n<8;n++)
		{
		    Z80Byte b;

		    b=ZX81ReadForDisassem(z80,curr);

		    GFXPrint(40+n*24,y,WHITE,"%2.2x",(int)b);

		    curr++;

		    asc[n]=b;
		}

		GFXPrintZX81(40+8*24,y, RED, asc, sizeof asc);
	    }
	    else
	    {
		strcpy(s,Z80Disassemble(z80,&curr));

		p=strtok(s,";");
		GFXPrint(40,y,WHITE,"%s",p);
	    }

	    if (f==0)
		next=curr;
	}

	GFXEndFrame(FALSE);

	e=GFXWaitKey(&is_text);

	if (!is_text)
	{
	    switch(e->key.keysym.sym)
	    {
		case SDLK_F1:
		    if (hexmode)
		    {
			GUIMessage(eMessageBox, "HEX MODE HELP","%s",
				    "ESC         - Exit              \n"
				    "H           - Switch disassembly\n"
				    "I           - Enter bytes       \n"
				    "L           - Load from file    \n"
				    "S           - Save to file      \n"
				    "Enter       - Enter address     \n"
				    "Up          - Prev byte         \n"
				    "Down        - Next op           \n"
				    "Page Up     - Back 1 page       \n"
				    "Page Down   - Forward 1 page    \n"
				    "Left        - Back 1 byte       \n"
				    "Right       - Forward 1 bytes   ");
		    }
		    else
		    {
			GUIMessage(eMessageBox, "DISASSEMBLY HELP","%s",
				    "ESC         - Exit              \n"
				    "H           - Switch hex mode   \n"
				    "I           - Enter bytes       \n"
				    "L           - Load from file    \n"
				    "S           - Save to file      \n"
				    "Enter       - Enter address     \n"
				    "Up          - Prev byte         \n"
				    "Down        - Next op           \n"
				    "Page Up     - Back 1 page       \n"
				    "Page Down   - Forward 1 page    \n"
				    "Left        - Forward 1024 bytes\n"
				    "Right       - Back 1024 bytes   ");
		    }
		    break;

		case SDLK_ESCAPE:
		    quit=TRUE;
		    break;

		case SDLK_RETURN:
		case SDLK_KP_ENTER:
		    EnterAddress(NULL,z80,&pc,FALSE);
		    break;

		case SDLK_UP:
		    if (hexmode)
			pc-=8;
		    else
			pc--;
		    break;

		case SDLK_DOWN:
		    pc=next;
		    break;

		case SDLK_PAGEUP:
		    if (hexmode)
			pc-=21*8;
		    else
			pc-=21;
		    break;

		case SDLK_PAGEDOWN:
		    pc=curr;
		    break;

		case SDLK_LEFT:
		    if (hexmode)
		    {
		    	pc--;
		    }
		    else
		    {
			pc -= 1024;
		    }
		    break;

		case SDLK_RIGHT:
		    if (hexmode)
		    {
		    	pc++;
		    }
		    else
		    {
			pc += 1024;
		    }
		    break;

		default:
		    break;
	    }
	}
	else
	{
	    switch(toupper(GFX_TEXT_ASCII(e)))
	    {
		case 'H':
		    hexmode=!hexmode;
		    break;

		case 'I':
		{
		    char prompt[32];
		    const char *input;
		    char *copy = NULL;

		    snprintf(prompt, sizeof prompt, "0x%4.4x:",
		    			(unsigned int)pc);

		    input = GUIInputString(prompt, "");

		    if (input)
		    {
			copy = StrCopy(input);
		    }

		    if (copy)
		    {
			Z80Word poke = pc;
			char *save;
		    	char *p;

			p = strtok_r(copy, ",", &save);

			while(p)
			{
			    long val;

			    if (ExprEval(p, &val, Expand, z80))
			    {
			    	ZX81WriteForDisassem(z80, poke, (Z80Byte)val);
			    }
			    else
			    {
			    	GUIMessage(eMessageBox, "ERROR",
					    "Invalid expression: %s", p);
			    }

			    poke++;
			    p = strtok_r(NULL, ",", &save);
			}
		    }

		    free(copy);
		    break;
		}

		case 'L':
		{
		    static char fname[MAX_PATH_BUFF]=".";
		    FILE *fp;
		    Z80Word start = pc;

		    if (EnterAddress("Load to address?", z80, &start, TRUE) &&
			GUIFileSelect("SELECT FILE", TRUE, fname, fname, NULL))
		    {
			if (!(fp=fopen(fname,"rb")))
			{
			    GUIMessage(eMessageBox,"ERROR",
			    		"Couldn't open file:\n%s", fname);
			}
			else
			{
			    int c;

			    c = fgetc(fp);

			    while(c != EOF)
			    {
				ZX81WriteForDisassem(z80, start++, (Z80Byte)c);
				c = fgetc(fp);
			    }

			    fclose(fp);
			}
		    }

		    break;
		}

		case 'S':
		{
		    static char fname[MAX_PATH_BUFF]=".";
		    FILE *fp;
		    Z80Word start = pc;
		    Z80Word len;

		    if (EnterAddress("Save from address?", z80, &start, TRUE) &&
			EnterAddress("How many bytes?", z80, &len, FALSE) &&
			GUIFileSelect("SELECT FILE", FALSE, fname, fname, NULL))
		    {
			if (!(fp=fopen(fname,"wb")))
			{
			    GUIMessage(eMessageBox,"ERROR",
			    		"Couldn't create file:\n%s", fname);
			}
			else
			{
			    while(len--)
			    {
			    	fputc(ZX81ReadForDisassem(z80, start++), fp);
			    }

			    fclose(fp);
			}
		    }

		    break;
		}

		default:
		    break;
	    }
	}
    }
}


static void DoDisassemFile(Z80 *z80)
{
    static char fname[MAX_PATH_BUFF]=".";
    FILE *fp;
    Z80Word start;
    Z80Word len;
    Z80Word prev;

    if (EnterAddress("Disassemble from?",z80,&start,FALSE) &&
	EnterAddress("For how many bytes?",z80,&len,FALSE) &&
	GUIFileSelect("SELECT FILE", FALSE, fname, fname, NULL))
    {
	if (!(fp=fopen(fname,"w")))
	{
	    GUIMessage(eMessageBox,"ERROR","Couldn't create file:\n%s",fname);
	    return;
	}

	prev=len;

	while(len<=prev)
	{
	    Z80Word orig=start;

	    fprintf(fp,"%4.4x: %s\n",orig,Z80Disassemble(z80,&start));
	    prev=len;
	    len-=(start-orig);
	}

	fclose(fp);
    }
}


static void GetMemTrace(Z80 *z80, MemTrace *t, Z80Word from, int count)
{
    int f;

    f=0;

    while(f<count)
    {
	Z80Word w;

	w=(Z80Word)ZX81ReadForDisassem(z80,from)|
	  (Z80Word)ZX81ReadForDisassem(z80,from+1)<<8;

	t[f].addr=from;
	t[f].val=w;

    	from+=2;
	f++;
    }
}


static int Instruction(Z80 *z80, Z80Val data)
{
    int f;

    if (trace)
    {
	Trace t;

	Z80GetState(z80, &t.s);
	t.c=Z80Cycles(z80);

	GetMemTrace(z80,t.hl,t.s.HL-(TRACEMEM_WIN/2+1),TRACEMEM_WIN);
	GetMemTrace(z80,t.de,t.s.DE-(TRACEMEM_WIN/2+1),TRACEMEM_WIN);
	GetMemTrace(z80,t.sp,t.s.SP-(TRACEMEM_WIN/2+1),TRACEMEM_WIN);

	fwrite(&t,sizeof t,1,trace);
    }

    for(f=0;f<bpoint.no;f++)
	if (bpoint.active[f])
	{
	    long l;

	    if (strstr(bpoint.expr[f], "=="))
	    {
		if (ExprEval(bpoint.expr[f],&l,Expand,z80))
		{
		    if (l)
			raised=bpoint.expr[f];
		}
	    }
	    else
	    {
		if (ExprEval(bpoint.expr[f],&l,Expand,z80))
		{
		    if (l == Z80GetPC(z80))
			raised=bpoint.expr[f];
		}
	    }
	}

    return TRUE;
}


static void EnableTrace(Z80 *z80)
{
    if (!trace)
    {
    	trace=fopen(TRACE,"wb");

	if (trace)
	{
	    GUIMessage(eMessageBox,"NOTICE","Created trace log");
	    SetCallback(z80);
	}
	else
	{
	    GUIMessage(eMessageBox,"ERROR","Failed to create trace log");
	}
    }
}


static void DisableTrace(Z80 *z80)
{
    if (trace)
    {
	GUIMessage(eMessageBox,"NOTICE","Closing current trace log");
    	fclose(trace);
	trace=NULL;
	ClearCallback(z80);
    }
}


static void DisplayTraceMem(int x, int y, const char *name,
			    MemTrace *m, Z80Word expect)
{
    int f;

    GFXPrint(x,y,GREEN,"%s",name);

    for(f=0;f<TRACEMEM_WIN;f++)
    {
	Uint32 paper;

	if (m[f].addr==expect)
	    paper=RED;
	else
	    paper=BLACK;

    	GFXPrintPaper(x,y+f*8+12,GREEN,paper,"%4.4x",m[f].addr);
    	GFXPrintPaper(x+32,y+f*8+12,WHITE,paper," %4.4x",m[f].val);
    }
}

static void PlaybackTrace(Z80 *z80)
{
    static int showmem=FALSE;
    FILE *fp;
    int quit;
    long prev_pos;
    long pos;
    long max_pos;
    Z80Word pc;
    Trace t;

    fp=fopen(TRACE,"rb");

    if (!fp)
    {
	GUIMessage(eMessageBox,"ERROR","Couldn't open trace file");
	return;
    }

    fseek(fp,0,SEEK_END);

    max_pos=ftell(fp)/sizeof t;

    if (max_pos==0)
    {
	GUIMessage(eMessageBox,"ERROR","Empty trace file");
	fclose(fp);
	return;
    }

    pos=0;
    prev_pos=pos;
    pc=0;
    quit=FALSE;

    while(!quit)
    {
	SDL_Event *e;
	int is_text;
	size_t rd;
	int f;

	GFXClear(BLACK);

    	Centre("TRACE PLAYBACK",0,WHITE);
    	Centre("Press F1 for help",9,RED);

	fseek(fp,pos*sizeof t,SEEK_SET);
	fread(&t,sizeof t,1,fp);

	if (showmem)
	{
	    DisplayTraceMem(0,136,"MEM (SP)",t.sp,t.s.SP);
	    DisplayTraceMem(100,136,"MEM (HL)",t.hl,t.s.HL);
	    DisplayTraceMem(200,136,"MEM (DE)",t.de,t.s.DE);
	}
	else
	    DisplayZ80State(t.s,t.c,136,WHITE);

	for(f=0;f<10;f++)
	{
	    char str[80];
	    char *p;
	    int paper;
	    int y;

	    y=24+f*8;

	    if (f==0)
		paper=RED;
	    else
		paper=BLACK;

	    GFXPrintPaper(0,y,GREEN,paper,"%4.4x ",t.s.PC);

	    strcpy(str,Z80Disassemble(z80,&t.s.PC));
	    p=strtok(str,";");
	    GFXPrintPaper(40,y,WHITE,paper,"%s",str);
	}

	GFXPrint(0,112,GREEN,"Current step: %ld",pos+1);
	GFXPrint(0,120,GREEN,"Total steps : %ld",max_pos);

	prev_pos=pos;

	GFXEndFrame(FALSE);

	e=GFXWaitKey(&is_text);

	if (!is_text)
	{
	    switch(e->key.keysym.sym)
	    {
		case SDLK_F1:
		    GUIMessage
			(eMessageBox,"PLAYBACK HELP","%s",
			   "ESC       - Exit                     \n"
			   "Enter     - Step number              \n"
			   "P         - Search for PC            \n"
			   "M         - Toggle CPU state/memory  \n"
			   "Up        - Prev step                \n"
			   "Down      - Next step                \n"
			   "Page Up   - Back 50 steps            \n"
			   "Page Down - Forward 50 steps         \n"
			   "Left      - Back 1000 steps          \n"
			   "Right     - Forward 1000 steps       \n \n"
			   "NOTE: Disassembly is as memory is NOW");
		    break;

		case SDLK_ESCAPE:
		    quit=TRUE;
		    break;

		case SDLK_RETURN:
		case SDLK_KP_ENTER:
		    if (EnterLong("Step number?",&pos))
		    {
			pos--;
		    }
		    break;

		case SDLK_UP:
		    pos--;
		    break;

		case SDLK_DOWN:
		    pos++;
		    break;

		case SDLK_PAGEUP:
		    pos-=50;
		    break;

		case SDLK_PAGEDOWN:
		    pos+=50;
		    break;

		case SDLK_LEFT:
		    pos-=1000;
		    break;

		case SDLK_RIGHT:
		    pos+=1000;
		    break;

		default:
		    break;
	    }
	}
	else
	{
	    switch(toupper(GFX_TEXT_ASCII(e)))
	    {
		case '\n':
		    break;

		case 'P':
		    if (EnterAddress("PC to search for?",z80,&pc,FALSE))
		    {
			while((rd=fread(&t,sizeof t,1,fp))==1)
			{
			    pos++;
			    if (t.s.PC==pc)
				break;
			}

			if (rd!=1)
			{
			    GUIMessage(eMessageBox,
			    		"NOTICE","Address not found");
			    pos=prev_pos;
			}
		    }
		    break;

		case 'M':
		    showmem=!showmem;
		    break;

		default:
		    break;
	    }
	}

	/* Check position before next loop
	*/
	if (pos<0)
	    pos=0;

	if (pos>=max_pos)
	    pos=max_pos-1;
    }

    fclose(fp);
}


static void DoAddBreakpoint(Z80 *z80)
{
    const char *expr;
    long l;

    expr=GUIInputString("Expression?","");

    if (expr && !*expr)
    	return;

    if (ExprEval(expr,&l,Expand,z80))
    {
	bpoint.no++;
	bpoint.expr=Realloc(bpoint.expr,bpoint.no * sizeof(*bpoint.expr));
	bpoint.active=Realloc(bpoint.active,bpoint.no * sizeof(*bpoint.active));

	bpoint.expr[bpoint.no-1]=StrCopy(expr);
	bpoint.active[bpoint.no-1]=TRUE;

	SetCallback(z80);
    }
    else
    {
	GUIMessage(eMessageBox,"INVALID EXPRESSION","%s",ExprError());
    }
}


static void DoActiveBreakpoint(Z80 *z80)
{
    if (bpoint.no==0)
    {
	GUIMessage(eMessageBox,"NOTICE","No breakpoints to set");
	return;
    }

    GFXClear(BLACK);

    GUIListOption("SELECT ACTIVE BREAKPOINTS",
		  bpoint.no,GUI_LIST_CAST(bpoint.expr),bpoint.active);
}


static void DoRemoveBreakpoint(Z80 *z80)
{
    int sel;

    if (bpoint.no==0)
    {
	GUIMessage(eMessageBox,"NOTICE","No breakpoints to delete");
	return;
    }

    GFXClear(BLACK);

    sel=GUIListSelect("BREAKPOINT TO DELETE",bpoint.no,
		      GUI_LIST_CAST(bpoint.expr));

    while (sel!=-1)
    {
	int f;

	free(bpoint.expr[sel]);

	for(f=sel;f<bpoint.no-1;f++)
	{
	    bpoint.expr[f]=bpoint.expr[f+1];
	    bpoint.active[f]=bpoint.active[f+1];
	}

	bpoint.no--;

	if (bpoint.no==0)
	{
	    free(bpoint.expr);
	    bpoint.expr=NULL;
	    bpoint.active=NULL;
	}
	else
	{
	    bpoint.expr=Realloc(bpoint.expr,
				bpoint.no * sizeof(*bpoint.expr));
	    bpoint.active=Realloc(bpoint.active,
				  bpoint.no * sizeof(*bpoint.active));
	}

	ClearCallback(z80);

	sel=GUIListSelect("BREAKPOINT TO DELETE",bpoint.no,
			  GUI_LIST_CAST(bpoint.expr));
    }
}


static void DoClearBreakpoints(Z80 *z80)
{
    if (GUIMessage(eYesNoBox,"BREAKPOINTS","Clear all breakpoints"))
    {
	int f;

	for(f=0;f<bpoint.no;f++)
	    free(bpoint.expr[f]);

	free(bpoint.expr);
	free(bpoint.active);
	bpoint.expr=NULL;
	bpoint.active=NULL;
	bpoint.no=0;

	ClearCallback(z80);
    }
}


static void DoMonitor(Z80 *z80)
{
    static int showmem=FALSE;
    int quit=FALSE;
    int running=FALSE;
    int step=FALSE;

    ZX81EnableScreen(FALSE);

    while(!quit)
    {
	Z80State state;
	Z80Word pc;
	MemTrace mt[TRACEMEM_WIN];
	const char *brkpoint;
	SDL_Event *keyevent;
	SDL_Event *textevent;
	int f;

	step=FALSE;

	GFXClear(BLACK);

    	CentrePaper("MONITOR",0,WHITE,BLACK);
    	CentrePaper("Press F1 for help",9,RED,BLACK);

	Z80GetState(z80, &state);

	if (showmem)
	{
	    GetMemTrace(z80,mt,state.SP-(TRACEMEM_WIN/2+1),TRACEMEM_WIN);
	    DisplayTraceMem(0,136,"MEM (SP)",mt,state.SP);
	    GetMemTrace(z80,mt,state.HL-(TRACEMEM_WIN/2+1),TRACEMEM_WIN);
	    DisplayTraceMem(100,136,"MEM (HL)",mt,state.HL);
	    GetMemTrace(z80,mt,state.DE-(TRACEMEM_WIN/2+1),TRACEMEM_WIN);
	    DisplayTraceMem(200,136,"MEM (DE)",mt,state.DE);
	}
	else
	{
	    Z80State state;
	    int y;

	    Z80GetState(z80, &state);

	    y=DisplayZ80State(state,Z80Cycles(z80),136,WHITE);
	    GFXPrint(0,y,GREEN,"%s",ZX81Info(z80));
	}

	pc=Z80GetPC(z80);

	for(f=0;f<10;f++)
	{
	    char str[80];
	    char *p;
	    int paper;
	    int y;

	    y=24+f*8;

	    if (f==0)
		paper=RED;
	    else
		paper=BLACK;

	    GFXPrintPaper(0,y,GREEN,paper,"%4.4x ",pc);

	    strcpy(str,Z80Disassemble(z80,&pc));
	    p=strtok(str,";");
	    GFXPrintPaper(40,y,WHITE,paper,"%s",str);
	}

	GFXEndFrame(FALSE);

	if (running)
	{
	    keyevent = GFXGetKey();
	    textevent = GFXGetTextKey();

	    if (keyevent && keyevent->key.state != SDL_PRESSED)
	    	keyevent = NULL;
	}
	else
	{
	    SDL_Event *e;
	    int is_text;

	    e = GFXWaitKey(&is_text);

	    if (is_text)
	    {
	    	textevent = e;
		keyevent = NULL;
	    }
	    else
	    {
	    	keyevent = e;
		textevent = NULL;
	    }
	}

	if (keyevent)
	{
	    switch(keyevent->key.keysym.sym)
	    {
		case SDLK_F1:
		    GUIMessage
			(eMessageBox,"MONITOR HELP","%s",
			   "ESC   - Exit                     \n"
			   "ENTER - Single step processor    \n"
			   "R     - Run till break or stop   \n"
			   "SPACE - Stop running             \n"
			   "M     - Toggle CPU state/memory  \n"
			   "5     - Add a new breakpoint     \n"
			   "6     - Set active breakpoints   \n"
			   "7     - Remove a breakpoint      \n"
			   "8     - Clear all breakpoints    ");
		    break;

		case SDLK_RETURN:
		case SDLK_KP_ENTER:
		    step=TRUE;
		    break;

		case SDLK_ESCAPE:
		    quit=TRUE;
		    break;

		default:
		    break;
	    }
	}

	if (textevent)
	{
	    switch(toupper(GFX_TEXT_ASCII(textevent)))
	    {
		case '\n':
		    break;

		case 'R':
		    running=TRUE;
		    break;

		case SDLK_SPACE:
		    running=FALSE;
		    break;

		case 'M':
		    showmem=!showmem;
		    break;

		case '5':
		    DoAddBreakpoint(z80);
		    break;

		case '6':
		    DoActiveBreakpoint(z80);
		    break;

		case '7':
		    DoRemoveBreakpoint(z80);
		    break;

		case '8':
		    DoClearBreakpoints(z80);
		    break;

		default:
		    break;
	    }
	}

	if (running || step)
	    Z80SingleStep(z80);

	if (running && (brkpoint=Break()))
	{
	    GUIMessage(eMessageBox,"BREAKPOINT","%s",brkpoint);
	    running=FALSE;
	}
    }

    ZX81EnableScreen(TRUE);
}


static int SortNames(const void *a, const void *b)
{
    const char *sa;
    const char *sb;

    sa = *(const char **)a;
    sb = *(const char **)b;

    return strcmp(sa, sb);
}


static void DoDisplayLabels(void)
{
    const Z80Label *labels = ZX81GetLabels();
    int no = 0;
    char **list;

    for(no = 0; labels[no].label; no++);

    list = Malloc(sizeof *list * no);

    for(int f = 0; f < no; f++)
    {
    	list[f] = Malloc(80);

	sprintf(list[f], "%-30.30s %4.4x",
				labels[f].label,
				(unsigned int)labels[f].address);
    }

    qsort(list, no, sizeof *list, SortNames);

    GUIDisplayList("LABELS", no, GUI_LIST_CAST(list));

    for(int f = 0; f < no; f++)
    {
	free(list[f]);
    }

    free(list);
}


static void DoSaveBreakpoints(void)
{
    if (bpoint.no == 0)
    {
	GUIMessage(eMessageBox,"ERROR","No breakpoints to save");
	return;
    }

    if (GUIFileSelect("SELECT BREAKPOINTS TO SAVE", FALSE, bpoint_file,
		      bpoint_file, bpoint_ext))
    {
    	void *fp;
	int f;

	fp = FILEOpen(bpoint_file, TRUE, bpoint_magic);

	if (!fp)
	{
	    return;
	}

	FILEWriteNumber(fp, bpoint.no);

	for(f = 0; f < bpoint.no; f++)
	{
	    FILEWriteNumber(fp, bpoint.active[f]);
	    FILEWriteString(fp, bpoint.expr[f]);
	}

	FILEClose(fp);
    }
}


static void DoLoadBreakpoints(Z80 *z80)
{
    if (GUIFileSelect("SELECT BREAKPOINTS TO LOAD", FALSE, bpoint_file,
		      bpoint_file, bpoint_ext))
    {
	void *fp;
	int start = 0;
	long no;
	int f;

	fp = FILEOpen(bpoint_file, FALSE, bpoint_magic);

	if (!fp)
	{
	    return;
	}

	if (bpoint.no)
	{
	    if (GUIMessage(eYesNoBox, "BREAKPOINTS", "Add to breakpoints?"))
	    {
		start = bpoint.no;
	    }
	    else
	    {
		for (f = 0; f < bpoint.no; f++)
		{
		    free(bpoint.expr[f]);
		}

		free(bpoint.expr);
		free(bpoint.active);

		bpoint.expr = NULL;
		bpoint.active = NULL;
		bpoint.no = 0;
	    }
	}

	no = FILEReadNumber(fp);

	bpoint.no += no;
	bpoint.expr = Realloc(bpoint.expr, bpoint.no * sizeof *bpoint.expr);
	bpoint.active = Realloc(bpoint.active, bpoint.no *
						    sizeof *bpoint.active);

	for(f = 0; f < no; f++)
	{
	    bpoint.active[start + f] = FILEReadNumber(fp);
	    bpoint.expr[start + f] = FILEReadString(fp);
	}

	FILEClose(fp);
	SetCallback(z80);
    }
}


/* ---------------------------------------- EXPORTED INTERFACES
*/
int MemoryMenu(Z80 *z80)
{
    Z80State state;
    SDL_Event *e;
    int is_text;
    int done=FALSE;
    int quit=FALSE;
    int y;

    GFXSetTextInput(TRUE);

    while(!done)
    {
	DisplayMenu();
	GFXEndFrame(FALSE);

	e=GFXWaitKey(&is_text);

	if (!is_text)
	{
	    switch(e->key.keysym.sym)
	    {
		case SDLK_ESCAPE:
		    done=TRUE;
		    break;

		default:
		    break;
	    }
	}
	else
	{
	    switch(toupper((unsigned char)GFX_TEXT_ASCII(e)))
	    {
		case '1':
		    DoDisassem(z80);
		    break;

		case '2':
		    DoDisassemFile(z80);
		    break;

		case '3':
		    if (!trace)
			EnableTrace(z80);
		    else
			DisableTrace(z80);
		    break;

		case '4':
		    DisableTrace(z80);
		    PlaybackTrace(z80);
		    break;

		case '5':
		    DoAddBreakpoint(z80);
		    break;

		case '6':
		    DoActiveBreakpoint(z80);
		    break;

		case '7':
		    DoRemoveBreakpoint(z80);
		    break;

		case '8':
		    DoClearBreakpoints(z80);
		    break;

		case '9':
		    DoMonitor(z80);
		    break;

		case 'R':
		    if (GUIMessage(eYesNoBox,"RESET","Sure?"))
		    {
			Z80Reset(z80);
			ZX81Reset(z80);
		    }
		    break;

		case 'X':
		    done=TRUE;
		    quit=TRUE;
		    break;

		case 'S':
		    Z80GetState(z80, &state);
		    GFXClear(BLACK);
		    Centre("CURRENT STATE",0,WHITE);
		    Centre("Press a key",9,RED);
		    y=DisplayZ80State(state,Z80Cycles(z80),20,WHITE);
		    GFXPrint(0,y+8,GREEN,"%s",ZX81Info(z80));
		    GFXEndFrame(FALSE);
		    GFXWaitKey(NULL);
		    break;

		case 'L':
		    DoDisplayLabels();
		    break;

		case 'B':
		    DoSaveBreakpoints();
		    break;

		case 'O':
		    DoLoadBreakpoints(z80);
		    break;

		default:
		    break;
	    }
	}
    }

    GFXClear(BLACK);
    GFXSetTextInput(FALSE);
    return quit;
}


const char *Break(void)
{
    const char *ret;

    ret=raised;
    raised=NULL;

    return ret;
}
