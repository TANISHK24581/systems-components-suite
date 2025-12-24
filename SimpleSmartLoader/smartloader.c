#define _GNU_SOURCE
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define PAGE_SIZE 4096

typedef struct {
    Elf32_Addr vaddr;         // virtual address of segment 
    Elf32_Off offset;         // Offset  
    Elf32_Word filesz;        // Size in file 
    Elf32_Word memsz;         // Size in memory 
    Elf32_Word flags;         // Segment flags 
    uint32_t page_base;       // Page-aligned base address of segment 
    int npages;               // Total pages in segment 
    unsigned char *loaded;    // Bitmap for pages loaded 
} segment_t;

static segment_t *segments = NULL;
static int nsegments = 0;
static int exe_fd = -1;
static Elf32_Addr entry_point = 0;


static unsigned long total_page_faults = 0;
static unsigned long total_page_allocs = 0;
static unsigned long total_internal_frag_bytes = 0;

// Convert ELF flags to mmap protections 
static int prot_from_flags(Elf32_Word f) {
    int prot = 0;
    if (f & PF_R) prot |= PROT_READ;
    if (f & PF_W) prot |= PROT_WRITE;
    if (f & PF_X) prot |= PROT_EXEC;
    return prot;
}

static inline uint32_t page_start(uint32_t addr) {
    return addr & ~(PAGE_SIZE - 1);
}

// Find which segment an address belongs to 
static int find_segment(uint32_t addr) {
    for (int i = 0; i < nsegments; i++) {
        uint32_t seg_start = segments[i].vaddr;
        uint32_t seg_end = seg_start + segments[i].memsz;
        if (addr >= seg_start && addr < seg_end)
            return i;
    }
    return -1;
}

