#include <3ds.h>
#include <source_port/old_heap.h>

extern void __real___system_allocateHeaps(void);

u32 source_old_commit_limit, source_old_commit_used;

void __wrap___system_allocateHeaps(void) {
    // Query the process, independent of how the title was launched.
    if (OS_KernelConfig->app_memtype < 6) {
        Handle limit = 0;
        ResourceLimitType commit = RESLIMIT_COMMIT;
        s64 maximum = 0, used = 0;
        if (R_SUCCEEDED(svcGetResourceLimit(&limit, CUR_PROCESS_HANDLE))) {
            const Result max_result = svcGetResourceLimitLimitValues(&maximum, limit, &commit, 1);
            const Result used_result = svcGetResourceLimitCurrentValues(&used, limit, &commit, 1);
            svcCloseHandle(limit);
            if (R_SUCCEEDED(max_result) && R_SUCCEEDED(used_result) && maximum >= used && used >= 0) {
                source_old_commit_limit = (u32)maximum;
                source_old_commit_used = (u32)used;
                const SourceOldHeaps heaps = source_old_heaps(maximum, used);
                if (heaps.app) {
                    extern u32 __ctru_heap_size, __ctru_linear_heap_size;
                    __ctru_heap_size = heaps.app;
                    __ctru_linear_heap_size = heaps.linear;
                }
            }
        }
    }
#ifdef __3DS__
    // The 178 MiB application region can exceed
    // libctru's virtual address window for the ordinary heap.
    else if (!envGetHeapSize() && !envGetLinearHeapSize()) {
        const u32 cap = OS_HEAP_AREA_END - OS_HEAP_AREA_BEGIN;
        Handle limit;
        if (osGetMemRegionSize(MEMREGION_APPLICATION)>cap+32u*1024*1024 &&
            R_SUCCEEDED(svcGetResourceLimit(&limit,CUR_PROCESS_HANDLE))) {
            ResourceLimitType field = RESLIMIT_COMMIT;
            s64 total = 0, used = 0;
            if (R_SUCCEEDED(svcGetResourceLimitLimitValues(&total,limit,&field,1)) &&
                R_SUCCEEDED(svcGetResourceLimitCurrentValues(&used,limit,&field,1)) &&
                total-used>cap+32u*1024*1024) {
                extern u32 __ctru_heap_size;
                __ctru_heap_size=cap;
            }
            svcCloseHandle(limit);
        }
    }
#endif
    __real___system_allocateHeaps();
}
