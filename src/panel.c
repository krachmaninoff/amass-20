#include "panel.h"
#include "controls.h"
#include "library.h"

#include <math.h>

static bool valid(const PanelFilter *s)
{
    return s && s->hp_hz >= 50 && s->hp_hz <= 15000 &&
           s->lp_hz >= 50 && s->lp_hz <= 15000 &&
           s->hp_peak >= 0 && s->hp_peak <= 1 &&
           s->lp_peak >= 0 && s->lp_peak <= 1 &&
           (unsigned)s->model <= PANEL_BUFFERED && s->focus >= 0 && s->focus <= 4;
}

bool panel_turn(PanelFilter *s, int knob, int detents, bool fine)
{
    if (!valid(s) || knob < 1 || knob > 4 || !detents) return false;
    float *control[] = {&s->hp_hz, &s->hp_peak, &s->lp_hz, &s->lp_peak};
    float *p = control[knob - 1];
    if (knob & 1) {
        /* Bound the exponent even for coalesced or corrupt input. */
        int n = detents < -15000 ? -15000 : detents > 15000 ? 15000 : detents;
        float hz = fine ? floorf(*p + 0.5f) + n :
                   n > 200 ? 15000 : n < -200 ? 50 : *p * exp2f(n / 24.0f);
        *p = hz < 50 ? 50 : hz > 15000 ? 15000 : hz;
    } else {
        float travel = *p + detents * (fine ? 0.01f : 0.05f);
        *p = travel < 0 ? 0 : travel > 1 ? 1 : travel;
    }
    s->focus = knob;
    return true;
}

typedef uint16_t Ink;
#define RGB(c) ((((c) >> 8) & 0xf800) | (((c) >> 5) & 0x07e0) | (((c) >> 3) & 31))
enum {
    BLACK = RGB(0x080f12), COAL = RGB(0x20272a), STEEL = RGB(0x465359),
    BONE = RGB(0xfff1d2), SILVER = RGB(0xc3cfca), MINT = RGB(0x58e6c6),
    HONEY = RGB(0xffb54b), PAPER = RGB(0xefe3c6), PETROL = RGB(0x005859),
    OXIDE = RGB(0x96361c), BLUE = RGB(0x102c43), GRID = RGB(0x285069)
};

typedef struct { Ink *p; int x, y, w, h; } Tile;

static void rect(Tile t, int x, int y, int w, int h, Ink c)
{
    int right = x+w < t.x+t.w ? x+w : t.x+t.w;
    int end = y+h < t.y+t.h ? y+h : t.y+t.h;
    if (x < t.x) x = t.x;
    if (y < t.y) y = t.y;
    if (x >= right || y >= end) return;
    for (; y < end; ++y) {
        Ink *p = t.p + (y-t.y)*t.w + (x-t.x);
        for (int i = x; i < right; ++i) *p++ = c;
    }
}

static void dot(Tile t, int x, int y, Ink c)
{
    if ((unsigned)(x-t.x) < (unsigned)t.w && (unsigned)(y-t.y) < (unsigned)t.h)
        t.p[(y-t.y)*t.w + (x-t.x)] = c;
}

/* Hand-cut five-column capitals; each row occupies the low five bits. */
static const uint8_t face[][7] = {
    ['A']={14,17,17,31,17,17,17}, ['B']={30,17,17,30,17,17,30},
    ['C']={15,16,16,16,16,16,15}, ['D']={30,17,17,17,17,17,30},
    ['E']={31,16,16,30,16,16,31}, ['F']={31,16,16,30,16,16,16},
    ['G']={15,16,16,23,17,17,15}, ['H']={17,17,17,31,17,17,17},
    ['I']={31,4,4,4,4,4,31},      ['J']={7,2,2,2,2,18,12},
    ['K']={17,18,20,24,20,18,17}, ['L']={16,16,16,16,16,16,31},
    ['M']={17,27,21,21,17,17,17}, ['N']={17,25,25,21,19,19,17},
    ['O']={14,17,17,17,17,17,14}, ['P']={30,17,17,30,16,16,16},
    ['Q']={14,17,17,17,21,18,13}, ['R']={30,17,17,30,20,18,17},
    ['S']={15,16,16,14,1,1,30},   ['T']={31,4,4,4,4,4,4},
    ['U']={17,17,17,17,17,17,14}, ['V']={17,17,17,17,17,10,4},
    ['W']={17,17,17,21,21,27,17}, ['X']={17,17,10,4,10,17,17},
    ['Y']={17,17,10,4,4,4,4},     ['Z']={31,1,2,4,8,16,31},
    ['0']={14,17,19,21,25,17,14}, ['1']={4,12,4,4,4,4,14},
    ['2']={30,1,1,14,16,16,31},   ['3']={30,1,1,14,1,1,30},
    ['4']={2,6,10,18,31,2,2},     ['5']={31,16,16,30,1,1,30},
    ['6']={14,16,16,30,17,17,14}, ['7']={31,1,2,4,8,8,8},
    ['8']={14,17,17,14,17,17,14}, ['9']={14,17,17,15,1,1,14},
    ['.']={0,0,0,0,0,3,3},        ['-']={0,0,0,31,0,0,0},
    ['z']={0,0,31,2,4,8,31}, ['>']={0,8,4,2,4,8,0},
    ['/']={1,1,2,4,8,16,16}, ['?']={14,17,1,2,4,0,4}, ['%']={25,26,2,4,8,11,19},
    ['+']={0,4,4,31,4,4,0}
};

static int width(const char *s, int scale)
{
    int n = 0;
    for (; *s; ++s) n += *s == '.' ? 3 : *s == ' ' ? 4 : 6;
    return (n-1)*scale;
}

static void label(Tile t, int x, int y, const char *s, int scale, Ink c)
{
    if (y >= t.y+t.h || y+7*scale <= t.y) return;
    for (; *s; ++s) {
        if (*s == ' ') { x += 4*scale; continue; }
        int w = *s == '.' ? 2 : 5;
        for (int j = 0; j < 7; ++j)
            for (int i = 0; i < w; ++i)
                if (face[(unsigned char)*s][j] & (1 << (w-1-i)))
                    rect(t, x+i*scale, y+j*scale, scale, scale, c);
        x += (w+1)*scale;
    }
}

static void center(Tile t, int x, int y, const char *s, int scale, Ink c)
{
    label(t, x-width(s,scale)/2, y, s, scale, c);
}

/* Tabular eight-pixel figures with two-pixel strokes and clipped shoulders.
   Keep 15000 inside a single knob's lane even at full height. */
static void figures(Tile t, int cx, int y, const char *s, Ink c)
{
    static const uint8_t numbers[10][14] = {
        {60,126,231,195,195,195,195,195,195,195,195,231,126,60},
        {24,56,120,88,24,24,24,24,24,24,24,24,126,126},
        {124,254,199,3,3,7,30,60,112,224,192,192,255,255},
        {254,255,3,3,7,62,60,7,3,3,3,7,254,252},
        {6,14,30,54,102,198,198,198,255,255,6,6,6,6},
        {255,255,192,192,192,252,254,7,3,3,3,199,254,124},
        {62,126,224,192,192,252,254,199,195,195,195,231,126,60},
        {255,255,3,7,6,14,12,28,24,56,48,48,48,48},
        {60,126,231,195,195,231,126,126,231,195,195,231,126,60},
        {60,126,231,195,195,195,227,127,63,3,3,7,126,124}
    };
    int x=cx+1;
    for (const char *p=s; *p; ++p) x -= *p=='.' ? 2 : 5;
    for (; *s; ++s) {
        if (*s=='.') {
            rect(t,x,y+11,2,3,c);
            x+=4;
        } else {
            for (int j=0; j<14; ++j)
                for (int i=0; i<8; ++i)
                    if (numbers[*s-'0'][j] & (128>>i)) dot(t,x+i,y+j,c);
            x+=10;
        }
    }
}

/* Italic wordmark, independent of the text face. */
static void wordmark(Tile t,int x,int y,int scale,Ink ink,Ink accent)
{
    static const char *const logo[] = {
        "  ####   ##   ##   ####   ######  ######       #####   #### ",
        " ##  ##  ### ###  ##  ## ##      ##                ## ##  ##",
        "##   ##  ####### ##   ## ##      ##                ## ##  ##",
        "#######  ## # ## #######  #####   #####  #####  ####  ##  ##",
        "##   ##  ##   ## ##   ##      ##      ##       ##     ##  ##",
        "##   ##  ##   ## ##   ##      ##      ##       ##     ##  ##",
        "##   ##  ##   ## ##   ## ######  ######        ######  #### "
    };
    for (int j=0; j<7; ++j)
        for (int i=0; logo[j][i]; ++i)
            if (logo[j][i]=='#') rect(t,x+i*scale+(6-j)/2+(i>=40?2:0),y+scale*j,scale,scale,i<40?ink:accent);
}

static void header(Tile t, PanelModel model, Ink paper, Ink ink, Ink accent)
{
    static const char *const names[] = {"EARLY", "LATE"};
    rect(t,0,0,240,31,paper);
    wordmark(t,8,8,2,ink,accent);
    rect(t,139,7,1,16,accent);
    label(t,149,12,"FILTER",1,ink);
    rect(t,191,8,41,15,accent);
    center(t,211,12,names[model],1,paper);
}

typedef struct {
    char number[6];
    float pos;
    bool active;
} Readout;

/* Keep decimal reciprocals and scope indexing separate from caller loads
   on the pi32v2 target (see the BSP CPU erratum). */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static Readout readout(float value,int model,int id,bool active)
{
    bool peak=id==HP_PEAK || id==LP_PEAK;
    Readout r = {{0}, control_position(model,id,value), active};
    int n = (int)((peak?r.pos*100:value)+0.5f);
    int units = peak ? n/10 : n;
    char *p = r.number;
    for (int d=10000; d; d/=10)
        if (units >= d || d == 1) *p++ = (char)('0'+units/d%10);
    if (peak) { *p++ = '.'; *p = (char)('0'+n%10); }
    return r;
}

static void key(Tile t, int x, int y, int i, bool active, Ink ink, Ink bg)
{
    char text[] = {'K',(char)('1'+i),0};
    if (active) rect(t,x-7,y-3,15,13,ink);
    center(t,x,y,text,1,active ? bg : ink);
}

static void slope(Tile t, int x, int y, bool low, Ink c)
{
    for (int i=0; i<17; ++i) {
        int d = low ? i-8 : 8-i;
        rect(t,x+i,y+(d>0?d:0),1,2,c);
    }
}

static void disc(Tile t, int x, int y, int r, Ink c)
{
    int w = r;
    for (int i=0; i<=r; ++i) {
        while (i*i+w*w > r*r) --w;
        rect(t,x-w,y-i,2*w+1,1,c);
        if (i) rect(t,x-w,y+i,2*w+1,1,c);
    }
}

/* Patch field. Each coordinate belongs to the socket, never to its cable. */
typedef struct { int x,y; } Point;
static const int field[6][6]={
    {KEY_CV,KEY_GATE,BOTH_HZ,TWO_HZ,FREQ,TOTAL},
    {AUDIO_IN,HP_CV,LP_CV,INITIAL,AUDIO_OUT,0},
    {EG1,INV1,INV2,TRIG,TRIG1,SWITCH},
    {RAMP,PULSE,WHITE,PINK,WHEEL,0},
    {SAMPLE_IN,CLOCK_IN,HOLD,MOD_IN,MOD_GAIN,MOD_OUT},
    {ESP_IN,AMP,BAND,PITCH,FOLLOW,DETECT}
};

static Point socket_at(int row,int column)
{
    return (Point){22+39*column,36+31*row};
}

int bay_hit(int x,int y)
{
    if (x<3 || x>236 || y<18 || y>=204) return 0;
    return field[(y-18)/31][(x-3)/39];
}

/* Keep reciprocal arithmetic out of the pi32v2 load sequence (CPU erratum). */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static int bay_axis(int at,int delta)
{
    return (at+6+delta%6)%6;
}

int bay_move(int j,int column,int row)
{
    for (int r=0;r<6;++r) for (int c=0;c<6;++c) if (field[r][c]==j) {
        int x=field[r][5]?bay_axis(c,column):(c+5+column%5)%5;
        int y=r;
        if (x==5) {
            static const int stops[]={0,2,4,5};
            y=stops[((r+1)/2+4+row%4)%4];
        } else y=bay_axis(r,row);
        return field[y][x];
    }
    return KEY_CV;
}

/* One patch field. Surface patterns and alternate hardware belong on the
   instrument cards and editors only. The final pair is the patch palette. */
typedef struct {
    uint8_t hardware;
    Ink base,face,trim,plate,legend,patch,print;
} Fascia;

#define FACE(bg,fg,trim,in,out,patch,print) RGB(bg),RGB(fg),RGB(trim),RGB(in),RGB(out),RGB(patch),RGB(print)
enum { RIM, SQUARE, BRASS, BANANA, PIN };
static const Fascia fascias[RACK_COUNT]={
    [RACK_CLASSIC]={RIM,COAL,COAL,STEEL,BLACK,BONE,COAL,BONE},
    [RACK_FOLD]={BANANA,FACE(0xf6d8a1,0xffefcb,0xc45c33,0x542744,0xffd376,0x362325,0xffd4a3)},
    [RACK_PHASE]={RIM,FACE(0x071832,0x102e52,0x307093,0x11223f,0x9fe5ff,0x11243e,0xabe3ff)},
    [RACK_SYNC]={SQUARE,FACE(0x181916,0x383a34,0xd7b526,0x161914,0xffdf62,0x29291e,0xffea93)},
    [RACK_SUB]={BRASS,FACE(0x411418,0x802526,0xb94832,0x351117,0xffddaa,0x371b20,0xffc1ac)},
    [RACK_CHOIR]={BRASS,FACE(0x392136,0x724459,0xb6866a,0x33172f,0xffedc4,0x2d1f39,0xedd1ff)},
    [RACK_BELL]={RIM,FACE(0x939fa1,0xe3e6dc,0x5d6e72,0x263645,0xffefbd,0x25313c,0xffdf9f)},
    [RACK_PLUCK]={BRASS,FACE(0x442619,0x995431,0xdfa454,0x40200f,0xffdfa1,0x30251e,0xaff1ca)},
    [RACK_REED]={BANANA,FACE(0x13362b,0x255344,0x78a266,0x103124,0xe1ec9a,0x162e27,0xe1ec9a)},
    [RACK_VOWEL]={RIM,FACE(0x481934,0x802f61,0xaf5278,0x35102a,0xffc7cf,0x35162e,0xffc3db)},
    [RACK_GONG]={BRASS,FACE(0x0b3439,0x155158,0x44887d,0x0a272c,0xfadc9d,0x0d2f35,0xa9eae6)},
    [RACK_LOGIC]={PIN,FACE(0x0d200d,0x203a17,0x4e7623,0x071704,0xbbfa69,0x192816,0xc6f799)},
    [RACK_CLOCK]={SQUARE,FACE(0x211c4a,0x393876,0x7365b4,0x1b153b,0xc8ccff,0x201f40,0xc1ccff)},
    [RACK_STEPS]={PIN,FACE(0xd9c7aa,0xf6e6c8,0xb65622,0x352a28,0xffc278,0x302b28,0xffcc8c)},
    [RACK_GATE]={BANANA,FACE(0x201211,0x542321,0xab492a,0x2d0c0b,0xffb67d,0x301b18,0xffb99c)},
    [RACK_SWARM]={RIM,FACE(0x416174,0x739797,0xb7d9ca,0x193849,0xd5ffea,0x15313b,0xb9ffff)}
};
#undef FACE

typedef struct { Ink shade, body, glint; } Cord;
static const Cord cords[]={
    {RGB(0x075853),RGB(0x1bc5ad),RGB(0x8afde1)},
    {RGB(0x8b3c18),RGB(0xfb9524),RGB(0xffda73)},
    {RGB(0x7d3333),RGB(0xeb5341),RGB(0xffa786)},
    {RGB(0x847563),RGB(0xe4cda1),RGB(0xfff7da)}
};

static Cord rubber(int j)
{
    enum Kind k=jack[j].kind;
    return cords[k==CONTACT||j==PULSE?1:k==SOUND?2:k==HZ_V?3:0];
}

/* Quadratic hanging cord, with an outward bow on near-vertical runs.
   Paint cast shadow, dark extrusion, insulation and a narrow specular edge. */
static void cord(Tile t,Point a,Point b,Cord c,bool preview)
{
    int dx=b.x-a.x,dy=b.y-a.y;
    int span=dx<0?-dx:dx, drop=dy<0?-dy:dy;
    int bend=span<50?(a.x>120?-25:25):0;
    int slack=10+span/6+drop/12;
    if ((a.y+b.y)/2+slack>197) slack=197-(a.y+b.y)/2;
    int length=span+drop+2*slack+50;
    Ink color[]={BLACK,c.shade,c.body,c.glint};
    for (int layer=0;layer<4;++layer) {
        for (int i=0;i<=length;++i) {
            if (preview && (i/8)%2) continue;
            int arc=4*i*(length-i), sq=length*length;
            int x=a.x+(dx*i*length+bend*arc)/sq;
            int y=a.y+(dy*i*length+slack*arc)/sq;
            if (y>201) y=201;
            if (x<4) x=4;
            if (x>235) x=235;
            disc(t,x+(layer==0),y+2-layer,layer==0?3:layer==1?2:layer==2?1:0,color[layer]);
        }
    }
}

static void socket_draw(Tile t,Point p,bool focus,bool target,bool origin)
{
    int x=p.x,y=p.y;
    disc(t,x+1,y+1,9,BLACK);
    /* Hex nut with split facets and a recessed black barrel. */
    for (int i=-7;i<=7;++i) {
        int d=i<0?-i:i, w=8-d/2;
        rect(t,x-w,y+i,2*w+1,1,i<0?SILVER:STEEL);
        rect(t,x-w,y+i,2,1,i<0?BONE:SILVER);
        rect(t,x+w-1,y+i,2,1,RGB(0x626666));
    }
    disc(t,x,y,6,BLACK); disc(t,x,y,5,SILVER); disc(t,x,y,4,BLACK);
    rect(t,x-2,y+3,4,1,STEEL);
    if (target) { rect(t,x-1,y-2,3,5,MINT); rect(t,x-2,y-1,5,3,MINT); }
    if (focus || origin) for (int side=-1;side<=1;side+=2) {
        Ink col=origin?MINT:HONEY;
        rect(t,x+(side<0?-13:12),y-7,2,15,col);
        rect(t,x+(side<0?-13:9),y-8,5,2,col);
        rect(t,x+(side<0?-13:9),y+7,5,2,col);
    }
}

