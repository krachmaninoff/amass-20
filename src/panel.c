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
        int y=bay_axis(r,row), x=bay_axis(c,column);
        if (!field[y][x]) x=column>0?0:4;
        return field[y][x];
    }
    return KEY_CV;
}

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

static void bay_hint(Tile t,int cx,const char *control,const char *action,Ink ink)
{
    int w=width(control,1)+6;
    int total=w+width(action,1)+7;
    int x=cx-total/2;
    /* One shared edge: filled key and outlined action have identical bounds. */
    rect(t,x,224,total,13,ink);
    rect(t,x+w,225,total-w-1,11,BLACK);
    label(t,x+3,227,control,1,BLACK);
    label(t,x+w+3,227,action,1,BONE);
}

static void caption(Tile t,const Cursor *c,const Patch *p)
{
    static const char *const kind[]={"AUDIO","CV","+CV","-CV","HZ/V","OCT/V","2 OCT/V","GATE"};
    int j=c->focus, src=inlet(j)?p->from[j]:0;
    bay_strip(t);
    unsigned rack=c->rack;
    bay_info(t,BAY_LEFT,inlet(j)?"IN":"OUT",rack_tag(rack,j),NULL,HONEY);
    bay_info(t,BAY_MID,rack && (j==MOD_IN || j==MOD_OUT)?"AUDIO":kind[jack[j].kind],NULL,NULL,BAY_WHITE);
    if (c->confirm) bay_info(t,BAY_RIGHT,c->confirm<0?"CLEAR ALL?":"REPLACE?",NULL,NULL,HONEY);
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
        bay_hint(t,60,"SEL",c->confirm?"CONFIRM":"CONNECT",c->confirm?HONEY:MINT);
        bay_hint(t,180,"HOME","CANCEL",SILVER);
    } else if (c->view==PATCH_ROUTES) {
        bay_hint(t,src?BAY_LEFT:60,"K2","NEXT",MINT);
        if (src) bay_hint(t,BAY_MID,"EDIT","PULL",SILVER);
        bay_hint(t,src?BAY_RIGHT:180,"FX","REDO",SILVER);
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
    Ink finish=rack_color(rack);
    int source=!c->start && inlet(focus)?p->from[focus]:0;
    rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,16,BLACK);
    if (rack) {
        rect(t,3,2,62,12,finish);
        center(t,34,5,racks[rack].name,1,BLACK);
        rack_emblem(t,rack,70,3,1,finish);
        label(t,94,5,c->trace?"TRACE":"PATCH",1,BONE);
    } else {
        label(t,6,5,"AMASS-20",1,BONE); label(t,68,5,c->trace?"CABLE TRACE":"PATCH FIELD",1,HONEY);
    }
    label(t,156,5,"IN",1,BONE); rect(t,176,3,26,11,BONE); label(t,181,5,"OUT",1,BLACK);
    disc(t,224,8,5,STEEL); disc(t,224,8,4,gate?HONEY:BLACK);
    if (gate) rect(t,222,6,3,2,BONE);
    for (int r=0;r<6;++r) {
        int sy=36+31*r;
        rect(t,3,sy-19,234,1,r==5?finish:STEEL);
        if (rack && r==4) {
            rect(t,120,sy-19,117,31,BLACK);
            rect(t,120,sy-19,117,1,finish);
            rect(t,235,sy-18,2,30,finish);
        }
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
        rect(t,q.x-10,q.y-10,21,9,COAL);
        center(t,q.x,q.y-9,r==1?"VCF":"MG",1,SILVER);
    }
    for (int i=1;i<JACK_COUNT;++i) {
        Point q=pos[i];
        bool target=c->start && inlet(i)!=inlet(c->start);
        bool special=rack && (i==MOD_IN || i==MOD_GAIN || i==MOD_OUT);
        Ink accent=focus==i || c->start==i?HONEY:i==source || target || (c->trace && plugged[i])?MINT:c->start?STEEL:special?finish:BONE;
        const char *tag=rack_tag(rack,i);
        int half=width(tag,1)/2+2;
        rect(t,q.x-half,q.y-18,2*half+1,9,inlet(i)?(special?BLACK:COAL):accent);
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

void module_draw(uint16_t *pixels,const char *title,const PanelKnob controls[4],
                 int focus,const float scope[216],bool gate)
{
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,27,BLACK);
    label(t,9,10,"AMASS-20",1,HONEY);
    label(t,72,10,title,1,BONE);
    disc(t,222,13,6,STEEL); disc(t,222,13,4,gate?HONEY:BLACK);
    rect(t,8,35,224,69,STEEL); rect(t,9,36,222,67,RGB(0x0b201f));
    int last=69;
    for (int i=0;i<216;++i) {
        int x=12+i;
        for (int y=39;y<100;++y) if (!(i%24) || !((y-39)%15)) dot(t,x,y,RGB(0x234141));
        int y=69-(int)roundf(45*scope[i]);
        if (i==0) last=y;
        rect(t,x,y<last?y:last,1,1+(y<last?last-y:y-last),MINT);
        last=y;
    }
    center(t,120,110,"EDIT OSC   ENV EG   LFO MG   SEL PATCH",1,SILVER);
    for (int k=0;k<4;++k) {
        int cx=30+60*k;
        Ink accent=k<2?MINT:HONEY;
        bool selected=k+1==focus;
        rect(t,cx-28,127,56,14,accent);
        center(t,cx,131,controls[k].name,1,BLACK);
        key(t,cx,149,k,selected,accent,BLACK);
        dial(t,cx,188,(Readout){.pos=controls[k].position,.active=selected},accent);
        center(t,cx,221,controls[k].value,1,selected?accent:BONE);
    }
}

