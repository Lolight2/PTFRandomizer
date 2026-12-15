/*
 * PTFRandomizer - PSP VSH plugin
 *
 * Selects and installs a random PTF synchronously during VSH plugin startup,
 * before XMB can consume a mixture of old/new theme resources.
 * Scanning is deliberately non-recursive: subfolders are always ignored.
 * Designed for PSP 1000/3000 on ARK and PSP Go on PRO/Infinity.
 *
 * MIT License. See LICENSE.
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
#endif

#include <stdarg.h>

PSP_MODULE_INFO("PTFRandomizer", PSP_MODULE_KERNEL, 1, 8);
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

static void load_config(void)
{
    int old_k1 = pspSdkSetK1(0);
    SceUID fd = sceIoOpen(g_config_path, PSP_O_RDONLY, 0777);
    if (fd < 0) {
        pspSdkSetK1(old_k1);
        log_line("config: not found, using defaults");
        return;
    }

    /* No worker runs concurrently. Reuse the copy buffer to spare kernel stack. */
    char *buf = (char *)g_io_buffer;
    int len = sceIoRead(fd, buf, IO_BUFFER_SIZE - 1);
    sceIoClose(fd);
    pspSdkSetK1(old_k1);
    if (len <= 0)
        return;
    buf[len] = '\0';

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
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    char *buf = (char *)g_io_buffer;
    int n = fd < 0 ? -1 : sceIoRead(fd, buf, MAX_PATH_LEN + 32);
    if (fd >= 0 && sceIoClose(fd) < 0) n = -1;
    pspSdkSetK1(old);
    if (n < 0 && go) return -1;
    if (n <= 0) return 0;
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
        if (w <= 0) return w < 0 ? w : -1;
        p += w;
        n -= w;
    }
    return 0;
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
    int old = pspSdkSetK1(0);
    SceUID fd = sceIoOpen(g_state_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    int r = fd < 0 ? fd : write_all(fd, buf, (int)n);
    if (fd >= 0 && sceIoClose(fd) < 0) r = -1;
    pspSdkSetK1(old);
    return r;
}

typedef struct {
    u32 seed, cursor, best, opposite;
    int count, candidates, resume, check_headers;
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

/* Retry with header filtering only if the original selection was malformed. */
static int check_header(const char *path)
{
    unsigned char magic[4];
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (fd < 0) return 0;
    int n = sceIoRead(fd, magic, sizeof(magic));
    return sceIoClose(fd) >= 0 && n == 4 && valid_prefix(magic);
}

static void consider_theme(ThemePick *p, const char *path, const History *h)
{
    if (p->check_headers && !check_header(path)) return;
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
            ent.d_stat.st_size >= 8 && ends_with_ptf(ent.d_name)) {
            char path[MAX_PATH_LEN];
            if (join_path(path, sizeof(path), dir, ent.d_name) == 0)
                consider_theme(p, path, h);
        }
    }
    if (sceIoDclose(fd) < 0) r = -1;
    pspSdkSetK1(old);
    return r;
}

static int pick_theme(ThemePick *p, const History *h, int check_headers)
{
    char card_themes[] = "xx0:/PSP/THEME";
    set_volume(card_themes, 0);
    int resume = g_shuffle && h->resume;
    for (;;) {
        memset(p, 0, sizeof(*p));
        p->resume = resume;
        p->check_headers = check_headers;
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

/* Stage first. Only the ENOTSUP path may copy over an existing live file,
 * after saving and verifying its backup and recording rollback intent. */
typedef struct {
    const char *dir, *live, *tmp, *backup, *marker;
    int available, existed, selected, staged, moved, installed, copying;
} Target;

#define TARGET(d) {d, d "/custom_theme.dat", d "/ptr18.tmp", d "/ptr18.bak", d "/ptr18.cpy", 0,0,0,0,0,0,0}
#define BAD_HEADER 1

/* Distinguish a missing file from an I/O failure during recovery. */
static int file_status(const char *path)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    int r = sceIoGetstat(path, &st);
    if ((u32)r == 0x80010002u) return 0;
    if (r < 0 || (st.st_attr & FIO_SO_IFDIR)) return -1;
    return 1;
}

#define UNSUPPORTED ((int)0x80010086u)

static int failure(const char *op, const char *path, int err)
{
    log_line("install: %s %s (%08X)", op, path, (u32)err);
    return err;
}

/* Retry only the reserved temporary file, and only if still absent. */
static int open_stage(const char *path)
{
    int fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_EXCL, 0777);
    if (fd == UNSUPPORTED && file_status(path) == 0) {
        log_line("compat: exclusive create unsupported %s (%08X)", path, (u32)fd);
        fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    }
    return fd < 0 ? failure("open stage", path, fd) : fd;
}

