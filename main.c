/*
 * PTFRandomizer - PSP VSH plugin
 *
 * Checks a private copy before VSH starts. Redirects the two theme reads
 * in this XMB session only. Never opens flash storage for writing.
 * Scanning is deliberately non-recursive: subfolders are always ignored.
 * Designed for PSP 1000/3000 on ARK and PSP Go on PRO/Infinity.
 *
 * GPL-3.0-or-later. See LICENSE.
 */

#ifdef PTF_HOST_TEST
#include "tests/psp_mock.h"
#else
#include <pspkernel.h>
#include <pspsdk.h>
#include <pspiofilemgr.h>
#include <psputils.h>
#include <pspthreadman.h>
#include <pspinit.h>
#include <pspsysmem_kernel.h>
#include <psploadcore.h>
#include <systemctrl.h>
#endif

#include <stdarg.h>
#include <stdint.h>
#include "theme_route.h"

PSP_MODULE_INFO("PTFRandomizer", PSP_MODULE_KERNEL | PSP_MODULE_SINGLE_LOAD | PSP_MODULE_SINGLE_START, 1, 9);
PSP_MAIN_THREAD_ATTR(0);

#define MAX_PATH_LEN 256
#define IO_BUFFER_SIZE 4096

#define DEFAULT_CHANGE_ON_BOOT 1
#define DEFAULT_CHANGE_ON_GAME_RETURN 1
#define DEFAULT_SHUFFLE 1
#define DEFAULT_AVOID_REPEAT 1
#define DEFAULT_SCAN_MS0 1
#define DEFAULT_SCAN_EF0 1
#define DEFAULT_LOG_ENABLED 0


/*
 * This is a kernel PRX. Modern PSPSDK's build.mak links kernel modules with
 * -nostdlib, so intentionally avoid newlib. These tiny helpers cover only
 * what this plugin needs and keep the PRX self-contained.
 */
static void *mini_memset(void *dst, int value, size_t n)
{
    unsigned char *p = (unsigned char *)dst;
    while (n--)
        *p++ = (unsigned char)value;
    return dst;
}

static void *mini_memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--)
        *d++ = *s++;
    return dst;
}

static size_t mini_strlen(const char *s)
{
    const char *p = s;
    while (*p)
        ++p;
    return (size_t)(p - s);
}

static int mini_strcmp(const char *a, const char *b)
{
    const unsigned char *ua = (const unsigned char *)a;
    const unsigned char *ub = (const unsigned char *)b;
    while (*ua && *ua == *ub) {
        ++ua;
        ++ub;
    }
    return (int)*ua - (int)*ub;
}

static int mini_strncmp(const char *a, const char *b, size_t n)
{
    const unsigned char *ua = (const unsigned char *)a;
    const unsigned char *ub = (const unsigned char *)b;

    while (n > 0) {
        if (*ua != *ub)
            return (int)*ua - (int)*ub;
        if (*ua == '\0')
            return 0;
        ++ua;
        ++ub;
        --n;
    }
    return 0;
}

static char *mini_strncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    while (i < n && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    while (i < n)
        dst[i++] = '\0';
    return dst;
}

static char *mini_strchr(const char *s, int c)
{
    char ch = (char)c;
    while (*s) {
        if (*s == ch)
            return (char *)s;
        ++s;
    }
    return ch == '\0' ? (char *)s : NULL;
}

static char *mini_strrchr(const char *s, int c)
{
    char ch = (char)c;
    const char *last = NULL;
    do {
        if (*s == ch)
            last = s;
    } while (*s++);
    return (char *)last;
}

static void fmt_putc(char *out, size_t out_size, size_t *pos, char c)
{
    if (*pos + 1 < out_size)
        out[*pos] = c;
    (*pos)++;
}

static void fmt_puts(char *out, size_t out_size, size_t *pos, const char *s)
{
    if (!s)
        s = "(null)";
    while (*s)
        fmt_putc(out, out_size, pos, *s++);
}

static void fmt_uint(char *out, size_t out_size, size_t *pos,
                     unsigned int value, unsigned int base,
                     int width, int zero_pad, int uppercase)
{
    char tmp[32];
    int n = 0;
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";

    do {
        tmp[n++] = digits[value % base];
        value /= base;
    } while (value && n < (int)sizeof(tmp));

    while (n < width)
        fmt_putc(out, out_size, pos, zero_pad ? '0' : ' '), --width;

    while (n > 0)
        fmt_putc(out, out_size, pos, tmp[--n]);
}

static int mini_vsnprintf(char *out, size_t out_size, const char *fmt, va_list ap)
{
    size_t pos = 0;

    while (*fmt) {
        if (*fmt != '%') {
            fmt_putc(out, out_size, &pos, *fmt++);
            continue;
        }

        ++fmt;
        if (*fmt == '%') {
            fmt_putc(out, out_size, &pos, '%');
            ++fmt;
            continue;
        }

        int zero_pad = 0;
        int width = 0;
        if (*fmt == '0') {
            zero_pad = 1;
            ++fmt;
        }
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt - '0');
            ++fmt;
        }

        switch (*fmt) {
            case 's':
                fmt_puts(out, out_size, &pos, va_arg(ap, const char *));
                break;

            case 'd': {
                int value = va_arg(ap, int);
                unsigned int mag;
                if (value < 0) {
                    fmt_putc(out, out_size, &pos, '-');
                    mag = (unsigned int)(-(value + 1)) + 1U;
                } else {
                    mag = (unsigned int)value;
                }
                fmt_uint(out, out_size, &pos, mag, 10, width, zero_pad, 0);
                break;
            }

            case 'u':
                fmt_uint(out, out_size, &pos, va_arg(ap, unsigned int),
                         10, width, zero_pad, 0);
                break;

            case 'x':
                fmt_uint(out, out_size, &pos, va_arg(ap, unsigned int),
                         16, width, zero_pad, 0);
                break;

            case 'X':
                fmt_uint(out, out_size, &pos, va_arg(ap, unsigned int),
                         16, width, zero_pad, 1);
                break;

            default:
                fmt_putc(out, out_size, &pos, '%');
                if (*fmt)
                    fmt_putc(out, out_size, &pos, *fmt);
                break;
        }

        if (*fmt)
            ++fmt;
    }

    if (out_size > 0) {
        size_t term = pos < out_size ? pos : out_size - 1;
        out[term] = '\0';
    }

    return (int)pos;
}

