/* Host-only PSP file API. All writes stay in memory. */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <dirent.h>
#define PSP_MODULE_INFO(...)
#define PSP_MAIN_THREAD_ATTR(...)
typedef int SceUID;
typedef unsigned SceSize;
typedef int64_t SceOff;
typedef uint32_t u32;
typedef u32 SceKernelUtilsMt19937Context;
typedef struct { int st_attr; SceOff st_size; } SceIoStat;
typedef struct { SceIoStat d_stat; char d_name[256]; } SceIoDirent;
enum { PSP_O_RDONLY=1, PSP_O_WRONLY=2, PSP_O_CREAT=4, PSP_O_APPEND=8,
       PSP_O_EXCL=16, PSP_O_TRUNC=32, FIO_SO_IFDIR=16, PSP_INIT_APITYPE_VSH_EXITGAME=9 };
enum Error { OK, READ, EARLY_EOF, WRITE, FULL, CLOSE, PROMOTE, SECOND, ROLLBACK,
             SHORT_WRITE, STATE, STAT_ERROR, SCAN, OPEN, SOURCE_CLOSE };
static enum Error fault;
static int reject_excl, reject_move, fail_copy, fail_save, fail_restore, bad_backup;
#define NO_SUPPORT ((int)0x80010086u)
static int model;
static int sceKernelGetModel(void) { return model; }
static int api, reverse_scan, k1 = 1, clock_seed = 51;
static int pspSdkSetK1(int v) { int prev = k1; k1 = v; return prev; }
static int sceKernelInitApitype(void) { return api; }
static u32 sceKernelGetSystemTimeLow(void) { return ++clock_seed; }
static void sceKernelUtilsMt19937Init(u32 *s, u32 v) { *s = v; }
static u32 sceKernelUtilsMt19937UInt(u32 *s) { return *s = *s * 1664525u + 1013904223u; }