// page-fault handler 
static void segv_handler(int sig, siginfo_t *si, void *ctx) {
    (void)sig;
    (void)ctx;
    uint32_t fault_addr = (uint32_t)(uintptr_t)si->si_addr;

    int idx = find_segment(fault_addr);
    if (idx < 0) {
        fprintf(stderr, "Invalid memory access at 0x%x. Terminating.\n", fault_addr);
        signal(SIGSEGV, SIG_DFL);
        raise(SIGSEGV);
        return;
    }

    total_page_faults++;

    segment_t *seg = &segments[idx];
    uint32_t page_addr = page_start(fault_addr);
    uint32_t page_idx = (page_addr - seg->page_base) / PAGE_SIZE;

    if (page_idx >= (uint32_t)seg->npages) {
        fprintf(stderr, "Access outside segment bounds (0x%x)\n", fault_addr);
        signal(SIGSEGV, SIG_DFL);
        raise(SIGSEGV);
        return;
    }

    // If already loaded, likely a write to read-only region 
    if (seg->loaded[page_idx]) {
        fprintf(stderr, "Protection fault at 0x%x (page already loaded)\n", fault_addr);
        signal(SIGSEGV, SIG_DFL);
        raise(SIGSEGV);
        return;
    }

    // Map one page at faulting address 
    void *mapped = mmap((void*)(uintptr_t)page_addr, PAGE_SIZE,
                        PROT_READ | PROT_WRITE | PROT_EXEC,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    if (mapped == MAP_FAILED) {
        perror("mmap");
        exit(EXIT_FAILURE);
    }

    // Offset inside segment 
    uint32_t seg_off = page_addr - seg->vaddr;
    off_t file_off = seg->offset + seg_off;

    
    if (seg_off < seg->filesz) {
        uint32_t remain = seg->filesz - seg_off;
        uint32_t bytes_from_file = remain < PAGE_SIZE ? remain : PAGE_SIZE;

        ssize_t r = pread(exe_fd, mapped, bytes_from_file, file_off);
        if (r < 0) {
            perror("pread");
            exit(EXIT_FAILURE);
        }

        if ((uint32_t)r < PAGE_SIZE)
            memset((char*)mapped + r, 0, PAGE_SIZE - r);
    } else {
        memset(mapped, 0, PAGE_SIZE);
    }

   
    uint32_t bytes_in_mem = 0;
    if (seg_off < seg->memsz) {
        uint32_t remain = seg->memsz - seg_off;
        bytes_in_mem = remain < PAGE_SIZE ? remain : PAGE_SIZE;
    }

    total_internal_frag_bytes += (PAGE_SIZE - bytes_in_mem);
    total_page_allocs++;
    seg->loaded[page_idx] = 1;

    
    int prot = prot_from_flags(seg->flags);
    if (mprotect(mapped, PAGE_SIZE, prot) < 0) {
        perror("mprotect");
        exit(EXIT_FAILURE);
    }
}


static int parse_elf(const char *path) {
    exe_fd = open(path, O_RDONLY);
    if (exe_fd < 0) {
        perror("open");
        return -1;
    }

    Elf32_Ehdr eh;
    if (pread(exe_fd, &eh, sizeof(eh), 0) != sizeof(eh)) {
        perror("pread ELF header");
        return -1;
    }

    if (memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 || eh.e_ident[EI_CLASS] != ELFCLASS32) {
        fprintf(stderr, "Not a valid 32-bit ELF executable\n");
        return -1;
    }

    Elf32_Phdr *phdrs = malloc(eh.e_phnum * sizeof(Elf32_Phdr));
    if (!phdrs) {
        perror("malloc");
        return -1;
    }

    if (pread(exe_fd, phdrs, eh.e_phnum * sizeof(Elf32_Phdr), eh.e_phoff)
        != (ssize_t)(eh.e_phnum * sizeof(Elf32_Phdr))) {
        perror("pread phdrs");
        free(phdrs);
        return -1;
    }

    // Count PT_LOAD segments 
    nsegments = 0;
    for (int i = 0; i < eh.e_phnum; i++)
        if (phdrs[i].p_type == PT_LOAD)
            nsegments++;

    segments = calloc(nsegments, sizeof(segment_t));
    if (!segments) {
        perror("calloc");
        free(phdrs);
        return -1;
    }

    int s = 0;
    for (int i = 0; i < eh.e_phnum; i++) {
        if (phdrs[i].p_type != PT_LOAD) continue;

        segments[s].vaddr = phdrs[i].p_vaddr;
        segments[s].offset = phdrs[i].p_offset;
        segments[s].filesz = phdrs[i].p_filesz;
        segments[s].memsz = phdrs[i].p_memsz;
        segments[s].flags = phdrs[i].p_flags;

        segments[s].page_base = page_start(segments[s].vaddr);
        uint32_t end = page_start(segments[s].vaddr + segments[s].memsz - 1);
        segments[s].npages = ((end - segments[s].page_base) / PAGE_SIZE) + 1;

        segments[s].loaded = calloc(segments[s].npages, 1);
        if (!segments[s].loaded) {
            perror("calloc loaded");
            free(phdrs);
            return -1;
        }
        s++;
    }

    entry_point = eh.e_entry;
    free(phdrs);
    return 0;
}


static void report(void) {
    double frag_kb = total_internal_frag_bytes / 1024.0;
    fprintf(stderr, "\n====== SimpleSmartLoader Report ======\n");
    fprintf(stderr, "Total page faults handled:     %lu\n", total_page_faults);
    fprintf(stderr, "Total page allocations done:   %lu\n", total_page_allocs);
    fprintf(stderr, "Total internal fragmentation:  %.3f KB\n", frag_kb);
    fprintf(stderr, "=====================================\n");

    for (int i = 0; i < nsegments; i++)
        free(segments[i].loaded);
    free(segments);
    if (exe_fd >= 0) close(exe_fd);
}

// Program entrypoint 
typedef int (*entry_t)(void);

int main(int argc, char **argv, char **envp) {
    (void)envp;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s <elf32-executable>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (parse_elf(argv[1]) < 0) {
        fprintf(stderr, "Failed to parse ELF executable.\n");
        return EXIT_FAILURE;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = segv_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;

    if (sigaction(SIGSEGV, &sa, NULL) < 0) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    atexit(report);

    fprintf(stderr, "Transferring control to entrypoint: 0x%08x\n", entry_point);
    entry_t entry = (entry_t)(uintptr_t)entry_point;

    int result = entry();
    fprintf(stderr, "Program returned %d\n", result);
    return 0;
}