#define memset    mini_memset
#define memcpy    mini_memcpy
#define strlen    mini_strlen
#define strcmp    mini_strcmp
#define strncmp   mini_strncmp
#define strncpy   mini_strncpy
#define strchr    mini_strchr
#define strrchr   mini_strrchr
#define vsnprintf mini_vsnprintf

#define PTF_DIR "/seplugins/PTFRandomizer"
static char g_base_dir[MAX_PATH_LEN] = "ms0:" PTF_DIR;
static char g_config_path[MAX_PATH_LEN];
static char g_log_path[MAX_PATH_LEN];
static char g_state_path[MAX_PATH_LEN];

static unsigned char g_io_buffer[IO_BUFFER_SIZE];

static int g_change_on_boot = DEFAULT_CHANGE_ON_BOOT;
static int g_change_on_game_return = DEFAULT_CHANGE_ON_GAME_RETURN;
static int g_avoid_repeat = DEFAULT_AVOID_REPEAT;
static int g_scan_ms0 = DEFAULT_SCAN_MS0;
static int g_scan_ef0 = DEFAULT_SCAN_EF0;
static int g_log_enabled = DEFAULT_LOG_ENABLED;
static int g_shuffle = DEFAULT_SHUFFLE;
#define MAX_CHOICES 8
static u32 rejected[MAX_CHOICES];
static unsigned rejected_count;
static unsigned char history_copy[MAX_PATH_LEN+32];
static int history_size;

static SceKernelUtilsMt19937Context g_rng;

static int join_path(char *out, size_t out_size, const char *dir, const char *leaf)
{
    if (!out || out_size == 0 || !dir || !leaf)
        return -1;

    size_t pos = 0;
    const char *p = dir;
    while (*p && pos + 1 < out_size)
        out[pos++] = *p++;
    if (*p) {
        out[out_size - 1] = '\0';
        return -1;
    }

    if (pos > 0 && out[pos - 1] != '/') {
        if (pos + 1 >= out_size) {
            out[pos] = '\0';
            return -1;
        }
        out[pos++] = '/';
    }

    p = leaf;
    while (*p && pos + 1 < out_size)
        out[pos++] = *p++;
    out[pos] = '\0';

    return *p ? -1 : 0;
}



static int directory_exists(const char *path)
{
    int old_k1 = pspSdkSetK1(0);
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    int r = sceIoGetstat(path, &st);
    pspSdkSetK1(old_k1);
    if (r < 0)
        return 0;
    return (st.st_attr & FIO_SO_IFDIR) != 0;
}

static void log_line(const char *fmt, ...)
{
    if (!g_log_enabled)
        return;

    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);

    int old_k1 = pspSdkSetK1(0);
    SceIoStat st;
    int sr=sceIoGetstat(g_log_path,&st);
    if ((sr<0 && (u32)sr!=0x80010002u) ||
        (sr>=0 && (st.st_size>65536-512 || (st.st_attr & FIO_SO_IFDIR)))) {
        pspSdkSetK1(old_k1);
        return;
    }
    SceUID fd = sceIoOpen(g_log_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd >= 0) {
        sceIoWrite(fd, line, strlen(line));
        sceIoWrite(fd, "\n", 1);
        sceIoClose(fd);
    }
    pspSdkSetK1(old_k1);
}

static size_t bounded_strlen(const char *s, size_t max_len)
{
    size_t n = 0;
    while (n < max_len && s[n] != '\0')
        n++;
    return n;
}

static int ascii_tolower(int c)
{
    if (c >= 'A' && c <= 'Z')
        return c + ('a' - 'A');
    return c;
}

static int ends_with_ptf(const char *name)
{
    size_t len = strlen(name);
    if (len < 4)
        return 0;
    return name[len - 4] == '.' &&
           ascii_tolower(name[len - 3]) == 'p' &&
           ascii_tolower(name[len - 2]) == 't' &&
           ascii_tolower(name[len - 1]) == 'f';
}

static void derive_base_dir(SceSize args, void *argp)
{
    memcpy(g_base_dir, "ms0:" PTF_DIR, sizeof("ms0:" PTF_DIR));
    /*
     * ARK/PRO normally pass the plugin path as the module-start argument.
     * Only inspect the supplied bytes. A loader may omit the final NUL.
     * If no usable path is supplied, keep the conservative ms0 default.
     */
    if (argp && args >= 5) {
        const char *src = (const char *)argp;
        if (((ascii_tolower(src[0]) == 'm' && ascii_tolower(src[1]) == 's') ||
             (ascii_tolower(src[0]) == 'e' && ascii_tolower(src[1]) == 'f')) &&
            !strncmp(src + 2, "0:/", 3)) {
            size_t n = bounded_strlen(src, args < MAX_PATH_LEN ? args : MAX_PATH_LEN);
            if (n > 0 && n < MAX_PATH_LEN) {
                char tmp[MAX_PATH_LEN];
                memcpy(tmp, src, n);
                tmp[n] = '\0';
                char *slash = strrchr(tmp, '/');
                if (slash && slash > tmp) {
                    *slash = '\0';
                    strncpy(g_base_dir, tmp, sizeof(g_base_dir) - 1);
                    g_base_dir[sizeof(g_base_dir) - 1] = '\0';
                }
            }
        }
    }
}

