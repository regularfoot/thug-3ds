#pragma once
#include <stdint.h>

enum {
    SOURCE_OLD_LINEAR_BYTES = 7424 * 1024,
    SOURCE_OLD_APP_CAP_BYTES = 36096 * 1024
};

// libctru commits whole pages. Leave the original linear budget available for
// graphics and audio even when a larger executable consumes a few more pages.
static inline uint32_t source_old_app_heap_size(int64_t available_bytes) {
    if (available_bytes <= 2 * SOURCE_OLD_LINEAR_BYTES) return 0;
    int64_t remaining = available_bytes & ~INT64_C(4095);
    int64_t app = remaining - SOURCE_OLD_LINEAR_BYTES;
    return app < SOURCE_OLD_APP_CAP_BYTES ? (uint32_t)app : SOURCE_OLD_APP_CAP_BYTES;
}

// Extra pages are optional. An ordinary launch keeps the hardware-tested
// split even if an emulator advertises more space after mapping the image.
typedef struct SourceOldHeaps { uint32_t app, linear; } SourceOldHeaps;
static inline SourceOldHeaps source_old_heaps(int64_t maximum, int64_t used) {
    SourceOldHeaps result = {0, 0};
    if (used < 0 || maximum <= used) return result;
    const int64_t available = maximum - used;
    result.app = source_old_app_heap_size(available);
    if (!result.app) return result;
    result.linear = SOURCE_OLD_LINEAR_BYTES;
    const int64_t mib = 1024 * 1024;
    if (maximum <= 64 * mib) return result;
    // Bound the increment by both the granted extension and the actual
    // uncommitted pages. Keep 512 KiB free and grow in 1 MiB pairs.
    int64_t extra = available - result.app - result.linear - mib/2;
    if (extra > maximum - 64 * mib) extra = maximum - 64 * mib;
    if (extra > 16 * mib) extra = 16 * mib;
    if (extra >= 2 * mib) {
        const uint32_t pairs = (uint32_t)(extra/(2*mib));
        const uint32_t gpu = pairs < 6 ? pairs : 6;
        result.app += (2*pairs-gpu)*1024*1024;
        result.linear += gpu*1024*1024;
    }
    return result;
}
