#include "platform.h"

#if defined(_WIN32)

#include <windows.h>

size_t platform_get_page_size(void) {
    SYSTEM_INFO sysinfo;
    GetSystemInfo(&sysinfo);
    
    return (size_t)sysinfo.dwPageSize;
}

void *platform_memory_reserve(size_t size) {
    return VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
}

bool platform_memory_commit(void *ptr, size_t size) {
    return VirtualAlloc(ptr, size, MEM_COMMIT, PAGE_READWRITE) != NULL;
}

bool platform_memory_decommit(void *ptr, size_t size) {
    return VirtualFree(ptr, size, MEM_DECOMMIT) != 0;
}

bool platform_memory_release(void *ptr, size_t size) {
    (void)size;
    return VirtualFree(ptr, 0, MEM_RELEASE) != 0;
}

#elif defined(__unix__) || defined(__APPLE__)

#include <sys/mman.h>
#include <unistd.h>

#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif

size_t platform_get_page_size(void) {
    long size = sysconf(_SC_PAGESIZE);

    return size > 0 ? (size_t)size : 0;
}

void *platform_memory_reserve(size_t size) {
    void *p = mmap(NULL, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}

bool platform_memory_commit(void *ptr, size_t size) {
    return mprotect(ptr, size, PROT_READ | PROT_WRITE) == 0;
}

bool platform_memory_decommit(void *ptr, size_t size) {
    if (madvise(ptr, size, MADV_DONTNEED) != 0) return false;
    return mprotect(ptr, size, PROT_NONE) == 0;
}

bool platform_memory_release(void *ptr, size_t size) {
    return munmap(ptr, size) == 0;
}

#else
#error "Unsupported platform"
#endif