void rack_module_header(uint16_t *pixels,unsigned id)
{
    if (!id || id>=RACK_COUNT) return;
    Tile t={pixels,0,0,240,240};
    rect(t,4,5,62,17,rack_color(id));
    center(t,35,10,racks[id].name,1,BLACK);
}

static bool filter_screen(uint16_t *pixels,int x,int y,int w,int h,
                          PanelView view,const PanelFilter *s,bool parallel);

void rack_filter_draw(uint16_t *pixels,unsigned id,const PanelFilter *filters)
{
    if (id>=RACK_COUNT || !filter_screen(pixels,0,0,240,240,PANEL_BENCH,filters,rack_path(id)==PARALLEL_BANDS) || !id) return;
    Tile t={pixels,0,0,240,240};
    Ink ink=rack_color(id);
    rect(t,0,0,240,31,BLACK);
    label(t,8,9,racks[id].name,2,ink);
    rack_emblem(t,id,102,6,2,ink);
    const char *path=rack_path(id)==PARALLEL_BANDS?"HP+LP":rack_path(id)==LP_TO_HP?"LP>HP":"HP>LP";
    label(t,147,12,path,1,BONE);
    rect(t,191,8,41,15,ink);
    center(t,211,12,filters->model?"LATE":"EARLY",1,BLACK);
}

void rack_picker_draw(uint16_t *pixels,unsigned choice,unsigned active)
{
    if (!pixels || choice>=RACK_COUNT || active>=RACK_COUNT) return;
    Tile t={pixels,0,0,240,240};
    const RackSpec *r=&racks[choice];
    Ink ink=rack_color(choice);
    rect(t,0,0,240,240,COAL); rect(t,0,0,240,26,BLACK);
    label(t,8,9,"PATCHBAY SYNTH",1,HONEY);
    label(t,125,9,"ON",1,SILVER); label(t,148,9,racks[active].name,1,MINT);
    for (unsigned i=0;i<RACK_COUNT;++i)
        rect(t,9+14*i,30,11,4,i==choice?ink:i==active?MINT:STEEL);
    rack_plate(t,choice,7,43,226,79);
    label(t,18,57,r->name,2,ink);
    rack_emblem(t,choice,158,57,4,ink);
    label(t,18,83,r->circuit,1,BONE);
    label(t,18,103,"SELECT BROWSE",1,SILVER);
    label(t,138,103,choice==active?"CURRENT":"SAVE WITH PATCH",1,ink);
    const char *names[]={r->signal,r->control,r->output};
    for (int i=0;i<3;++i) {
        int x=44+76*i;
        if (i==2) rect(t,x-27,128,54,13,ink);
        center(t,x,131,names[i],1,i==2?BLACK:ink);
        socket_draw(t,(Point){x,153},false,false,false);
        center(t,x,168,i==2?"OUTPUT":rack_normal(choice,i?MOD_GAIN:MOD_IN),1,SILVER);
    }
    rect(t,0,184,240,56,BLACK);
    center(t,120,190,r->tip,1,ink);
    center(t,120,205,"PRESET AND CABLES STAY IN PLACE",1,BONE);
    bay_hint(t,60,"SEL","APPLY",MINT); bay_hint(t,180,"HOME","CANCEL",SILVER);
}

