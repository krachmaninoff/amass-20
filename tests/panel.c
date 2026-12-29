#include "panel.h"
#include "rack.h"

/* Zig cc defines NDEBUG at -O2. Always execute the host checks. */
#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { N = PANEL_SIZE, W = 43, H = 17 };
static uint16_t screen[N*N], changed[N*N], tile[W*H+2];
static const PanelFilter base = {220,.65f,3600,.4f,PANEL_LOADED,3};

static void controls(void)
{
    PanelFilter s=base;
    assert(!panel_turn(NULL,1,1,false));
    assert(!panel_turn(&s,0,1,false) && !panel_turn(&s,5,-1,false));
    assert(!panel_turn(&s,4,0,false) && s.focus==3);
    assert(panel_turn(&s,1,24,false) && s.hp_hz==440 && s.focus==1);
    assert(panel_turn(&s,2,-1,true) && fabsf(s.hp_peak-.64f)<1e-6f && s.focus==2);
    assert(panel_turn(&s,3,-24,false) && s.lp_hz==1800 && s.focus==3);
    assert(panel_turn(&s,4,2,false) && s.lp_peak==.5f && s.focus==4);
    assert(panel_turn(&s,1,1,true) && s.hp_hz==441);
    assert(panel_turn(&s,3,-1,true) && s.lp_hz==1799);
    for (int i=1; i<=4; ++i) assert(panel_turn(&s,i,INT_MAX,i<=2));
    assert(s.hp_hz==15000 && s.lp_hz==15000 && s.hp_peak==1 && s.lp_peak==1);
    for (int i=1; i<=4; ++i) assert(panel_turn(&s,i,INT_MIN,i>2));
    assert(s.hp_hz==50 && s.lp_hz==50 && s.hp_peak==0 && s.lp_peak==0);
    assert(s.model==PANEL_LOADED);
    s.lp_hz=NAN;
    assert(!panel_turn(&s,1,5,false));
    assert(!panel_draw(screen,0,0,N,N,PANEL_BENCH,&s));
    assert(!panel_draw(NULL,0,0,N,N,PANEL_BENCH,&base));
    assert(!panel_draw(screen,1,0,INT_MAX,1,PANEL_BENCH,&base));
    assert(!panel_draw(screen,0,-1,N,N,PANEL_BENCH,&base));
    assert(!panel_draw(screen,0,0,N,N,(PanelView)99,&base));
    assert(screen[0]==0);
}

static void verify_tiles(PanelView v, const PanelFilter *s)
{
    for (int y=0; y<N; y+=H) for (int x=0; x<N; x+=W) {
        int w=x+W>N ? N-x : W, h=y+H>N ? N-y : H;
        memset(tile,0xa5,sizeof tile);
        assert(panel_draw(tile+1,x,y,w,h,v,s));
        assert(tile[0]==0xa5a5 && tile[w*h+1]==0xa5a5);
        for (int j=0; j<h; ++j)
            assert(!memcmp(tile+1+j*w,screen+(y+j)*N+x,w*sizeof(*tile)));
    }
}

static void verify_edits(PanelView v)
{
    for (int i=1; i<=4; ++i) {
        PanelFilter s=base;
        s.focus=i;
        assert(panel_draw(screen,0,0,N,N,v,&s));
        assert(panel_turn(&s,i,5,false));
        assert(panel_draw(changed,0,0,N,N,v,&s));
        /* Focus held fixed: the actual value must change the picture. */
        assert(memcmp(screen,changed,sizeof screen));
        if (v==PANEL_BENCH) {
            /* The plot and the chosen readout both respond. No sibling
               dial or readout needs repainting when focus hasn't moved. */
            int left=6+(i-1)*56+(i>2?4:0);
            int digits=0;
            assert(memcmp(screen+52*N,changed+52*N,48*N*sizeof(*screen)));
            for (int y=145; y<N; ++y) for (int x=0; x<N; ++x) {
                if (screen[y*N+x]==changed[y*N+x]) continue;
                assert(x>=left && x<left+56);
                if (y>=218) ++digits;
            }
            assert(digits>0);
        }
    }
}

static void check_cable_layers(void)
{
    Patch p={0};
    Cursor c={.focus=TOTAL};
    /* AMP -> TOTAL crosses the centre of the SIG jack at (139,160). */
    assert(bay_hit(139,160)==MOD_IN);
    assert(bay_draw(screen,0,0,N,N,&c,&p,false));
    assert(patch_set(&p,TOTAL,AMP,false));
    assert(bay_draw(changed,0,0,N,N,&c,&p,false));
    assert(screen[160*N+139]!=changed[160*N+139]);
    /* Stress all label backings with a full patch and a pending lead.
       Pick a focus whose source highlight doesn't depend on the patch. */
    c=(Cursor){.focus=FREQ,.start=DETECT};
    Patch empty={0};
    assert(bay_draw(screen,0,0,N,N,&c,&empty,false));
    for (int i=1;i<KEY_CV;++i) assert(patch_set(&p,i,i%2?DETECT:KEY_CV,true));
    assert(bay_draw(changed,0,0,N,N,&c,&p,false));
    for (int y=36;y<=191;y+=31) for (int x=22;x<=217;x+=39) {
        int id=bay_hit(x,y);
        int label_y=y-(id?18:10);
        int half=id?(int)(6*strlen(jack[id].tag)-1)/2+2:10;
        for (int row=label_y;row<label_y+9;++row) {
            int offset=row*N+x-half;
            assert(!memcmp(screen+offset,changed+offset,(2*half+1)*sizeof *screen));
        }
    }
}

