/* Build from the project root per README. No console files are written. */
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
static void reset(void)
{
    for (int i=0;i<count;++i) free(files[i].data);
    memset(files,0,sizeof(files));
    count=0; api=0; fault=OK;
    reject_excl=reject_move=fail_copy=fail_save=fail_restore=bad_backup=0;
    g_change_on_boot=g_change_on_game_return=g_scan_ms0=g_scan_ef0=g_avoid_repeat=g_shuffle=1;
    g_log_enabled=0;
    folder("flash1:/vsh/theme");
    folder("ms0:/PSP/THEME");
    put(LIVE,"OLD",3);
}
static void boot(void)
{
    char plugin[]=BASE "PTFRandomizer.prx";
    reverse_scan=!reverse_scan;
    assert(module_start(sizeof(plugin),plugin)==0);
    assert(k1==1);
    for (int i=0;i<count;++i) assert(!files[i].open);
}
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
            same(LIVE,files[id].data,files[id].size);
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
    reset();
    boot();
    same(LIVE,"OLD",3);
    assert(find(STATEFILE)<0 && find(BASE "PTFRandomizer.log")<0);
    put(MS "bad.ptf","no magic",8);
    put(MS "empty.ptf",NULL,0);
    put(MS "nested/no.ptf",ptf,sizeof(ptf));
    folder(MS "fake.ptf");
    boot();
    same(LIVE,"OLD",3);
    put(MS "a.PtF",ptf,sizeof(ptf));
    cycles(1,4);
    folder("ef0:/PSP/THEME");
    put(EF "a.PtF",ptf,sizeof(ptf));
    cycles(2,40);
    reset();
    for (int i=0;i<218;i++) {
        char s[120];
        snprintf(s,sizeof(s),MS "theme %d.PTF",i);
        put(s,ptf,32);
    }
    cycles(218,5);
    History h;
    read_history(&h);
    sceIoRemove(h.last);
    put(MS "new.ptf",ptf,32);
    boot();
    read_history(&h);
    assert(h.resume && find(h.last)>=0);
    get(STATEFILE)->data[get(STATEFILE)->size-2]^=1;
    read_history(&h);
    assert(!h.resume);
    boot();
    read_history(&h);
    assert(h.resume);

    reset();
    put(MS "a.ptf",ptf,sizeof(ptf));
    put(MS "b.ptf",ptf,sizeof(ptf));
    put(STATEFILE,MS "a.ptf\r\n",strlen(MS "a.ptf\r\n"));
    boot();
    read_history(&h);
    assert(h.resume && !strcmp(h.last,MS "b.ptf"));
    config("ShuffleMode = 0 ; classic\nStageDelayMs=3000\n");
    boot();
    read_history(&h);
    assert(!h.resume && !strcmp(h.last,MS "a.ptf"));
    boot();
    read_history(&h);
    assert(!strcmp(h.last,MS "b.ptf"));
    reset();
    put(MS "a.ptf",ptf,sizeof(ptf));
    config("ChangeOnGameReturn=0\nChangeOnBoot=0\nShuffleMode=9999999999999999999999999\n");
    boot();
    api=PSP_INIT_APITYPE_VSH_EXITGAME;
    boot();
    assert(g_shuffle && find(STATEFILE)<0);
    config("ChangeOnGameReturn=1\nScanMS0=0\n");
    boot();
    assert(find(STATEFILE)<0);
    config("ScanMS0=1\n");
    boot();
    same(LIVE,ptf,sizeof(ptf));
    char tiny[2]={'e','f'}, bounded[12]="ef0:/cfg/abc";
    derive_base_dir(sizeof(tiny),tiny);
    derive_base_dir(sizeof(bounded),bounded);
    assert(!strcmp(g_base_dir,"ef0:/cfg"));
    puts("Selection, migration, directory order, settings and bounds passed");

    enum Error failures[]={OPEN,READ,EARLY_EOF,WRITE,FULL,CLOSE,SOURCE_CLOSE,
                           PROMOTE,STAT_ERROR,SCAN,SECOND};
    for (unsigned i=0;i<sizeof(failures)/sizeof(*failures);i++) {
        reset();
        folder("flash1:/vsn/theme");
        put(SECONDARY,"old2",4);
        put(MS "test.ptf",ptf,sizeof(ptf));
        put(STATEFILE,"previous",8);
        fault=failures[i];
        boot();
        same(LIVE,"OLD",3);
        same(SECONDARY,"old2",4);
        same(STATEFILE,"previous",8);
        assert(find(TMP)<0 && find(BAK)<0);
        fault=SHORT_WRITE;
        boot();
        same(LIVE,ptf,sizeof(ptf));
        same(SECONDARY,ptf,sizeof(ptf));
    }
    reset();
    put(MS "test.ptf",ptf,sizeof(ptf));
    fault=ROLLBACK;
    boot();
    same(BAK,"OLD",3);
    assert(find(LIVE)<0);
    fault=OK;
    sceIoRemove(MS "test.ptf");
    put(TMP,"partial",7);
    boot();
    same(LIVE,"OLD",3);
    assert(find(BAK)<0 && find(TMP)<0);
    put(BAK,"prior",5);
    boot();
    same(LIVE,"OLD",3);
    assert(find(BAK)<0);
    reset();
    sceIoRemove(LIVE);
    sceIoRemove("flash1:/vsh/theme");
    folder("flash1:/vsn/theme");
    put(MS "test.ptf",ptf,sizeof(ptf));
    fault=STATE;
    config("Log=1\n");
    boot();
    same(SECONDARY,ptf,sizeof(ptf));
    assert(strstr((char *)get(BASE "PTFRandomizer.log")->data,"failed to save"));
    puts("Copy, rollback, recovery and history fault tests passed");
    reset();
    for (int kind=0;kind<=3;kind++) {
        reset();
        folder("flash1:/vsn/theme");
        put(SECONDARY,"old2",4);
        put(MS "test.ptf",ptf,sizeof(ptf));
        put(MS "second.ptf",ptf,sizeof(ptf));
        reject_excl=1; reject_move=kind;
        cycles(2,3);
        assert(find(TMP)<0 && find(BAK)<0 && find("flash1:/vsh/theme/ptr18.cpy")<0);
        same(SECONDARY,ptf,sizeof(ptf));
    }
    for (int kind=0;kind<4;kind++) {
        reset();
        put(MS "test.ptf",ptf,sizeof(ptf));
        put(STATEFILE,"previous",8);
        reject_move=2;
        fail_save=kind==0;
        bad_backup=kind==1;
        fail_copy=kind>=2;
        fail_restore=kind==3;
        boot();
        same(STATEFILE,"previous",8);
        if (fail_restore) {
            same(BAK,"OLD",3);
            assert(find("flash1:/vsh/theme/ptr18.cpy")>=0);
            fail_restore=0;
            sceIoRemove(MS "test.ptf");
            boot();
            assert(find("flash1:/vsh/theme/ptr18.cpy")<0);
            same(STATEFILE,"previous",8);
        }
        same(LIVE,"OLD",3);
    }
    reset();
    put(MS "test.ptf",ptf,sizeof(ptf));
    put(BAK,"tamper",6);
    put("flash1:/vsh/theme/ptr18.cpy","invalid!",8);
    reject_move=2;
    boot();
    same(LIVE,"OLD",3);
    same(BAK,"tamper",6);
    assert(find(STATEFILE)<0);
    puts("ENOTSUP, rooted rename, verified backup, rollback and recovery passed");
    reset();
    if (argc>1) load_collection(argv[1]);
    reset();
    return 0;
}
