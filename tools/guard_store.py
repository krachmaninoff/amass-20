"""Pin the store ABI and patch only the private fm1-base build export."""
from guard_loader import pinned, once, ROOT, BLOBS

PANEL = '81894eaad30876d7baa5205a83607bc576744317'
STORE = 'e157809646447853677d2511e85704d62c31b565'


def transform_panel(text):
    text=once(text,'    return (int)ok;', '''    for (i=0;ok && i<NB;i++)
        for (unsigned j=0;j<i;j++) if (p->btn[i]==p->btn[j]) ok=0;
    for (i=0;ok && i<NE;i++)
        for (unsigned j=0;j<i;j++) if (p->enc[i]==p->enc[j]) ok=0;
    return (int)ok;''')
    text=once(text,'    if (plat_store_load(OBJ_PANEL, &p, sizeof p) == (int)sizeof p && panel_valid(&p))',
              '''    panel = PANEL_DEFAULT;
    if (plat_store_size(OBJ_PANEL)==(int)sizeof p &&
        plat_store_load(OBJ_PANEL, &p, sizeof p)==(int)sizeof p && panel_valid(&p))''')
    text=once(text,'    plat_store_save(OBJ_PANEL, &panel, sizeof panel);',
              '    /* AMASS: calibration changes apply to this session only. */')
    return once(text,'"TEACH EACH BUTTON AND KNOB"','"SESSION ONLY - NOT SAVED"')


def transform_store(text):
    line='    base = st_sector(obj, cur <= -2 ? (uint32_t)(-cur - 2) : cur == 0 ? 1u : 0u);'
    return once(text,line,line+'\n    if (!am_store_authorized(obj,base,seq)) return -10;\n')


def stage(tree):
    if tree.name!='amass20-loader-stage' or (tree/'.git').exists():
        raise ValueError('Expected private staging directory')
    for name,pin,transform in [('panel.c',PANEL,transform_panel),('storage.c',STORE,transform_store)]:
        path=tree/'device'/name
        data=transform(pinned(path,pin))
        path.write_text(data,encoding='utf-8',newline='\n')
    ota='bsp/chip/ota.c'
    path=tree/ota
    data=pinned(path,BLOBS[ota])
    guard=(ROOT/'platform/loader/staging.h').read_text(encoding='utf-8')
    entry='static int ota_session(void)\n{'
    data=once(data,entry,guard+'\n'+entry+'\n    if (!am_staging_owned()) { ota_show(9,-51); return -51; }')
    cleanup='    if (used)\n        ota_unstage();'
    data=once(data,cleanup,'    if (used && !am_staging_owned()) return -1;\n'+cleanup)
    path.write_text(data,encoding='utf-8',newline='\n')