static void plug(Tile t,Point p,Cord c)
{
    int x=p.x,y=p.y;
    disc(t,x,y,6,BLACK);
    disc(t,x,y-1,5,c.shade);
    rect(t,x-4,y-4,9,6,c.body);
    rect(t,x-3,y-5,6,2,c.glint);
    rect(t,x-3,y-2,2,3,c.glint);
    for (int i=0;i<3;++i) rect(t,x-3,y+1+2*i,7,1,c.shade);
    rect(t,x-1,y+2,3,4,c.body);
}

/* A miniature instrument, independent of the live patch. Only the foreground
   lead and the scope move, so the LCD can keep most of its first frame. */
static void boot_knob(Tile t,int x,int y,int setting)
{
    static const int8_t arc[][2]={{-8,11},{-13,6},{-14,-1},{-12,-7},{-7,-12},
                                 {0,-14},{7,-12},{12,-7},{14,-1},{13,6},{8,11}};
    for (int i=0;i<11;++i) {
        int dx=arc[i][0],dy=arc[i][1];
        dot(t,x+dx,y+dy,i<=setting?BONE:STEEL);
        if (!(i&1)) dot(t,x+dx*9/10,y+dy*9/10,SILVER);
    }
    disc(t,x+1,y+2,11,BLACK);
    disc(t,x,y,10,SILVER); disc(t,x,y+1,10,STEEL);
    disc(t,x,y+1,9,BLACK); disc(t,x,y,8,RGB(0x374245));
    disc(t,x,y+1,7,RGB(0x151b20));
    for (int j=2;j<=10;++j)
        rect(t,x+arc[setting][0]*j/14,y+arc[setting][1]*j/14,2,2,BONE);
}

static void boot_scope(Tile t,int ms)
{
    rect(t,80,61,80,43,STEEL); rect(t,81,62,78,40,BLACK);
    rect(t,84,65,72,34,RGB(0x092221));
    for (int y=66;y<99;y+=4) for (int x=85;x<156;x+=4)
        dot(t,x,y,RGB(0x24504c));
    int sweep=ms*72/STARTUP_MS;
    int last=0;
    for (int i=0;i<72;++i) {
        int wave=(i+9)&31;
        if (wave>16) wave=32-wave;
        int amp=ms<STARTUP_SEAT_MS?5:5+(ms-STARTUP_SEAT_MS)/32;
        int y=82+(wave-8)*amp/8;
        Ink ink=i<sweep?MINT:RGB(0x39716a);
        if (!i) last=y;
        rect(t,84+i,y<last?y:last,1,1+(y<last?last-y:y-last),ink);
        last=y;
    }
    if (sweep<72) rect(t,84+sweep,66,1,32,RGB(0x7ad5b1));
}

/* A continuous bow, even for short patch leads. */
static void boot_lead(Tile t,Point a,Point tip,int sag,Cord c)
{
    Ink ink[]={BLACK,c.shade,c.body,c.glint};
    int step=tip.x-a.x>64?1:4;
    for (int layer=0;layer<4;++layer) for (int i=0;i<=256;i+=step) {
        int x=a.x+((tip.x-a.x)*i+128)/256;
        int y=a.y+((tip.y-a.y)*i*256+4*sag*i*(256-i)+32768)/65536;
        disc(t,x+(layer==0),y+2-layer,3-layer,ink[layer]);
    }
    plug(t,a,c);
    int exposed=tip.y-a.y;
    if (exposed>12) exposed=12;
    if (exposed>0) {
        rect(t,tip.x-3,tip.y-exposed-5,7,exposed+4,BLACK);
        rect(t,tip.x-2,tip.y-exposed-4,5,exposed+3,STEEL);
        rect(t,tip.x-1,tip.y-exposed-4,2,exposed+2,BONE);
        rect(t,tip.x-2,tip.y-exposed-2,5,2,BLACK);
    }
    plug(t,tip,c);
}

void startup_draw(uint16_t *pixels,uint32_t elapsed)
{
    int ms=elapsed>STARTUP_MS?STARTUP_MS:(int)elapsed;
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,BLACK);
    rect(t,4,4,232,232,STEEL);
    rect(t,5,5,230,230,COAL);
    rect(t,6,6,228,49,RGB(0x131a1d));
    wordmark(t,28,14,3,BONE,HONEY);
    center(t,120,42,"SEMI-MODULAR SYNTHESIZER",1,SILVER);
    for (int i=0;i<2;++i) rect(t,14+182*i,45,30,1,STEEL);
    rect(t,6,55,228,1,STEEL);
    static const char *const dials[]={"VCO 1","VCO 2","CUTOFF","PEAK"};
    static const int angles[]={3,6,7,4};
    for (int i=0;i<4;++i) {
        int x=25+i*36+(i>=2?82:0);
        boot_knob(t,x,78,angles[i]);
        center(t,x,96,dials[i],1,SILVER);
    }
    boot_scope(t,ms);
    rect(t,8,110,224,107,BLACK);
    rect(t,9,111,222,103,RGB(0x192125));
    static const char *const legends[]={"MG","KEY","VCO","GATE","TRIG","LPF",
                                        "ENV","PULS","CLK","WHITE","SAMP","HOLD"};
    Point sockets[12];
    for (int i=0;i<12;++i) {
        int x=30+(i%6)*36,y=i<6?137:196;
        bool output=i==0 || i==1 || i==3 || i==6 || i==7 || i==9 || i==11;
        sockets[i]=(Point){x,y};
        if (output) rect(t,x-15,y-22,31,10,i?SILVER:MINT);
        center(t,x,y-20,legends[i],1,output?BLACK:i==5?HONEY:BONE);
        socket_draw(t,sockets[i],false,false,false);
    }
    const Cord ivory={RGB(0x64594e),RGB(0xa4987e),RGB(0xddd0ac)};
    const Cord amber={RGB(0x753b21),RGB(0xc56a24),RGB(0xf1ae49)};
    const Cord red={RGB(0x642e2d),RGB(0xb54331),RGB(0xf68161)};
    boot_lead(t,sockets[1],sockets[2],10,ivory);
    boot_lead(t,sockets[3],sockets[4],12,amber);
    boot_lead(t,sockets[7],sockets[8],12,amber);
    boot_lead(t,sockets[9],sockets[10],10,red);
    /* A nonzero starting velocity, then a soft brake above LPF. The last
       96 ms are the actual insertion, with the metal tip retracting. */
    int u=ms<544?ms*1024/544:1024;
    int travel=u+(u*u*(1024-u)+524288)/1048576;
    int seat=ms<544?0:ms<STARTUP_SEAT_MS?ms-544:96;
    int lift=seat*seat*(288-2*seat);
    Point tip={51+(159*travel+512)/1024,
               152+(7*4*u*(1024-u)+524288)/1048576-(15*lift+442368)/884736};
    int sag=10+travel*9/1024;
    if (ms>=STARTUP_SEAT_MS) {
        int age=ms-STARTUP_SEAT_MS;
        sag+=age<80?age/16:age<180?(180-age)/20:0;
        disc(t,210,137,11,HONEY);
        socket_draw(t,sockets[5],false,false,false);
    }
    boot_lead(t,sockets[0],tip,sag,cords[0]);
    rect(t,16,224,208,1,STEEL);
    rect(t,76,217,88,15,COAL);
    center(t,120,221,"FM-1  /  V1.2.1",1,BONE);
    for (int i=0;i<4;++i) {
        int x=(i&1)?225:14, y=i<2?14:225;
        disc(t,x,y,4,BLACK); disc(t,x,y-1,3,SILVER);
        for (int j=-2;j<=2;++j) dot(t,x+j,y-j-1,STEEL);
    }
}

/* Centre each complete group within its share of the 240-pixel display. */
enum { BAY_LEFT=40, BAY_MID=120, BAY_RIGHT=200, BAY_TEXT=209, BAY_WHITE=0xffff };
static void bay_strip(Tile t)
{
    rect(t,0,205,240,35,BLACK);
    rect(t,0,220,240,1,STEEL);
}

static void bay_info(Tile t,int cx,const char *a,const char *b,const char *d,Ink accent)
{
    int x=cx-(width(a,1)+(b?5+width(b,1):0)+(d?5+width(d,1):0))/2;
    label(t,x,BAY_TEXT,a,1,d?MINT:b?BAY_WHITE:accent);
    if (b) {
        x+=width(a,1)+5;
        label(t,x,BAY_TEXT,b,1,d?BAY_WHITE:accent);
        if (d) label(t,x+width(b,1)+5,BAY_TEXT,d,1,accent);
    }
}

static void hint(Tile t,int cx,int y,const char *control,const char *action,Ink ink)
{
    int w=width(control,1)+6;
    int total=w+width(action,1)+7;
    int x=cx-total/2;
    /* One shared edge: filled key and outlined action have identical bounds. */
    rect(t,x,y,total,13,ink);
    rect(t,x+w,y+1,total-w-1,11,BLACK);
    label(t,x+3,y+3,control,1,BLACK);
    label(t,x+w+3,y+3,action,1,BONE);
}

static void bay_hint(Tile t,int cx,const char *control,const char *action,Ink ink)
{
    hint(t,cx,224,control,action,ink);
}

/* Fixed lower rail: the same filled control and outlined verb as Patch. */
static void menu_bar(Tile t,const char *key1,const char *verb1,const char *key2,const char *verb2,const char *back)
{
    rect(t,0,220,240,20,BLACK);
    rect(t,0,220,240,1,STEEL);
    if (key1) bay_hint(t,BAY_LEFT,key1,verb1,SILVER);
    if (key2) bay_hint(t,key1?BAY_MID:60,key2,verb2,MINT);
    bay_hint(t,key1?BAY_RIGHT:180,"HOME",back,SILVER);
}

static void caption(Tile t,const Cursor *c,const Patch *p)
{
    static const char *const kind[]={"AUDIO","CV","+CV","-CV","HZ/V","OCT/V","2 OCT/V","GATE"};
    int j=c->focus, src=inlet(j)?p->from[j]:0;
    bay_strip(t);
    unsigned rack=c->rack;
    bay_info(t,BAY_LEFT,inlet(j)?"IN":"OUT",rack_tag(rack,j),NULL,HONEY);
    bay_info(t,BAY_MID,rack && (j==MOD_IN || j==MOD_OUT)?"AUDIO":kind[jack[j].kind],NULL,NULL,BAY_WHITE);
    if (c->confirm==CONFIRM_PULL) bay_info(t,BAY_RIGHT,"PULL?",NULL,NULL,HONEY);
    else if (c->confirm) bay_info(t,BAY_RIGHT,c->confirm==CONFIRM_CLEAR?"CLEAR ALL?":"REPLACE?",NULL,NULL,HONEY);
    else if (c->start) {
        bay_info(t,BAY_RIGHT,rack_tag(rack,c->start),">",inlet(j)!=inlet(c->start)?rack_tag(rack,j):inlet(j)?"OUT?":"IN?",HONEY);
    } else if (inlet(j)) {
        bay_info(t,BAY_RIGHT,src?"FROM":"NORM",src?rack_tag(rack,src):rack_normal(rack,j),NULL,src?MINT:BAY_WHITE);
    } else {
        int n=0;
        for (int i=1;i<KEY_CV;++i) if (p->from[i]==j) ++n;
        char number[]={(char)('0'+n/10),(char)('0'+n%10),0};
        bay_info(t,BAY_RIGHT,"PATCHED",number,NULL,n?MINT:BAY_WHITE);
    }
    if (c->confirm || c->start) {
        bay_hint(t,60,"SEL",c->confirm==CONFIRM_PULL?"REMOVE":c->confirm?"CONFIRM":"CONNECT",c->confirm?HONEY:MINT);
        bay_hint(t,180,"HOME","CANCEL",SILVER);
    } else if (c->view==PATCH_ROUTES) {
        bay_hint(t,src?BAY_LEFT:60,"K2","NEXT",MINT);
        if (src) bay_hint(t,BAY_MID,"EDIT","PULL",SILVER);
        bay_hint(t,src?BAY_RIGHT:180,"FX","REDO",SILVER);
    } else if (!src && c->past) {
        bay_hint(t,BAY_LEFT,"SEL","PATCH",MINT);
        if (c->trace) bay_hint(t,BAY_MID,"LFO","SHOW ALL",SILVER);
        else bay_hint(t,BAY_MID,"K2","NEXT",SILVER);
        bay_hint(t,BAY_RIGHT,"FX","UNDO",HONEY);
    } else if (src || c->trace) {
        bay_hint(t,src?BAY_LEFT:60,"SEL",src?"REWIRE":"PATCH",MINT);
        if (src) bay_hint(t,BAY_MID,"EDIT","PULL",SILVER);
        if (c->trace) bay_hint(t,src?BAY_RIGHT:180,"LFO","SHOW ALL",HONEY);
        else bay_hint(t,BAY_RIGHT,"FX","UNDO",SILVER);
    } else {
        bay_hint(t,BAY_LEFT,"SEL","PATCH",MINT);
        bay_hint(t,BAY_MID,"SELECT","COL",SILVER);
        bay_hint(t,BAY_RIGHT,"K1","ROW",SILVER);
    }
}

/* Piecewise-linear front-panel engravings, not sampled audio. */
static void rack_emblem(Tile t,unsigned rack,int x,int y,int scale,Ink ink)
{
    const char *shape=racks[rack].shape;
    int last=y+9*scale-(shape[0]-'0')*scale;
    for (int i=0;i<15;++i) {
        int delta=shape[i+1]-shape[i];
        for (int k=0;k<scale;++k) {
            int next=last-delta;
            rect(t,x++,next<last?next:last,1,1+(delta<0?-delta:delta),ink);
            last=next;
        }
    }
}

static Ink rack_color(unsigned rack) { return RGB(racks[rack].color); }

/* Printed stock for the editor and instrument card. */
static void rack_stock(Tile t,unsigned id,int top,int bottom)
{
    const Fascia *f=&fascias[id];
    int h=bottom-top;
    rect(t,0,top,240,h,f->base);
    switch (id) {
    case RACK_FOLD: /* cream split panels, contrasting diagonal silk screen */
        rect(t,120,top,120,h,f->face);
        for (int i=0;i<h;++i) rect(t,115+((i>>2)&7),top+i,4,1,f->trim);
        for (int y=top;y<bottom;y+=62) rect(t,1,y,238,2,f->trim);
        break;
    case RACK_PHASE: /* blue oscilloscope graticule */
        for (int x=1;x<240;x+=17) rect(t,x,top,1,h,f->face);
        for (int y=top;y<bottom;y+=9) rect(t,0,y,240,1,f->face);
        for (int r=1;r<5;++r) {
            int radius=r*21;
            for (int a=-radius;a<=radius;++a) {
                int b=(int)sqrtf((float)(radius*radius-a*a));
                if (b<h/2) for (int sign=-1;sign<=1;sign+=2)
                    dot(t,120+a,top+h/2+sign*b,f->trim);
            }
        }
        break;
    case RACK_SYNC: /* industrial transverse rails */
        for (int y=top;y<bottom;y+=26) {
            rect(t,7,y,226,24,f->face);
            for (int i=0;i<24;++i) rect(t,1+(i&3),y+i,2,1,f->trim);
            rect(t,235,y,3,24,f->trim);
        }
        break;
    case RACK_SUB: /* red enamel with a central pair of black bus bars */
        rect(t,43,top,154,h,f->face);
        for (int x=114;x<=124;x+=5) rect(t,x,top,3,h,f->plate);
        for (int y=top;y<bottom;y+=62) rect(t,4,y,232,2,f->trim);
        break;
    case RACK_CHOIR: /* organ stop tabs */
        for (int i=0;i<7;++i) {
            int x=3+34*i;
            rect(t,x,top,30,h,(i&1)?f->face:RGB(0x51304a));
            rect(t,x,top,1,h,f->trim); rect(t,x+29,top,1,h,BLACK);
            rect(t,x+3,top,24,3,i==3?rack_color(id):f->trim);
        }
        break;
    case RACK_BELL: /* horizontal brushed aluminium */
        for (int i=0;i<h;++i) rect(t,0,top+i,240,1,(i&3)==0?RGB(0xbecac8):f->face);
        for (int y=top;y<bottom;y+=62) rect(t,0,y,240,1,f->trim);
        for (int x=39;x<240;x+=79) rect(t,x,top,2,h,f->base);
        break;
    case RACK_PLUCK: /* wooden soundboard and five strings */
        for (int i=0;i<h;++i) {
            int band=(i*13+(i>>2))&31;
            rect(t,0,top+i,240,1,band<5?RGB(0x743c26):band<21?f->face:RGB(0x884a28));
            rect(t,band*6,top+i,24,1,RGB(0x733e27));
        }
        for (int x=26;x<240;x+=47) {
            rect(t,x,top,2,h,f->plate); rect(t,x-1,top,1,h,f->trim);
        }
        break;
    case RACK_REED: /* fluted lacquered pipes */
        for (int x=1;x<240;x+=34) {
            rect(t,x+3,top,27,h,f->face);
            rect(t,x+6,top,2,h,f->trim); rect(t,x+27,top,3,h,RGB(0x15382d));
            rect(t,x+31,top,2,h,BLACK);
        }
        break;
    case RACK_VOWEL: /* paired pink and plum formant bands */
        for (int i=0;i<h;++i) {
            int a=(i&63)-32;
            int w=34+(a*a>>5);
            rect(t,120-w,top+i,2*w,1,f->face);
            rect(t,117-w,top+i,2,1,f->trim); rect(t,121+w,top+i,2,1,f->trim);
        }
        break;
    case RACK_GONG: /* concentric hammer marks in verdigris */
        for (int r=13;r<h/2;r+=9) {
            disc(t,120,top+h/2,h/2-r+9,((r/9)&1)?f->face:f->base);
        }
        for (int x=0;x<240;x+=236) rect(t,x,top,4,h,f->trim);
        break;
    case RACK_LOGIC: /* stepped PCB traces with terminal pads */
        for (int x=1;x<240;x+=34) for (int y=top;y<bottom;y+=37) {
            rect(t,x,y,1,20,f->trim); rect(t,x,y+19,9,1,f->trim);
            rect(t,x+8,y+19,1,18,f->trim); rect(t,x,y+36,9,1,f->trim);
            rect(t,x+6,y+31,5,4,f->trim); rect(t,x+7,y+32,3,2,BLACK);
        }
        break;
    case RACK_CLOCK: /* interlaced clock lanes */
        for (int r=0;r<6;++r) for (int k=0;k<6;++k) {
            int x=1+k*39+(k>=3?5:0), y=top+r*31;
            rect(t,x,y,38,30,((r^k)&1)?f->face:f->base);
            rect(t,x,y+(((r^k)&1)?2:27),38,2,f->trim);
        }
        break;
    case RACK_STEPS: /* stepped orange registration marks on kraft stock */
        for (int i=0;i<7;++i) {
            rect(t,3,top+i*26,234,25,(i&1)?f->face:f->base);
            rect(t,0,top+i*26,8+i*3,25,f->trim);
            rect(t,214+i*3,top+i*26,26-i*3,25,f->plate);
        }
        break;
    case RACK_GATE: /* heater slots, three independently framed banks */
        for (int i=0;i<3;++i) {
            int y=top+i*62;
            rect(t,3,y,234,60,f->face);
            for (int x=7;x<236;x+=8) rect(t,x,y+3,3,54,f->base);
            rect(t,118,y,4,60,f->trim);
        }
        break;
    case RACK_SWARM: /* offset banks of circular apertures */
        for (int r=0;r<5;++r) for (int k=0;k<7;++k) {
            int x=18+34*k,y=top+10+37*r;
            disc(t,x,y,13,(k+r)&1?f->face:f->trim);
            disc(t,x,y,12,f->plate);
        }
        break;
    default:break;
    }
}