void setup_draw(uint16_t *pixels,bool host,bool linked,bool esp,bool blocked,
                uint32_t peak_ticks,uint32_t overruns)
{
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,26,BLACK);
    label(t,8,9,"AMASS-20",1,HONEY); label(t,104,9,"PORTS AND AUDIO",1,BONE);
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
    rect(t,119,150,112,15,MINT);
    center(t,175,154,"TURN SELECT  RACK",1,BLACK);
    label(t,10,177,host?"SEL  RETURN TO DEVICE":"SEL  HOST WITH EXTERNAL POWER",1,HONEY);
    label(t,10,192,host?"ENV SETTINGS   LFO ESP":"EDIT USB IN   ENV SETTINGS   LFO ESP",1,BONE);
    rect(t,0,211,240,29,BLACK);
    center(t,120,222,"FX ANALOG   GLO MIDI   HOME FILTER",1,BONE);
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
    label(t,9,y,name,1,SILVER);
    rect(t,72,y,158,8,BLACK);
    for (int i=0;i<32 && i<level*32;++i) rect(t,72+5*i,y,3,8,i>28?HONEY:MINT);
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
        center(t,120,180,"SELECT COLUMN   K1 ROW   K2 NEXT",1,SILVER);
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
    rect(t,72+(int)(s->threshold*157),79,2,12,HONEY);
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
    label(t,9,181,"K1 GAIN   K2 LOW   K3 HIGH   K4 THR",1,BONE);
    label(t,9,197,"SELECT TRACKING    GLO PORTS",1,SILVER);
    rect(t,0,213,240,27,BLACK);
    center(t,120,223,src?"PATCH OVERRIDES USB INPUT":s->usb?"USB INPUT   GLO EDIT TO DISABLE":"GLO THEN EDIT FOR USB INPUT",1,HONEY);
}

void prefs_draw(uint16_t *pixels,bool low,bool ignore,bool coast,bool recall,bool feedback,const char *notice)
{
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL); rect(t,0,0,240,26,BLACK);
    label(t,9,9,"PREFERENCES",1,HONEY); label(t,156,9,"GLO BACK",1,SILVER);
    const char *names[]={"K1  NOTE PRIORITY","K2  SUSTAIN CC64","K3  CLOCK LOSS","K4  BOOT SOUND","FX  USB CC OUT"};
    const char *values[]={low?"LOW":"HIGH",ignore?"IGNORE":"FOLLOW",coast?"MG COAST":"MG HOLD",recall?"RECALL":"INITIAL",feedback?"ON SESSION":"OFF"};
    for (int i=0;i<5;++i) {
        label(t,10,37+20*i,names[i],1,BONE);
        label(t,146,37+20*i,values[i],1,MINT);
    }
    rect(t,8,136,224,1,STEEL);
    label(t,10,147,"USB PATCH   EDIT SEND   SEL RECEIVE",1,SILVER);
    label(t,10,166,"SAVE SETTINGS WHEN QUIET",1,BONE);
    rect(t,0,208,240,32,BLACK);
    center(t,120,220,notice?notice:"HOME EXIT   PLAY PANIC",1,notice?HONEY:BONE);
}

