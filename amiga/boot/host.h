/* What "Amiget" (amiget.c) hands stage 2, in exec's memory: a3 at its start. */
#ifndef HOST_H
#define HOST_H

/* The kernel and the root are at their places already, AmigaDOS's disks are
 * written out, and nothing of it runs any more. */
struct host {
	unsigned long root;		/* where the root is */
	struct a500_extent *ext;	/* Amiget.img's blocks; NULL: no such file, a partition then */
	unsigned int n_ext, blocks;
	char *device;			/* its disk's driver, and what de_BufMemType says */
	unsigned int unit, flags, memtype;
};
#endif
