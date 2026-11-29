#ifndef SML_GDI_POLICY_H
#define SML_GDI_POLICY_H
#include <stdbool.h>
typedef enum { GDI_AUTO, GDI_DIRECT, GDI_CACHED } GdiMode;
/* Modern memory-DIB measurements favor direct 8-bit sources and caching
 * 32-bit sources on 15/16-bit destinations. The user can override this
 * conservative heuristic on a real legacy display driver. */
static inline bool gdi_should_cache(GdiMode mode, unsigned source_bits, unsigned display_bits) {
    if (display_bits < 15 || mode == GDI_DIRECT) return false;
    return mode == GDI_CACHED || (source_bits == 32 && display_bits <= 16);
}
#endif
