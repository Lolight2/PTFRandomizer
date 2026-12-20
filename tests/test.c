/* Build from the project root per README. No console files are written. */
#define _GNU_SOURCE
#include <sys/mman.h>
#define PTF_HOST_TEST
#include "../main.c"
#undef memset
#undef memcpy
#undef strlen
#undef strcmp
#undef strncmp
#undef strrchr
#undef strchr
#undef strncpy
#undef vsnprintf

static unsigned char ptf[9001] = {0,'P','T','F',0,1};
static char *vmem;
static const char *plugin=BASE "PTFRandomizer.prx";
#define INDEX BASE "P19.idx"
#define ROOT_E "ef0:/seplugins/PTFRandomizer/"
static File *get(const char *s)
{
    int i=find(s);
    assert(i>=0);
    return files+i;
}
static void same(const char *s,const void *data,int n)
{
    File *f=get(s);
    assert(f->size==n && !memcmp(f->data,data,n));
}
static void config(const char *s) { put(INI,s,strlen(s)); }
static void layout(int alt)
{
    memset(vmem,0,SEGMENT_SIZE);
    strcpy(vsh.modname,"vsh_module");
    vsh.nsegment=2;
    vsh.segmentaddr[0]=vsh.text_addr=0x08800000u;
    vsh.segmentsize[0]=SEGMENT_SIZE;
    const char *live=alt?ALTERNATE:INSTALLED;
    strcpy(vmem+0x4319c,"custom_theme_mode");
    strcpy(vmem+0x431b0,live);strcpy(vmem+0x43d60,live);
    strcpy(vmem+0x45064,FACTORY);strcpy(vmem+0x4508c,EXTRA);
    strcpy(vmem+MENU_PATH,live);strcpy(vmem+WALL_PATH,live);
    strcpy(vmem+0x45c1c,FACTORY);strcpy(vmem+0x45c88,EXTRA);
    strcpy(vmem+0x45c68,alt?"flash1:/vsn/theme/wallpaper.bmp":"flash1:/vsh/theme/wallpaper.bmp");
}
static void reset(void)
{
    for (int i=0;i<count;++i) free(files[i].data);
    memset(files,0,sizeof(files));
    count=0;api=0;fault=OK;reject_excl=0;model=0;cxmb=0;ready=1;
    key=PSP_INIT_KEYCONFIG_VSH;fault_thread=0;
    plugin=BASE "PTFRandomizer.prx";
    folder("flash1:/vsh/theme");folder("ms0:/PSP/THEME");
    put(LIVE,"OLD DATA",8);
}
static int launch_test(void)
{
    registered=0; chained=created=action=0; callback=NULL;
    listening=outcome=conflict=matched=segment_bytes=0;
    g_change_on_boot=g_change_on_game_return=g_scan_ms0=g_scan_ef0=g_avoid_repeat=g_shuffle=1;
    g_log_enabled=0; selected[0]=0;
    reverse_scan=!reverse_scan;
    layout(find(LIVE)<0 && find(SECONDARY)>=0);
    int rc=module_start(strlen(plugin)+1,(void*)plugin);
    assert(k1==1 && (!!callback)==!rc);
    return rc;
}
static void boot(void)
{
    if (!launch_test()) {
        assert(callback(&vsh)==0 && chained==1);
        assert(module_stop(0,NULL)==1);
        finish(0,NULL);
        assert(!created);
    } else assert(module_stop(0,NULL)==0);
    assert(k1==1);
    for(int i=0;i<count;i++) assert(!files[i].open);
}
static void set32(int offset,uint32_t value){memcpy(ptf+offset,&value,4);}
static void cycles(int n,int rounds)
{
    char last[256]="";
    for (int c=0;c<rounds;c++) {
        int seen[520]={0};
        for (int i=0;i<n;++i) {
            api= i%2 ? PSP_INIT_APITYPE_VSH_EXITGAME : 0;
            boot();
            History h;
            read_history(&h);
            assert(h.resume && (n==1 || strcmp(last,h.last)));
            int id=find(h.last);
            assert(id>=0 && !seen[id]++);
            same(LIVE,"OLD DATA",8);
            same(alias[slot],files[id].data,files[id].size);
            assert(cache.active==slot+1 && cache.pending==0);
            assert(!strcmp(vmem+MENU_PATH,alias[slot]) && !strcmp(vmem+WALL_PATH,alias[slot]));
            strcpy(last,h.last);
        }
    }
    printf("%d paths x %d complete cycles passed\n",n,rounds);
}
static void load_collection(const char *dir)
{
    DIR *d=opendir(dir);
    assert(d);
    int n=0;
    struct dirent *e;
    while ((e=readdir(d))) {
        if (!ends_with_ptf(e->d_name)) continue;
        char src[1024],name[512];
        snprintf(src,sizeof(src),"%s/%s",dir,e->d_name);
        snprintf(name,sizeof(name),MS "%s",e->d_name);
        FILE *f=fopen(src,"rb");
        assert(f && !fseek(f,0,SEEK_END));
        long len=ftell(f);
        assert(len>=8 && len<16000000);
        rewind(f);
        File *memory=files+put(name,NULL,(int)len);
        assert(fread(memory->data,1,len,f)==(size_t)len && !fclose(f));
        ++n;
    }
    closedir(d);
    assert(n>0);
    cycles(n,2);
}
int main(int argc,char **argv)
{
    vmem=mmap((void*)0x08800000u,SEGMENT_SIZE,PROT_READ|PROT_WRITE,
              MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(vmem==(void*)0x08800000u);
    set32(256,288);set32(292,sizeof(ptf)-320);set32(296,320);
    reset();boot();
    assert(find(STATEFILE)<0 && find(INDEX)<0 && find(BASE "PTFRandomizer.log")<0);
    put(MS "bad.ptf","no magic",8);
    put(MS "nested/no.ptf",ptf,sizeof(ptf));
    folder(MS "fake.ptf");boot();assert(find(STATEFILE)<0);
    put(MS "a.PtF",ptf,sizeof(ptf));cycles(1,4);
    folder("ef0:/PSP/THEME");put(EF "b.ptf",ptf,sizeof(ptf));cycles(2,7);
    reset();
    for (int i=0;i<218;i++) {
        char s[120];snprintf(s,sizeof(s),MS "theme %d.PTF",i);
        put(s,ptf,sizeof(ptf));
    }
    cycles(218,3);
    History h;read_history(&h);
    int id=find(h.last);assert(id>=0);files[id].path[0]=0;
    put(MS "new.ptf",ptf,sizeof(ptf));boot();read_history(&h);
    assert(h.resume && find(h.last)>=0);
    get(STATEFILE)->data[get(STATEFILE)->size-2]^=1;
    read_history(&h);assert(!h.resume);boot();read_history(&h);assert(h.resume);
    puts("P18 cycle and changing library passed");
    for(int storage=0;storage<2;storage++)for(int cfg=0;cfg<4;cfg++) {
        reset();model=4;
        if(storage)plugin=ROOT_E "PTFRandomizer.prx";
        folder("ef0:/seplugins/PTFRandomizer");folder("ef0:/PSP/THEME");
        put(MS "a.ptf",ptf,sizeof(ptf));put(EF "b.ptf",ptf,sizeof(ptf));
        int internal=!(cfg==1);
        if(cfg&1)config("Log=1\nScanEF0=0\n");
        if(cfg&2)put(ROOT_E "PTFRandomizer.ini","Log=1\nScanMS0=0\n",16);
        const char *legacy=internal?STATEFILE:ROOT_E "last_theme.txt";
        put(legacy,MS "old.ptf\n",strlen(MS "old.ptf\n"));
        boot();
        assert(action==2 && !strncmp(vmem+MENU_PATH,internal?ROOT_E:BASE,29));
        assert(find(internal?ROOT_E "P19.idx":INDEX)>=0 && find(internal?INDEX:ROOT_E "P19.idx")<0);
        same(legacy,MS "old.ptf\n",strlen(MS "old.ptf\n"));
        read_history(&h);
        assert(h.resume);
        if(cfg) {
            assert(!strcmp(h.last,internal?EF "b.ptf":MS "a.ptf"));
            assert(find(internal?ROOT_E "PTFRandomizer.log":BASE "PTFRandomizer.log")>=0);
        }
    }
    reset();put(MS "a.ptf",ptf,sizeof(ptf));put(MS "b.ptf",ptf,sizeof(ptf));
    put(STATEFILE,MS "a.ptf\r\n",strlen(MS "a.ptf\r\n"));
    config("ShuffleMode=0\nChangeOnGameReturn=0\nLog=0\n");boot();read_history(&h);
    assert(!h.resume && !strcmp(h.last,MS "b.ptf") && action==2);
    u32 active=cache.active;api=PSP_INIT_APITYPE_VSH_EXITGAME;
    boot();assert(action==2 && cache.active==active);
    same(STATEFILE,MS "b.ptf\n",strlen(MS "b.ptf\n"));
    config("ChangeOnBoot=0\nChangeOnGameReturn=0\n");boot();
    assert(action==0 && !strcmp(vmem+MENU_PATH,LIVE));
    config("ChangeOnBoot=0\nChangeOnGameReturn=1\n");boot();
    assert(action==2 && cache.active!=active);
    assert(find(BASE "PTFRandomizer.log")<0);
    puts("Go storage matrix, legacy history, classic, skip and disabled passed");
    enum Error errors[]={OPEN,READ,EARLY_EOF,WRITE,FULL,CLOSE,SOURCE_CLOSE,STAT_ERROR,SCAN,STATE};
    for(unsigned i=0;i<sizeof(errors)/sizeof(*errors);++i){
        reset();put(MS "a.ptf",ptf,sizeof(ptf));put(STATEFILE,"previous",8);fault=errors[i];
        boot();same(LIVE,"OLD DATA",8);same(STATEFILE,"previous",8);
        if(errors[i]!=STATE)assert(!action);
        fault=SHORT_WRITE;reject_excl=1;boot();
        assert(action==2);same(alias[slot],ptf,sizeof(ptf));
    }
    reset();put(MS "a.ptf",ptf,sizeof(ptf));
    put(BAK,"old",3);boot();assert(!action);same(BAK,"old",3);
    reset();put(MS "a.ptf",ptf,sizeof(ptf));
    for(int t=1;t<=2;t++){fault_thread=t;boot();assert(!action&&!created);}
    fault_thread=0;cxmb=1;boot();assert(!action);
    cxmb=0;key=0x200;boot();assert(!action);
    key=0x100;ready=0;boot();assert(action && find(STATEFILE)<0);
    ready=1;boot();assert(!action && find(STATEFILE)<0);
    boot();assert(!action && find(STATEFILE)<0);
    /* A loader can register CXMB without forwarding its start notification. */
    reset();put(MS "a.ptf",ptf,sizeof(ptf));
    assert(!launch_test());
    cxmb=1;
    assert(callback(&vsh)==0 && chained==1 && outcome==CONFLICT);
    assert(!action && !strcmp(vmem+MENU_PATH,LIVE) && !strcmp(vmem+WALL_PATH,LIVE));
    cxmb=0;
    finish(0,NULL);
    assert(!created && !cache.pending && !cache.active && find(STATEFILE)<0);
    boot();assert(action==2 && find(STATEFILE)>=0);
    reset();put(MS "a.ptf",ptf,sizeof(ptf));
    assert(!launch_test());vmem[0x45c68]='?';callback(&vsh);finish(0,NULL);
    assert(!action && find(STATEFILE)<0 && !strcmp(vmem+MENU_PATH,LIVE));
    assert(!launch_test());vsh.segmentsize[0]--;callback(&vsh);finish(0,NULL);
    assert(!action && find(STATEFILE)<0);
    assert(!launch_test());callback(&vsh);
    boot();assert(!action && find(STATEFILE)<0);
    put(MS "b.ptf",ptf,sizeof(ptf));boot();read_history(&h);assert(!strcmp(h.last,MS "b.ptf"));
    reset();put(MS "a.ptf",ptf,sizeof(ptf));
    put(BASE "P19.A","unique",6);put(BASE "P19.B","private",7);boot();assert(!action);
    same(BASE "P19.A","unique",6);same(BASE "P19.B","private",7);
    put(INDEX,"user",4);boot();same(INDEX,"user",4);
    reset();put(MS "a.ptf",ptf,sizeof(ptf));
    set32(256,0xfffffff0);put(MS "bad1.ptf",ptf,sizeof(ptf));
    boot();assert(action==2);read_history(&h);assert(!strcmp(h.last,MS "a.ptf"));
    set32(256,4090);set32(4094,sizeof(ptf)-4122);set32(4098,4122);
    reset();put(MS "boundary.ptf",ptf,sizeof(ptf));boot();assert(action==2);
    reset();set32(4098,0xffffffff);put(MS "broken.ptf",ptf,sizeof(ptf));boot();assert(!action);
    puts("Interruption, I/O faults, failed callbacks, conflicts and ownership checks passed");
    if(argc>1){reset();load_collection(argv[1]);}
    reset();for(int i=0;i<count;i++)free(files[i].data);
    assert(!munmap(vmem,SEGMENT_SIZE));
    return 0;
}
