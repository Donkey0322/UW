#include "types.h"
#include "defs.h"
#include "param.h"
#include "stat.h"
#include "mmu.h"
#include "proc.h"
#include "fs.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "fcntl.h"

#include "memlayout.h"
#include "wmap.h"

// ====================================================================
// Function Declarations
// ====================================================================

int validate_input(uint addr, int length, int flags, int fd, struct file *f);
struct mmap_region *fix_addr_place_mmap(struct proc *proc, uint addr, int length, int flags);
struct mmap_region *find_addr_place_mmap(struct proc *proc, int length, int flags);
struct mmap_region *find_unused_mmap(struct proc *proc);
void init_one_mmap(struct mmap_region *mmap);
void init_mmaps(struct proc *proc);
uint get_physical_page(struct proc *p, uint va, pte_t **pte);
int count_loaded_pages(struct proc *p, uint start, uint end);
int write_to_file(struct file *f, uint va, int offset, int n_bytes);
int remove_map(uint addr);

// ====================================================================
// System Calls
// ====================================================================

/**
 * @brief System call to create a new memory mapping in the process's address space.
 *
 * @return Returns the starting address of the mapping if successful, or FAILED if an error occurs.
 */
int sys_wmap(void)
{
    uint addr;
    int length, flags;
    int fd;
    struct file *f;
    // Integer arguements
    if (argint(0, (int *)&addr) < 0 || argint(1, &length) < 0 || argint(2, &flags) < 0)
    {
        cprintf("wmap arg ERROR: size or flags\n");
        return FAILED;
    }
    // File descriptor arguement
    if (argfd(3, &fd, &f) < 0)
    {
        fd = -1;
        f = 0;
    }
    else
    {
        // NOTE: without filedup(), if the file is closed before pgfault handler
        // reads the file, xv6 will panic. Close it in munmap in case of full unmapping.
        f = filedup(f);
    }

    // Validate input
    if (validate_input(addr, length, flags, fd, f) < 0)
    {
        cprintf("wmap ERROR: invalid input\n");
        return FAILED;
    }

    // TODO: implement your memory mapping

    return 0;
}

/**
 * @brief System call to remove an existing memory mapping from the process's address space.
 *
 * @return Returns 0 on success, or FAILED if an error occurs.
 */
int sys_wunmap(void)
{
    uint addr;
    // validate input
    if (argint(0, (int *)&addr) < 0)
    {
        cprintf("wunmap arg ERROR: addr\n");
        return FAILED;
    }
    if (addr % PGSIZE != 0)
    {
        cprintf("wunmap ERROR: addr not page aligned\n");
        return FAILED;
    }

    if (remove_map(addr) < 0)
    {
        cprintf("wunmap ERROR: unmap failed\n");
        return FAILED;
    }

    // TODO: implement your unmap here

    return 0;
}

/**
 * @brief System call to partially remove a part of existing memory mapping from the process's address space.
 *
 * @return Returns 0 on success, or FAILED if an error occurs.
 */
int sys_wpunmap(void)
{
    uint addr;
    int length;
    // validate input
    if (argint(0, (int *)&addr) < 0 || argint(1, &length) < 0)
    {
        cprintf("wpunmap arg ERROR: size or flags\n");
        return FAILED;
    }
    if ((addr + length) % PGSIZE != 0)
    {
        cprintf("wpunmap ERROR: partial unmap addr end not page aligned\n");
        return FAILED;
    }
    if (length <= 0)
    {
        cprintf("wpunmap ERROR: partial unmap length <= 0\n");
        return FAILED;
    }

    // TODO: implement your partial unmap here

    return 0;
}

/**
 * @brief System call to retrieve detailed information about all memory mappings in the process's address space.
 *
 * @return Returns 0 on success, or FAILED if an error occurs.
 */
int sys_getwmapinfo(void)
{
    struct wmapinfo *info;
    if (argptr(0, (void *)&info, sizeof(*info)) < 0)
    {
        cprintf("getwmapinfo arg ERROR\n");
        return FAILED;
    }

    // TODO: get mmap information into the buffer

    return 0;
}

/**
 * @brief System call to retrieve information about the current page directory.
 *
 * @return Returns 0 on success, or FAILED if an error occurs.
 */
int sys_getpgdirinfo(void)
{
    struct pgdirinfo *info;
    if (argptr(0, (void *)&info, sizeof(*info)) < 0)
    {
        return FAILED;
    }

    // TODO: get page directory information into the buffer

    return 0;
}

// ====================================================================
// Functions related to wmap
// ====================================================================

/**
 * @brief validates input parameters for memory mapping.
 *
 * @return 0 if input is valid, or a negative error code if validation fails.
 */
int validate_input(uint addr, int length, int flags, int fd, struct file *f)
{
    return 0;
}

/**
 * @brief searches for an unused mmap structure in the process's mmap list
 * and returns a pointer to it.
 *
 * @return Pointer to the unused mmap structure if found, or NULL if not found.
 */