/* PRO may rewrite ms0 literals in an internal PRX. Set the prefix at
 * runtime and retain the loader's relative installation directory. */
static void set_volume(char *path, int internal)
{
    path[0] = internal ? 'e' : 'm';
    path[1] = internal ? 'f' : 's';
}

static int data_file(const char *path)
{
    SceIoStat st;
    int rc = sceIoGetstat(path, &st);
    if ((u32)rc == 0x80010002u) return 0;
    if (rc < 0 && path[0] == 'm') {
        char card[] = "xx0:/";
        set_volume(card, 0);
        if (!directory_exists(card)) return 0; /* Go without a card */
    }
    return rc < 0 || (st.st_attr & FIO_SO_IFDIR) ? -1 : 1;
}

static int select_data_dir(void)
{
    int go = sceKernelGetModel() == 4;
    if (join_path(g_config_path, MAX_PATH_LEN, g_base_dir, "PTFRandomizer.ini"))
        return -1;
    if (go) {
        set_volume(g_config_path, 1);
        int ef = data_file(g_config_path);
        if (ef < 0) return -1;
        if (!ef) {
            set_volume(g_config_path, 0);
            int ms = data_file(g_config_path);
            if (ms < 0) return -1;
            if (!ms) {
                set_volume(g_base_dir, 1);
                set_volume(g_config_path, directory_exists(g_base_dir));
            }
        }
        set_volume(g_base_dir, g_config_path[0] == 'e');
    }
    return join_path(g_log_path, MAX_PATH_LEN, g_base_dir, "PTFRandomizer.log") ||
           join_path(g_state_path, MAX_PATH_LEN, g_base_dir, "last_theme.txt") ? -1 : 0;
}

static void strip_spaces(char *dst, const char *src, size_t dst_size)
{
    size_t j = 0;
    while (*src && j + 1 < dst_size) {
        char c = *src++;
        if (c == ' ' || c == '\t' || c == '\r')
            continue;
        dst[j++] = c;
    }
    dst[j] = '\0';
}

static int parse_switch(const char *line, const char *key, int *out)
{
    size_t key_len = strlen(key);
    if (strncmp(line, key, key_len) != 0 || line[key_len] != '=')
        return 0;
    const char *value = line + key_len + 1;
    if ((value[0] == '0' || value[0] == '1') &&
        (!value[1] || value[1] == '#' || value[1] == ';'))
        *out = value[0] - '0';
    return 1;
}

static int status(const char *path, SceIoStat *st);
static int read_exact(int fd, void *data, unsigned n);

/* A positive short read is not EOF. Require the complete measured file and
 * its end before treating a switch, history snapshot or index as authoritative. */
static int read_small(const char *path, void *buf, unsigned capacity, int *length)
{
    SceIoStat st;
    int present = status(path, &st);
    if (present <= 0) return present;
    if (st.st_size < 0 || st.st_size > capacity) return -1;
    int fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return -1;
    unsigned char extra;
    int n = (int)st.st_size;
    int ok = !read_exact(fd, buf, (unsigned)n) && sceIoRead(fd, &extra, 1) == 0;
    if (sceIoClose(fd) < 0 || !ok) return -1;
    *length = n;
    return 1;
}

static int load_config(void)
{
    /* No worker runs concurrently. Reuse the copy buffer to spare kernel stack. */
    char *buf = (char *)g_io_buffer;
    int len;
    int rc = read_small(g_config_path, buf, IO_BUFFER_SIZE-1, &len);
    if (rc <= 0) return rc;
    buf[len] = '\0';
    if (strlen(buf) != (size_t)len) return -1;

    char *p = buf;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol)
            *eol = '\0';

        char clean[256];
        strip_spaces(clean, p, sizeof(clean));
        if (clean[0] && clean[0] != '#' && clean[0] != ';' && clean[0] != '[') {
            /* StageDelayMs and unknown keys have no effect. */
            (void)(parse_switch(clean, "ChangeOnBoot", &g_change_on_boot) ||
                   parse_switch(clean, "ChangeOnGameReturn", &g_change_on_game_return) ||
                   parse_switch(clean, "AvoidImmediateRepeat", &g_avoid_repeat) ||
                   parse_switch(clean, "ScanMS0", &g_scan_ms0) ||
                   parse_switch(clean, "ScanEF0", &g_scan_ef0) ||
                   parse_switch(clean, "Log", &g_log_enabled) ||
                   parse_switch(clean, "ShuffleMode", &g_shuffle));
        }

        if (!eol)
            break;
        p = eol + 1;
    }
    return 0;
}

/* A cycle is a seeded ordering of full paths. Keeping the last path and
 * the seed gives a stable cursor even if the directory order changes.
 * The high bit reverses the order to avoid a repeat at a cycle boundary. */
#define REVERSE 0x80000000u
typedef struct {
    char last[MAX_PATH_LEN];
    u32 seed;
    int resume;
} History;