static void rack_socket(Tile t,unsigned id,Point q,bool focus,bool target,bool origin)
{
    const Fascia *f=&fascias[id];
    int x=q.x,y=q.y;
    Ink rim=f->legend;
    switch (f->hardware) {
    case SQUARE:
        rect(t,x-8,y-7,17,15,BLACK); rect(t,x-7,y-6,15,13,rim);
        rect(t,x-6,y-5,13,11,f->plate); rect(t,x-4,y-4,9,9,STEEL);
        break;
    case BRASS:
        disc(t,x,y,8,BLACK); disc(t,x,y,7,RGB(0xc68a42));
        rect(t,x-4,y-6,9,2,RGB(0xffdf8f)); disc(t,x,y,5,RGB(0x714022));
        break;
    case BANANA:
        disc(t,x,y,8,BLACK); disc(t,x,y,7,rim); disc(t,x,y,6,f->trim);
        disc(t,x-3,y-3,1,BONE); break;
    case PIN:
        rect(t,x-6,y-6,13,13,f->plate);
        for (int k=-1;k<=1;k+=2) rect(t,x+7*k-1,y-2,3,5,rim);
        disc(t,x,y,5,rim); break;
    default:
        disc(t,x,y,8,rim); disc(t,x,y,7,f->plate); disc(t,x,y,5,rim);
    }
    disc(t,x,y,4,BLACK);
    if (target) { rect(t,x-1,y-2,3,5,MINT); rect(t,x-2,y-1,5,3,MINT); }
    if (focus || origin) for (int side=-1;side<=1;side+=2) {
        Ink ink=origin?MINT:HONEY;
        int left=x+(side<0?-13:9);
        rect(t,left-1,y-8,7,17,BLACK);
        rect(t,x+(side<0?-13:12),y-7,2,15,ink);
        rect(t,left,y-7,5,2,ink); rect(t,left,y+6,5,2,ink);
    }
}

static void rack_plate(Tile t,unsigned rack,int x,int y,int w,int h)
{
    Ink color=rack_color(rack);
    rect(t,x,y,w,h,BLACK);
    rect(t,x,y,w,1,color);
    rect(t,x,y+h-1,w,1,color);
    for (int i=0;i<4;++i) {
        int xx=x+(i&1?w-4:3), yy=y+(i&2?h-5:4);
        disc(t,xx,yy,2,STEEL); dot(t,xx,yy,SILVER);
    }
}

bool bay_draw(uint16_t *pixels,int x,int y,int w,int h,
              const Cursor *c,const Patch *p,bool gate)
{
    if (!pixels || !c || !patch_valid(p) || c->focus<=0 || c->focus>=JACK_COUNT ||
        c->start<0 || c->start>=JACK_COUNT || w<=0 || h<=0 || x<0 || y<0 ||
        x>240-w || y>240-h) return false;
    Tile t={pixels,x,y,w,h};
    Point pos[JACK_COUNT]={{0}};
    bool plugged[JACK_COUNT]={false};
    int focus=c->focus;
    unsigned rack=c->rack;
    if (rack>=RACK_COUNT) return false;
    int source=!c->start && inlet(focus)?p->from[focus]:0;
    Ink paper=fascias[rack].patch, print=fascias[rack].print, tint=rack_color(rack);
    rect(t,0,0,240,240,paper);
    rect(t,0,0,240,16,BLACK);
    label(t,6,5,rack?racks[rack].name:"AMASS-20",1,print);
    label(t,68,5,c->trace?"CABLE TRACE":"PATCH FIELD",1,tint);
    label(t,156,5,"IN",1,print); rect(t,176,3,26,11,print); label(t,181,5,"OUT",1,BLACK);
    disc(t,224,8,5,STEEL); disc(t,224,8,4,gate?HONEY:BLACK);
    if (gate) rect(t,222,6,3,2,BONE);
    for (int r=0;r<6;++r) {
        int sy=36+31*r;
        rect(t,3,sy-19,234,1,r==5?tint:STEEL);
        for (int k=0;k<6;++k) {
            int j=field[r][k];
            Point q=socket_at(r,k);
            if (!j) {
                if (r==1) slope(t,q.x-8,sy+1,true,BONE);
                else for (int i=0;i<25;++i) dot(t,q.x-12+i,sy+5-(i<=12?i:24-i),BONE);
                continue;
            }
            pos[j]=q;
            if ((k==2 && (r==0 || r==3)) || (k==3 && (r==2 || r==4)) ||
                (r==3 && k==4) || (r==2 && k==5) || (r==5 && k==1))
                rect(t,q.x-20,sy-18,1,30,SILVER);
            if (inlet(j) && !p->from[j])
                for (int a=-17;a<=17;a+=4) rect(t,q.x+a,sy,2,1,SILVER);
            bool target=c->start && inlet(j)!=inlet(c->start);
            socket_draw(t,q,focus==j,target,j==c->start || j==source);
        }
    }
    /* Each lead and its plugs sit above the hardware. Draw the focused
       route last so it also passes over unrelated plug caps. */
    for (int layer=0;layer<2;++layer) for (int i=1;i<KEY_CV;++i) {
        int j=p->from[i];
        if (!j || (focus==i || focus==j)!=layer || (c->trace && !layer)) continue;
        Cord color=rubber(j);
        cord(t,pos[j],pos[i],color,false);
        plug(t,pos[j],color);
        plug(t,pos[i],color);
        plugged[i]=plugged[j]=true;
    }
    bool pending=c->start && inlet(focus)!=inlet(c->start);
    if (pending) cord(t,pos[c->start],pos[focus],cords[3],true);
    if (c->start) plug(t,pos[c->start],cords[3]);
    /* Keep an opaque backing under every legend, including the two
       diagram cells crossed by long cables and dashed previews. */
    for (int r=1;r<=3;r+=2) {
        Point q=socket_at(r,5);
        rect(t,q.x-10,q.y-10,21,9,paper);
        center(t,q.x,q.y-9,r==1?"VCF":"MG",1,SILVER);
    }
    for (int i=1;i<JACK_COUNT;++i) {
        Point q=pos[i];
        bool target=c->start && inlet(i)!=inlet(c->start);
        Ink accent=focus==i || c->start==i?HONEY:i==source || target || (c->trace && plugged[i])?MINT:c->start?RGB(0xa6afb2):print;
        const char *tag=rack_tag(rack,i);
        int half=width(tag,1)/2+2;
        rect(t,q.x-half,q.y-18,2*half+1,9,inlet(i)?paper:accent);
        center(t,q.x,q.y-17,tag,1,inlet(i)?accent:BLACK);
    }
    caption(t,c,p);
    return true;
}

/* Raised cap, cast shadow and 0..10 engraved arc. */
static void dial(Tile t, int x, int y, Readout r, Ink accent)
{
    if (y+27 < t.y || y-27 >= t.y+t.h || x+27 < t.x || x-27 >= t.x+t.w) return;
    static const int8_t arc[][2] = {
        {-12,21},{-17,17},{-21,12},{-23,6},{-24,0},{-23,-6},{-21,-12},
        {-17,-17},{-12,-21},{-6,-23},{0,-24},{6,-23},{12,-21},{17,-17},
        {21,-12},{23,-6},{24,0},{23,6},{21,12},{17,17},{12,21}
    };
    for (int i=0; i<=20; ++i) {
        int a=arc[i][0], b=arc[i][1];
        Ink c = i <= r.pos*20 ? accent : RGB(0x819091);
        for (int j=22; j<=(i%2 ? 23 : 26); ++j)
            dot(t,x+(a*j+(a<0?-12:12))/24,y+(b*j+(b<0?-12:12))/24,c);
    }
    disc(t,x+1,y+2,19,BLACK);
    disc(t,x,y,19,r.active?accent:STEEL);
    disc(t,x,y+1,18,BLACK);
    for (int i=0; i<=20; ++i) {
        int a=arc[i][0], b=arc[i][1];
        dot(t,x+a*18/24,y+b*18/24,STEEL);
    }
    disc(t,x,y-1,16,RGB(0x849294));
    disc(t,x,y,16,RGB(0x394244));
    disc(t,x,y+1,15,RGB(0x171c20));
    for (int j=-13; j<=13; ++j) {
        Ink c = RGB(0x303a3d) - (j+13)/7 * 0x0841;
        for (int i=-13; i<=13; ++i)
            if (i*i+j*j<=180) dot(t,x+i,y+j,c);
    }
    float angle=(r.pos-0.5f)*5.235988f;
    float dx=sinf(angle), dy=-cosf(angle);
    for (int j=5; j<=17; ++j) {
        int a=(int)roundf(dx*j), b=(int)roundf(dy*j);
        rect(t,x+a-1,y+b-1,3,3,BONE);
    }
    disc(t,x,y,2,BLACK);
}

static void meter(Tile t,int y,const char *name,float level);

/* Interpolate packed RGB565 channels independently. Amount is 0..32. */
static Ink shade(Ink a,Ink b,int amount)
{
    unsigned n=(unsigned)amount,m=32-n;
    return (((((a&0xf81fu)*m+(b&0xf81fu)*n)>>5)&0xf81fu) |
            ((((a&0x07e0u)*m+(b&0x07e0u)*n)>>5)&0x07e0u));
}

static void stroke(Tile t,int x,int y,int u,int v,Ink color)
{
    int dx=u>x?u-x:x-u,dy=v>y?y-v:v-y,err=dx+dy;
    for (;;) {
        dot(t,x,y,color);
        if (x==u && y==v) break;
        int twice=err+err;
        if (twice>=dy) { err+=dy; x+=x<u?1:-1; }
        if (twice<=dx) { err+=dx; y+=y<v?1:-1; }
    }
}

static void bevel(Tile t,int x,int y,int w,int h,Ink light,Ink dark)
{
    rect(t,x,y,w,1,light); rect(t,x,y,1,h,light);
    rect(t,x+w-1,y,1,h,dark); rect(t,x,y+h-1,w,1,dark);
}

/* A lit lip, broad midtone and dark undercut, quantized to native pixels. */
static void enamel(Tile t,int x,int y,int w,int h,Ink tint)
{
    for (int i=0;i<h;++i) {
        int f=i*32/h;
        Ink c=f<10?shade(tint,BONE,12-f):shade(tint,BLACK,(f-10)>>1);
        rect(t,x,y+i,w,1,c);
    }
    bevel(t,x,y,w,h,shade(tint,BONE,21),shade(tint,BLACK,22));
    rect(t,x+1,y+h-2,w-2,1,shade(tint,BLACK,15));
}

/* Turned metal, lit from above and left. The rim is cut separately from
   the cap so the pointer stays readable at the two travel limits. */
static void spindle(Tile t,int x,int y,int r,Ink metal)
{
    disc(t,x+1,y+2,r+1,BLACK);
    for (int j=-r;j<=r;++j) {
        int half=(int)sqrtf((float)(r*r-j*j));
        Ink rim=shade(BLACK,metal,18-j*12/r);
        rect(t,x-half,y+j,2*half+1,1,rim);
        if (half>3 && j>-r+2 && j<r-2) {
            rect(t,x-half+2,y+j,2*half-3,1,BLACK);
            rect(t,x-half+3,y+j,2*half-5,1,shade(BLACK,metal,12-j*7/r));
        }
    }
}

/* Widths show knob travel, not seconds. The stage and level are live. */
static void contour(Tile t,unsigned eg,const PanelKnob *k,const PanelMotion *m,Ink ink,unsigned style,Ink fill,Ink text)
{
    static const char *const names[]={"IDLE","DELAY","ATTACK","DECAY","SUSTAIN","RELEASE"};
    unsigned stage=m->stage[eg];
    int a=eg?0:12+(int)(32*k[0].position);
    int b=a+16+(int)(48*k[!eg].position);
    int c=eg?b+16+(int)(48*k[1].position):b;
    int d=199-(int)(44*k[eg?3:2].position);
    float sustain=eg?k[2].position:1;
    int last=96;
    for (int x=12;x<=227;x+=12) for (int y=57;y<98;y+=8) dot(t,x,y,fill);
    for (int x=0;x<=215;++x) {
        float v=x<a?0:x<b?(float)(x-a)/(b-a):x<c?1-(1-sustain)*(x-b)/(c-b):
                x<d?sustain:sustain*(215-x)/(215-d);
        int y=96-(int)(36*v);
        unsigned part=x<a?1:x<b?2:x<c?3:x<d?4:5;
        Ink line=part==stage?text:ink;
        if (style==1) {
            if (!(x%6)) rect(t,12+x,y,4,2,ink);
            if (part==stage) dot(t,12+x,99,ink);
        } else if (style==2) {
            for (int j=0;j<7;++j) dot(t,12+x,96-(((96-y)*(10+j))>>4),j==6?text:ink);
        } else if (style==3) {
            if (!(x&3)) {
                rect(t,12+x,y,3,97-y,shade(fill,line,18));
                rect(t,12+x,y,3,2,line);
                for (int h=95;h>y+2;h-=4) rect(t,12+x,h,3,1,BLACK);
            }
        } else {
            if (!(x%3)) rect(t,12+x,y,1,97-y,part==stage?STEEL:fill);
            rect(t,12+x,y<last?y:last,1,2+(y<last?last-y:y-last),line);
        }
        last=y;
    }
    int nodes[]={a,b,c,d};
    for (int j=0;j<4;++j) {
        int x=12+nodes[j],y=j==0?96:j==1?60:96-(int)(36*sustain);
        for (int h=57;h<97;h+=4) dot(t,x,h,fill);
        disc(t,x,y,3,fill); disc(t,x,y,2,ink); dot(t,x,y,fill);
    }
    label(t,16,43,names[stage],1,text);
    rect(t,74,43,153,7,fill);
    rect(t,74,43,(int)(153*m->level[eg]),7,ink);
    for (int x=80;x<227;x+=7) rect(t,x,43,1,7,fill);
}

enum { CAP, FADER, LADDER, RING_DIAL, STRIP, MATRIX, SILK };
enum { MIRROR, VECTOR, STEPPED, STACK, BLOCKS };
static const struct { uint8_t control,scope; } decks[RACK_COUNT]={
    [RACK_FOLD]={CAP,MIRROR}, [RACK_PHASE]={MATRIX,VECTOR},
    [RACK_SYNC]={FADER,STEPPED}, [RACK_SUB]={STRIP,BLOCKS},
    [RACK_CHOIR]={FADER,BLOCKS}, [RACK_BELL]={RING_DIAL,STACK},
    [RACK_PLUCK]={SILK,STACK}, [RACK_REED]={CAP,VECTOR},
    [RACK_VOWEL]={SILK,MIRROR}, [RACK_GONG]={RING_DIAL,MIRROR},
    [RACK_LOGIC]={LADDER,STEPPED}, [RACK_CLOCK]={LADDER,STACK},
    [RACK_STEPS]={LADDER,BLOCKS}, [RACK_GATE]={CAP,STACK},
    [RACK_SWARM]={SILK,VECTOR}
};

/* A two-line LCD and four membrane edit stations. Each row is a real
   parameter, with an absolute position strip and a separate unit readout. */
static void matrix_key(Tile t,int k,const PanelKnob *knob,bool active)
{
    int x=6+116*(k%2),y=125+55*(k/2);
    Ink edge=active?RGB(0xff9bbb):k<2?RGB(0x9ec9ff):RGB(0x9de5d9);
    char tag[]={'K','1'+k,0};
    rect(t,x,y,112,51,BLACK);
    enamel(t,x+1,y+1,110,46,RGB(0x303f58));
    bevel(t,x+1,y+1,110,47,RGB(0x678098),RGB(0x152536));
    rect(t,x+2,y+2,108,1,RGB(0x637993));
    enamel(t,x+6,y+7,22,30,edge); center(t,x+17,y+11,tag,1,BLACK);
    for (int j=0;j<3;++j) rect(t,x+11,y+25+3*j,12,1,BLACK);
    center(t,x+70,y+8,knob->name,1,RGB(0xe4efff));
    rect(t,x+34,y+19,72,17,BLACK);
    bevel(t,x+33,y+18,74,19,RGB(0x1b2537),RGB(0x52667c));
    center(t,x+70,y+24,knob->value,1,edge);
    for (int j=0;j<20;++j) rect(t,x+7+5*j,y+41,3,3,j<20*knob->position?edge:BLACK);
}