static double channel(unsigned u,unsigned max)
{
    double v=(double)u/max;
    return v<=.04045?v/12.92:pow((v+.055)/1.055,2.4);
}

static double light(unsigned p)
{
    return .05+.2126*channel(p>>11,31)+.7152*channel((p>>5)&63,63)+.0722*channel(p&31,31);
}

static void check_rack_navigation(void)
{
    for (unsigned rack=0;rack<RACK_COUNT;++rack) {
        int x[JACK_COUNT]={0},y[JACK_COUNT]={0},hits[JACK_COUNT]={0};
        for (int r=0;r<N;++r) for (int k=0;k<N;++k) {
            int j=bay_hit(k,r);
            if (!j) continue;
            assert(j>0 && j<JACK_COUNT && r>=18 && r<204);
            x[j]+=k; y[j]+=r; ++hits[j];
        }
        bool seen[JACK_COUNT]={false};
        seen[KEY_CV]=true;
        for (int j=1;j<JACK_COUNT;++j) {
            assert(hits[j]>700);
            x[j]/=hits[j]; y[j]/=hits[j];
            assert(bay_hit(x[j],y[j])==j);
        }
        for (int step=0;step<JACK_COUNT;++step) for (int j=1;j<JACK_COUNT;++j) if (seen[j]) {
            int h=bay_move(j,1,0),v=bay_move(j,0,1);
            assert(h!=j && v!=j && y[h]==y[j] && x[v]==x[j]);
            assert(bay_move(h,-1,0)==j && bay_move(v,0,-1)==j);
            seen[h]=seen[v]=true;
        }
        for (int j=1;j<JACK_COUNT;++j) assert(seen[j]);
        Cursor c={.rack=rack,.focus=MOD_GAIN,.start=PULSE};
        Patch p={0};
        for (int j=1;j<KEY_CV;++j) p.from[j]=KEY_CV+j;
        assert(bay_draw(screen,0,0,N,N,&c,&p,true));
        for (int r=0;r<N;r+=8) {
            assert(bay_draw(changed+r*N,0,r,N,8,&c,&p,true));
        }
        assert(!memcmp(screen,changed,sizeof screen));
        for (int mode=0;mode<3;++mode) {
            c.start=mode==1?PULSE:0; c.trace=mode==2;
            assert(bay_draw(screen,0,0,N,N,&c,&p,true));
            for (int j=1;j<JACK_COUNT;++j) {
                double lo=2,hi=0;
                for (int dy=-15;dy<-8;++dy) for (int dx=-5;dx<=5;++dx) {
                    double v=light(screen[(y[j]+dy)*N+x[j]+dx]);
                    if (v<lo) lo=v;
                    if (v>hi) hi=v;
                }
                assert(hi/lo>=4.5);
            }
        }
    }
    puts("16 panels: 544 sockets, reversible navigation, dense tile parity and legend contrast passed");
}

int main(int argc, char **argv)
{
    controls();
    check_cable_layers();
    check_rack_navigation();
    const PanelFilter cases[]={base, {15000,1,15000,1,PANEL_BUFFERED,4},
        {50,0,50,0,PANEL_LOADED,0}, {9876,.92f,105,.8f,PANEL_BUFFERED,1},
        {50,0,15000,0,PANEL_LOADED,2}};
    FILE *out=NULL;
    if (argc==2 && !strcmp(argv[1],"--screens")) {
        out=fopen("build/panel.rgb565","wb");
        if (!out) return 1;
    } else if (argc!=1) return 2;
    for (int v=PANEL_BENCH; v<=PANEL_LOCUS; ++v) {
        verify_edits((PanelView)v);
        for (size_t j=0; j<sizeof cases/sizeof cases[0]; ++j) {
            assert(panel_draw(screen,0,0,N,N,(PanelView)v,&cases[j]));
            verify_tiles((PanelView)v,&cases[j]);
            if (out && fwrite(screen,sizeof screen,1,out)!=1) return 1;
        }
    }
    if (out && fclose(out)) return 1;
    puts("panel: K1-K4, bounds, 3 views x 5 snapshots, tile parity OK");
    return 0;
}
