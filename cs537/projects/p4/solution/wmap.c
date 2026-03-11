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
#include "x86.h"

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
        if (f)
            fileclose(f);
        cprintf("wmap ERROR: invalid input\n");
        return FAILED;
    }

    struct proc *p = myproc();
    struct mmap_region *mmap;

    if (flags & MAP_FIXED)
        mmap = fix_addr_place_mmap(p, addr, length, flags);
    else
        mmap = find_addr_place_mmap(p, length, flags);

    if (mmap == 0) // failed to find a suitable address or insert the mmap structure
    {
        if (f)
            fileclose(f);
        return FAILED;
    }

    mmap->fd = fd;
    mmap->f = f;
    mmap->refcnt = 0;
    mmap->n_loaded_pages = 0;
    return mmap->addr;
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

    return 0;
}

/**
 * @brief System call to partially remove a part of existing memory mapping from the process's address space.
 *
 * @return Returns 0 on success, or FAILED if an error occurs.
 */
int sys_wpunmap(void)
{
    uint addr, end;
    uint va, pa;
    int length;
    struct mmap_region *current;
    pte_t *pte;

    if (argint(0, (int *)&addr) < 0 || argint(1, &length) < 0)
    {
        cprintf("wpunmap arg ERROR: size or flags\n");
        return FAILED;
    }
    if (length <= 0)
    {
        cprintf("wpunmap ERROR: partial unmap length <= 0\n");
        return FAILED;
    }

    end = addr + length;
    if (end < addr)
    {
        cprintf("wpunmap ERROR: overflow\n");
        return FAILED;
    }

    if (end % PGSIZE != 0)
    {
        cprintf("wpunmap ERROR: partial unmap addr end not page aligned\n");
        return FAILED;
    }

    struct proc *proc = myproc();

    // find the mmap region that fully contains [addr, end)
    current = proc->mmap_head;
    while (current)
    {
        if (addr >= current->addr && end <= current->addr + current->length)
            break;
        current = current->next;
    }

    if (current == 0)
    {
        cprintf("wpunmap ERROR: no containing mmap region\n");
        return FAILED;
    }

    // partial unmap only allowed for MAP_PRIVATE | MAP_ANONYMOUS
    if (!(current->flags & MAP_PRIVATE) ||
        !(current->flags & MAP_ANONYMOUS) ||
        (current->flags & MAP_SHARED))
    {
        cprintf("wpunmap ERROR: only MAP_PRIVATE|MAP_ANONYMOUS supported\n");
        return FAILED;
    }

    uint old_start = current->addr;
    uint old_end = current->addr + current->length;
    // if this is actually a whole-region unmap, reuse remove_map
    if (addr == old_start && end == old_end)
    {
        return remove_map(addr);
    }

    // free only fully-covered pages in [PGROUNDUP(addr), end)
    uint free_start = PGROUNDUP(addr);
    for (va = free_start; va < end; va += PGSIZE)
    {
        pa = get_physical_page(proc, va, &pte);
        if (pa != 0)
        {
            kfree(P2V(pa));
            *pte = 0;
        }
    }

    lcr3(V2P(proc->pgdir));

    // case 1: remove prefix
    if (addr == old_start)
    {
        current->addr = end;
        current->length = old_end - end;
        current->n_loaded_pages =
            count_loaded_pages(proc, current->addr, current->addr + PGROUNDUP(current->length));
        return 0;
    }

    // case 2: remove suffix
    if (end == old_end)
    {
        current->length = addr - old_start;
        current->n_loaded_pages =
            count_loaded_pages(proc, current->addr, current->addr + PGROUNDUP(current->length));
        return 0;
    }

    // case 3: remove middle -> split into two regions
    struct mmap_region *new_region = find_unused_mmap(proc);
    if (new_region == 0)
    {
        cprintf("wpunmap ERROR: no free mmap slot for split\n");
        return FAILED;
    }

    init_one_mmap(new_region);
    new_region->addr = end;
    new_region->length = old_end - end;
    new_region->flags = current->flags;
    new_region->fd = current->fd;
    new_region->f = 0;
    new_region->refcnt = 0;
    new_region->n_loaded_pages = 0;

    new_region->next = current->next;
    current->next = new_region;

    current->length = addr - old_start;

    current->n_loaded_pages =
        count_loaded_pages(proc, current->addr, current->addr + PGROUNDUP(current->length));
    new_region->n_loaded_pages =
        count_loaded_pages(proc, new_region->addr, new_region->addr + PGROUNDUP(new_region->length));

    proc->total_mmaps++;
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

    struct proc *proc = myproc();
    struct mmap_region *current;
    int i = 0;

    info->total_mmaps = proc->total_mmaps; // total number of mmap regions
    for (i = 0; i < MAX_WMMAP_INFO; i++)
    {
        info->addr[i] = 0;
        info->length[i] = 0;
        info->flags[i] = 0;
        info->fd[i] = -1;
        info->refcnt[i] = 0;
        info->n_loaded_pages[i] = 0;
    }

    i = 0;
    current = proc->mmap_head;
    while (current && i < MAX_WMMAP_INFO)
    {
        info->addr[i] = current->addr;
        info->length[i] = current->length;
        info->flags[i] = current->flags;
        info->fd[i] = current->fd;
        info->refcnt[i] = current->refcnt;
        info->n_loaded_pages[i] = count_loaded_pages(proc, current->addr, current->addr + PGROUNDUP(current->length));
        i++;
        current = current->next;
    }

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

    struct proc *proc = myproc();
    uint va, pa;
    pte_t *pte;
    int n = 0;

    info->n_upages = 0;
    for (n = 0; n < MAX_UPAGE_INFO; n++)
    {
        info->va[n] = 0;
        info->pa[n] = 0;
    }

    n = 0;
    for (va = 0; va < KERNBASE && n < MAX_UPAGE_INFO; va += PGSIZE)
    {
        pte = walkpgdir(proc->pgdir, (char *)va, 0);
        if (pte == 0)
            continue;
        if ((*pte & PTE_P) == 0)
            continue;
        if ((*pte & PTE_U) == 0)
            continue;

        pa = PTE_ADDR(*pte);
        info->va[n] = va;
        info->pa[n] = pa;
        n++;
    }

    info->n_upages = n;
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
    if (length <= 0)
    {
        return FAILED;
    }

    // must choose exactly one of the two flags
    if (!!(flags & MAP_PRIVATE) + !!(flags & MAP_SHARED) != 1)
        return FAILED;

    // if MAP_FIXED is set, addr must be page aligned
    if (flags & MAP_FIXED && addr % PGSIZE != 0)
        return FAILED;

    // mapping range must be inside mmap area
    if (flags & MAP_FIXED)
    {
        if (addr < 0x60000000 || addr >= KERNBASE)
            return FAILED;
        if ((uint)length > KERNBASE - addr)
            return FAILED;
    }

    // anonymous mapping ignores fd. Like malloc.
    if (flags & MAP_ANONYMOUS)
        return 0;

    // file-backed mapping requires valid fd
    if (fd < 0 || f == 0)
        return FAILED;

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
    int i;
    for (i = 0; i < MAX_NMMAP; i++)
    {
        if (proc->mmaps[i].addr == (uint)-1)
        {
            return &proc->mmaps[i];
        }
    }
    return 0; // null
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
    struct mmap_region *node, *prev, *current;
    uint end;

    if (proc->total_mmaps >= MAX_NMMAP)
        return 0;

    // PGROUNDUP: round up to the next page boundary. E.g. 5000 -> 8192
    end = addr + PGROUNDUP(length);
    if (addr < 0x60000000 || end > KERNBASE || end < addr)
        return 0;

    // iterate through the mmap list to find the correct position to insert the new mmap structure
    prev = 0;
    current = proc->mmap_head;
    while (current)
    {
        uint head = current->addr;
        uint tail = current->addr + PGROUNDUP(current->length);

        // overlap
        if (!(end <= head || addr >= tail))
            return 0;

        if (addr < current->addr)
            break;

        prev = current;
        current = current->next;
    }

    node = find_unused_mmap(proc);
    if (node == 0)
        return 0;

    init_one_mmap(node);
    node->addr = addr;
    node->length = length;
    node->flags = flags;
    node->next = current;

    if (prev)
        prev->next = node;
    else
        proc->mmap_head = node;

    proc->total_mmaps++;
    return node;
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
    struct mmap_region *node, *prev, *current;
    uint rounded_length = PGROUNDUP(length);
    uint start = 0x60000000;
    uint end;

    if (proc->total_mmaps >= MAX_NMMAP)
        return 0;

    prev = 0;
    current = proc->mmap_head;
    while (current)
    {
        if (start + rounded_length <= current->addr)
            break;

        start = current->addr + PGROUNDUP(current->length);
        prev = current;
        current = current->next;
    }

    end = start + rounded_length;
    if (start < 0x60000000 || end > KERNBASE || end < start)
        return 0;

    node = find_unused_mmap(proc);
    if (node == 0)
        return 0;

    init_one_mmap(node);
    node->addr = start;
    node->length = length;
    node->flags = flags;
    node->next = current;

    if (prev)
        prev->next = node;
    else
        proc->mmap_head = node;

    proc->total_mmaps++;
    return node;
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
    struct proc *proc = myproc();
    struct mmap_region *prev = 0, *current = proc->mmap_head;
    uint va, pa;
    pte_t *pte;

    while (current)
    {
        if (current->addr == addr)
            break;
        prev = current;
        current = current->next;
    }

    if (current == 0)
        return FAILED;

    int should_free_pages = 1;
    struct mmap_region *parent_mmap;
    uint offset;

    // child unmapping shared map should NOT free the physical pages
    if ((current->flags & MAP_SHARED) && proc->parent)
    {
        parent_mmap = proc->parent->mmap_head;
        while (parent_mmap)
        {
            if (parent_mmap->addr == current->addr &&
                parent_mmap->length == current->length &&
                parent_mmap->flags == current->flags)
            {
                if (parent_mmap->refcnt > 0)
                    parent_mmap->refcnt--;
                should_free_pages = 0;
                break;
            }
            parent_mmap = parent_mmap->next;
        }
    }

    // write back only if this process is the owner who actually frees pages
    if (should_free_pages &&
        !(current->flags & MAP_ANONYMOUS) &&
        (current->flags & MAP_SHARED) &&
        current->f)
    {
        offset = 0;
        for (va = current->addr; va < current->addr + PGROUNDUP(current->length); va += PGSIZE)
        {
            pa = get_physical_page(proc, va, &pte);
            if (pa == 0)
            {
                offset += PGSIZE;
                continue;
            }

            int bytes_to_write = current->length - offset;
            if (bytes_to_write > PGSIZE)
                bytes_to_write = PGSIZE;
            if (bytes_to_write > 0 && write_to_file(current->f, va, offset, bytes_to_write) < 0)
                return FAILED;

            offset += PGSIZE;
        }
    }

    // remove this process's mappings
    for (va = current->addr; va < current->addr + PGROUNDUP(current->length); va += PGSIZE)
    {
        pa = get_physical_page(proc, va, &pte);
        if (pa != 0)
        {
            if (should_free_pages)
                kfree(P2V(pa));
            *pte = 0;
        }
    }

    lcr3(V2P(proc->pgdir)); // flush TLB

    // remove from linked list
    if (prev)
        prev->next = current->next;
    else
        proc->mmap_head = current->next;

    if (current->f)
        fileclose(current->f);

    // reset the mmap list element
    init_one_mmap(current);
    proc->total_mmaps--;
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
    mmap->addr = (uint)-1;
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
    int i;
    for (i = 0; i < MAX_NMMAP; i++)
        init_one_mmap(&proc->mmaps[i]);

    proc->mmap_head = 0;
    proc->total_mmaps = 0;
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
    pte_t *entry;

    entry = walkpgdir(p->pgdir, (char *)va, 0);
    if (pte)
        *pte = entry;

    if (entry == 0) // PTE not present. This va is not mapped.
        return 0;
    if (!(*entry & PTE_P)) // page is not allocated. Like demand paging.
        return 0;

    return PTE_ADDR(*entry);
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
    uint va;
    int count = 0;
    for (va = start; va < end; va += PGSIZE)
    {
        if (get_physical_page(p, va, 0) != 0)
            count++;
    }
    return count;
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
    struct proc *proc = myproc();
    struct mmap_region *current;
    uint va = PGROUNDDOWN(pgflt_vaddr);
    char *page;

    current = proc->mmap_head;
    while (current)
    {
        if (va >= current->addr && va < current->addr + PGROUNDUP(current->length))
            break;
        current = current->next;
    }

    if (current == 0)
        return FAILED;

    // if already mapped, nothing to do
    if (get_physical_page(proc, va, 0) != 0)
        return 0;

    // allocate a physical page
    page = kalloc();
    if (page == 0)
        return FAILED;

    memset(page, 0, PGSIZE);

    // file-backed mapping: read file contents into this page
    if (!(current->flags & MAP_ANONYMOUS))
    {
        int offset = va - current->addr;
        int bytes_to_read = current->length - offset;

        // read at most one page
        if (bytes_to_read > PGSIZE)
            bytes_to_read = PGSIZE;

        ilock(current->f->ip); // lock inode
        int r = readi(current->f->ip, page, offset, bytes_to_read);
        iunlock(current->f->ip);

        if (r < 0)
        {
            kfree(page);
            cprintf("handle_page_fault ERROR: readi failed\n");
            return FAILED;
        }
    }

    if (mappages(proc->pgdir, (void *)va, PGSIZE, V2P(page), PTE_W | PTE_U) < 0)
    {
        kfree(page);
        return FAILED;
    }
    current->n_loaded_pages = count_loaded_pages(proc, current->addr, current->addr + PGROUNDUP(current->length));
    lcr3(V2P(proc->pgdir)); // flush tlb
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
    struct mmap_region *parent_mmap, *child_mmap, *child_tail;
    uint va, pa;
    pte_t *pte;
    char *mem;

    child_tail = 0;
    for (parent_mmap = parent->mmap_head; parent_mmap; parent_mmap = parent_mmap->next)
    {
        child_mmap = find_unused_mmap(child);
        if (child_mmap == 0)
            return FAILED;

        init_one_mmap(child_mmap);
        child_mmap->addr = parent_mmap->addr;
        child_mmap->length = parent_mmap->length;
        child_mmap->flags = parent_mmap->flags;
        child_mmap->fd = parent_mmap->fd;
        child_mmap->refcnt = parent_mmap->refcnt;
        child_mmap->n_loaded_pages = 0;
        child_mmap->next = 0;

        // file-backed mapping: copy file pointer
        // child has to own the file pointer, otherwise when parent exits, the file will be closed.
        if (parent_mmap->f)
            child_mmap->f = filedup(parent_mmap->f);
        else
            child_mmap->f = 0;

        // insert into child's mmap linked list in order
        if (child->mmap_head == 0)
            child->mmap_head = child_mmap;
        else
            child_tail->next = child_mmap;
        child_tail = child_mmap;
        child->total_mmaps++;

        // copy or share loaded pages
        for (va = parent_mmap->addr; va < parent_mmap->addr + PGROUNDUP(parent_mmap->length); va += PGSIZE)
        {
            pa = get_physical_page(parent, va, &pte);
            if (pa == 0)
                continue;

            if (parent_mmap->flags & MAP_SHARED)
            {
                if (mappages(child->pgdir, (void *)va, PGSIZE, pa, PTE_W | PTE_U) < 0)
                    return FAILED;
            }
            else
            {
                mem = kalloc();
                if (mem == 0)
                    return FAILED;

                memmove(mem, (char *)P2V(pa), PGSIZE);

                if (mappages(child->pgdir, (void *)va, PGSIZE, V2P(mem), PTE_W | PTE_U) < 0)
                {
                    kfree(mem);
                    return FAILED;
                }
            }
        }

        if (parent_mmap->flags & MAP_SHARED)
        {
            parent_mmap->refcnt++;
            child_mmap->refcnt = parent_mmap->refcnt;
        }
        child_mmap->n_loaded_pages = count_loaded_pages(child, child_mmap->addr, child_mmap->addr + PGROUNDUP(child_mmap->length));
    }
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
    struct mmap_region *mmap = curproc->mmap_head;
    uint va, pa;
    pte_t *pte;

    while (mmap)
    {
        struct mmap_region *next = mmap->next;
        int should_free_pages = 1;

        // If this is a shared mapping in a child, do not free physical pages.
        // Parent exits after child per spec, so parent is treated as the owner.
        if ((mmap->flags & MAP_SHARED) && curproc->parent)
        {
            struct mmap_region *parent_mmap = curproc->parent->mmap_head;
            while (parent_mmap)
            {
                if (parent_mmap->addr == mmap->addr &&
                    parent_mmap->length == mmap->length &&
                    parent_mmap->flags == mmap->flags)
                {
                    if (parent_mmap->refcnt > 0)
                        parent_mmap->refcnt--;
                    should_free_pages = 0;
                    break;
                }
                parent_mmap = parent_mmap->next;
            }
        }

        // write back only when this process is the owner who actually frees pages
        if (should_free_pages &&
            !(mmap->flags & MAP_ANONYMOUS) &&
            (mmap->flags & MAP_SHARED) &&
            mmap->f)
        {
            uint offset = 0;
            for (va = mmap->addr; va < mmap->addr + PGROUNDUP(mmap->length); va += PGSIZE)
            {
                pa = get_physical_page(curproc, va, &pte);
                if (pa == 0)
                {
                    offset += PGSIZE;
                    continue;
                }

                int bytes_to_write = mmap->length - offset;
                if (bytes_to_write > PGSIZE)
                    bytes_to_write = PGSIZE;
                if (bytes_to_write > 0 && write_to_file(mmap->f, va, offset, bytes_to_write) < 0)
                    return FAILED;

                offset += PGSIZE;
            }
        }

        // unmap this process's page table entries
        for (va = mmap->addr; va < mmap->addr + PGROUNDUP(mmap->length); va += PGSIZE)
        {
            pa = get_physical_page(curproc, va, &pte);
            if (pa != 0)
            {
                if (should_free_pages)
                    kfree(P2V(pa));
                *pte = 0;
            }
        }

        if (mmap->f)
            fileclose(mmap->f);

        init_one_mmap(mmap);
        mmap = next;
    }

    curproc->mmap_head = 0;
    curproc->total_mmaps = 0;
    lcr3(V2P(curproc->pgdir));
    return 0;
}