#define LIVE "flash1:/vsh/theme/custom_theme.dat"
#define SECONDARY "flash1:/vsn/theme/custom_theme.dat"
#define TMP "flash1:/vsh/theme/ptr18.tmp"
#define BAK "flash1:/vsh/theme/ptr18.bak"
#define BASE "ms0:/seplugins/PTFRandomizer/"
#define STATEFILE BASE "last_theme.txt"
#define INI BASE "PTFRandomizer.ini"
#define MS "ms0:/PSP/THEME/"
#define EF "ef0:/PSP/THEME/"
typedef struct { char path[512]; int size, dir, pos, open; unsigned char *data; } File;
static File files[520];
static int count, index_dir;
static const char *root;
static int find(const char *s)
{
    for (int i=0; i<count; ++i) if (*files[i].path && !strcmp(files[i].path,s)) return i;
    return -1;
}
static int put(const char *s, const void *buf, int n)
{
    int i=find(s);
    if (i<0) {
        for (i=0; i<count && *files[i].path; ++i) {}
        assert(i<520);
        if (i==count) ++count;
    }
    File *f=files+i;
    assert(!f->open && strlen(s)<sizeof(f->path));
    strcpy(f->path,s);
    free(f->data);
    f->data=calloc(n+1,1);
    if (buf) memcpy(f->data,buf,n);
    f->size=n; f->dir=0;
    return i;
}
static void folder(const char *s) { files[put(s,NULL,0)].dir=1; }
static int sceIoRemove(const char *s)
{
    int i=find(s);
    if (i<0) return -1;
    assert(!files[i].open);
    files[i].path[0]=0;
    return 0;
}
static int sceIoRename(const char *from, const char *to)
{
    char full[512];
    if (*to=='/') {
        snprintf(full,sizeof(full),"flash1:%s",to);
        to=full;
    } else if (reject_move==1) return NO_SUPPORT;
    if (reject_move==2 || (reject_move==3 && strstr(from,".tmp"))) return NO_SUPPORT;
    if (((fault==PROMOTE || fault==ROLLBACK) && !strcmp(from,TMP)) ||
        (fault==ROLLBACK && !strcmp(from,BAK)) ||
        (fault==SECOND && !strcmp(to,SECONDARY) && strstr(from,".tmp"))) return -5;
    int i=find(from);
    if (i<0 || find(to)>=0) return -1;
    assert(!files[i].open);
    strcpy(files[i].path,to);
    return 0;
}
static int sceIoGetstat(const char *s,SceIoStat *st)
{
    if (fault==STAT_ERROR && !strcmp(s,LIVE)) return -4;
    int i=find(s);
    if (i<0) return (int)0x80010002u;
    st->st_size=files[i].size;
    st->st_attr=files[i].dir ? FIO_SO_IFDIR : 0;
    return 0;
}
static int sceIoOpen(const char *s,int flags,int perm)
{
    (void)perm;
    if (fault==OPEN && strstr(s,"/PSP/THEME/")) return -2;
    int i=find(s);
    if (reject_excl && (flags & PSP_O_EXCL)) return NO_SUPPORT;
    if ((flags & PSP_O_WRONLY) && (!strcmp(s,LIVE) || !strcmp(s,SECONDARY))) {
        assert(reject_move>=2);
        if (i>=0) {
            assert(find(!strcmp(s,LIVE) ? BAK : "flash1:/vsn/theme/ptr18.bak")>=0);
            assert(find(!strcmp(s,LIVE) ? "flash1:/vsh/theme/ptr18.cpy" : "flash1:/vsn/theme/ptr18.cpy")>=0);
        }
    }
    if (i>=0 && (flags & PSP_O_EXCL)) return -3;
    if (i<0 && !(flags & PSP_O_CREAT)) return -2;
    if (i<0 || flags & PSP_O_TRUNC) i=put(s,NULL,0);
    File *f=files+i;
    assert(!f->open);
    f->open=1;
    f->pos=(flags & PSP_O_APPEND) ? f->size : 0;
    return i;
}
static int sceIoRead(int i,void *buf,int n)
{
    File *f=files+i;
    assert(f->open);
    if (strstr(f->path,"/PSP/THEME/") && f->pos>0) {
        if (fault==READ) return -5;
        if (fault==EARLY_EOF) return 0;
    }
    if (n>f->size-f->pos) n=f->size-f->pos;
    memcpy(buf,f->data+f->pos,n); f->pos+=n;
    return n;
}
static int sceIoWrite(int i,const void *buf,int n)
{
    File *f=files+i;
    assert(f->open);
    if (fail_save && !strcmp(f->path,BAK)) return -6;
    if (fail_copy && strstr(f->path,"custom_theme.dat") && f->pos>0) {
        fail_copy=0;
        return -7;
    }
    if (fail_restore && !fail_copy && !strcmp(f->path,LIVE)) return -8;
    if (fault==STATE && !strcmp(f->path,STATEFILE)) return -6;
    if (strstr(f->path,".tmp") && f->pos>0) {
        if (fault==WRITE) return -7;
        if (fault==FULL) return 0;
    }
    if (fault==SHORT_WRITE && n>100) n=100;
    f->size=f->pos+n;
    f->data=realloc(f->data,f->size+1);
    memcpy(f->data+f->pos,buf,n); f->data[f->size]=0; f->pos+=n;
    if (bad_backup && !strcmp(f->path,BAK)) f->data[0]^=1;
    return n;
}
static int sceIoClose(int i)
{
    assert(files[i].open);
    files[i].open=0;
    if ((fault==CLOSE && strstr(files[i].path,".tmp")) ||
        (fault==SOURCE_CLOSE && strstr(files[i].path,"/PSP/THEME/"))) return -9;
    return 0;
}
static int sceIoDopen(const char *s)
{
    if (find(s)<0) return -1;
    root=s; index_dir=0; return 1;
}
static int sceIoDclose(int fd) { (void)fd; return 0; }
static int sceIoDread(int fd,SceIoDirent *e)
{
    (void)fd;
    size_t len=strlen(root);
    while (index_dir<count) {
        int i=reverse_scan ? count-1-index_dir : index_dir;
        ++index_dir;
        const char *s=files[i].path;
        if (strncmp(s,root,len) || s[len]!='/' || strchr(s+len+1,'/')) continue;
        assert(strlen(s+len+1)<sizeof(e->d_name));
        strcpy(e->d_name,s+len+1);
        sceIoGetstat(s,&e->d_stat);
        return 1;
    }
    return fault==SCAN ? -1 : 0;
}