void recipe_draw(uint16_t *pixels,int index,bool discard)
{
    if ((unsigned)index>=RECIPE_COUNT) return;
    const Recipe *r=&recipes[index];
    Tile t={pixels,0,0,240,240};
    rect(t,0,0,240,240,COAL); rect(t,0,0,240,26,BLACK);
    label(t,9,9,"PATCH RECIPES",1,HONEY); midi_num(t,105,9,index+1,MINT);
    label(t,125,9,"/ 10",1,SILVER); label(t,164,9,"K1 BROWSE",1,BONE);
    center(t,120,37,r->name,2,BONE); center(t,120,60,factory_name(r->program),1,MINT);
    const char *titles[]={"PATH","TRY","LISTEN"}, *lines[]={r->path,r->try_it,r->listen};
    for (int i=0;i<3;++i) {
        int y=81+40*i;
        label(t,10,y,titles[i],1,HONEY); rect(t,55,y+3,175,1,STEEL);
        label(t,10,y+15,lines[i],1,BONE);
    }
    rect(t,0,208,240,32,BLACK);
    center(t,120,220,discard?"SEL DISCARD EDITS   HOME CANCEL":"SEL LOAD AND FOCUS   HOME BACK",1,discard?HONEY:MINT);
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
    const char *names[]={"K1  OSC SHAPE / PWM","K2  FILTER DRIVE","K3  PITCH DRIFT"};
    for (int i=0;i<3;i++) {
        int y=39+i*42;
        label(t,12,y,names[i],1,BONE);
        midi_num(t,200,y,v[i],HONEY);
        rect(t,12,y+15,216,9,BLACK);
        for (int j=0;j<20;++j)
            rect(t,14+j*11,y+17,4,5,j*5<v[i]?(enabled?MINT:HONEY):STEEL);
    }
    label(t,12,168,"K4  KNOB MODE",1,BONE);
    label(t,129,168,travel?"POT TRAVEL":"STANDARD",1,HONEY);
    label(t,12,192,"SEL  A/B     FX  RETURN",1,MINT);
    rect(t,0,211,240,29,BLACK);
    center(t,120,222,"SESSION ONLY   HOME FILTER",1,BONE);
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
    label(t,10,35,"K1  RX CHANNEL",1,SILVER);
    if (m->channel) midi_num(t,135,35,m->channel,BONE); else label(t,135,35,"OMNI",1,BONE);
    label(t,10,50,"K2  CLOCK SOURCE",1,SILVER); label(t,135,50,source[m->source],1,BONE);
    label(t,10,65,m->source?"    INPUT BPM":"K3  TEMPO BPM",1,SILVER);
    if (m->source && !m->tempo) label(t,135,65,"---",1,BONE);
    else midi_num(t,135,65,m->source?m->tempo:m->bpm,BONE);
    label(t,10,80,"K4  MG SYNC",1,SILVER); label(t,135,80,division[m->division],1,MINT);
    rect(t,8,95,224,1,STEEL);
    label(t,10,104,"SELECT",1,HONEY); label(t,60,104,group,1,BONE);
    label(t,10,119,name,1,MINT); label(t,135,119,"CC",1,SILVER);
    if (m->learning || !m->cc) label(t,158,119,m->learning?"LISTEN":"---",1,HONEY);
    else midi_num(t,158,119,m->cc,MINT);
    label(t,10,134,"EDIT LEARN    LFO UNMAP",1,SILVER);
    rect(t,8,150,224,1,STEEL);
    label(t,10,159,"FX PROGRAM CHANGE",1,BONE); label(t,135,159,m->programs?"ON":"OFF",1,HONEY);
    label(t,10,174,"ENV USB CLOCK OUT",1,BONE); label(t,135,174,m->transmit?"ON":"OFF",1,HONEY);
    label(t,10,193,m->source?"TRANSPORT FROM INPUT":"SEL START / STOP   REC CONTINUE",1,MINT);
    rect(t,0,211,240,29,BLACK); center(t,120,222,"GLO PORTS   HOME EXIT   PLAY PANIC",1,BONE);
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

static void sketch(Tile t, const Readout *r,bool parallel)
{
    if (t.y>=119 || t.y+t.h<=32) return;
    rect(t,6,32,228,87,STEEL);
    rect(t,6,32,228,86,BLACK);
    rect(t,9,35,222,80,RGB(0x0b201f));
    label(t,15,40,"HP",1,MINT);
    rect(t,31,43,15,2,MINT);
    center(t,120,40,"SKETCH",1,SILVER);
    for (int j=0; j<4; ++j) rect(t,193+j*4,43,3,2,HONEY);
    label(t,214,40,"LP",1,HONEY);
    int hp=16+mark(r[0],207), lp=16+mark(r[2],207);
    for (int x=16; x<=223; ++x) {
        int a=trace(x-hp,r[1].pos), b=trace(lp-x,r[3].pos);
        for (int y=52; y<=99; ++y) {
            if ((x-16)%23==0 || (y-52)%12==0) dot(t,x,y,RGB(0x234141));
            if ((parallel?(y>a || y>b):(y>a && y>b)) && ((x+y)&3)==0) dot(t,x,y,RGB(0x426658));
            if ((x==hp || x==lp) && y%3==0) dot(t,x,y,SILVER);
        }
        if (a<99) rect(t,x,a,1,2,MINT);
        if (b<99 && (x%5<4 || x==lp)) rect(t,x,b,1,2,HONEY);
    }
    for (int j=0; j<4; ++j) {
        rect(t,hp-j,51-j,2*j+1,1,MINT);
        rect(t,lp-j,97+j,2*j+1,1,HONEY);
    }
    label(t,13,104,"50",1,SILVER);
    center(t,53,104,"100",1,SILVER);
    center(t,120,104,"500",1,SILVER);
    center(t,144,104,"1K",1,SILVER);
    center(t,168,104,"Hz",1,SILVER);
    label(t,210,104,"15K",1,SILVER);
}

static void bench(Tile t, PanelModel model, const Readout *r,bool parallel)
{
    rect(t,0,0,240,240,COAL);
    header(t,model,COAL,BONE,HONEY);
    sketch(t,r,parallel);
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
static bool program_preview(Tile t,const Library *l)
{
    static Sound preview;
    if (!library_preview(l,&preview)) {
        center(t,120,158,program_name(l,l->index)?"READ FAILED":"EMPTY SLOT",2,BONE);
        return false;
    }
    int count=0,in=library_input(l,&preview.cables);
    for (int i=1;i<KEY_CV;++i) count+=preview.cables.from[i]!=0;
    int src=preview.cables.from[in];
    unsigned rack=library_rack(l,l->index);
    int n=l->route+1;
    char position[]={(char)('0'+n/10),(char)('0'+n%10),'/',(char)('0'+count/10),(char)('0'+count%10),0};
    if (l->wiring && l->status==LIB_READY) {
        Cursor c={.focus=in?in:KEY_CV,.trace=in && l->isolate,.rack=rack};
        bay_draw(t.p,0,0,240,240,&c,&preview.cables,false);
        rect(t,0,0,240,16,BLACK);
        label(t,7,5,"PREVIEW",1,HONEY);
        const char *name=program_name(l,l->index);
        for (int i=0;name && i<BANK_NAME_MAX && name[i];++i)
            library_glyph(t,62+6*i,5,(unsigned char)name[i],1,BONE);
        label(t,177,5,"SEQ LIST",1,MINT);
        bay_strip(t);
        if (in) bay_hint(t,BAY_LEFT,"LFO",l->isolate?"SHOW ALL":"ISOLATE",SILVER);
        else bay_hint(t,BAY_LEFT,"PRESET","NEXT",SILVER);
        bay_hint(t,BAY_MID,"SEL","LOAD",MINT);
        bay_hint(t,BAY_RIGHT,"HOME","BACK",SILVER);
        if (in) {
            bay_info(t,BAY_LEFT,position,NULL,NULL,BAY_WHITE);
            bay_info(t,BAY_MID,rack_tag(rack,src),">",rack_tag(rack,in),HONEY);
            bay_info(t,BAY_RIGHT,"SELECT",NULL,NULL,BAY_WHITE);
        } else bay_info(t,BAY_MID,"NO CABLES   NORMAL ROUTING",NULL,NULL,BAY_WHITE);
        return true;
    } else {
        rect(t,7,149,226,32,BLACK);
        label(t,13,170,l->index<FACTORY_COUNT?factory_category(l->index):"USER",1,HONEY);
        label(t,62,170,"ALGO GROUP",1,SILVER);
        label(t,131,170,"SEQ MAP  ENV BOOK",1,MINT);
    }
    int y=155;
    if (!in) center(t,120,y,"NO CABLES   NORMAL ROUTING",1,SILVER);
    else {
        label(t,14,y,position,1,SILVER);
        disc(t,57,y+3,3,rubber(src).body);
        label(t,68,y,rack_tag(rack,src),1,BONE);
        rect(t,104,y+3,23,1,rubber(src).body);
        label(t,126,y,">",1,rubber(src).glint);
        label(t,138,y,rack_tag(rack,in),1,BONE);
        label(t,183,y,"SELECT",1,MINT);
    }
    return true;
}

void library_draw(uint16_t *pixels,const Library *l)
{
    if (!pixels || !l || !l->open || l->index>=LIBRARY_COUNT || l->rack>=RACK_COUNT ||
        (l->saving && l->index<FACTORY_COUNT)) return;
    Tile t={pixels,0,0,240,240};
    Ink accent=l->saving?HONEY:MINT;
    rect(t,0,0,240,240,COAL);
    rect(t,0,0,240,26,BLACK);
    unsigned rack=l->saving?l->rack:library_rack(l,l->index);
    if (rack<RACK_COUNT) label(t,8,10,racks[rack].name,1,rack_color(rack));
    else label(t,8,10,"EMPTY",1,SILVER);
    label(t,64,6,"LIBRARY",2,BONE);
    rect(t,155,6,32,14,accent);
    center(t,171,10,l->saving?"SAVE":"LOAD",1,BLACK);
    disc(t,197,13,5,STEEL); disc(t,197,13,4,l->dirty?HONEY:BLACK);
    if (l->dirty) rect(t,195,11,3,2,BONE);
    label(t,205,10,l->dirty?"EDITS":"CLEAN",1,l->dirty?HONEY:SILVER);
    program_list(t,l,accent);

    bool available=true;
    if (l->saving) program_editor(t,l);
    else {
        available=program_preview(t,l);
        if (available && l->wiring && l->status==LIB_READY) return;
    }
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
    } else if (l->saving) {
        key(t,48,192,0,true,HONEY,BLACK); label(t,61,192,"CURSOR",1,BONE);
        key(t,126,192,1,true,HONEY,BLACK); label(t,139,192,"CHARACTER",1,BONE);
    } else {
        const char *help=factory_help(l->index);
        center(t,120,192,help?help:available?"USER PROGRAM":"PRESET TO CHOOSE ANOTHER SLOT",1,BONE);
    }
    rect(t,0,211,240,29,BLACK);
    rect(t,7,218,42,14,SILVER); center(t,28,222,"PRESET",1,BLACK);
    label(t,53,222,"SLOT",1,BONE);
    if (available) {
        bool armed=l->status==LIB_DISCARD || l->status==LIB_OVERWRITE;
        rect(t,88,218,24,14,armed?HONEY:accent); center(t,100,222,"SEL",1,BLACK);
        label(t,116,222,armed?"CONFIRM":l->saving?"SAVE":"LOAD",1,BONE);
    }
    rect(t,164,218,30,14,SILVER); center(t,179,222,"HOME",1,BLACK);
    label(t,198,222,"CANCEL",1,BONE);
}
