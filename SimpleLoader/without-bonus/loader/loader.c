#include "loader.h"

Elf32_Ehdr *ehdr = NULL;
Elf32_Phdr *phdr = NULL;
int fd = -1;
void *segment_mem = NULL;
size_t file_size;
void *elf_buf = NULL;

/*
 * release memory and other cleanups
 */
// if either of them is true, respective cleanup will be done
void loader_cleanup()
{
    if (fd != -1){
        close(fd);
    }

    if (elf_buf){
        free(elf_buf);
    }

    if (segment_mem)
    {
        munmap(segment_mem, ehdr ? ehdr->e_phnum * sizeof(Elf32_Phdr) : 0);
    }
}

/*
 * Load and run the ELF executable file
 */
void load_and_run_elf(char **exe)
{
    // Load entire binary content into the memory from the ELF file.
    const char *exe_path = exe[0];

    //  Opening  ELF file
    fd = open(exe_path, O_RDONLY);
    if (fd<0)
    {
        perror("open failed");
        exit(1);
    }

    // file size
    off_t sz = lseek(fd, 0, SEEK_END);
    if (sz == -1)
    {
        perror("lseek failed");
        exit(1);
    }

    // pointer at the starting of the file
    lseek(fd, 0, SEEK_SET);

    // covert int into unsigned int
    file_size = (size_t)sz;

    //  alloacating the mem
    elf_buf = malloc(file_size);
    if (!elf_buf)
    {
        perror("malloc failed");
        exit(1);
    }

    if (read(fd, elf_buf, file_size) != file_size)
    {
        perror("read failed");
        exit(1);
    }


    // 4. Validate ELF header
    ehdr = (Elf32_Ehdr *)elf_buf;
    if (ehdr->e_ident[EI_CLASS] != ELFCLASS32){
        printf("Not a valid 32-bit ELF file\n");
        exit(1);
    }


    // Iterate through the PHDR table and find the section of PT_LOAD 

    // 5. Locate PT_LOAD segment containing entrypoint
    phdr = (Elf32_Phdr *)(elf_buf + ehdr->e_phoff);
    Elf32_Addr entry = ehdr->e_entry;
    Elf32_Phdr *load_phdr = NULL;
    for (int i = 0; i < ehdr->e_phnum; ++i)
    {
        if (phdr[i].p_type == PT_LOAD && entry >= phdr[i].p_vaddr && entry < phdr[i].p_vaddr + phdr[i].p_memsz)
        // segment should be PT_LOAD and entry of the _start should be in between of the virtual address and memsize pf PT_LOAD
        {
            load_phdr = &phdr[i];
            break;
        }
    }
    if (!load_phdr)
    {
        printf("No PT_LOAD segment contains entrypoint,It's empty\n");
        exit(1);
    }

    // 6. Allocate memory of the size "p_memsz" using mmap function 
    segment_mem = mmap(NULL,                               // kernal choosess memory address so it has been set NULL
                       load_phdr->p_memsz,                 // size of memory to allocate(size of PT_LOAD segment mem size)
                       PROT_READ | PROT_WRITE | PROT_EXEC, // Permissions: readable, writable, executable
                       MAP_PRIVATE | MAP_ANONYMOUS,        // data will be private
                       -1,
                       0);
    if (segment_mem == MAP_FAILED)
    {
        perror("mmap failed");
        exit(1);
    }

    
    memset(segment_mem, 0, load_phdr->p_memsz); // fills the entire memory block with zeros,zero initialize for bss
    //copy the segment content
    memcpy(segment_mem, elf_buf + load_phdr->p_offset, load_phdr->p_filesz);

    // 7. Calculate entrypoint address
    void *entry_addr = segment_mem + (entry - load_phdr->p_vaddr);
    // (entry - load_phdr->p_vaddr)-This gives the offset from the start of the segment.
    // entry- its like the official start address of the program.
    // entry_addr-  points to the first instruction of the ELF program in memory.

    // 8. Typecast and call _start
    int (*_start)(void) = (int (*)(void))entry_addr;
    int result = _start();
    // STATIC LAUCHER 
    printf("User _start return value = %d\n",result);
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        printf("Usage: %s <ELF Executable> \n", argv[0]);
        exit(1);
    }
    load_and_run_elf(argv + 1);
    loader_cleanup();
    return 0;
}