static void silk_key(Tile t,unsigned id,int k,const PanelKnob *knob,bool active)
{
    int x=33+58*k;
    Ink ink=rack_color(id),text=fascias[id].print;
    char tag[]={'K','1'+k,0};
    if (id==RACK_PLUCK) {
        /* Brass bridge and string travel, with the nut at the zero end. */
        int row=125+28*k,stop=86+(int)(79*knob->position);
        rect(t,6,row,228,25,fascias[id].patch);
        rect(t,7,row+1,226,1,RGB(0x74513c));
        rect(t,7,row+23,226,1,RGB(0x130e11));
        label(t,12,row+9,tag,1,text); center(t,54,row+9,knob->name,1,BONE);
        for (int j=0;j<=8;++j) rect(t,86+j*10,row+5,1,15,RGB(0x75523c));
        rect(t,83,row+11,87,2,RGB(0xdba96b));
        spindle(t,stop,row+12,7,HONEY); disc(t,stop,row+12,3,active?HONEY:ink);
        rect(t,stop-2,row+10,4,1,BONE);
        center(t,203,row+9,knob->value,1,text);
        return;
    }
    int cx=x,cy=176;
    center(t,x,132,knob->name,1,text);
    disc(t,cx,cy,25,fascias[id].patch);
    disc(t,cx,cy,22,BLACK);
    if (id==RACK_VOWEL) {
        int opening=2+(int)(10*knob->position);
        for (int dy=-opening;dy<=opening;++dy) {
            int w=16-(int)(14.f*dy*dy/(opening*opening));
            rect(t,x-w,cy+dy,2*w+1,1,shade(RGB(0x722444),ink,18-dy));
            if (dy<0) dot(t,x-w+1,cy+dy,text);
        }
        rect(t,x-13,cy-1,27,3,BLACK);
        center(t,x,199,tag,1,text);
        center(t,x,219,knob->value,1,active?HONEY:ink);
        return;
    }
    spindle(t,cx,cy,14,ink);
    for (int j=0;j<=32;++j) {
        float a=(j-16)*.152f;
        disc(t,cx+(int)roundf(19*sinf(a)),cy-(int)roundf(19*cosf(a)),j<=32*knob->position?1:0,
             j<=32*knob->position?ink:SILVER);
    }
    float a=(knob->position-.5f)*4.864f;
    disc(t,cx+(int)roundf(14*sinf(a)),cy-(int)roundf(14*cosf(a)),3,text);
    center(t,cx,cy-3,tag,1,ink);
    rect(t,x-24,210,49,18,active?ink:fascias[id].patch);
    center(t,x,216,knob->value,1,active?BLACK:text);
    rect(t,x,201,1,8,ink);
}

static void deck_control(Tile t,unsigned id,int k,const PanelKnob *knob,bool active)
{
    int kind=decks[id].control,x=30+60*k;
    if (kind==MATRIX) { matrix_key(t,k,knob,active); return; }
    if (kind==SILK) { silk_key(t,id,k,knob,active); return; }
    Ink color=k<2?rack_color(id):fascias[id].print;
    float p=knob->position;
    char tag[]={'K','1'+k,0};
    if (id==RACK_SYNC) {
        int y=125+28*k;
        rect(t,6,y,228,25,BLACK);
        enamel(t,7,y+1,20,23,color); center(t,17,y+9,tag,1,BLACK);
        center(t,55,y+9,knob->name,1,BONE);
        for (int j=0;j<14;++j) {
            int h=6+(j>>1);
            rect(t,85+j*6,y+19-h,4,h,j<14*p?color:STEEL);
        }
        rect(t,83+(int)(79*p),y+3,7,3,active?HONEY:BONE);
        center(t,202,y+9,knob->value,1,color);
        return;
    }
    if (kind==RING_DIAL) {
        int left=6+116*(k&1),y=125+55*(k/2);
        int cx=left+25,cy=y+25;
        rect(t,left,y,112,51,BLACK);
        if (id==RACK_GONG) {
            for (int radius=20;radius>=8;radius-=3)
                disc(t,cx,cy,radius,radius&1?RGB(0x956738):RGB(0xe5bc77));
            float a=(p-.5f)*5.1f;
            disc(t,cx+(int)(16*sinf(a)),cy-(int)(16*cosf(a)),3,BLACK);
            disc(t,cx,cy,9,BLACK);
        } else {
            spindle(t,cx,cy,17,SILVER);
            disc(t,cx,cy,10,BLACK);
        }
        for (int j=0;j<25;++j) {
            float a=(j-12)*.212f;
            int dx=(int)roundf(21*sinf(a)),dy=(int)roundf(21*cosf(a));
            disc(t,cx+dx,cy-dy,1,j<=24*p?color:STEEL);
        }
        center(t,cx,cy-3,tag,1,color);
        center(t,left+78,y+10,knob->name,1,color);
        rect(t,left+53,y+22,50,1,active?color:STEEL);
        center(t,left+78,y+31,knob->value,1,BONE);
        return;
    }
    if (kind==STRIP) {
        int y=125+28*k;
        rect(t,6,y,228,25,BLACK);
        hint(t,44,y+6,tag,knob->name,active?HONEY:color);
        rect(t,84,y+11,87,3,STEEL);
        int w=(int)(86*p);
        rect(t,84,y+11,w,3,color);
        for (int j=0;j<=10;++j) rect(t,84+j*86/10,y+5,1,j%5?2:4,SILVER);
        enamel(t,80+w,y+8,9,12,color); rect(t,84+w,y+9,1,10,BLACK);
        center(t,205,y+9,knob->value,1,BONE);
        return;
    }
    x=33+58*k;
    Ink stock=kind==CAP && id!=RACK_GATE?fascias[id].print:BLACK;
    Ink type=stock==BLACK?color:BLACK;
    if (stock==BLACK) {
        for (int j=0;j<110;++j) rect(t,x-27,125+j,54,1,shade(BLACK,color,(109-j)>>4));
    } else enamel(t,x-27,125,54,110,stock);
    bevel(t,x-27,125,54,110,shade(stock,color,13),shade(stock,BLACK,17));
    enamel(t,x-26,126,52,16,active?HONEY:stock==BLACK?color:stock);
    center(t,x,131,knob->name,1,BLACK);
    rect(t,x-20,144,41,1,kind==CAP?BLACK:STEEL);
    center(t,x,149,tag,1,type);
    rect(t,x-24,218,49,14,BLACK);
    center(t,x,222,knob->value,1,fascias[id].print);
    if (kind==FADER) {
        rect(t,x-5,160,11,54,COAL);
        bevel(t,x-5,160,11,54,STEEL,shade(COAL,color,8));
        for (int j=0;j<=10;++j) for (int side=-1;side<=1;side+=2)
            rect(t,x+side*15-(j%5?2:4),162+j*5,j%5?4:8,1,color);
        int y=209-(int)(46*p);
        rect(t,x-1,y,3,213-y,color);
        rect(t,x-15,y-6,31,14,STEEL);
        for (int j=0;j<11;++j) rect(t,x-14,y-6+j,29,1,shade(BLACK,color,32-j));
        for (int j=-3;j<=3;j+=3) rect(t,x-11,y+j,23,1,j?BONE:BLACK);
    } else if (id==RACK_CLOCK || id==RACK_STEPS) {
        for (int j=0;j<8;++j) {
            int w=6+j*5;
            if (id==RACK_CLOCK) {
                for (int col=0;col<6;++col) {
                    int n=j*6+col;
                    rect(t,x-17+6*col,207-6*j,4,4,n<p*48?color:COAL);
                }
            } else rect(t,x-w/2,207-j*6,w,4,j<p*8?color:STEEL);
        }
    } else if (kind==LADDER) {
        for (int j=0;j<13;++j) {
            int y=209-4*j;
            rect(t,x-15,y,31,3,j<p*13?color:COAL);
            if (!(j%3)) rect(t,x+18,y+1,4,1,SILVER);
        }
        rect(t,x-22,209-(int)(48*p),5,3,HONEY);
    } else if (id==RACK_REED) {
        for (int j=-9;j<=9;++j) rect(t,x+j,161,1,51,shade(BLACK,RGB(0xa6c272),23-((j+2)*(j+2)>>3)));
        for (int n=0;n<6;++n) {
            int y=207-8*n;
            disc(t,x,y,4,BLACK);disc(t,x,y,3,n<p*6?RGB(0x83de9c):STEEL);
            rect(t,x-1,y-2,3,1,n<p*6?BONE:SILVER);
            rect(t,x+10,y,6,1,BLACK);
        }
        int y=207-(int)(40*p);
        rect(t,x-18,y-3,10,7,BLACK); rect(t,x-16,y-1,7,2,BONE);
    } else if (id==RACK_GATE) {
        for (int j=0;j<5;++j) {
            int h=40-(j-2)*(j-2)*3,lit=(int)(h*p);
            rect(t,x-16+7*j,187-h/2,5,h,RGB(0x51241d));
            for (int dy=0;dy<lit;++dy) {
                Ink hot=shade(RGB(0xcf3813),BONE,dy*30/h);
                rect(t,x-16+7*j,187+h/2-dy,5,1,hot);
                dot(t,x-15+7*j,187+h/2-dy,shade(hot,BONE,9));
            }
        }
        rect(t,x-19,210,39,3,RGB(0x946854));
    } else {
        disc(t,x+1,189,19,RGB(0x967c61));
        spindle(t,x,187,18,RGB(0x958477));
        for (int j=0;j<=20;++j) {
            float a=(j-10)*.255f;
            int dx=(int)roundf(23*sinf(a)),dy=(int)roundf(23*cosf(a));
            disc(t,x+dx,187-dy,!(j%5),BLACK);
        }
        float a=(p-.5f)*5.1f;
        float dx=sinf(a),dy=cosf(a);
        for (int j=0;j<=15;++j)
            disc(t,x+(int)roundf(j*dx),187-(int)roundf(j*dy),j<9?3:2,BONE);
        disc(t,x,187,6,rack_color(id));
        disc(t,x,187,2,BLACK);
    }
}

/* Native pixel scenery. Coordinates are local to the instrument window.
   Fixed silhouettes and palettes keep still areas stable on the LCD. */
typedef struct { Ink night,sky,rim,ridge,near,light; } Vista;
static const Vista dusk={RGB(0x151433),RGB(0x584373),RGB(0xff9764),RGB(0x543a61),RGB(0x211c38),RGB(0xffdda1)};
static const Vista fjord={RGB(0x08162c),RGB(0x145276),RGB(0x67d9c8),RGB(0x215474),RGB(0x0d293e),RGB(0xc0fff0)};
static const Vista kiln={RGB(0x201129),RGB(0x852f39),RGB(0xff9a42),RGB(0x6a2636),RGB(0x2d1423),RGB(0xffedac)};
static const Vista marsh={RGB(0x122638),RGB(0x316568),RGB(0xffda87),RGB(0x516848),RGB(0x162e34),RGB(0xfdeca8)};

static const Vista *weather(unsigned id)
{
    switch (id) {
    case RACK_GATE: case RACK_SYNC: case RACK_STEPS: return &kiln;
    case RACK_REED: case RACK_PLUCK: case RACK_LOGIC: return &marsh;
    case RACK_SWARM: case RACK_GONG: case RACK_CLOCK: case RACK_PHASE: return &fjord;
    default: return &dusk;
    }
}

static void pine(Tile t,int x,int foot,int h,Ink c)
{
    rect(t,x,foot-h,1,h,c);
    for (int j=2;j<h-1;++j) {
        int w=(j+((j&3)<<1))>>2;
        rect(t,x-w,foot-h+j,2*w+1,1,c);
    }
}

static void glint(Tile t,int x,int y,int radius,Ink c)
{
    rect(t,x-radius,y,2*radius+1,1,c); rect(t,x,y-radius,1,2*radius+1,c);
    dot(t,x,y,BONE);
}

static void horizon(Tile t,unsigned id,int top,int bottom,int light,unsigned sweep)
{
    const Vista *p=weather(id);
    int h=bottom-top;
    for (int j=0;j<h;++j) {
        int f=j*48/h;
        Ink c=f<32?shade(p->night,p->sky,f):shade(p->sky,p->rim,(f-32)*2);
        rect(t,6,top+j,228,1,c);
    }
    for (int i=0;i<42;++i) {
        int x=13+((i*73+19*i*i)&255)*13/16;
        int y=top+3+(((i*43)&63)*h>>7);
        dot(t,x,y,(i&3)?p->ridge:p->light);
        if (light && ((i*11+(int)sweep)&31)==0) glint(t,x,y,1,p->light);
    }
    int sun=id==RACK_FOLD?53:id==RACK_SUB?171:184;
    int r=h<24?4:11,sy=bottom-r-4;
    disc(t,sun,sy,r+3,shade(p->sky,p->rim,19));
    disc(t,sun,sy,r+1,p->rim); disc(t,sun,sy,r,p->light);
    if (p==&fjord) disc(t,sun-3,sy-2,r-1,shade(p->sky,p->rim,13));
    for (int j=0;j<7;++j) {
        int x=15+((j*79+id*13)&255)*11/16,y=bottom-3-((int)(j*9)&15)*h/32;
        rect(t,x,y,22+(j&3)*4,1,p->rim);
        rect(t,x+6,y-1,12+(j&7),1,shade(p->sky,p->rim,23));
    }
}

/* Broken slopes, snow caps, pine silhouettes and a reflected shaft of
   light. The peaks are stationary; only the wavelets follow the signal. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void coast(Tile t,unsigned id,const float *s,float peak,int light,unsigned sweep)
{
    const Vista *p=weather(id);
    static const int8_t ridge[]={12,16,10,5,14,25,11,8,2,6,4,15,23,11,15,8,19,3,7,12,16,10,5,14,25,11,8,2,6,4,15,23,11};
    for (int x=6;x<234;++x) {
        int k=(x>>4)+(id&15),u=x&15;
        int a=ridge[k],b=ridge[k+1],h=((16-u)*a+u*b)>>4;
        h+=((x*13^(x>>2))&3)>>1;
        rect(t,x,83-h,1,h+1,p->ridge);
        if (h>15) rect(t,x,83-h,1,1+((h-15)>>1),b>a?p->light:shade(p->ridge,p->rim,17));
        int front=3+((x*11>>5)&3)+(ridge[29-(x>>4)]>>2);
        rect(t,x,85-front,1,front,p->near);
    }
    rect(t,6,85,228,15,p->night);
    for (int j=0;j<15;++j) {
        int x=(id==RACK_SUB?171:184)+(int)(s[8*j]*6/peak);
        rect(t,6,85+j,228,1,shade(p->near,p->sky,25-j));
        rect(t,x-6-(j&3),85+j,12+2*(j&3),1,shade(p->sky,p->light,light+5));
        for (int n=0;n<9;++n) {
            int xx=9+(((n*67+j*11+(int)sweep)&255)*13>>4);
            rect(t,xx,85+j,2+((n+j)&7),1,(n&1)?p->near:p->sky);
        }
    }
    for (int i=0;i<6;++i) {
        pine(t,16+6*i,88,10+((5*i+id)&15),p->night);
        pine(t,224-5*i,88,9+((i*9)&15),p->night);
    }
    if (id==RACK_SUB) {
        /* Lighthouse, lantern and rotating beam. */
        for (int j=0;j<24;++j) rect(t,53-(j>>3),59+j,7+2*(j>>3),1,(j&8)?RGB(0xbe5041):PAPER);
        rect(t,51,54,11,6,p->night); rect(t,53,55,7,3,p->light);
        for (int j=0;j<5;++j) rect(t,56-j,49+j,1+2*j,1,p->near);
        int end=90+((int)sweep>>1);
        stroke(t,61,56,end,47,p->light); stroke(t,61,56,end,57,p->rim);
        glint(t,56,56,1+light/8,p->light);
    }
}

/* An industrial skyline with punched windows. Each group samples its own
   part of the audio block. Lit windows and sparks track level and MG. */
static void skyline(Tile t,unsigned id,const float *s,float peak,int light,unsigned sweep)
{
    const Vista *p=weather(id);
    for (int i=0;i<28;++i) {
        int h=7+((i*19+id*3)&15),x=7+i*8;
        rect(t,x,89-h,7,h,p->ridge);
        if (!(i&3)) rect(t,x+3,79-h,1,12,p->ridge);
    }
    for (int i=0;i<14;++i) {
        int x=8+16*i,h=9+((i*23+id*11)&15);
        int lit=(int)(fabsf(s[15*i])*h/peak);
        rect(t,x,97-h,15,h,p->near);rect(t,x,96-h,12,1,p->rim);
        rect(t,x+12,97-h,3,h,p->night);
        for (int j=3;j<h;j+=4) for (int k=0;k<3;++k)
            rect(t,x+2+3*k,96-j,2,2,j<=lit && ((j+i+k)&3)?p->light:p->sky);
        if ((i&3)==1) {
            rect(t,x+3,85-h,5,13,p->near);rect(t,x+3,85-h,1,13,p->rim);
            rect(t,x+2,84-h,7,2,p->night);
            if (light) glint(t,x+5,83-h,1,p->rim);
            for (int j=0;j<5;++j) {
                int f=((int)sweep+43*j)&255;
                int y=81-h-(f>>4);
                disc(t,x+5+(f>>5),y,1+(f>>6),shade(p->sky,p->night,f>>4));
            }
        }
    }
    rect(t,6,97,228,3,p->night);
}

