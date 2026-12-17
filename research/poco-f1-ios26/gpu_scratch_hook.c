/* ponytail: binary graft into the sweet kernel (no macOS build possible here). Same logic as xnu patch 1132:
 * every page of the GPU client window 0x80000000-0xffffffff that no buffer owns points at ONE scratch page,
 * so a wild GPU access reads zeros / writes garbage instead of an SMMU fault that wedges the whole phone. */
typedef unsigned long u64;
typedef int (*dma_fn)(u64, u64 *, u64 *);
#define DMA        ((dma_fn)0xfffffe000763b780ul)
#define CPMEM      (*(volatile u64 *)0xfffffe000821b768ul)   /* cp_memory; its first 4 slots are the L1 table */
#define PTP_USED   (*(volatile unsigned *)0xfffffe000821b830ul)
#define SCR_PTE    (*(volatile u64 *)0xfffffe000821b740ul)   /* gvm_free[4095].start: never used (list stays short) */
#define PTE_NC     0xe43ul
#define TABLE      3ul

int hook(u64 size, u64 *pva, u64 *ppa)
{
	int r = DMA(size, pva, ppa);
	u64 sva, spa;
	if (!r || size != 0x404000ul || !DMA(0x4000, &sva, &spa))
		return r;
	volatile u64 *l1 = (volatile u64 *)CPMEM;
	u64 va = *pva, pa = *ppa, pte = spa | PTE_NC;
	SCR_PTE = pte;
	for (unsigned i1 = 0; i1 < 2; i1++) {
		volatile u64 *l2 = (volatile u64 *)(va + 0x1000ul * i1);
		for (unsigned i2 = 0; i2 < 512; i2++) {
			unsigned page = 2 + i1 * 512 + i2;
			volatile u64 *l3 = (volatile u64 *)(va + 0x1000ul * page);
			for (unsigned i3 = 0; i3 < 512; i3++)
				l3[i3] = pte;
			l2[i2] = (pa + 0x1000ul * page) | TABLE;
		}
	}
	PTP_USED = 1026;
	__asm__ volatile ("dsb osh" ::: "memory");
	l1[2] = (pa + 0x0000ul) | TABLE;
	l1[3] = (pa + 0x1000ul) | TABLE;
	__asm__ volatile ("dsb osh" ::: "memory");
	return r;
}