static u32 path_hash(const char *p, u32 seed)
{
    u32 h = 2166136261u ^ seed;
    while (*p)
        h = (h ^ (unsigned char)*p++) * 16777619u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

static int read_hex(const char *p, u32 *out)
{
    u32 n = 0;
    for (int i = 0; i < 8; ++i) {
        int c = ascii_tolower(p[i]);
        if (c >= '0' && c <= '9') n = n * 16 + c - '0';
        else if (c >= 'a' && c <= 'f') n = n * 16 + c - 'a' + 10;
        else return -1;
    }
    *out = n;
    return 0;
}

static int read_history(History *h)
{
    memset(h, 0, sizeof(*h));
    int old = pspSdkSetK1(0);
    /* Read a sole legacy cursor in place. All saves use the selected root.
     * A failed probe must not look like permission to start a new cycle. */
    history_size = -1;
    const char *path = g_state_path;
    char alternate[MAX_PATH_LEN];
    int go = sceKernelGetModel() == 4;
    if (go) {
        int have = data_file(path);
        if (!have) {
            memcpy(alternate, path, strlen(path) + 1);
            set_volume(alternate, path[0] != 'e');
            have = data_file(alternate);
            path = alternate;
        }
        if (have <= 0) { pspSdkSetK1(old); return have; }
    }
    char *buf = (char *)g_io_buffer;
    int n;
    int loaded = read_small(path, buf, sizeof(history_copy)-1, &n);
    pspSdkSetK1(old);
    if (loaded <= 0) return go ? -1 : loaded;
    if (path == g_state_path) {
        memcpy(history_copy,buf,n);
        history_size=n;
    }
    if (!n) return 0;
    buf[n] = 0;
    char *next = strchr(buf, '\n');
    if (next) *next++ = 0;
    size_t len = strlen(buf);
    if (len && buf[len - 1] == '\r') buf[--len] = 0;
    if (len >= sizeof(h->last) || !ends_with_ptf(buf)) return 0;
    memcpy(h->last, buf, len + 1);
    /* 1.7 and classic random mode save just the first line. */
    u32 check;
    if (next && strlen(next) == 22 && !strncmp(next, "P18 ", 4) &&
        next[12] == ' ' && next[21] == '\n' &&
        read_hex(next + 4, &h->seed) == 0 && read_hex(next + 13, &check) == 0 &&
        check == path_hash(h->last, h->seed))
        h->resume = 1;
    return 0;
}

static int write_all(SceUID fd, const void *buf, int n)
{
    const unsigned char *p = buf;
    while (n > 0) {
        int w = sceIoWrite(fd, p, n);
        if (w <= 0 || w > n) return w < 0 ? w : -1;
        p += w;
        n -= w;
    }
    return 0;
}

static int snapshot_matches(const unsigned char *expected, int length)
{
    unsigned char check[MAX_PATH_LEN+32];
    int n;
    int present=read_small(g_state_path,check,sizeof(check),&n);
    if (present <= 0) return !present && length < 0;
    return n==length && !memcmp(check,expected,n);
}

static int save_history(const char *path, u32 seed)
{
    char *buf = (char *)g_io_buffer;
    size_t n = strlen(path);
    memcpy(buf, path, n);
    buf[n++] = '\n';
    if (g_shuffle) {
        fmt_puts(buf, IO_BUFFER_SIZE, &n, "P18 ");
        fmt_uint(buf, IO_BUFFER_SIZE, &n, seed, 16, 8, 1, 0);
        buf[n++] = ' ';
        fmt_uint(buf, IO_BUFFER_SIZE, &n, path_hash(path, seed), 16, 8, 1, 0);
        buf[n++] = '\n';
    }
    if (!snapshot_matches(history_copy,history_size)) return -1;
    SceUID fd = sceIoOpen(g_state_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return fd;
    int r = write_all(fd,buf,(int)n);
    if (sceIoClose(fd)<0) r=-1;
    if (!r && snapshot_matches((unsigned char *)buf,(int)n)) return 0;
    /* Best effort restore after an operating error. Never touch the other
     * Go volume. Power loss during a media write cannot be made atomic. */
    if (history_size>=0) {
        fd=sceIoOpen(g_state_path,PSP_O_WRONLY | PSP_O_TRUNC,0777);
        if (fd>=0) {
            write_all(fd,history_copy,history_size);
            sceIoClose(fd);
        }
    } else sceIoRemove(g_state_path);
    return -1;
}

typedef struct {
    u32 seed, cursor, best, opposite;
    int count, candidates, resume;
    char choice[MAX_PATH_LEN], other[MAX_PATH_LEN];
} ThemePick;

static int compare_rank(u32 a, const char *pa, u32 b, const char *pb, u32 seed)
{
    int order = a < b ? -1 : a > b ? 1 : strcmp(pa, pb);
    return seed & REVERSE ? -order : order;
}

static int valid_prefix(const unsigned char *p)
{
    return p[0] == 0 && p[1] == 'P' && p[2] == 'T' && p[3] == 'F';
}

static void consider_theme(ThemePick *p, const char *path, const History *h)
{
    if (rejected_count) {
        u32 id=path_hash(path,0);
        for (unsigned i=0;i<rejected_count;i++)
            if (id==rejected[i]) return;
    }
    ++p->count;
    if (!g_shuffle) {
        if (g_avoid_repeat && !strcmp(path, h->last)) {
            memcpy(p->other, path, strlen(path) + 1);
            return;
        }
        if (sceKernelUtilsMt19937UInt(&g_rng) % (u32)++p->candidates == 0)
            memcpy(p->choice, path, strlen(path) + 1);
        return;
    }

    u32 key = path_hash(path, p->seed & ~REVERSE);
    if (p->resume && compare_rank(key, path, p->cursor, h->last, p->seed) <= 0)
        return;
    if (!p->choice[0] || compare_rank(key, path, p->best, p->choice, p->seed) < 0) {
        p->best = key;
        memcpy(p->choice, path, strlen(path) + 1);
    }
    if (!p->resume && g_avoid_repeat &&
        (!p->other[0] || compare_rank(key, path, p->opposite, p->other, p->seed) > 0)) {
        p->opposite = key;
        memcpy(p->other, path, strlen(path) + 1);
    }
}

static int scan_theme_dir(const char *dir, ThemePick *p, const History *h)
{
    int old = pspSdkSetK1(0);
    SceUID fd = sceIoDopen(dir);
    if (fd < 0) {
        pspSdkSetK1(old);
        log_line("scan: %s unavailable (%08X)", dir, fd);
        return 0; /* ef0 is optional, as is the Go's memory card. */
    }
    SceIoDirent ent;
    int r;
    for (;;) {
        memset(&ent, 0, sizeof(ent));
        r = sceIoDread(fd, &ent);
        if (r <= 0) break;
        ent.d_name[sizeof(ent.d_name) - 1] = 0;
        if (!(ent.d_stat.st_attr & FIO_SO_IFDIR) &&
            ent.d_stat.st_size >= 320 && ent.d_stat.st_size <= 4*1024*1024 &&
            !strchr(ent.d_name,'/') && !strchr(ent.d_name,'\\') &&
            !strchr(ent.d_name,':') && !strchr(ent.d_name,'\n') && !strchr(ent.d_name,'\r') &&
            ends_with_ptf(ent.d_name)) {
            char path[MAX_PATH_LEN];
            if (join_path(path, sizeof(path), dir, ent.d_name) == 0)
                consider_theme(p, path, h);
        }
    }
    if (sceIoDclose(fd) < 0) r = -1;
    pspSdkSetK1(old);
    return r;
}

static int pick_theme(ThemePick *p, const History *h)
{
    char card_themes[] = "xx0:/PSP/THEME";
    set_volume(card_themes, 0);
    int resume = g_shuffle && h->resume;
    for (;;) {
        memset(p, 0, sizeof(*p));
        p->resume = resume;
        if (g_shuffle) {
            p->seed = resume ? h->seed : sceKernelUtilsMt19937UInt(&g_rng);
            p->cursor = path_hash(h->last, p->seed & ~REVERSE);
        }
        if ((g_scan_ms0 && scan_theme_dir(card_themes, p, h) < 0) ||
            (g_scan_ef0 && scan_theme_dir("ef0:/PSP/THEME", p, h) < 0) ||
            !p->count) return -1;

        if (resume && !p->choice[0]) {
            resume = 0; /* End of cycle. Rescan with a fresh seed once. */
            continue;
        }
        if (g_shuffle && !resume && g_avoid_repeat && !strcmp(p->choice, h->last)) {
            p->seed ^= REVERSE;
            memcpy(p->choice, p->other, sizeof(p->choice));
        } else if (!g_shuffle && !p->choice[0]) {
            memcpy(p->choice, p->other, sizeof(p->choice));
        }
        return p->choice[0] ? 0 : -1;
    }
}

/* Cache names fit the 34 visible bytes in the original XMB path. Never
 * derive the destination from the theme or from an entry in last_theme.txt. */
#define MAX_PTF (4u * 1024u * 1024u)
#define BAD_PTF 1
#define MISSING 0x80010002u
#define UNSUPPORTED 0x80010086u
#define HASH_INIT 2166136261u
#define CACHE_MAGIC 0x33435450u
typedef struct { u32 bytes, hash; } Stamp;
typedef struct {
    u32 magic, active, pending, generation, blocked, blocked_hash;
    Stamp file[2];
    u32 path_id[2];
    u32 check;
} Cache;
_Static_assert(sizeof(Cache) == 52, "cache layout");
static Cache cache, disk;
static int disk_record;
static char index_name[MAX_PATH_LEN], alias[2][PATH_BYTES];
static char selected[MAX_PATH_LEN];
static u32 selected_seed;
static unsigned slot, available, began;
static int changing;
static int status(const char *path, SceIoStat *st)
{
    memset(st,0,sizeof(*st));
    int r = sceIoGetstat(path,st);
    if ((u32)r == MISSING) return 0;
    if (r < 0 || (st->st_attr & FIO_SO_IFDIR) || FIO_S_ISDIR(st->st_mode) ||
        ((st->st_mode & FIO_S_IFMT) && !FIO_S_ISREG(st->st_mode))) return -1;
    return 1;
}

static u32 sum_bytes(u32 hash, const void *buf, unsigned n)
{
    const unsigned char *p = buf;
    while (n--) hash = (hash ^ *p++) * 16777619u;
    return hash;
}

static int read_exact(int fd, void *data, unsigned n)
{
    unsigned char *out = data;
    while (n) {
        int got = sceIoRead(fd,out,n);
        if (got <= 0 || (unsigned)got > n) return -1;
        out += got;
        n -= got;
    }
    return 0;
}

static int valid_record(const Cache *c)
{
    return c->magic == CACHE_MAGIC && c->active <= 2 && c->pending <= 2 &&
           sum_bytes(HASH_INIT,c,sizeof(*c)-sizeof(c->check)) == c->check;
}

/* Each update goes to the older half. If a write tears, the previous
 * checked record remains usable. Unknown files never authorize an edit. */
static int read_index(Cache *c)
{
    Cache pair[2];
    int n;
    int r=read_small(index_name,pair,sizeof(pair),&n);
    if (r<=0) return r;
    int first=n>=(int)sizeof(Cache) && valid_record(pair);
    int second=n==(int)sizeof(pair) && valid_record(pair+1);
    if (!first && !second) return -1;
    if (first && second && pair[0].generation+1 != pair[1].generation &&
        pair[1].generation+1 != pair[0].generation) return -1;
    int i=second && (!first || pair[0].generation+1 == pair[1].generation);
    memcpy(c,pair+i,sizeof(*c));
    return i+1;
}

static int create_output(const char *path, int exists)
{
    if (exists) return sceIoOpen(path,PSP_O_WRONLY | PSP_O_TRUNC,0777);
    int fd = sceIoOpen(path,PSP_O_WRONLY | PSP_O_CREAT | PSP_O_EXCL,0777);
    if ((u32)fd == UNSUPPORTED) {
        SceIoStat st;
        if (status(path,&st) == 0) fd = sceIoOpen(path,PSP_O_WRONLY | PSP_O_CREAT,0777);
    }
    return fd;
}

static int index_unchanged(void)
{
    Cache cur;
    return read_index(&cur) == disk_record &&
           (!disk_record || !memcmp(&cur,&disk,sizeof(cur)));
}

static int save_index(void)
{
    if (!index_unchanged()) return -1;
    cache.generation=disk_record ? disk.generation+1 : 1;
    cache.check = sum_bytes(HASH_INIT,&cache,sizeof(cache)-sizeof(cache.check));
    int fd=disk_record ? sceIoOpen(index_name,PSP_O_WRONLY,0) : create_output(index_name,0);
    if (fd < 0) return -1;
    int target=disk_record==1 ? 2 : 1;
    int offset=target==2 ? (int)sizeof(Cache) : 0;
    int r=0;
    if (offset && sceIoLseek32(fd,offset,PSP_SEEK_SET)!=offset) r=-1;
    if (!r) r=write_all(fd,&cache,sizeof(cache));
    if (sceIoClose(fd)<0) r=-1;
    Cache verify;
    if (read_index(&verify)!=target || memcmp(&cache,&verify,sizeof(cache))) {
        /* Remove a failed first creation only while it is still our prefix. */
        int n;
        if (!disk_record && read_small(index_name,&verify,sizeof(verify),&n)==1 &&
            n<(int)sizeof(verify) && !memcmp(&cache,&verify,n)) sceIoRemove(index_name);
        return -1;
    }
    memcpy(&disk,&verify,sizeof(disk));
    disk_record=target;
    if (r<0) return -1;
    return 0;
}

static int cache_init(void)
{
    if (join_path(index_name,sizeof(index_name),g_base_dir,"P19.idx")) return -1;
    for (int i=0;i<2;++i) {
        const char *leaf = i ? "P19.B" : "P19.A";
        size_t n = strlen(g_base_dir);
        if (n > 28) leaf = n <= 30 ? (i ? "19B" : "19A") : (i ? "B" : "A");
        memset(alias[i],0,PATH_BYTES);
        if (join_path(alias[i],PATH_BYTES,g_base_dir,leaf)) return -1;
    }
    memset(&cache,0,sizeof(cache));
    disk_record = read_index(&disk);
    if (disk_record < 0) return -1;
    if (disk_record) memcpy(&cache,&disk,sizeof(cache));
    else cache.magic = CACHE_MAGIC;
    if (cache.pending) {
        /* Give the installed theme a clean start. A repaired file with
         * different contents is eligible again even at the same path. */
        cache.blocked=cache.path_id[cache.pending-1];
        cache.blocked_hash=cache.file[cache.pending-1].hash;
        log_line("interrupted startup, skipping path id %08X",cache.blocked);
        if (cache.pending == cache.active) cache.active = 0;
        cache.pending = 0;
        save_index();
        return -1;
    }
    return 0;
}

static u32 little32(const unsigned char *p)
{
    return p[0] | ((u32)p[1]<<8) | ((u32)p[2]<<16) | ((u32)p[3]<<24);
}

/* Bound the header's offset table and each present section. A standard
 * PTF has a 256 byte prefix, then eight offsets and 32 byte section headers.
 * The contents of the images are still the responsibility of the XMB. */
static int offsets(const unsigned char *b, unsigned bytes, u32 table[9])
{
    if (bytes < 320 || !valid_prefix(b)) return 0;
    unsigned n=0;
    for (int i=0;i<8;i++) {
        unsigned at = little32(b+256+i*4);
        if (!at) continue;
        if (at < 288 || at > bytes-32 || (n && at < table[n-1]+32)) return 0;
        table[n++] = at;
    }
    table[n] = bytes;
    return (int)n;
}

/* A bad or vanished input can be skipped. An output error stops this boot.
 * Section headers can straddle the 4 KiB boundary. */
static int stream_ptf(const char *path, const char *dst, int exists, Stamp *result)
{
    SceIoStat st;
    if (status(path,&st) != 1) return BAD_PTF;
    if (st.st_size < 320 || st.st_size > MAX_PTF) return BAD_PTF;
    unsigned bytes = (unsigned)st.st_size, pos = 0;
    int fd = sceIoOpen(path, PSP_O_RDONLY,0);
    if (fd < 0) return BAD_PTF;
    int out=-1, err=0, sections=0, part=0;
    u32 table[9], hash=HASH_INIT;
    unsigned char header[12];
    while (pos < bytes) {
        unsigned len = bytes-pos;
        if (len>IO_BUFFER_SIZE) len=IO_BUFFER_SIZE;
        if (read_exact(fd,g_io_buffer,len)) { err=BAD_PTF; break; }
        if (!pos) {
            sections = offsets(g_io_buffer,bytes,table);
            if (!sections) { err=BAD_PTF; break; }
            if (dst) {
                out=create_output(dst,exists);
                if (out<0) { err=-1; break; }
            }
        }
        while (part < sections && table[part] < pos+len) {
            unsigned at=table[part];
            unsigned begin=at>pos ? at : pos;
            unsigned end=at+sizeof(header);
            if (end>pos+len) end=pos+len;
            memcpy(header+(begin-at),g_io_buffer+(begin-pos),end-begin);
            if (end<at+sizeof(header)) break;
            unsigned start=little32(header+8), amount=little32(header+4);
            if (start<at+32 || start>table[part+1] ||
                amount>table[part+1]-start) { err=BAD_PTF; break; }
            ++part;
        }
        if (err) break;
        hash=sum_bytes(hash,g_io_buffer,len);
        if (out>=0 && write_all(out,g_io_buffer,len)<0) { err=-1; break; }
        pos+=len;
    }
    if (!err && (part!=sections || sceIoRead(fd,g_io_buffer,1)!=0)) err=BAD_PTF;
    if (sceIoClose(fd)<0 && !err) err=BAD_PTF;
    if (out>=0) {
        if (sceIoClose(out)<0) err=-1;
        if (err && sceIoRemove(dst)<0) err=-1; /* only the inactive file opened above */
    }
    if (!err) { result->bytes=bytes; result->hash=hash; }
    return err;
}

static int checked(unsigned id)
{
    Stamp s;
    return cache.file[id].bytes && !stream_ptf(alias[id],NULL,0,&s) &&
           s.bytes==cache.file[id].bytes && s.hash==cache.file[id].hash;
}

static int stage_choice(void)
{
    SceIoStat st;
    slot = cache.active == 1 ? 1u : 0u;
    int exists = status(alias[slot],&st);
    if (!cache.active && exists && !cache.file[slot].bytes) {
        slot ^= 1;
        exists = status(alias[slot],&st);
    }
    /* A foreign file or a changed cache slot must never be truncated. */
    if (exists < 0 || (exists && !checked(slot))) return -1;
    Stamp s;
    int r=stream_ptf(selected,alias[slot],exists,&s);
    if (r) return r;
    cache.file[slot]=s;
    if (!checked(slot)) return -1;
    return 0;
}

static int prepare_choice(void)
{
    if (!changing) {
        if (!cache.active) return -1;
        slot=cache.active-1;
        return checked(slot) ? 0 : -1;
    }
    History h;
    if (read_history(&h)<0) { log_line("cannot read history"); return -1; }
    ThemePick p;
    /* Keep the same history cursor until a choice actually works. Bound
     * extra directory passes and never probe the whole library's contents. */
    unsigned start=sceKernelGetSystemTimeLow();
    rejected_count=0;
    while (rejected_count<MAX_CHOICES) {
        if (rejected_count && sceKernelGetSystemTimeLow()-start>=1500000u) break;
        if (pick_theme(&p,&h)<0) break;
        memcpy(selected,p.choice,strlen(p.choice)+1);
        selected_seed=p.seed;
        log_line("selected %s from %d",selected,p.count);
        u32 id=path_hash(selected,0);
        if (cache.blocked && cache.blocked==id) {
            Stamp s;
            if (stream_ptf(selected,NULL,0,&s) || s.hash==cache.blocked_hash) {
                log_line("skipping unconfirmed theme %s",selected);
                rejected[rejected_count++]=id;
                continue;
            }
        }
        int r=stage_choice();
        if (!r) cache.path_id[slot]=id;
        if (r!=BAD_PTF) return r;
        log_line("skipping invalid or unreadable theme %s",selected);
        rejected[rejected_count++]=id;
    }
    return -1;
}

static unsigned installed_layouts(void)
{
    const char *names[]={INSTALLED, ALTERNATE};
    const char *recovery[][3]={
        {"flash1:/vsh/theme/ptr18.tmp","flash1:/vsh/theme/ptr18.bak","flash1:/vsh/theme/ptr18.cpy"},
        {"flash1:/vsn/theme/ptr18.tmp","flash1:/vsn/theme/ptr18.bak","flash1:/vsn/theme/ptr18.cpy"}
    };
    unsigned layouts=0;
    SceIoStat st;
    for (int i=0;i<2;++i) {
        if (status(names[i],&st)!=1 || st.st_size<8) continue;
        for (int k=0;k<3;++k)
            if (status(recovery[i][k],&st)!=0) return 0;
        layouts|=1u<<i;
    }
    return layouts;
}

static int conflict_name(const char *s)
{
    return !strcmp(s,"PTFTest") || !strcmp(s,"cxmb") ||
           !strcmp(s,"CXMB") || !strcmp(s,"Cxmb");
}

static int conflicts(void)
{
    return sceKernelFindModuleByName("PTFTest") || sceKernelFindModuleByName("cxmb") ||
           sceKernelFindModuleByName("CXMB") || sceKernelFindModuleByName("Cxmb");
}

enum { WAITING, REDIRECTED, BAD_SEGMENT, BAD_STRINGS, CONFLICT, RESTORED, EXPIRED };
static STMOD_HANDLER previous;
static volatile unsigned listening, outcome, conflict;
static unsigned matched, vsh_time, segment_bytes;
static int registered;

/* Run only at module start. Forward the complete handler chain exactly
 * once. All file access is outside this callback, including diagnostics. */
static int starting(SceModule *m)
{
    int rc=previous ? previous(m) : 0;
    if (!listening || !m) return rc;
    conflict |= conflict_name(m->modname);
    if (strcmp(m->modname,"vsh_module")) return rc;
    listening=0;
    vsh_time=sceKernelGetSystemTimeLow()-began;
    segment_bytes=m->segmentsize[0];
    if (conflict || rc<0 || !previous) outcome=CONFLICT;
    else if (vsh_time > 8000000u) outcome=EXPIRED;
    else if (!valid_segment(m->text_addr,m->nsegment,m->segmentaddr[0],segment_bytes))
        outcome=BAD_SEGMENT;
    /* A plugin loaded since launch may have missed our start handler.
     * Recheck the module list once, before changing either XMB path. */
    else if (conflicts()) outcome=CONFLICT;
    else {
        char *p=(char *)(uintptr_t)m->text_addr;
        int r=redirect_pair(p,alias[slot],available,&matched);
        if (r) {
            sceKernelDcacheWritebackRange(p+MENU_PATH,PATH_BYTES);
            sceKernelDcacheWritebackRange(p+WALL_PATH,PATH_BYTES);
        }
        outcome=r==1 ? REDIRECTED : r<0 ? RESTORED : BAD_STRINGS;
    }
    return rc;
}

static int live_pair(void)
{
    SceModule *m=sceKernelFindModuleByName("vsh_module");
    return m && valid_segment(m->text_addr,m->nsegment,m->segmentaddr[0],m->segmentsize[0]) &&
           routed((const char *)(uintptr_t)m->text_addr,alias[slot]);
}

/* The XMB uses the same path for its whole lifetime. Only persistence
 * runs later, once ARK/PRO reports a ready system and both paths match. */
static int finish(SceSize size, void *arg)
{
    (void)size; (void)arg;
    for (int i=0;i<60;i++) {
        sceKernelDelayThread(200000);
        if (outcome && (outcome!=REDIRECTED || sceKernelGetSystemStatus()==0x20000))
            break;
    }
    listening=0;
    if (outcome==REDIRECTED) sceKernelDelayThread(1500000);
    int k1=pspSdkSetK1(0);
    int timed_out=outcome==REDIRECTED && sceKernelGetSystemStatus()!=0x20000;
    int ready=outcome==REDIRECTED && !timed_out &&
              !conflict && !conflicts() && live_pair() && checked(slot);
    log_line("route=%u segment=%08X matches=%08X time=%u us ready=%d",
             outcome,segment_bytes,matched,vsh_time,ready);
    /* If the menu never became ready after a redirect, leave the pending
     * marker intact, just as on an interruption. Do not retry in live VSH. */
    if (timed_out) log_line("XMB not ready, leaving startup unconfirmed");
    else if (index_unchanged()) {
        if (ready && changing) {
            if (save_history(selected,selected_seed)==0) {
                cache.active=slot+1;
                log_line("saved %s",selected);
            } else log_line("history write failed");
        }
        cache.pending=0;
        if (save_index()<0) log_line("cache finalization failed");
    } else log_line("cache index changed, skipping history");
    pspSdkSetK1(k1);
    sceKernelExitDeleteThread(0);
    return 0;
}

static int launch(SceSize args, void *argp)
{
    if (sceKernelInitKeyConfig()!=PSP_INIT_KEYCONFIG_VSH || conflicts()) return 1;
    derive_base_dir(args,argp);
    set_volume(g_base_dir,ascii_tolower(g_base_dir[0])=='e');
    if (select_data_dir()<0 || load_config()<0) return 1;
    unsigned api=sceKernelInitApitype();
    changing=api==PSP_INIT_APITYPE_VSH_EXITGAME ? g_change_on_game_return : g_change_on_boot;
    if (!g_change_on_boot && !g_change_on_game_return) return 1;
    log_line("PTFRandomizer 1.9-rc2 model=%d fw=%08X api=%08X change=%d",
             sceKernelGetModel(),sceKernelDevkitVersion(),api,changing);
    log_line("base=%s shuffle=%d avoid=%d ms=%d ef=%d",g_base_dir,g_shuffle,
             g_avoid_repeat,g_scan_ms0,g_scan_ef0);
    available=installed_layouts();
    if (!available || cache_init()<0) {
        log_line("skip: no installed PTF, recovery pending or cache unavailable");
        return 1;
    }
    sceKernelUtilsMt19937Init(&g_rng,sceKernelGetSystemTimeLow());
    if (prepare_choice()<0) {
        log_line("skip: no usable choice or working copy");
        return 1;
    }
    log_line("working file %s bytes=%u checksum=%08X",alias[slot],
             cache.file[slot].bytes,cache.file[slot].hash);
    int th=sceKernelCreateThread("PTFCommit",finish,0x28,0x1800,0,NULL);
    cache.pending=slot+1;
    if (th<0 || save_index()<0 || sceKernelStartThread(th,0,NULL)<0) {
        if (th>=0) sceKernelDeleteThread(th);
        cache.pending=0;
        /* Don't strand a newly checked copy without an ownership record.
         * Never discard an active slot or remove a file that has changed. */
        if (save_index()<0 && changing && index_unchanged() &&
            (!disk_record || (disk.active!=slot+1 &&
             memcmp(&cache.file[slot],&disk.file[slot],sizeof(Stamp)))) &&
            checked(slot)) sceIoRemove(alias[slot]);
        log_line("skip: could not start or save pending state");
        return 1;
    }
    began=sceKernelGetSystemTimeLow();
    unsigned intr=sceKernelCpuSuspendIntr();
    registered=1;
    previous=sctrlHENSetStartModuleHandler(starting);
    if (previous==starting) previous=NULL;
    listening=previous!=NULL;
    sceKernelCpuResumeIntr(intr);
    return 0;
}

int module_start(SceSize args, void *argp)
{
    if (registered) return 0;
    int k1=pspSdkSetK1(0);
    int ret=launch(args,argp);
    pspSdkSetK1(k1);
    return ret;
}

int module_stop(SceSize args, void *argp)
{
    (void)args; (void)argp;
    /* Newer handlers may still reference us. Only reboot can retire this chain. */
    return registered ? 1 : 0;
}