/* Polar scope: one radius per sample. The concentric reference rings stay
   fixed; adjacent points are joined in sample order, not FFT bins. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void resonance(Tile t,const float *samples,float peak,Ink ink,int phase)
{
    static const int8_t sine[]={0,6,12,17,23,28,32,36,38,40,41,40,38,36,32,28,23,17,12,6,
        0,-6,-12,-17,-23,-28,-32,-36,-38,-40,-41,-40,-38,-36,-32,-28,-23,-17,-12,-6,0};
    for (int ring=0;ring<5;++ring) {
        int x=0,y=0;
        for (int i=0;i<=40;++i) {
            int r=ring==4?20+(int)(samples[5*i]*10/peak):8+6*ring;
            int u=120+sine[i]*r/16,v=68-((sine[i<31?i+10:i-30]*r*25)>>10);
            if (i) stroke(t,x,y,u,v,ring==4?ink:shade(BLACK,ink,5+ring*2));
            x=u;y=v;
        }
    }
    int step=phase*40>>8;
    disc(t,120+sine[step]*26/16,68-((sine[step<31?step+10:step-30]*650)>>10),2,BONE);
    disc(t,120,68,5,RGB(0xe4b466)); disc(t,120,68,3,RGB(0x885327));
    for (int i=0;i<16;++i) {
        int w=2+(int)(fabsf(samples[12*i])*22/peak);
        rect(t,17,44+3*i,w,2,ink); rect(t,223-w,44+3*i,w,2,ink);
    }
}

/* A fan of delayed traces crosses a lit triangular glass section. */
static void prism_scope(Tile t,const float *s,float peak,int phase)
{
    static const Ink beam[]={RGB(0xff7966),RGB(0xffb54b),RGB(0xffed96),RGB(0x6eebcd),RGB(0x70caff),RGB(0xc3a3ff)};
    for (int j=0;j<=54;++j) {
        int half=(j*154)>>8;
        rect(t,100-half,41+j,half*2+1,1,shade(BLACK,RGB(0x7b98ae),5+j/4));
        rect(t,100+half/2,41+j,half/2+1,1,shade(BLACK,BONE,5+j/5));
    }
    stroke(t,68,95,100,41,BONE);stroke(t,100,41,132,95,BONE);stroke(t,68,95,132,95,SILVER);
    stroke(t,100,41,105,82,STEEL);stroke(t,68,95,105,82,STEEL);stroke(t,105,82,132,95,STEEL);
    for (int j=0;j<6;++j) {
        int last=70;
        for (int i=0;i<128;++i) {
            int y=70+((2*j-5)*i>>5)+(int)(s[i+13*j]*7/peak);
            rect(t,101+i,y-1,1,3,shade(RGB(0x392859),beam[j],13));
            stroke(t,100+i,last,101+i,y,beam[j]); last=y;
        }
    }
    int last=70;
    for (int x=13;x<=101;++x) {
        int y=70+(int)(s[x-13]*10/peak);
        rect(t,x,y-1,1,3,RGB(0x9e7547));
        stroke(t,x-1,last,x,y,BONE);
        if (x==14+phase*86/256) disc(t,x,y,2,HONEY);
        last=y;
    }
}

/* Hardware-inspired views of the output block, with phase from the selected VCO. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void deck_scope(Tile t,unsigned id,const float *samples,Ink ink,int phase,const PanelMotion *m)
{
    int mode=decks[id].scope;
    static const char *const titles[]={"MIRROR","XY  +24","STEPS","3 SWEEPS","LEVELS"};
    float peak=.08f;
    for (int i=0;i<216;++i) if (fabsf(samples[i])>peak) peak=fabsf(samples[i]);
    int light=(int)(m->level[1]*24);
    unsigned sweep=m->phase[2]>>24;
    horizon(t,id,36,98,light,sweep);
    if (id==RACK_FOLD || id==RACK_SUB || id==RACK_REED || id==RACK_GONG)
        coast(t,id,samples,peak,light,sweep);
    else skyline(t,id,samples,peak,light,sweep);
    if (id==RACK_FOLD) { prism_scope(t,samples,peak,phase); return; }
    if (id==RACK_GONG) { resonance(t,samples,peak,ink,phase); return; }
    if (id==RACK_CHOIR || id==RACK_BELL || id==RACK_GATE) {
        for (int n=0;n<27;++n) {
            int x=13+8*n;
            int h=4+(int)(49*fabsf(samples[8*n])/peak);
            if (id==RACK_GATE) {
                for (int j=0;j<h;++j) {
                    int w=1+(h-j)*3/h;
                    rect(t,x+3-w,95-j,2*w,1,shade(RGB(0xff5620),BONE,30*j/h));
                }
            } else {
                int top=id==RACK_BELL?42:96-h;
                for (int col=0;col<6;++col) rect(t,x+col,top,1,h,shade(BLACK,ink,31-5*(col>1?col-1:1-col)));
                rect(t,x,top,6,1,BONE);
                rect(t,x+1,top+h-3,4,2,BLACK);
                if (id==RACK_BELL) disc(t,x+3,top+h,2,HONEY);
            }
        }
        rect(t,13,id==RACK_BELL?40:97,214,2,STEEL);
        rect(t,13+phase*208/256,id==RACK_BELL?39:96,6,4,BONE);
        return;
    }
    if (id==RACK_LOGIC || id==RACK_SYNC || id==RACK_CLOCK || id==RACK_STEPS) {
        int lanes=id==RACK_LOGIC?3:2;
        for (int row=0;row<lanes;++row) {
            int cy=lanes==3?49+20*row:54+29*row,prev=cy;
            Ink color=row==0?ink:row==1?fascias[id].print:HONEY;
            for (int i=0;i<64;++i) {
                int x=28+3*i;
                float v=samples[i+row*64]/peak;
                int y=cy-(id==RACK_LOGIC?(v>0?6:-6):(int)(11*v));
                if (!(i&7)) rect(t,x,cy-8,1,17,COAL);
                if (id==RACK_CLOCK) {
                    rect(t,x,cy-9,2,19,COAL);
                    rect(t,x,y<cy?y:cy,2,1+(y<cy?cy-y:y-cy),color);
                } else {
                    stroke(t,x-1,prev,x-1,y,BLACK);
                    rect(t,x,y-1,3,4,BLACK);
                    stroke(t,x,prev,x,y,color);rect(t,x,y,3,2,color);
                }
                prev=y;
            }
            char lane[]={'1'+row,0};rect(t,12,cy-6,11,13,BLACK);label(t,15,cy-3,lane,1,color);
        }
        rect(t,28+phase*192/256,40,1,58,SILVER);
        return;
    }
    if (id==RACK_SUB) {
        for (int i=0;i<216;++i) {
            int y=89+(int)(samples[i]*7/peak);
            rect(t,12+i,y,1,2,shade(ink,BONE,12));
        }
        glint(t,14+phase*210/256,89,2,BONE);
        return;
    }
    rect(t,11,40,52,11,BLACK);label(t,15,42,titles[mode],1,SILVER);
    rect(t,86,45,139,1,STEEL); disc(t,87+phase*138/256,45,3,ink);
    if (mode==VECTOR) {
        rect(t,120,54,1,45,STEEL);
        for (int i=0;i<192;++i) {
            int x=120+(int)(85*samples[i]/peak),y=76-(int)(20*samples[i+24]/peak);
            rect(t,x,y,2,2,i<96?fascias[id].print:ink);
        }
        return;
    }
    for (int i=0;i<216;++i) {
        int x=12+i,v=(int)(20*samples[i]/peak);
        if (mode==BLOCKS) {
            if (i&3) continue;
            rect(t,x,76,4,1,SILVER);
            for (int h=1;h<=(v<0?-v:v);h+=4) rect(t,x,v<0?76+h:74-h,4,3,v<0?BONE:ink);
        }
    }
}

/* A thread samples a different delay of the same block. No frame clock,
   history buffer or synthetic motion; silence collapses the strands. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void threads(Tile t,unsigned id,const float *scope,const PanelMotion *m,bool mg,float skew)
{
    Ink ink=rack_color(id);
    float peak=.08f;
    if (!mg) for (int i=0;i<216;++i) if (fabsf(scope[i])>peak) peak=fabsf(scope[i]);
    unsigned phase=m->phase[2]>>24;
    if (!mg) {
        horizon(t,id,36,95,(int)(24*m->level[1]),phase);
        coast(t,id,scope,peak,(int)(24*m->level[1]),phase);
    }
    int last[13]={0};
    for (int x=0;x<216;++x) {
        int base=(x*175)>>8;
        for (int j=0;j<13;++j) {
            int at=x+j*3;
            float p=(at>=216?at-216:at)/216.f;
            float v=mg?2*(p<skew?p/skew:(1-p)/(1-skew))-1:scope[base+5*j]/peak;
            int y=(mg?70:58)+(int)(v*(mg?11+j:9+(j>>1)));
            if (id==RACK_VOWEL) y+=(j-6)/2;
            if (id==RACK_PLUCK) y=70+((y-70)*(108*108-(x-108)*(x-108))>>14)+(j-6)*2;
            Ink color=shade(id==RACK_SWARM?RGB(0x8160ff):fascias[id].patch,ink,8+2*j);
            if (!mg && id==RACK_SWARM && j==6) {
                for (int d=1;d<14;++d)
                    dot(t,12+x,y+d,shade(ink,RGB(0x205076),d*2));
            }
            if (j==6) color=BONE;
            if (x && (j==6 || id==RACK_PLUCK || ((x+3*j)&3)<2))
                stroke(t,11+x,last[j],12+x,y,color);
            if (((x+19*j+(int)phase)&63)==0) disc(t,12+x,y,1,fascias[id].print);
            last[j]=y;
        }
    }
}

static void needle(Tile t,int x,int y,float p,Ink ink)
{
    float a=2.2f*p-1.1f,dx=sinf(a),dy=cosf(a);
    for (int j=0;j<=21;++j) dot(t,x+(int)roundf(dx*j),y-(int)roundf(dy*j),ink);
    disc(t,x,y,2,ink);
}

/* Four signal taps, one physical scale per instrument family. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void instruments(Tile t,unsigned id,const int *taps,const PanelSignals *s,Ink ink,Ink text)
{
    int kind=decks[id].control;
    for (int i=0;i<4;++i) {
        int j=taps[i],x=33+58*i,y=42+15*i;
        const char *tag=jack[j].tag;
        float volts=s->volts[j],p=fabsf(volts)*.2f;
        if (p>1) p=1;
        if (kind==MATRIX) {
            int left=18+108*(i%2),top=40+31*(i/2);
            int v=(int)roundf(fabsf(volts)*100);
            if (v>999) v=999;
            char value[]={volts<0?'-':'+','0'+v/100,'.','0'+v/10%10,'0'+v%10,'V',0};
            label(t,left,top,tag,1,text); label(t,left+58,top,value,1,ink);
            for (int b=0;b<19;++b) rect(t,left+5*b,top+12,4,6,b<19*p?ink:RGB(0x86a678));
        } else if (id==RACK_REED || id==RACK_GATE || id==RACK_CLOCK || id==RACK_PLUCK) {
            center(t,x,44,tag,1,text);
            if (id==RACK_CLOCK) {
                for (int b=0;b<8;++b) for (int col=0;col<6;++col)
                    rect(t,x-17+6*col,92-5*b,4,3,b*6+col<p*48?ink:STEEL);
            } else if (id==RACK_PLUCK) {
                for (int b=-20;b<=20;++b) {
                    int h=(int)((400-b*b)*p*.045f);
                    dot(t,x+b,75-h,text); dot(t,x+b,75+h,ink);
                }
                disc(t,x-21,75,2,HONEY); disc(t,x+21,75,2,HONEY);
            } else {
                int w=id==RACK_REED?5:12;
                rect(t,x-w-2,56,2*w+5,41,STEEL);
                rect(t,x-w,57,2*w+1,39,COAL);
                int height=(int)(38*p);
                rect(t,x-w+1,95-height,2*w-1,height,ink);
                rect(t,x-w,95-height,2*w+1,1,BONE);
                for (int b=0;b<5;++b) rect(t,x+w+4,59+8*b,4,1,text);
            }
        } else if (kind==SILK) {
            label(t,19,y,tag,1,text);
            for (int a=0;a<170;++a) {
                int span=a<85?a:169-a;
                int d=(int)(p*span*(85-span)/330.f);
                dot(t,56+a,y+3,a%4?STEEL:ink);
                for (int b=-d;b<=d;b+=2) dot(t,56+a,y+3+b,(a+b)%3?ink:text);
            }
            disc(t,56+(int)(169*p),y+3,2,text);
        } else if (kind==CAP) {
            for (int v=0;v<56;++v) rect(t,x-26,40+v,52,1,shade(BLACK,text,32-((v-20)*(v-20)>>7)));
            bevel(t,x-26,40,52,56,BONE,RGB(0x714735));
            center(t,x,45,tag,1,BLACK);
            for (int b=-10;b<=10;++b) {
                float a=b*.11f,dx=sinf(a),dy=cosf(a);
                int r=(b&1)?23:21;
                stroke(t,x+(int)roundf(25*dx),84-(int)roundf(25*dy),x+(int)roundf(r*dx),84-(int)roundf(r*dy),b>=6?OXIDE:BLACK);
            }
            needle(t,x,84,p,RGB(0xab2518));
            disc(t,x,85,4,BLACK);disc(t,x,84,2,STEEL);dot(t,x-1,83,BONE);
            rect(t,x-15,91,31,2,RGB(0x967f6d));
        } else if (kind==RING_DIAL) {
            for (int b=0;b<=24;++b) {
                float a=(b-12)*.21f;
                disc(t,x+(int)roundf(20*sinf(a)),64-(int)roundf(20*cosf(a)),1,b<24*p?ink:STEEL);
            }
            center(t,x,61,tag,1,text);
            rect(t,x-18,91,36,3,STEEL); rect(t,x-18,91,(int)(36*p),3,ink);
        } else if (kind==STRIP) {
            label(t,19,y,tag,1,text);
            rect(t,54,y+3,172,1,STEEL);
            int w=(int)(83*p);
            rect(t,volts<0?140-w:140,y,1+w,7,ink);
            rect(t,140,y-2,1,11,text);
        } else if (kind==LADDER) {
            label(t,19,y,tag,1,text);
            for (int b=0;b<24;++b) {
                int left=57+7*b;
                if (id==RACK_STEPS) rect(t,left,y+6-b/4,5,2+b/4,b<24*p?ink:STEEL);
                else if (b<24*p) rect(t,left,y,5,7,ink);
                else rect(t,left,y+3,5,1,STEEL);
            }
        } else {
            center(t,x,89,tag,1,text);
            for (int b=0;b<10;++b) {
                Ink led=b<p*10?(b>7?HONEY:ink):COAL;
                rect(t,x-15,80-4*b,30,3,led);
                rect(t,x-12,80-4*b,24,1,shade(led,BONE,b<p*10?12:2));
                if (!(b&1)) rect(t,x+21,81-4*b,3,1,text);
            }
            rect(t,x-20,44,2,39,STEEL); rect(t,x+18,44,2,39,STEEL);
        }
    }
}

/* Translate the drawing window, never the framebuffer. A split console has
   two stations above the glass and two below it, in physical knob order. */
static Tile window_at(Tile t,int offset)
{
    t.y-=offset;
    return t;
}

static Tile display_window(Tile t,unsigned id)
{
    int kind=decks[id].control;
    if (kind==FADER || kind==LADDER) return window_at(t,115);
    if (kind==RING_DIAL || kind==MATRIX) return window_at(t,55);
    return t;
}

static void stations(Tile t,unsigned id,const PanelKnob *knobs,int focus)
{
    int kind=decks[id].control;
    for (int i=0;i<4;++i) {
        bool raised=kind==FADER || kind==LADDER || ((kind==RING_DIAL || kind==MATRIX) && i<2);
        deck_control(window_at(t,raised?-90:0),id,i,&knobs[i],i+1==focus);
    }
}

static void nameplate(Tile t,unsigned id,const char *title,const char *counter,bool gate)
{
    int kind=decks[id].control;
    Ink ink=rack_color(id),type=fascias[id].print;
    rect(t,0,0,240,31,BLACK);
    if (kind==CAP || kind==FADER) {
        enamel(t,6,5,228,25,kind==CAP?type:ink);
        for (int x=13;x<240;x+=213) {
            disc(t,x,17,4,STEEL); rect(t,x-2,17,5,1,BLACK);
        }
        label(t,22,9,racks[id].name,1,BLACK);
        label(t,22,19,counter,1,BLACK);
        center(t,135,14,title,1,BLACK);
        disc(t,211,17,5,BLACK); disc(t,211,17,3,gate?RGB(0xff5634):STEEL);
    } else if (kind==SILK || kind==RING_DIAL) {
        label(t,9,10,racks[id].name,2,ink);
        label(t,105,6,title,1,type);
        label(t,105,19,counter,1,ink);
        rect(t,141,22,78,1,STEEL);
        disc(t,227,22,3,gate?ink:STEEL);
    } else {
        enamel(t,6,5,62,23,ink); center(t,37,13,racks[id].name,1,BLACK);
        center(t,130,13,title,1,type);
        center(t,204,13,counter,1,ink);
        rect(t,222,10,9,13,gate?ink:STEEL);
        if (kind==MATRIX) rect(t,6,29,228,2,RGB(0xff86ac));
    }
}

