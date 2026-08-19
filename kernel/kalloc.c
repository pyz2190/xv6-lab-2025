// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
  int nfree;
} kmem[NCPU];

static int totalfree;

static int
trylock(struct spinlock *lk)
{
  if(__sync_lock_test_and_set(&lk->locked, 1) != 0)
    return 0;
  __sync_synchronize();
  lk->cpu = mycpu();
  return 1;
}

static void
kmem_unlock(struct spinlock *lk)
{
  lk->cpu = 0;
  __sync_synchronize();
  __sync_lock_release(&lk->locked);
}

static void
kmem_lock(struct spinlock *lk)
{
  while(!trylock(lk))
    ;
}

void
kinit()
{
  for(int i = 0; i < NCPU; i++)
    initlock(&kmem[i].lock, "kmem");
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  push_off();
  int id = cpuid();
  kmem_lock(&kmem[id].lock);
  r->next = kmem[id].freelist;
  kmem[id].freelist = r;
  __atomic_fetch_add(&kmem[id].nfree, 1, __ATOMIC_RELAXED);
  __atomic_fetch_add(&totalfree, 1, __ATOMIC_RELAXED);
  kmem_unlock(&kmem[id].lock);
  pop_off();
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r = 0;

  push_off();
  int id = cpuid();
  kmem_lock(&kmem[id].lock);
  r = kmem[id].freelist;
  if(r){
    kmem[id].freelist = r->next;
    __atomic_fetch_sub(&kmem[id].nfree, 1, __ATOMIC_RELAXED);
    __atomic_fetch_sub(&totalfree, 1, __ATOMIC_RELAXED);
  }
  kmem_unlock(&kmem[id].lock);

  if(r == 0){
    while(r == 0 && __atomic_load_n(&totalfree, __ATOMIC_RELAXED) != 0){
      for(int off = 1; off < NCPU; off++){
        int donor = (id + off) % NCPU;
        if(__atomic_load_n(&kmem[donor].nfree, __ATOMIC_RELAXED) == 0)
          continue;
        if(!trylock(&kmem[donor].lock))
          continue;
        int donor_free = __atomic_load_n(&kmem[donor].nfree, __ATOMIC_RELAXED);
        if(donor_free == 0){
          kmem_unlock(&kmem[donor].lock);
          continue;
        }

        int n = (donor_free + 1) / 2;
        struct run *first = kmem[donor].freelist;
        struct run *last = first;
        for(int i = 1; i < n; i++)
          last = last->next;
        kmem[donor].freelist = last->next;
        last->next = 0;
        __atomic_fetch_sub(&kmem[donor].nfree, n, __ATOMIC_RELAXED);
        __atomic_fetch_sub(&totalfree, 1, __ATOMIC_RELAXED);
        kmem_unlock(&kmem[donor].lock);

        r = first;
        first = first->next;
        if(first){
          kmem_lock(&kmem[id].lock);
          last->next = kmem[id].freelist;
          kmem[id].freelist = first;
          __atomic_fetch_add(&kmem[id].nfree, n - 1, __ATOMIC_RELAXED);
          kmem_unlock(&kmem[id].lock);
        }
        break;
      }
    }
  }
  pop_off();

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}
