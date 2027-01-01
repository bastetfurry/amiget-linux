/* What "Amiget" (amiget.c) hands stage 2, in exec's memory: a3 at its start. */
#ifndef HOST_H
#define HOST_H

/* The kernel and the root are at their places already, and AmigaDOS's disks
 * written out. Either the machine has been reset since, and stage 2 comes as a
 * module of Kickstart's, before AmigaDOS (reset 1: only what the ROMs have set
 * up is there); or AmigaDOS's programs are all stopped, their memory lost. */
struct host {
	unsigned long root;		/* where the root is */
	struct a500_extent *ext;	/* Amiget.img's blocks; NULL: no such file, a partition then */
	unsigned int n_ext, blocks;
	char *device;			/* its disk's driver, and what de_BufMemType says */
	unsigned int unit, flags, memtype;
	unsigned int reset, sum;	/* (the kernel's and the root's: sum_of) */
};

/* n bytes' (whole longs) checksum, going on from s */
static unsigned int sum_of(const void *p, unsigned long n, unsigned int s)
{
	const unsigned int *l = p;

	for (n >>= 2; n; n--)
		s = (s << 1 | s >> 31) + *l++;
	return s;
}
#endif