#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void alternate_display(Tile t,unsigned id,unsigned page,const PanelKnob *k,const float *samples,
                              const PanelMotion *m,const PanelSignals *s,const int *taps)
{
    int kind=decks[id].control;
    bool lcd=kind==MATRIX;
    Ink ink=lcd?RGB(0x122719):rack_color(id),text=lcd?RGB(0x243521):fascias[id].print;
    Ink background=lcd?RGB(0xc0df94):BLACK;
    rect(t,6,35,228,85,background);
    bevel(t,5,34,230,87,BLACK,shade(BLACK,rack_color(id),14));
    if (lcd) {
        bevel(t,6,35,228,85,RGB(0x6a8555),RGB(0xe4f6b4));
        rect(t,8,37,224,1,RGB(0xa6c179));
        rect(t,10,99,220,1,ink);
        label(t,14,106,"OP 02",1,ink); label(t,188,106,"OP 01",1,ink);
        rect(t,50,109,130,1,ink); label(t,178,106,">",1,ink);
        rect(t,86,103,68,13,ink); center(t,120,106,"PHASE MOD",1,background);
    } else {
        if (kind==SILK) {
            rect(t,6,35,228,85,fascias[id].patch);
            rect(t,6,102,228,1,BLACK);
        }
        if (kind==FADER || kind==LADDER) {
            for (int i=0;i<8;++i) rect(t,17+11*i,106,9,7,(unsigned)i==page?ink:COAL);
            center(t,165,106,racks[id].circuit,1,text);
        } else {
            center(t,120,106,racks[id].circuit,1,text);
            for (int j=0;j<2;++j) {
                int n=(int)(m->level[j]*10+.5f);
                for (int b=0;b<10;++b) rect(t,j?219-b*3:18+b*3,105,2,9,b<n?ink:STEEL);
            }
        }
    }
    if (taps) {
        /* Deep glass behind the meters. Leave the calibrated scales and
           captions clean; give the signal its own reflected light. */
        if (!lcd) {
            for (int y=38;y<100;++y) {
                int d=y-62;
                rect(t,9,y,222,1,shade(BLACK,ink,2+((1444-d*d)>>8)));
            }
            bevel(t,8,37,224,64,shade(BLACK,ink,10),BLACK);
        }
        instruments(t,id,taps,s,ink,text);
        return;
    }
    if (page==4 || page==5) {
        if (!lcd) {
            const Vista *p=weather(id);
            horizon(t,id,54,99,(int)(24*m->level[page-4]),m->phase[2]>>24);
            for (int x=7;x<233;++x) {
                int height=3+((x*13>>5)&3)+((x<120?120-x:x-120)>>4);
                rect(t,x,99-height,1,height,p->near);
            }
            for (int i=0;i<6;++i) {
                pine(t,13+6*i,98,10+((i*7)&15),p->night);
                pine(t,226-6*i,98,8+((i*5)&15),p->night);
            }
        }
        contour(t,page-4,k,m,ink,lcd?1:kind==SILK?2:kind==LADDER||kind==FADER?3:0,
                lcd?RGB(0x86a678):COAL,text);
        return;
    }
    bool mg=page==6;
    unsigned phase=m->phase[mg?2:page]>>24;
    float skew=1-k[1].position;
    if (kind==SILK) {
        if (mg) horizon(t,id,36,99,(int)(m->level[1]*24),phase);
        threads(t,id,samples,m,mg,skew);
        rect(t,12,39,216,1,STEEL); disc(t,14+(int)(phase*211/256),39,2,text);
    } else if (lcd) {
        label(t,18,42,mg?"MG CYCLE":"XY  +24",1,ink);
        for (int j=0;j<25;++j) rect(t,102+5*j,42,4,7,j*256<25*(int)phase?ink:RGB(0x86a678));
        for (int x=18;x<225;x+=12) dot(t,x,74,RGB(0x759163));
        for (int y=54;y<=94;y+=4) dot(t,120,y,RGB(0x759163));
        if (mg) {
            for (int i=0;i<72;++i) {
                float p=i/72.f;
                int y=94-(int)(36*(p<skew?p/skew:(1-p)/(1-skew)));
                rect(t,12+i*3,y,2,3,ink);
            }
        } else {
            float peak=.08f;
            for (int i=0;i<216;++i) if (fabsf(samples[i])>peak) peak=fabsf(samples[i]);
            for (int side=0;side<2;++side) {
                int x=side?181:17;
                rect(t,x,55,42,39,ink);rect(t,x+1,56,40,37,background);
                center(t,x+21,59,side?"OUT B":"OUT A",1,ink);
                for (int b=0;b<8;++b) {
                    int h=1+(int)(fabsf(samples[side*108+b*12])*19/peak);
                    rect(t,x+5+4*b,90-h,2,h,text);
                }
            }
            /* The oscillator phase moves the terminator on a banded planet.
               The two output windows flank the XY orbit. */
            for (int y=-16;y<=16;++y) {
                int w=(int)sqrtf((float)(256-y*y));
                int split=(int)(phase<128?phase:255-phase)*w/64-w;
                for (int x=-w;x<=w;++x) {
                    int d=x*x+y*y;
                    int tone=d>214?22:x>split?13:6;
                    if (((y+((x*x)>>6))&7)<2) tone+=4;
                    dot(t,120+x,74+y,shade(background,ink,tone));
                }
            }
            for (int x=-29;x<=29;++x) {
                int h=(int)sqrtf((float)(841-x*x))>>2;
                if (x<-15 || x>15) dot(t,120+x,74-x/4-h,text);
                dot(t,120+x,74-x/4+h,background);dot(t,120+x,75-x/4+h,ink);
            }
            int px=0,py=0;
            for (int i=0;i<192;++i) {
                int x=120+(int)(54*samples[i]/peak),y=74-(int)(19*samples[i+24]/peak);
                if (i) {
                    stroke(t,px,py+1,x,y+1,background);
                    stroke(t,px,py,x,y,i<96?RGB(0x50663b):ink);
                }
                px=x;py=y;
            }
            disc(t,px,py,2,ink);
        }
    } else {
        if (!mg) { deck_scope(t,id,samples,ink,(int)phase,m); return; }
        /* Two synchronized MG outputs: skewed ramp and pulse. Show the
           actual polarity change and mark the sampled phase on both. */
        label(t,17,50,"TRI",1,text); label(t,17,84,"PULS",1,text);
        int previous=0;
        for (int i=0;i<176;++i) {
            float p=i/176.f;
            int x=50+i,y=73-(int)(31*(p<skew?p/skew:(1-p)/(1-skew)));
            if (!(i&15)) rect(t,x,40,1,57,COAL);
            if (kind==LADDER || kind==FADER) {
                if (!(i&3)) rect(t,x,y,3,74-y,ink);
            } else {
                if (!(i&1)) rect(t,x,y,1,74-y,shade(BLACK,ink,8));
                if (i) stroke(t,x-1,previous,x,y,ink);
            }
            previous=y;
            rect(t,x,p<skew?80:94,1,2,text);
            if (i==(int)(176*skew)) rect(t,x,80,1,16,text);
            if (i==(int)(phase*176/256)) {
                rect(t,x,40,1,58,SILVER); disc(t,x,y,2,BONE);
                disc(t,x,p<skew?80:94,2,HONEY);
            }
        }
    }
}

void module_draw(uint16_t *pixels,unsigned id,unsigned page,const PanelKnob controls[4],
                 int focus,const float scope[216],const PanelMotion *m,const PanelSignals *s)
{
    Tile t={pixels,0,0,240,240};
    Ink ink=rack_color(id),paper=fascias[id].patch;
    rect(t,0,0,240,240,id && decks[id].control==SILK?BLACK:paper);
    char counter[]={'1'+page,'/','0'+PAGES,0};
    static const int taps[][4]={{TOTAL,FREQ,BOTH_HZ,TWO_HZ},{HP_CV,LP_CV,INV2,RAMP},{ESP_IN,AMP,BAND,FOLLOW}};
    const int *signals=page==2?taps[0]:page==3?taps[1]:page==7?taps[2]:NULL;
    if (id) {
        nameplate(t,id,pages[page],counter,m->gate);
        alternate_display(display_window(t,id),id,page,controls,scope,m,s,signals);
        stations(t,id,controls,focus);
        return;
    }
    rect(t,0,0,240,27,BLACK);
    rect(t,5,5,59,17,ink);
    center(t,34,10,racks[id].name,1,BLACK);
    center(t,126,10,pages[page],1,fascias[id].print);
    center(t,200,10,counter,1,ink);
    for (int i=0;i<PAGES;++i) rect(t,8+i*28,28,26,3,i==(int)page?ink:STEEL);
    disc(t,222,13,6,STEEL); disc(t,222,13,4,m->gate?HONEY:BLACK);
    rect(t,7,34,226,86,ink); rect(t,8,35,224,84,BLACK);
    rack_emblem(t,id,15,105,1,ink);
    center(t,124,106,racks[id].circuit,1,fascias[id].print);
    if (page==4 || page==5) contour(t,page-4,controls,m,ink,0,COAL,HONEY);
    else if (signals) {
        for (int i=0;i<4;++i) {
            int j=signals[i];
            meter(t,41+15*i,jack[j].tag,fabsf(s->volts[j])*.2f);
        }
    } else {
        bool mg=page==6;
        label(t,13,42,mg?"MG CYCLE":"OUTPUT",1,SILVER);
        label(t,87,42,mg?"MG":page?"OSC2":"OSC1",1,ink);
        rect(t,119,44,106,3,STEEL);
        disc(t,120+(int)((m->phase[mg?2:page]>>24)*104/256),45,3,HONEY);
        int last=76;
        float skew=1-controls[1].position;
        for (int i=0;i<216;++i) {
            int x=12+i;
            if (!(i%24)) rect(t,x,55,1,44,COAL);
            for (int y=56;y<99;y+=10) dot(t,x,y,COAL);
            float p=i/216.f;
            float v=mg?2*(p<skew?p/skew:(1-p)/(1-skew))-1:scope[i]*1.6f;
            int y=76-(int)(20*(v<-1?-1:v>1?1:v));
            if (!i) last=y;
            rect(t,x,y<last?y:last,1,2+(y<last?last-y:y-last),ink);
            last=y;
        }
        if (mg) rect(t,12+(int)((m->phase[2]>>24)*216/256),55,1,44,HONEY);
    }
    for (int k=0;k<4;++k) {
        int cx=30+60*k;
        bool selected=k+1==focus;
        Ink accent=k<2?MINT:HONEY;
        rect(t,cx-28,127,56,89,paper);
        rect(t,cx-28,127,56,14,accent);
        center(t,cx,131,controls[k].name,1,BLACK);
        key(t,cx,149,k,selected,accent,BLACK);
        dial(t,cx,188,(Readout){.pos=controls[k].position,.active=selected},accent);
        center(t,cx,221,controls[k].value,1,selected?accent:BONE);
    }
}

void rack_picker_draw(uint16_t *pixels,unsigned choice,unsigned active)
{
    if (!pixels || choice>=RACK_COUNT || active>=RACK_COUNT) return;
    Tile t={pixels,0,0,240,240};
    const RackSpec *r=&racks[choice];
    Ink ink=rack_color(choice);
    if (choice) rack_stock(t,choice,0,205);
    else rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,26,BLACK);
    rect(t,0,26,240,11,COAL);
    label(t,8,9,"CHOOSE SYNTH",1,HONEY);
    label(t,125,9,"ON",1,SILVER); label(t,148,9,racks[active].name,1,MINT);
    for (unsigned i=0;i<RACK_COUNT;++i)
        rect(t,9+14*i,30,11,4,i==choice?ink:i==active?MINT:STEEL);
    rack_plate(t,choice,7,43,226,79);
    label(t,18,57,r->name,2,ink);
    rack_emblem(t,choice,158,57,4,ink);
    label(t,18,83,r->circuit,1,BONE);
    hint(t,65,100,"SELECT","SYNTH",SILVER);
    label(t,138,103,choice==active?"CURRENT":"SAVE WITH PATCH",1,ink);
    const char *names[]={r->signal,r->control,r->output};
    for (int i=0;i<3;++i) {
        int x=44+76*i;
        if (choice) rect(t,x-29,126,58,53,fascias[choice].plate);
        if (i==2) rect(t,x-27,128,54,13,ink);
        center(t,x,131,names[i],1,i==2?BLACK:ink);
        if (choice) rack_socket(t,choice,(Point){x,153},false,false,false);
        else socket_draw(t,(Point){x,153},false,false,false);
        center(t,x,168,i==2?"OUTPUT":rack_normal(choice,i?MOD_GAIN:MOD_IN),1,SILVER);
    }
    rect(t,0,184,240,56,BLACK);
    center(t,120,190,rack_family[choice],1,BONE);
    center(t,120,205,r->tip,1,ink);
    rect(t,0,220,240,1,STEEL);
    bay_hint(t,60,"SEL","USE SYNTH",MINT); bay_hint(t,180,"HOME","CANCEL",SILVER);
}

void setup_draw(uint16_t *pixels,bool host,bool linked,bool esp,bool blocked,
                uint32_t peak_ticks,uint32_t overruns)
{
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,26,BLACK);
    label(t,8,9,"SETUP",1,HONEY);
    hint(t,167,6,"SELECT","CHANGE SYNTH",MINT);
    label(t,10,37,"USB MIDI",1,SILVER);
    label(t,103,37,host?(linked?"HOST CONNECTED":"HOST SEARCH"):"DEVICE",1,MINT);
    label(t,10,55,"TRS MIDI",1,SILVER); label(t,103,55,"INPUT",1,MINT);
    label(t,10,73,"USB TO ESP",1,SILVER); label(t,103,73,host?"UNAVAILABLE":esp?"ON":"OFF",1,HONEY);
    label(t,10,91,"BANK",1,SILVER); label(t,103,91,blocked?"READ ONLY":"SAVE WHEN QUIET",1,BONE);
    rect(t,8,110,224,1,STEEL);
    label(t,10,121,"MAX AUDIO BUDGET",1,BONE);
    unsigned load=peak_ticks>=139264?220:peak_ticks*220/139264;
    rect(t,10,135,220,8,BLACK); rect(t,10,135,(int)load,8,load>165?HONEY:MINT);
    rect(t,175,132,1,14,BONE);
    label(t,10,154,overruns?"BLOCK OVERRUN":"NO BLOCK OVERRUN",1,overruns?HONEY:SILVER);
    hint(t,120,173,"SEL",host?"RETURN TO DEVICE":"HOST WITH EXTERNAL POWER",HONEY);
    if (!host) hint(t,40,196,"EDIT","USB IN",SILVER);
    hint(t,host?60:120,196,"ENV","SETTINGS",SILVER);
    hint(t,host?180:200,196,"LFO","ESP",SILVER);
    menu_bar(t,"FX","ANALOG","GLO","MIDI","FILTER");
}

static void midi_num(Tile t,int x,int y,int n,Ink ink)
{
    /* Keep decimal conversion off pi32v2's wide multiply/load path. */
    static const char pairs[]="0001020304050607080910111213141516171819"
        "2021222324252627282930313233343536373839"
        "4041424344454647484950515253545556575859"
        "6061626364656667686970717273747576777879"
        "8081828384858687888990919293949596979899";
    if (n<0 || n>399) return;
    int h=(n>=100)+(n>=200)+(n>=300),at=2*(n-h*100);
    char text[4]={'0'+h,pairs[at],pairs[at+1],0};
    label(t,x,y,text+(n<10?2:n<100?1:0),1,ink);
}

static void meter(Tile t,int y,const char *name,float level)
{
    label(t,20,y,name,1,SILVER);
    rect(t,72,y,148,8,BLACK);
    for (int i=0;i<30;++i) rect(t,72+5*i,y,3,8,i<level*30?(i>26?HONEY:MINT):COAL);
}

/* Small decimal fields without reciprocal wide multiplies on pi32v2. */
static char take_digit(int *n,int place)
{
    char digit='0';
    while (*n>=place) { *n-=place; ++digit; }
    return digit;
}

static void voltage(Tile t,int x,int y,float value)
{
    int n=(int)(fabsf(value)*100+.5f);
    if (n>999) n=999;
    char str[]="+0.00 V";
    if (value<0) str[0]='-';
    str[1]=take_digit(&n,100);
    str[3]=take_digit(&n,10);
    str[4]='0'+n;
    label(t,x,y,str,2,MINT);
}

void inspect_draw(uint16_t *pixels,const Cursor *c,const Patch *p,const PanelSignals *s)
{
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,24,BLACK);
    bool routes=c->view==PATCH_ROUTES;
    label(t,8,8,routes?"ROUTES   FX REDO":"PROBE    FX UNDO",1,HONEY);
    label(t,144,8,"K3 CHANGE VIEW",1,SILVER);
    int j=c->focus;
    if (routes) {
        int y=30;
        for (int i=1;i<KEY_CV;++i) if (p->from[i]) {
            int src=p->from[i];
            if (i==j || src==j) rect(t,5,y-2,230,11,PETROL);
            label(t,12,y,rack_tag(c->rack,src),1,MINT); label(t,55,y,">",1,HONEY);
            label(t,74,y,rack_tag(c->rack,i),1,BONE); label(t,125,y,"NORM",1,SILVER);
            label(t,162,y,rack_normal(c->rack,i),1,BONE);
            y+=11;
        }
        if (y==30) center(t,120,105,"NO CABLES   SEL TO PATCH",1,BONE);
    } else {
        label(t,10,38,rack_tag(c->rack,j),2,BONE); voltage(t,142,38,s->volts[j]);
        float lo=jack[j].min,hi=jack[j].max;
        float v=s->volts[j];
        int zero=(int)(-lo*212/(hi-lo)),end=(int)((v-lo)*212/(hi-lo));
        if (end<0) end=0;
        if (end>212) end=212;
        rect(t,12,70,216,22,BLACK);
        rect(t,14+(end<zero?end:zero),73,end<zero?zero-end:end-zero,16,end<zero?HONEY:MINT);
        rect(t,14+zero,68,1,26,BONE);
        if (inlet(j)) {
            label(t,12,112,"NORMAL",1,SILVER); label(t,92,112,rack_normal(c->rack,j),1,BONE);
            label(t,12,130,"SOURCE",1,SILVER); label(t,92,130,p->from[j]?rack_tag(c->rack,p->from[j]):"NORMAL",1,MINT);
        } else {
            label(t,12,104,"DESTINATIONS",1,SILVER);
            int x=12,y=119;
            for (int i=1;i<KEY_CV;++i) if (p->from[i]==j) {
                label(t,x,y,rack_tag(c->rack,i),1,MINT);
                x+=44;
                if (x>=232) { x=12; y+=15; }
            }
            if (x==12 && y==119) label(t,12,119,"UNPATCHED",1,BONE);
        }
        hint(t,40,177,"SELECT","COL",SILVER);
        hint(t,120,177,"K1","ROW",SILVER);
        hint(t,200,177,"K2","NEXT",SILVER);
    }
    caption(t,c,p);
}

void esp_draw(uint16_t *pixels,const Patch *p,const PanelSignals *s)
{
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL); rect(t,0,0,240,25,BLACK);
    label(t,9,9,"ESP MONITOR",1,HONEY);
    int src=p->from[ESP_IN];
    label(t,111,9,src?"PATCH":s->usb?"USB":"INPUT",1,SILVER);
    label(t,159,9,src?rack_tag(s->rack,src):s->usb?(s->linked?"ROUTED":"NO LINK"):"OFF",1,MINT);
    meter(t,36,"INPUT",fabsf(s->volts[ESP_IN])); meter(t,51,"AMP",fabsf(s->volts[AMP]));
    meter(t,66,"BAND",fabsf(s->volts[BAND])); meter(t,81,"ENV",s->volts[FOLLOW]*.2f);
    rect(t,72+(int)(s->threshold*147),79,2,12,HONEY);
    label(t,9,99,s->peak?"CLIP":"HEADROOM",1,s->peak?HONEY:SILVER);
    label(t,85,99,s->gate?"TRIG ON":"TRIG OFF",1,s->gate?MINT:SILVER);
    label(t,160,99,s->stable?"STABLE":"FAST",1,BONE);
    int hz=(int)(s->hz+.5f);
    char num[]="0000 HZ";
    num[0]=take_digit(&hz,1000);
    num[1]=take_digit(&hz,100);
    num[2]=take_digit(&hz,10);
    num[3]='0'+hz;
    label(t,10,117,s->hz>0?num:"---- HZ",2,BONE); voltage(t,140,117,s->volts[PITCH]);
    meter(t,144,"CONF",s->confidence);
    label(t,9,161,"GATE ON / OFF  %",1,SILVER);
    midi_num(t,140,161,(int)(s->threshold*100+.5f),HONEY);
    midi_num(t,181,161,(int)(s->threshold*75+.5f),MINT);
    hint(t,30,177,"K1","GAIN",SILVER); hint(t,90,177,"K2","LOW",SILVER);
    hint(t,150,177,"K3","HIGH",SILVER); hint(t,210,177,"K4","THR",SILVER);
    hint(t,60,192,"SELECT","TRACKING",SILVER); hint(t,180,192,"GLO","PORTS",SILVER);
    bay_strip(t);
    center(t,120,209,src?"PATCH OVERRIDES USB INPUT":s->usb?"USB INPUT   GLO EDIT TO DISABLE":"GLO THEN EDIT FOR USB INPUT",1,HONEY);
    menu_bar(t,"FX","FINE","GLO","PORTS","FILTER");
}