/* All callers supply same-directory flash1 paths. Some drivers receive
 * the destination verbatim, so also try its volume-relative form. */
static int move_theme(const char *from, const char *to)
{
    int r = sceIoRename(from, to);
    if (r == UNSUPPORTED && file_status(from) == 1 && file_status(to) == 0) {
        log_line("compat: rename %s -> %s (%08X), retry rooted", from, to, (u32)r);
        r = sceIoRename(from, to + sizeof("flash1:") - 1);
    }
    if (r < 0) log_line("install: rename %s -> %s (%08X)", from, to, (u32)r);
    return r;
}

/* Bounded-memory copy and readback. With dst == NULL, just check the
 * source. A valid marker binds the previous theme to its size and checksum. */
typedef struct { u32 size, hash; } Stamp;
static int transfer(const char *src, const char *dst, Stamp *result)
{
    SceIoStat st;
    int r = sceIoGetstat(src, &st);
    if (r < 0 || st.st_size < 0 || st.st_size > 0x7FFFFFFF)
        return failure("stat", src, r < 0 ? r : -1);
    int in = sceIoOpen(src, PSP_O_RDONLY, 0777);
    if (in < 0) return failure("open", src, in);
    int out = -1;
    if (dst) {
        out = sceIoOpen(dst, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        if (out < 0) r = failure("open output", dst, out);
    }
    Stamp stamp = {0, 2166136261u};
    while (r >= 0) {
        int n = sceIoRead(in, g_io_buffer, IO_BUFFER_SIZE);
        if (!n && stamp.size == st.st_size) break;
        if (n <= 0 || stamp.size + (u32)n > st.st_size) {
            r = failure("read", src, n < 0 ? n : -1);
            break;
        }
        stamp.size += (u32)n;
        for (int j = 0; j < n; ++j) stamp.hash = (stamp.hash ^ g_io_buffer[j]) * 16777619u;
        if (dst && (r = write_all(out, g_io_buffer, n)) < 0)
            failure("write", dst, r);
    }
    int close_in = sceIoClose(in);
    int close_out = out < 0 ? 0 : sceIoClose(out);
    if (close_in < 0) return failure("close", src, close_in);
    if (close_out < 0) return failure("close", dst, close_out);
    if (r < 0) return r;
    *result = stamp;
    return 0;
}

static int verify_file(const char *path, const Stamp *expected)
{
    Stamp actual;
    int r = transfer(path, NULL, &actual);
    if (r < 0) return r;
    if (actual.size != expected->size || actual.hash != expected->hash)
        return failure("verify", path, -1);
    return 0;
}

static int copy_checked(const char *src, const char *dst, Stamp *stamp)
{
    int r = transfer(src, dst, stamp);
    return r < 0 ? r : verify_file(dst, stamp);
}

static int read_marker(Target *t, Stamp *stamp)
{
    SceIoStat st;
    if (sceIoGetstat(t->marker, &st) < 0 || st.st_size != (SceOff)sizeof(*stamp)) return -1;
    int fd = sceIoOpen(t->marker, PSP_O_RDONLY, 0777);
    if (fd < 0) return -1;
    int n = sceIoRead(fd, stamp, sizeof(*stamp));
    return sceIoClose(fd) >= 0 && n == (int)sizeof(*stamp) ? 0 : -1;
}

static int restore_copy(Target *t)
{
    Stamp saved, restored;
    if (read_marker(t, &saved) < 0 ||
        verify_file(t->backup, &saved) < 0 ||
        copy_checked(t->backup, t->live, &restored) < 0 ||
        restored.size != saved.size || restored.hash != saved.hash) return -1;
    return sceIoRemove(t->marker);
}

static int prepare_target(Target *t)
{
    t->available = directory_exists(t->dir);
    if (!t->available) return 0;
    int pending = file_status(t->marker);
    if (pending < 0 || (pending && restore_copy(t) < 0)) return -1;
    if (pending) log_line("compat: restored %s", t->live);
    t->existed = file_status(t->live);
    int backup = file_status(t->backup);
    if (t->existed < 0 || backup < 0) return -1;
    if (backup) {
        if (t->existed) {
            if (sceIoRemove(t->backup) < 0) return -1;
        } else {
            if (move_theme(t->backup, t->live) < 0) return -1;
            t->existed = 1;
        }
    }
    int tmp = file_status(t->tmp);
    if (tmp < 0 || (tmp && sceIoRemove(t->tmp) < 0)) return -1;
    return 0;
}

/* Called with K1 cleared. Stream once into one or both staging files. */
static int stage_theme(const char *src, Target *targets)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(src, &st) < 0 || st.st_size < 8) return -1;
    SceUID in = sceIoOpen(src, PSP_O_RDONLY, 0777);
    if (in < 0) return failure("open PTF", src, in);
    SceUID out[2] = {-1, -1};
    SceOff total = 0;
    int r = 0;
    while (r == 0) {
        int n = sceIoRead(in, g_io_buffer, sizeof(g_io_buffer));
        if (n <= 0) {
            r = n < 0 ? n : total == st.st_size ? 0 : -1;
            if (r) failure("read PTF", src, r);
            break;
        }
        if (total + n > st.st_size) { r = -1; break; }
        if (!total) {
            if (n < 4) { r = -1; break; }
            if (!valid_prefix(g_io_buffer)) { r = BAD_HEADER; break; }
            for (int i = 0; i < 2; ++i) {
                if (!targets[i].selected) continue;
                out[i] = open_stage(targets[i].tmp);
                if (out[i] < 0) { r = out[i]; break; }
                targets[i].staged = 1;
            }
        }
        for (int i = 0; i < 2 && !r; ++i)
            if (out[i] >= 0 && (r = write_all(out[i], g_io_buffer, n)) < 0)
                failure("write stage", targets[i].tmp, r);
        total += n;
    }
    int end = sceIoClose(in);
    if (end < 0) r = failure("close PTF", src, end);
    for (int i = 0; i < 2; ++i)
        if (out[i] >= 0 && (end = sceIoClose(out[i])) < 0)
            r = failure("close stage", targets[i].tmp, end);
    return r;
}

