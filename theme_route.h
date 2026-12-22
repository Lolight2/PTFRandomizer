/* GPL-3.0-or-later. Guarded, session-only PSP XMB data paths.
 * The two read sites were isolated in 6.60 and 6.61 by giving each of
 * four strings a distinct test path. Never search code or patch instructions. */
#ifndef PTF_ROUTE_H
#define PTF_ROUTE_H
#include <string.h>

#define INSTALLED "flash1:/vsh/theme/custom_theme.dat"
#define ALTERNATE "flash1:/vsn/theme/custom_theme.dat"
#define FACTORY "flash0:/vsh/resource/custom_theme.dat"
#define EXTRA "flash3:/custom_theme.dat"
enum {
    SEGMENT_SIZE = 0x556c0, MENU_PATH = 0x450a8, WALL_PATH = 0x45c44,
    PATH_BYTES = sizeof(INSTALLED), SHAPE_OK = 0x3ff
};
_Static_assert(sizeof(ALTERNATE) == PATH_BYTES, "layout mismatch");
_Static_assert(WALL_PATH + PATH_BYTES <= 0x45c68, "wallpaper overlap");
_Static_assert(sizeof("ms0:/seplugins/PTFRandomizer/P19.A") <= PATH_BYTES, "path too long");

static int valid_segment(unsigned text, unsigned segments, unsigned base, unsigned bytes)
{
    return segments && segments <= 4 && text == base && !(base & 3) &&
           base >= 0x08800000u && base <= 0x0c000000u - SEGMENT_SIZE &&
           bytes == SEGMENT_SIZE;
}

static unsigned shape(const char *p, int vsn)
{
#define IS(at, what) (!memcmp(p + (at), (what), sizeof(what)))
    const char *target = vsn ? ALTERNATE : INSTALLED;
    unsigned bits = (IS(0x4319c, "custom_theme_mode") << 0)
                   | (!memcmp(p + 0x431b0, target, PATH_BYTES) << 1)
                   | (!memcmp(p + 0x43d60, target, PATH_BYTES) << 2)
                   | (IS(0x45064, FACTORY) << 3)
                   | (IS(0x4508c, EXTRA) << 4)
                   | (!memcmp(p + MENU_PATH, target, PATH_BYTES) << 5)
                   | (IS(0x45c1c, FACTORY) << 6)
                   | (!memcmp(p + WALL_PATH, target, PATH_BYTES) << 7)
                   | ((vsn ? IS(0x45c68, "flash1:/vsn/theme/wallpaper.bmp")
                           : IS(0x45c68, "flash1:/vsh/theme/wallpaper.bmp")) << 8)
                   | (IS(0x45c88, EXTRA) << 9);
#undef IS
    return bits;
}

static int routed(const char *p, const char name[PATH_BYTES])
{
    return !memcmp(p + MENU_PATH, name, PATH_BYTES) &&
           !memcmp(p + WALL_PATH, name, PATH_BYTES);
}

static int redirect_pair(char *p, const char name[PATH_BYTES], unsigned available, unsigned *matched)
{
    int vsn = !memcmp(p + MENU_PATH, ALTERNATE, PATH_BYTES);
    const char *original = vsn ? ALTERNATE : INSTALLED;
    *matched = shape(p, vsn);
    if (*matched != SHAPE_OK || !(available & (1u << vsn)) ||
        name[PATH_BYTES-1] || !name[5] || name[2]!='0' || name[3]!=':' || name[4]!='/' ||
        !((name[0]=='m' && name[1]=='s') || (name[0]=='e' && name[1]=='f'))) return 0;
    memcpy(p + MENU_PATH, name, PATH_BYTES);
    memcpy(p + WALL_PATH, name, PATH_BYTES);
    if (routed(p, name)) return 1;
    memcpy(p + MENU_PATH, original, PATH_BYTES);
    memcpy(p + WALL_PATH, original, PATH_BYTES);
    return -1;
}
#endif