void prefs_draw(uint16_t *pixels,bool low,bool ignore,bool coast,bool recall,bool feedback,const char *notice,int prompt)
{
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL); rect(t,0,0,240,26,BLACK);
    label(t,9,9,"PREFERENCES",1,HONEY);
    const char *keys[]={"K1","K2","K3","K4","FX"};
    const char *names[]={"NOTE PRIORITY","SUSTAIN CC64","CLOCK LOSS","BOOT SOUND","USB CC OUT"};
    const char *values[]={low?"LOW":"HIGH",ignore?"IGNORE":"FOLLOW",coast?"MG COAST":"MG HOLD",recall?"RECALL":"INITIAL",feedback?"ON SESSION":"OFF"};
    for (int i=0;i<5;++i) {
        hint(t,64,34+20*i,keys[i],names[i],SILVER);
        label(t,146,37+20*i,values[i],1,MINT);
    }
    rect(t,8,136,224,1,STEEL);
    center(t,120,145,"USB PATCH",1,SILVER);
    hint(t,60,159,"EDIT","SEND",SILVER); hint(t,180,159,"SEL","RECEIVE",SILVER);
    center(t,120,184,"SAVE SETTINGS WHEN QUIET",1,BONE);
    bay_strip(t);
    if (notice) center(t,120,209,notice,1,HONEY);
    else hint(t,120,206,"PLAY","PANIC",SILVER);
    if (prompt==2) menu_bar(t,NULL,NULL,"SEL","REPLACE","CANCEL");
    else if (prompt==3) menu_bar(t,NULL,NULL,"PLAY","PANIC","CANCEL");
    else menu_bar(t,"GLO","BACK","SAVE",prompt?"CONFIRM":"STORE","EXIT");
}

void analog_draw(uint16_t *pixels,Analog a,bool enabled,bool travel,PanelModel model)
{
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,26,BLACK);
    label(t,9,10,"ANALOG",1,HONEY);
    label(t,90,10,model==PANEL_LOADED?"EARLY VCF":"LATE VCF",1,BONE);
    label(t,189,10,enabled?"ACTIVE":"BYPASS",1,enabled?MINT:SILVER);
    const int v[]={a.character,a.drive,a.drift};
    const char *keys[]={"K1","K2","K3"};
    const char *names[]={"OSC SHAPE / PWM","FILTER DRIVE","PITCH DRIFT"};
    for (int i=0;i<3;i++) {
        int y=39+i*42;
        hint(t,72,y-3,keys[i],names[i],SILVER);
        midi_num(t,200,y,v[i],HONEY);
        rect(t,12,y+15,216,9,BLACK);
        for (int j=0;j<20;++j)
            rect(t,14+j*11,y+17,4,5,j*5<v[i]?(enabled?MINT:HONEY):STEEL);
    }
    hint(t,72,165,"K4","KNOB MODE",SILVER);
    label(t,129,168,travel?"POT TRAVEL":"STANDARD",1,HONEY);
    menu_bar(t,"FX","BACK","SEL",enabled?"BYPASS":"ENABLE","FILTER");
}

void midi_draw(uint16_t *pixels,const PanelMidi *m,const char *group,const char *name)
{
    static const char *const source[]={"INTERNAL","TRS IN","USB IN"};
    static const char *const division[]={"FREE","1/16","1/8","1/4","1/2","1 BAR"};
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL); rect(t,0,0,240,25,BLACK);
    label(t,8,9,"MIDI / CLOCK",1,HONEY);
    label(t,126,9,m->lost?"LOST":m->running?"RUN":"STOP",1,m->lost?HONEY:MINT);
    label(t,176,9,!m->source?"MASTER":m->locked?"LOCKED":"WAIT",1,SILVER);
    hint(t,64,32,"K1","RX CHANNEL",SILVER);
    if (m->channel) midi_num(t,135,35,m->channel,BONE); else label(t,135,35,"OMNI",1,BONE);
    hint(t,64,47,"K2","CLOCK SOURCE",SILVER); label(t,135,50,source[m->source],1,BONE);
    if (m->source) center(t,64,65,"INPUT BPM",1,SILVER);
    else hint(t,64,62,"K3","TEMPO BPM",SILVER);
    if (m->source && !m->tempo) label(t,135,65,"---",1,BONE);
    else midi_num(t,135,65,m->source?m->tempo:m->bpm,BONE);
    hint(t,64,77,"K4","MG SYNC",SILVER); label(t,135,80,division[m->division],1,MINT);
    rect(t,8,95,224,1,STEEL);
    hint(t,120,100,"SELECT",group,HONEY);
    label(t,10,119,name,1,MINT); label(t,135,119,"CC",1,SILVER);
    if (m->learning || !m->cc) label(t,158,119,m->learning?"LISTEN":"---",1,HONEY);
    else midi_num(t,158,119,m->cc,MINT);
    hint(t,60,131,"EDIT","LEARN",SILVER); hint(t,180,131,"LFO","UNMAP",SILVER);
    rect(t,8,150,224,1,STEEL);
    hint(t,64,156,"FX","PROGRAM CHANGE",SILVER); label(t,135,159,m->programs?"ON":"OFF",1,HONEY);
    hint(t,64,172,"ENV","USB CLOCK OUT",SILVER); label(t,135,175,m->transmit?"ON":"OFF",1,HONEY);
    if (m->source) center(t,120,197,"TRANSPORT FROM INPUT",1,MINT);
    else { hint(t,60,194,"SEL","START / STOP",MINT); hint(t,180,194,"REC","CONTINUE",MINT); }
    menu_bar(t,"GLO","PORTS","PLAY","PANIC","EXIT");
}

static int mark(Readout r, int span) { return (int)(r.pos*span+0.5f); }

/* Qualitative knee, not gain in dB. Signed distance in log-frequency pixels
   is positive on the passing side; both curves return to the same rail. */
static int trace(int d, float peak)
{
    int skirt = d < 0 ? -d : 0;
    int bump = (int)(peak*22*100/(100+d*d)+0.5f);
    return 74 + (skirt>40 ? 40 : skirt) - bump;
}

#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void sketch(Tile t, const Readout *r,bool parallel,unsigned id)
{
    if (t.y>=119 || t.y+t.h<=32) return;
    bool lcd=id && decks[id].control==MATRIX;
    Ink hpInk=lcd?RGB(0x132817):id?rack_color(id):MINT;
    Ink lpInk=lcd?RGB(0x433434):id?fascias[id].print:HONEY;
    Ink type=lcd?hpInk:SILVER;
    rect(t,6,32,228,87,STEEL);
    rect(t,6,32,228,86,BLACK);
    rect(t,9,35,222,80,lcd?RGB(0xc0df94):id?fascias[id].patch:RGB(0x0b201f));
    label(t,15,40,id?"HIGH PASS":"HP",1,hpInk);
    rect(t,id?73:31,43,15,2,hpInk);
    center(t,120,40,"SKETCH",1,type);
    for (int j=0; j<4; ++j) rect(t,(id?151:193)+j*4,43,3,2,lpInk);
    label(t,id?177:214,40,id?"LOW PASS":"LP",1,lpInk);
    int hp=16+mark(r[0],207), lp=16+mark(r[2],207);
    for (int x=16; x<=223; ++x) {
        int a=trace(x-hp,r[1].pos), b=trace(lp-x,r[3].pos);
        for (int y=52; y<=99; ++y) {
            if ((x-16)%23==0 || (y-52)%12==0) dot(t,x,y,lcd?RGB(0x97be80):id?STEEL:RGB(0x234141));
            if ((parallel?(y>a || y>b):(y>a && y>b)) && ((x+y)&3)==0) dot(t,x,y,lcd?RGB(0x789565):id?RGB(0x586474):RGB(0x426658));
            if ((x==hp || x==lp) && y%3==0) dot(t,x,y,type);
        }
        if (a<99) rect(t,x,a,1,2,hpInk);
        if (b<99 && (x%5<4 || x==lp)) rect(t,x,b,1,2,lpInk);
    }
    for (int j=0; j<4; ++j) {
        rect(t,hp-j,51-j,2*j+1,1,hpInk);
        rect(t,lp-j,97+j,2*j+1,1,lpInk);
    }
    label(t,13,104,"50",1,type);
    center(t,53,104,"100",1,type);
    center(t,120,104,"500",1,type);
    center(t,144,104,"1K",1,type);
    center(t,168,104,"Hz",1,type);
    label(t,210,104,"15K",1,type);
}

void rack_filter_draw(uint16_t *pixels,unsigned id,const PanelFilter *s)
{
    if (!pixels || id>=RACK_COUNT || !valid(s)) return;
    if (!id) { panel_draw(pixels,0,0,240,240,PANEL_BENCH,s); return; }
    Tile t={pixels,0,0,240,240};
    Readout r[4];
    const float values[]={s->hp_hz,s->hp_peak,s->lp_hz,s->lp_peak};
    const char *names[]={"HP HZ","HP PEAK","LP HZ","LP PEAK"};
    const char *path=rack_path(id)==PARALLEL_BANDS?"HP+LP":rack_path(id)==LP_TO_HP?"LP>HP":"HP>LP";
    rect(t,0,0,240,240,decks[id].control==SILK?BLACK:fascias[id].patch);
    nameplate(t,id,s->model?"LATE FILTER":"EARLY FILTER",path,false);
    PanelKnob knobs[4]={0};
    for (int i=0;i<4;++i) {
        r[i]=readout(values[i],s->model,HP_FREQ+i,s->focus==i+1);
        knobs[i].name=names[i]; knobs[i].position=r[i].pos;
        for (int j=0;j<6;++j) knobs[i].value[j]=r[i].number[j];
    }
    stations(t,id,knobs,s->focus);
    sketch(display_window(t,id),r,rack_path(id)==PARALLEL_BANDS,id);
}

static void bench(Tile t, PanelModel model, const Readout *r,bool parallel)
{
    rect(t,0,0,240,240,COAL);
    header(t,model,COAL,BONE,HONEY);
    sketch(t,r,parallel,0);
    rect(t,119,145,1,88,STEEL);
    for (int k=0; k<2; ++k) {
        int x=7+116*k;
        Ink c=k?HONEY:MINT;
        rect(t,x,124,110,16,c);
        slope(t,x+12,127,k,BLACK);
        center(t,x+66,129,k?"LOW PASS":"HIGH PASS",1,BLACK);
        for (int i=k*2; i<k*2+2; ++i) {
            int cx=x+27+(i%2)*56;
            key(t,cx-16,149,i,r[i].active,c,BLACK);
            center(t,cx+10,149,i%2?"PEAK":"CUT Hz",1,BONE);
            dial(t,cx,188,r[i],c);
            figures(t,cx,218,r[i].number,r[i].active?c:BONE);
        }
    }
}

static void vernier(Tile t, PanelModel model, const Readout *r)
{
    rect(t,0,0,240,240,PAPER);
    header(t,model,BLACK,PAPER,HONEY);
    for (int k=0; k<2; ++k) {
        int y=38+101*k, i=2*k;
        Ink c=k?OXIDE:PETROL;
        rect(t,8,y,224,17,c);
        slope(t,16,y+3,k,BONE);
        label(t,41,y+5,k?"LOW PASS":"HIGH PASS",1,BONE);
        label(t,146,y+5,"PEAK",1,BONE);
        key(t,118,y+5,i,r[i].active,BONE,c);
        key(t,214,y+5,i+1,r[i+1].active,BONE,c);
        rect(t,134,y,2,17,PAPER);
        rect(t,134,y+17,2,71,c);
        center(t,70,y+24,r[i].number,3,BLACK);
        center(t,184,y+24,r[i+1].number,3,BLACK);
        for (int j=0; j<2; ++j) {
            int left=j?149:16, len=j?76:106;
            for (int q=0; q<=20; ++q)
                rect(t,left+(q*len+10)/20,y+52,1,q%2?4:8,BLACK);
            rect(t,left-4,y+61,len+9,7,STEEL);
            rect(t,left-4,y+61,len+9,5,BLACK);
            int x=left+mark(r[i+j],len);
            rect(t,x-5,y+57,12,16,RGB(0xb4aa94));
            rect(t,x-6,y+56,12,16,BLACK);
            rect(t,x-5,y+57,10,13,c);
            rect(t,x-5,y+58,10,1,SILVER);
            rect(t,x-1,y+54,2,15,BONE);
            rect(t,x-1,y+50,2,5,c);
        }
        label(t,10,y+79,"50",1,BLACK);
        center(t,69,y+79,"CUTOFF Hz",1,c);
        label(t,110,y+79,"15K",1,BLACK);
        label(t,146,y+79,"0",1,BLACK);
        label(t,219,y+79,"10",1,BLACK);
    }
}

/* A hollow ring and a small cross remain distinct at identical settings. */
static void cursor(Tile t, int x, int y, bool low)
{
    if (low) {
        for (int j=-6; j<=6; ++j) for (int i=-6; i<=6; ++i) {
            int d=i*i+j*j;
            if (d>=21 && d<=40) dot(t,x+i,y+j,HONEY);
        }
    } else {
        rect(t,x-3,y-1,7,3,MINT);
        rect(t,x-1,y-3,3,7,MINT);
    }
}

static void locus(Tile t, PanelModel model, const Readout *r)
{
    rect(t,0,0,240,240,BLUE);
    header(t,model,BLUE,BONE,MINT);
    rect(t,8,31,224,1,SILVER);
    label(t,9,39,"PEAK",1,BONE);
    label(t,179,39,"CUTOFF Hz",1,BONE);
    for (int j=0; j<=10; ++j) {
        int y=56+j*7;
        rect(t,30,y,196,1,j%5?GRID:SILVER);
        for (int x=30; x<=225; x+=13) rect(t,x,y,1,j==10?1:7,GRID);
    }
    label(t,9,53,"10",1,BONE);
    label(t,15,88,"5",1,BONE);
    label(t,15,123,"0",1,BONE);
    label(t,24,137,"50",1,BONE);
    center(t,128,137,"500",1,BONE);
    label(t,214,137,"15K",1,BONE);
    for (int k=0; k<2; ++k) {
        int i=k*2, x=30+mark(r[i],195), y=126-mark(r[i+1],70);
        int row=151+42*k;
        Ink c=k?HONEY:MINT;
        for (int a=30; a<x; a+=4) dot(t,a,y,c);
        for (int a=126; a>y; a-=4) dot(t,x,a,c);
        cursor(t,x,y,k);
        cursor(t,22,row+15,k);
        center(t,22,row+27,k?"LP":"HP",1,c);
        rect(t,8,row,224,1,c);
        for (int q=0; q<2; ++q) {
            int a=60+106*q;
            key(t,a,row+8,i+q,r[i+q].active,c,BLUE);
            label(t,a+17,row+8,q?"PEAK":"CUT Hz",1,c);
            figures(t,a+17,row+22,r[i+q].number,BONE);
        }
    }
}

static bool filter_screen(uint16_t *pixels, int x, int y, int w, int h,
                          PanelView view, const PanelFilter *s,bool parallel)
{
    if (!pixels || !valid(s) || (unsigned)view>PANEL_LOCUS ||
        x<0 || y<0 || w<=0 || h<=0 || x>PANEL_SIZE-w || y>PANEL_SIZE-h) return false;
    Tile t={pixels,x,y,w,h};
    Readout r[] = {
        readout(s->hp_hz,s->model,HP_FREQ,s->focus==1), readout(s->hp_peak,s->model,HP_PEAK,s->focus==2),
        readout(s->lp_hz,s->model,LP_FREQ,s->focus==3), readout(s->lp_peak,s->model,LP_PEAK,s->focus==4)
    };
    switch (view) {
    case PANEL_BENCH: bench(t,s->model,r,parallel); break;
    case PANEL_VERNIER: vernier(t,s->model,r); break;
    case PANEL_LOCUS: locus(t,s->model,r); break;
    }
    return true;
}

bool panel_draw(uint16_t *pixels,int x,int y,int w,int h,PanelView view,const PanelFilter *s)
{
    return filter_screen(pixels,x,y,w,h,view,s,false);
}

/* Fixed-pitch program strip. Complete the legend face here only: bank names
   can contain any printable ASCII, including distinct lower-case letters. */