/* ENOTSUP only. Do not retry permissions, space or generic I/O failures.
 * A backup from an already successful live -> backup move is also usable. */
static int copy_fallback(Target *t, const char *src)
{
    Stamp saved, installed, expected;
    log_line("compat: checked copy %s", t->live);
    if (file_status(t->tmp) != 1 || file_status(t->marker) != 0 ||
        file_status(t->live) != (t->existed && !t->moved) ||
        file_status(t->backup) != t->moved) return -1;
    if (transfer(src, NULL, &expected) < 0 || expected.size < 8 ||
        verify_file(t->tmp, &expected) < 0) return failure("check staged PTF", t->tmp, -1);
    if (t->existed) {
        int r = t->moved ? transfer(t->backup, NULL, &saved) :
                           copy_checked(t->live, t->backup, &saved);
        if (r < 0) return r;
        int fd = sceIoOpen(t->marker, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        if (fd < 0) return failure("open marker", t->marker, fd);
        r = write_all(fd, &saved, sizeof(saved));
        int end = sceIoClose(fd);
        Stamp check;
        if (r < 0 || end < 0 || read_marker(t, &check) < 0 ||
            check.size != saved.size || check.hash != saved.hash) {
            sceIoRemove(t->marker);
            return failure("save marker", t->marker, r < 0 ? r : end < 0 ? end : -1);
        }
    }
    t->copying = 1;
    int r = copy_checked(t->tmp, t->live, &installed);
    if (r < 0) return r;
    return installed.size == expected.size && installed.hash == expected.hash ? 0 : -1;
}

static int install_theme(const char *src, Target *targets)
{
    int r = stage_theme(src, targets);
    for (int i = 0; i < 2 && !r; ++i) {
        Target *t = &targets[i];
        if (!t->selected) continue;
        if (t->existed) {
            r = move_theme(t->live, t->backup);
            if (r == UNSUPPORTED) {
                r = copy_fallback(t, src);
                continue;
            }
            if (r < 0) break;
            t->moved = 1;
        }
        r = move_theme(t->tmp, t->live);
        if (r == UNSUPPORTED) {
            r = copy_fallback(t, src);
            continue;
        }
        if (r < 0) break;
        t->staged = 0;
        t->installed = 1;
        r = 0;
    }

    for (int i = 0; i < 2; ++i) {
        Target *t = &targets[i];
        if (t->copying) {
            if (r) {
                int back = t->existed ? restore_copy(t) : sceIoRemove(t->live);
                if (back < 0) log_line("compat: rollback incomplete %s", t->live);
                else if (t->existed) sceIoRemove(t->backup);
            } else if (t->existed) {
                if (sceIoRemove(t->marker) < 0) {
                    log_line("compat: commit pending %s", t->marker);
                    r = -1;
                } else if (sceIoRemove(t->backup) < 0)
                    log_line("backup retained: %s", t->backup);
            }
            t->moved = 0;
        }
        if (r && t->installed && move_theme(t->live, t->tmp) >= 0) {
            t->installed = 0;
            t->staged = 1;
        }
        if (t->moved) {
            if (!r) {
                if (sceIoRemove(t->backup) < 0) log_line("backup retained: %s", t->backup);
            } else if (t->installed || move_theme(t->backup, t->live) < 0) {
                log_line("rollback incomplete: %s", t->backup);
            }
        }
        if (t->staged && sceIoRemove(t->tmp) < 0) log_line("temporary file retained: %s", t->tmp);
    }
    return r;
}

static int apply_random_theme(const char *reason)
{
    Target targets[2] = {TARGET("flash1:/vsh/theme"), TARGET("flash1:/vsn/theme")};
    int old = pspSdkSetK1(0);
    int a = prepare_target(&targets[0]);
    int b = prepare_target(&targets[1]);
    pspSdkSetK1(old);
    if (a < 0 || b < 0 || (!targets[0].available && !targets[1].available)) {
        log_line("target: unavailable or recovery failed");
        return -1;
    }
    targets[0].selected = targets[0].existed;
    targets[1].selected = targets[1].existed;
    if (!targets[0].selected && !targets[1].selected)
        targets[targets[0].available ? 0 : 1].selected = 1;

    History h;
    ThemePick p;
    if (read_history(&h) < 0) return -1;
    for (int retry = 0; retry < 2; ++retry) {
        if (pick_theme(&p, &h, retry) < 0) {
            log_line("scan failed or no eligible themes");
            return -1;
        }
        log_line("%s: selected %s from %d", reason, p.choice, p.count);
        old = pspSdkSetK1(0);
        int r = install_theme(p.choice, targets);
        pspSdkSetK1(old);
        if (r == BAD_HEADER) {
            log_line("bad PTF signature: %s", p.choice);
            continue;
        }
        if (r < 0) {
            log_line("apply failed: %08X", r);
            return r;
        }
        if (save_history(p.choice, p.seed) < 0)
            log_line("installed but failed to save shuffle progress");
        return 0;
    }
    return -1;
}

int module_start(SceSize args, void *argp)
{
    /*
     * 1.6 deliberately waited until XMB had settled and then overwrote the
     * live custom_theme.dat. That turns out to be unsafe for PTFs: XMB loads
     * some resources eagerly and others lazily, so a later overwrite can make
     * one VSH session contain icons/background/sub-icons from different PTFs.
     *
     * Since 1.7 we perform the scan and copy synchronously
     * here. The plugin loader does not continue starting XMB until the PTF is
     * complete, so every resource in the session sees one coherent file.
     *
     * CXMB must remain disabled; its custom_theme.dat write hook conflicts
     * with this plugin's normal PTF installation path.
     */
    derive_base_dir(args, argp);
    int saved_k1 = pspSdkSetK1(0);
    int selected = select_data_dir();
    pspSdkSetK1(saved_k1);
    if (selected < 0) return 0;

    sceKernelUtilsMt19937Init(&g_rng, sceKernelGetSystemTimeLow());

    load_config();

    int old_k1 = pspSdkSetK1(0);
    int apitype = sceKernelInitApitype();
    pspSdkSetK1(old_k1);

    int is_game_return = (apitype == PSP_INIT_APITYPE_VSH_EXITGAME);
    int should_change = is_game_return
        ? g_change_on_game_return
        : g_change_on_boot;

    log_line("PTFRandomizer 1.8-rc2 starting, shuffle=%d", g_shuffle);
    log_line("base: %s", g_base_dir);
    log_line("startup: apitype=%08X game_return=%d change=%d",
             apitype, is_game_return, should_change);
    log_line("config: boot=%d game_return=%d repeat=%d ms0=%d ef0=%d",
             g_change_on_boot, g_change_on_game_return,
             g_avoid_repeat, g_scan_ms0, g_scan_ef0);
    log_line("scan: direct files only; subfolders ignored");

    if (should_change) {
        int r = apply_random_theme(
            is_game_return ? "game return" : "VSH startup");
        if (r >= 0)
            log_line("startup: theme installed before XMB continues");
    } else {
        log_line("startup: keeping current theme");
    }

    return 0;
}

int module_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    return 0;
}
