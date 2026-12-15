/* EPM: clib4's memcpy gives wrong results when source and destination overlap. That is
   undefined in C, but code written on Linux (where it happens to work) sometimes does it:
   libde265 (HEIC) and Qt's GIF animation reader did, and pictures came out garbled.
   The program is linked with -Wl,--wrap=memcpy, so every memcpy comes here and uses
   memmove, which handles overlap correctly. */
#include <string.h>
void *__wrap_memcpy(void *dst, const void *src, size_t n)
{
    return memmove(dst, src, n);
}