static void library_glyph(Tile t,int x,int y,unsigned ch,int size,Ink ink)
{
    static const uint8_t extra[][7]={
        ['!']={4,4,4,4,4,0,4},        ['"']={10,10,10},
        ['#']={10,10,31,10,31,10,10}, ['$']={4,15,20,14,5,30,4},
        ['&']={12,18,20,8,21,18,13},  ['\'']={4,4,8},
        ['(']={2,4,8,8,8,4,2},        [')']={8,4,2,2,2,4,8},
        ['*']={0,21,14,31,14,21},     [',']={0,0,0,0,6,4,8},
        [':']={0,4,4,0,4,4},          [';']={0,4,4,0,6,4,8},
        ['<']={0,2,4,8,4,2},          ['=']={0,0,31,0,31},
        ['@']={14,17,23,21,23,16,15}, ['[']={14,8,8,8,8,8,14},
        ['\\']={16,16,8,4,2,1,1},    [']']={14,2,2,2,2,2,14},
        ['^']={4,10,17},              ['_']={0,0,0,0,0,0,31},
        ['`']={8,4},                  ['a']={0,0,14,1,15,17,15},
        ['b']={16,16,30,17,17,17,30}, ['c']={0,0,15,16,16,16,15},
        ['d']={1,1,15,17,17,17,15},   ['e']={0,0,14,17,31,16,14},
        ['f']={6,8,8,30,8,8,8},       ['g']={0,0,15,17,15,1,14},
        ['h']={16,16,30,17,17,17,17}, ['i']={4,0,12,4,4,4,14},
        ['j']={2,0,6,2,2,18,12},      ['k']={16,16,18,20,24,20,18},
        ['l']={12,4,4,4,4,4,14},      ['m']={0,0,26,21,21,21,21},
        ['n']={0,0,30,17,17,17,17},   ['o']={0,0,14,17,17,17,14},
        ['p']={0,0,30,17,30,16,16},   ['q']={0,0,15,17,15,1,1},
        ['r']={0,0,22,25,16,16,16},   ['s']={0,0,15,16,14,1,30},
        ['t']={8,8,30,8,8,8,6},       ['u']={0,0,17,17,17,17,15},
        ['v']={0,0,17,17,17,10,4},    ['w']={0,0,17,17,21,21,10},
        ['x']={0,0,17,10,4,10,17},    ['y']={0,0,17,17,15,1,14},
        ['{']={3,4,4,8,4,4,3},        ['|']={4,4,4,4,4,4,4},
        ['}']={24,4,4,2,4,4,24},      ['~']={0,0,8,21,2}
    };
    if (ch<'!' || ch>'~') return;
    for (int j=0;j<7;++j) {
        int row=extra[ch][j];
        if (ch<sizeof face/sizeof *face) row|=face[ch][j];
        for (int i=0;i<5;++i) if (row & (16>>i))
            rect(t,x+i*size,y+j*size,size,size,ink);
    }
}

static const char *program_name(const Library *l,unsigned index)
{
    return index<FACTORY_COUNT ? factory_name(index) : bank_name(&l->bank,index-FACTORY_COUNT);
}

/* Detent scale doubles as a free-space map. The pointer and enlarged row
   identify the selection even without color. */
static void program_list(Tile t,const Library *l,Ink accent)
{
    label(t,8,33,"F",1,l->saving?SILVER:MINT);
    label(t,171,33,"U",1,HONEY);
    for (unsigned i=0;i<LIBRARY_COUNT;++i) {
        bool rom=i<FACTORY_COUNT;
        int x=rom?18+2*(int)i:181+3*(int)(i-FACTORY_COUNT);
        Ink c=rom?(l->saving?STEEL:MINT):HONEY;
        if (program_name(l,i)) rect(t,x,33,rom?1:2,7,c);
        else rect(t,x,38,2,2,SILVER);
        if (i==l->index) {
            rect(t,x,31,2,9,BONE);
            for (int j=0;j<4;++j) rect(t,x-j,42+j,2+2*j,1,accent);
        }
    }
    rect(t,6,49,228,96,STEEL);
    rect(t,6,48,228,96,BLACK);
    rect(t,8,50,224,92,RGB(0x111c1f));
    int start=l->saving?FACTORY_COUNT:0, count=LIBRARY_COUNT-start;
    for (int r=-2;r<=2;++r) {
        int i=start+((int)l->index-start+r+count)%count;
        bool rom=i<FACTORY_COUNT;
        int n=(rom?i:i-FACTORY_COUNT)+1;
        char id[]={rom?'F':'U',(char)('0'+n/10),(char)('0'+n%10),0};
        const char *name=program_name(l,i);
        int y=89+15*r+(r<0?-5:r>0?12:0);
        int scale=r?1:2;
        if (!r) {
            rect(t,8,y-6,224,26,accent);
            rect(t,9,y-5,39,24,BLACK);
            rect(t,10,y-5,37,1,STEEL);
        }
        label(t,r?20:12,y,id,scale,r?(rom?MINT:HONEY):accent);
        if (name) {
            for (int j=0;j<BANK_NAME_MAX && name[j];++j)
                library_glyph(t,51+j*6*scale,y,(unsigned char)name[j],scale,r?BONE:BLACK);
            if (r && (unsigned)i==l->origin) {
                rect(t,183,y-2,44,11,STEEL);
                center(t,205,y,"SOURCE",1,BONE);
            }
        } else {
            label(t,51,y+(r?0:4),"- EMPTY -",1,r?SILVER:BLACK);
            for (int x=111;x<225;x+=6) rect(t,x,y+(r?3:7),2,1,r?STEEL:BLACK);
        }
    }
}

static void program_editor(Tile t,const Library *l)
{
    label(t,9,161,"NAME",1,HONEY);
    rect(t,39,150,195,31,STEEL);
    rect(t,39,149,195,31,BLACK);
    for (unsigned i=0;i<BANK_NAME_MAX;++i) {
        int x=46+12*(int)i;
        bool selected=i==l->cursor;
        if (selected) rect(t,x-1,154,12,19,HONEY);
        library_glyph(t,x,157,(unsigned char)l->name[i],2,selected?BLACK:MINT);
        rect(t,x,175,10,1,selected?HONEY:STEEL);
    }
}

/* Read only the highlighted program, never the playing voice. */
static void route_row(Tile t,int y,const char *src,const char *dst,const char *position)
{
    /* Equal outside margins, with a stable centre for the cable. */
    int cx=position?144:120;
    if (position) {
        hint(t,59,y,"SELECT","ROUTE",SILVER);
        center(t,204,y+3,position,1,BONE);
    }
    label(t,cx-7-width(src,1),y+3,src,1,MINT);
    center(t,cx,y+3,">",1,SILVER);
    label(t,cx+8,y+3,dst,1,HONEY);
}

static bool program_preview(Tile t,const Library *l)
{
    static Sound preview;
    if (!library_preview(l,&preview)) {
        center(t,120,158,program_name(l,l->index)?"READ FAILED":"EMPTY SLOT",2,BONE);
        return false;
    }
    int count=library_routes(&preview.cables),in=library_input(l,&preview.cables);
    int src=preview.cables.from[in];
    unsigned rack=library_rack(l,l->index);
    int n=l->route+1;
    char position[]={(char)('0'+n/10),(char)('0'+n%10),'/',(char)('0'+count/10),(char)('0'+count%10),0};
    {
        Cursor c={.focus=in?in:KEY_CV,.trace=in && l->isolate,.rack=rack};
        bay_draw(t.p,0,0,240,240,&c,&preview.cables,false);
        /* Surround the read-only diagram without obscuring jack legends. */
        Ink rim=RGB(0x648990),mist=RGB(0xade0df);
        rect(t,0,0,240,17,BLACK);
        rect(t,1,16,238,1,rim); rect(t,1,203,238,1,rim);
        for (int side=0;side<2;++side) {
            int x=side?238:1;
            rect(t,x,16,1,188,rim);
            for (int end=0;end<2;++end) {
                rect(t,side?227:1,end?203:16,12,1,mist);
                rect(t,x,end?192:16,1,12,mist);
            }
        }
        center(t,40,5,"MAP PREVIEW",1,mist);
        const char *name=program_name(l,l->index);
        int length=0;
        while (name && length<BANK_NAME_MAX && name[length]) ++length;
        for (int i=0;name && i<BANK_NAME_MAX && name[i];++i)
            library_glyph(t,124-length*3+6*i,5,(unsigned char)name[i],1,BONE);
        hint(t,204,2,"SEQ","LIST",mist);
        bay_strip(t);
        if (count>1) bay_hint(t,BAY_LEFT,"LFO",l->isolate?"SHOW ALL":"ISOLATE",SILVER);
        else bay_hint(t,BAY_LEFT,"PRESET","NEXT",SILVER);
        bay_hint(t,BAY_MID,"SEL","LOAD",MINT);
        bay_hint(t,BAY_RIGHT,"HOME","BACK",SILVER);
        if (in) {
            route_row(t,206,rack_tag(rack,src),rack_tag(rack,in),count>1?position:NULL);
        } else bay_info(t,BAY_MID,"NO CABLES   NORMAL ROUTING",NULL,NULL,BAY_WHITE);
        return true;
    }
}

/* A dedicated symbol column keeps every number and name on its own axis. */
static void inventory_icon(Tile t,int cx,int cy,unsigned group,Ink ink)
{
    static const uint16_t marks[GROUP_COUNT][9]={
        {0x1ff,0x101,0x155,0x101,0x1ff,0x101,0x155,0x101,0x1ff},
        {0x070,0x088,0x104,0x104,0x104,0x088,0x070,0x000,0x1ff},
        {0x003,0x007,0x00d,0x019,0x031,0x061,0x0c1,0x181,0x101},
        {0x1ff,0x155,0x155,0x155,0x155,0x155,0x129,0x129,0x1ff},
        {0x000,0x038,0x044,0x183,0x101,0x1ff,0x000,0x0fe,0x000},
        {0x002,0x004,0x008,0x1ff,0x101,0x155,0x129,0x101,0x1ff},
        {0x010,0x092,0x054,0x038,0x1ff,0x038,0x054,0x092,0x010},
        {0x100,0x1c0,0x1f0,0x1fc,0x1ff,0x1fc,0x1f0,0x1c0,0x100},
        {0x1fe,0x112,0x112,0x101,0x1ff,0x183,0x183,0x183,0x1ff}
    };
    for (int r=0;r<9;++r) for (int k=0;k<9;++k)
        if (marks[group][r]&(1u<<(8-k))) dot(t,cx-4+k,cy-4+r,ink);
}

static void inventory_draw(Tile t,const Library *l)
{
    static const Ink colors[GROUP_COUNT]={BONE,RGB(0xff9372),HONEY,RGB(0x87ceff),
        RGB(0xd0a6ff),RGB(0xffdc76),MINT,RGB(0xafe686),RGB(0xffa6c4)};
    bool synth=l->synths;
    int count=synth?RACK_COUNT:l->count, at=synth?l->choice:l->position;
    rect(t,0,0,240,240,BLACK);
    rect(t,5,4,230,18,COAL);
    rect(t,synth?85:5,4,70,18,MINT);
    center(t,40,10,"SOUNDS",1,synth?SILVER:BLACK);
    center(t,120,10,"SYNTHS",1,synth?BLACK:SILVER);
    if (l->dirty) label(t,157,10,"EDITS",1,HONEY);
    int n=count?at+1:0;
    char pos[]={'0'+n/10,'0'+n%10,'/','0'+count/10,'0'+count%10,0};
    center(t,215,10,pos,1,BONE);
    if (synth) {
        center(t,40,29,"PLAYING",1,SILVER); center(t,120,29,racks[l->rack].name,1,MINT);
        center(t,200,29,"KEEP PATCH",1,HONEY);
    } else {
        static const char *const orders[]={"MIXED","NUMBER","SYNTH","A-Z"};
        hint(t,40,26,"ALGO",group_names[l->group],colors[l->group]);
        hint(t,120,26,"K1",orders[l->order],SILVER);
        hint(t,200,26,"ARP","ALL",SILVER);
    }
    rect(t,6,43,228,103,COAL);
    if (!count) {
        center(t,120,75,"NO SAVED SOUNDS",2,BONE);
        center(t,120,104,"SAVE STORES YOUR CURRENT PATCH",1,SILVER);
    }
    int preceding=count>=5?2:count>=3?1:0;
    int first=at-preceding;
    int y=77-16*preceding;
    for (int row=0;row<5 && row<count;++row) {
        int rank=(first+row+count)%count;
        unsigned id=synth?(unsigned)rank:l->rows[rank];
        unsigned rack=synth?id:library_rack(l,id);
        if (rack>=RACK_COUNT) continue;
        unsigned group=synth?0:library_category(id);
        bool selected=rank==at;
        Ink category=colors[group],accent=rack_color(rack);
        if (selected) rect(t,6,y,228,35,synth?accent:category);
        Ink fg=selected?BLACK:BONE;
        if (selected && synth) {
            rack_emblem(t,rack,17,y+12,1,BLACK);
            label(t,46,y+4,racks[rack].name,2,BLACK);
            label(t,46,y+23,racks[rack].circuit,1,BLACK);
        } else if (synth) {
            rack_emblem(t,rack,17,y+3,1,rack_color(rack));
            label(t,46,y+4,racks[rack].name,1,fg);
            label(t,224-width(racks[rack].circuit,1),y+4,racks[rack].circuit,1,accent);
        } else {
            int num=(id<FACTORY_COUNT?id:id-FACTORY_COUNT)+1;
            char code[]={'0'+num/10,'0'+num%10,0};
            int right=224-width(racks[rack].name,1);
            if (selected) {
                center(t,25,y+4,code,2,BLACK);
                label(t,46,y+23,id<FACTORY_COUNT?"FACTORY":"USER",1,BLACK);
                if (id<FACTORY_COUNT) label(t,146-width(group_names[group],1),y+23,group_names[group],1,BLACK);
                inventory_icon(t,158,y+26,group,BLACK);
                rect(t,174,y+20,55,13,BLACK);
                label(t,right,y+23,racks[rack].name,1,accent);
            } else {
                center(t,25,y+4,code,1,category);
                inventory_icon(t,158,y+7,group,category);
                label(t,right,y+4,racks[rack].name,1,accent);
            }
            const char *name=program_name(l,id);
            int scale=selected?2:1;
            for (int j=0;name && j<BANK_NAME_MAX && name[j];++j)
                library_glyph(t,46+j*6*scale,y+4,(unsigned char)name[j],scale,fg);
        }
        y+=selected?36:16;
    }
    if (count==1) {
        unsigned rack=library_rack(l,l->index);
        if (rack<RACK_COUNT) {
            center(t,120,57,racks[rack].circuit,1,BONE);
            center(t,120,126,rack_family[rack],1,SILVER);
        }
    }
    bay_strip(t);
    if (synth) {
        const RackSpec *r=&racks[at];
        center(t,120,156,rack_family[at],1,rack_color(at));
        center(t,120,173,r->tip,1,BONE);
        hint(t,60,203,"PRESET","SCROLL",SILVER);
        hint(t,180,203,"SELECT","SCROLL",SILVER);
        menu_bar(t,"EDIT","SOUNDS","SEL","SWITCH","BACK");
        return;
    }
    if (count) {
        const char *help=factory_help(l->index);
        center(t,120,156,help?help:"USER PATCH",1,BONE);
        static Sound preview;
        if (library_preview(l,&preview)) {
            int in=library_input(l,&preview.cables);
            if (in) {
                unsigned rack=library_rack(l,l->index);
                int routes=library_routes(&preview.cables);
                int r=l->route+1;
                char pos[]={'0'+(r>=10),'0'+r-10*(r>=10),'/',
                            '0'+(routes>=10),'0'+routes-10*(routes>=10),0};
                route_row(t,173,rack_tag(rack,preview.cables.from[in]),rack_tag(rack,in),routes>1?pos:NULL);
            } else center(t,120,176,"NORMAL ROUTING",1,SILVER);
        }
    }
    if (l->status==LIB_READ_FAILED) {
        center(t,120,209,"READ FAILED   SOUND KEPT",1,HONEY);
        menu_bar(t,"PRESET","NEXT","ARP","ALL","EXIT");
    } else if (l->status==LIB_DISCARD) {
        rect(t,5,150,230,53,BLACK);center(t,120,159,"DISCARD EDITS?",2,HONEY);
        center(t,120,186,"LOAD THE HIGHLIGHTED PRESET",1,BONE);
        menu_bar(t,NULL,NULL,"SEL","DISCARD","CANCEL");
    } else {
        if (count) {
            hint(t,60,203,"PRESET","SCROLL",SILVER);
            hint(t,180,203,"SEQ","MAP",HONEY);
        }
        menu_bar(t,"EDIT","SYNTHS",count?"SEL":"ARP",count?"LOAD":"ALL","EXIT");
    }
}

void library_draw(uint16_t *pixels,const Library *l)
{
    if (!pixels || !l || !l->open || l->index>=LIBRARY_COUNT || l->rack>=RACK_COUNT ||
        l->group>=GROUP_COUNT || l->order>=ORDER_COUNT || l->choice>=RACK_COUNT ||
        l->count>LIBRARY_COUNT || (l->count && l->position>=l->count) ||
        (l->saving && l->index<FACTORY_COUNT)) return;
    Tile t={pixels,0,0,240,240};
    if (!l->saving) {
        if (!l->wiring || l->status!=LIB_READY || !l->count || !program_preview(t,l))
            inventory_draw(t,l);
        return;
    }
    Ink accent=HONEY;
    rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,26,BLACK);
    label(t,8,10,racks[l->rack].name,1,rack_color(l->rack));
    label(t,64,6,"LIBRARY",2,BONE);
    rect(t,155,6,32,14,accent);
    center(t,171,10,"SAVE",1,BLACK);
    disc(t,197,13,5,STEEL); disc(t,197,13,4,l->dirty?HONEY:BLACK);
    if (l->dirty) rect(t,195,11,3,2,BONE);
    label(t,205,10,l->dirty?"EDITS":"CLEAN",1,l->dirty?HONEY:SILVER);
    program_list(t,l,accent);

    program_editor(t,l);
    const char *warning=NULL;
    switch (l->status) {
    case LIB_DISCARD: warning="DISCARD EDITS?"; break;
    case LIB_OVERWRITE: warning="OVERWRITE SLOT?"; break;
    case LIB_SAVE_FAILED: warning="SAVE FAILED"; break;
    case LIB_READ_FAILED: warning="READ FAILED"; break;
    case LIB_NEEDS_NAME: warning="ENTER A NAME"; break;
    case LIB_READY: break;
    }
    if (warning) {
        rect(t,7,184,226,23,HONEY);
        for (int j=0;j<23;++j) {
            rect(t,8+(22-j)%8,184+j,4,1,BLACK);
            rect(t,221+(22-j)%8,184+j,4,1,BLACK);
        }
        center(t,120,189,warning,2,BLACK);
    } else {
        hint(t,60,190,"K1","CURSOR",HONEY);
        hint(t,180,190,"K2","CHARACTER",HONEY);
    }
    menu_bar(t,"PRESET","SLOT","SEL",l->status==LIB_OVERWRITE?"CONFIRM":"SAVE","CANCEL");
}