struct mmap_region *find_unused_mmap(struct proc *proc)
{
    return (struct mmap_region *)0;
}

/**
 * @brief places an mmap structure in the process's mmap list at a fixed address
 * if the address is available and does not overlap with existing mappings.
 *
 * @param addr The fixed address for the mapping.
 * @param length The length of the mapping.
 * @return Pointer to the placed mmap structure if successful, or NULL if failed.
 */
struct mmap_region *fix_addr_place_mmap(struct proc *proc, uint addr, int length, int flags)
{
    return (struct mmap_region *)0;
}

/**
 * @brief finds a suitable address for the mapping and places an mmap structure
 * in the process's mmap list.
 *
 * @param length The length of the mapping.
 * @return Pointer to the placed mmap structure if successful, or NULL if failed.
 */
struct mmap_region *find_addr_place_mmap(struct proc *proc, int length, int flags)
{
    return (struct mmap_region *)0;
}

// ====================================================================
// Functions related to unmapping
// ====================================================================

/**
 * @brief removes a memory mapping at a given virtual address from the process's
 * address space. It deallocates physical pages if necessary, decrements reference counts,
 * and updates the process's memory mapping list.
 *
 * @param addr The virtual address of the memory mapping to remove.
 * @return 0 if successful, or a negative error code if an error occurs.
 */
int remove_map(uint addr)
{
    return 0;
}

/**
 * @brief writes the contents of a memory region to a file at the specified offset.
 *
 * @return The number of bytes written if successful, or -1 if an error occurs.
 */
int write_to_file(struct file *f, uint va, int offset, int n_bytes)
{
    int r;
    int max = ((MAXOPBLOCKS - 1 - 1 - 2) / 2) * 512;
    int i = 0;
    while (i < n_bytes)
    {
        int n1 = n_bytes - i;
        if (n1 > max)
            n1 = max;
        begin_op();
        ilock(f->ip);
        if ((r = writei(f->ip, (char *)va + i, offset, n1)) > 0)
            offset += r;
        iunlock(f->ip);
        end_op();

        if (r < 0)
            break;
        if (r != n1)
            panic("wmap: short filewrite");
        i += r;
    }
    r = (i == n_bytes ? n_bytes : -1);
    return r;
}

// ====================================================================
// Common Functions
// ====================================================================

/**
 * @brief resets the fields of an mmap_region struct to their default values.
 *
 * @param mmap Pointer to the mmap_region struct to reset.
 */
void init_one_mmap(struct mmap_region *mmap)
{
    mmap->addr = -1;
    mmap->length = -1;
    mmap->flags = -1;
    mmap->fd = -1;
    mmap->f = 0;
    mmap->refcnt = 0;
    mmap->n_loaded_pages = 0;
    mmap->next = 0;
}

/**
 * @brief initializes memory maps for a process by resetting its mmap structures.
 *
 * @param proc Pointer to the process structure to initialize.
 */
void init_mmaps(struct proc *proc)
{
}

/**
 * @brief retrieves the physical address of a page from its virtual address in the process's address space.
 *
 * @param va Virtual address of the page.
 * @param pte Pointer to the page table entry. this will be updated with the address of the page table entry.
 * @return Physical address of the page if found, or 0 if not found.
 */
uint get_physical_page(struct proc *p, uint va, pte_t **pte)
{
    return 0;
}

/**
 * @brief find the loaded pages number of a virtual address range
 *
 * @param start Virtual address start.
 * @param end Virtual address end.
 * @return number of loaded pages.
 */
int count_loaded_pages(struct proc *p, uint start, uint end)
{
    return 0;
}

// ====================================================================
// Functions related to demand allocation
// ====================================================================

/**
 * @brief This function is called when a page fault occurs. It allocates a physical page,
 * maps it to the corresponding virtual address, and reads content from a file if necessary.
 *
 * @param pgflt_vaddr The virtual address that caused the page fault.
 * @return Returns 0 on success, or FAILED if an error occurs.
 */
int handle_page_fault(uint pgflt_vaddr)
{
    return 0;
}

// ====================================================================
// Functions related to fork
// ====================================================================

/**
 * @brief copies memory mappings from the parent process to the child process.
 * It also copies the physical pages if the memory mapping is MAP_PRIVATE.
 * It also increments the reference count of the memory mapping if it is MAP_SHARED.
 *
 * @return Returns 0 on success, or FAILED if an error occurs.
 */
int copy_maps(struct proc *parent, struct proc *child)
{
    return 0;
}

// ====================================================================
// Functions related to exit
// ====================================================================

/**
 * @brief deletes memory mappings of a process during its exit.
 * It removes mappings with zero reference count and resets the mmap_region struct.
 *
 * @return Returns 0 on success, or FAILED if an error occurs.
 */
int delete_mmaps(struct proc *curproc)
{
    return 0;
}