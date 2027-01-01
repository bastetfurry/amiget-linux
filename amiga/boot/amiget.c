// SPDX-License-Identifier: GPL-2.0
/*
 * "Amiget", the AmigaDOS program that starts Linux: its icon opened from
 * Workbench, or from a CLI or a startup-sequence. Kickstart 1.3 and later.
 *
 *   Amiget [WORDS...]	the words added to the kernel's command line (a500.lace);
 *			from Workbench, the icon's tool type OPTIONS=
 *
 * In its drawer:
 *   Amiget.sys   stage 2, the kernel and the root, as they are
 *   Amiget.img   the disk Linux keeps its files on (/dev/hd0, pfs's format)
 *   Amiget.base  both of them, packed: they're made from it the first time,
 *                the image as big as the user says
 *
 * The image: its blocks are looked up here, in the fast file system's own
 * (whose data blocks are nothing but data), and Linux reads and writes just
 * those, by the disk's driver (68000/a500/romdisk.c). The file never changes
 * its size or its place, so nothing of the file system's changes. With no
 * image, stage 2 looks for a partition of ours (keep.c).
 *
 * It comes back if it can't start -- until everything else has been
 * stopped; from there on it's Linux, or a reset.
 *
 * The order matters: everything is read while AmigaDOS is whole, then the
 * other programs are stopped, then the file systems told to write what they
 * have and to leave the disks alone, then they are stopped too. Only then is
 * any memory taken that isn't ours, and nothing's left that could write.
 *
 * And then, with an image, the machine is reset, as LOADLIN threw DOS out: the
 * kernel and the root stay where they are in the fast RAM, stage 2 and what it
 * has to know in chip RAM that exec is told to leave alone (KickMemPtr), and
 * Kickstart calls it (KickTagPtr) once the controllers' ROMs have set up their
 * drivers. Nothing of AmigaDOS is there then, nor in the way. a500.direct:
 * without the reset (as a partition's start is), its memory lost.
 *
 * Linked at 0; mkadf.py makes the program, one hunk and its relocations.
 */
#include "layout.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define STATIC static
#define PREBOOT
#define INIT
#include <linux/types.h>
#include <linux/stddef.h>
static unsigned long free_mem_ptr, free_mem_end_ptr;
#include "../../src/linux/lib/decompress_inflate.c"
#include <asm/a500.h>
#include "host.h"

/* the entry: its stack pointer kept, the bss cleared */
__asm__(".section .entry,\"ax\"\n"
	"	movem.l	%d2-%d7/%a2-%a6,-(%sp)\n"
	"	lea	_data_end,%a1\n"
	"	move.l	#_end,%d1\n"
	"1:	clr.l	(%a1)+\n"
	"	cmp.l	%a1,%d1\n"
	"	bhi.s	1b\n"
	"	move.l	%d0,-(%sp)\n"
	"	move.l	%a0,-(%sp)\n"
	"	jsr	amiget_main\n"
	"	addq.l	#8,%sp\n"
	"	movem.l	(%sp)+,%d2-%d7/%a2-%a6\n"
	"	rts\n"
	".text\n");

void *memcpy(void *d, const void *s, unsigned long n)
{
	u8 *dp = d;
	const u8 *sp = s;

	if (!(((unsigned long)dp | (unsigned long)sp) & 1)) {
		u32 *dl = (u32 *)dp;
		const u32 *sl = (const u32 *)sp;

		for (; n >= 16; n -= 16) {
			*dl++ = *sl++; *dl++ = *sl++;
			*dl++ = *sl++; *dl++ = *sl++;
		}
		dp = (u8 *)dl;
		sp = (const u8 *)sl;
	}
	while (n--)
		*dp++ = *sp++;
	return d;
}

void *memset(void *d, int c, unsigned long n)
{
	u8 *dp = d;

	while (n--)
		*dp++ = c;
	return d;
}

/* ---- exec, dos.library ---- */
#define EXEC	(*(u8 **)4)
#define L(p, o)	(*(u32 *)((u8 *)(p) + (o)))
#define P(p, o)	(*(u8 **)((u8 *)(p) + (o)))
#define W(p, o)	(*(u16 *)((u8 *)(p) + (o)))
#define BP(b)	((u8 *)((u32)(b) << 2))		/* (a BCPL pointer) */

static u32 lib(u8 *base, int lvo, u32 d0, u32 d1, u32 d2, u32 d3, void *a0, void *a1)
{
	register u32 r0 __asm__("d0") = d0;
	register u32 r1 __asm__("d1") = d1;
	register u32 r2 __asm__("d2") = d2;
	register u32 r3 __asm__("d3") = d3;
	register void *ra0 __asm__("a0") = a0;
	register void *ra1 __asm__("a1") = a1;
	register u8 *b __asm__("a2") = base;
	register u8 *fn __asm__("a3") = base + lvo;

	__asm__ volatile ("move.l %%a6,-(%%sp)\n\tmove.l %%a2,%%a6\n\tjsr (%%a3)\n\tmove.l (%%sp)+,%%a6"
			  : "+d" (r0), "+d" (r1), "+a" (ra0), "+a" (ra1)
			  : "d" (r2), "d" (r3), "a" (b), "a" (fn) : "memory", "cc");
	return r0;
}
#define exec_(lvo, d0, d1, a0, a1)	lib(EXEC, lvo, d0, d1, 0, 0, a0, a1)
#define AllocMem(n, t)	((u8 *)exec_(-198, n, t, NULL, NULL))
#define AllocAbs(n, p)	exec_(-204, n, 0, NULL, (void *)(p))
#define FreeMem(p, n)	exec_(-210, n, 0, NULL, (void *)(p))
#define MEMF_PUBLIC	1
#define MEMF_CLEAR	0x10000

static u8 *dos;
#define dos_(lvo, d1, d2, d3)	lib(dos, lvo, 0, (u32)(d1), (u32)(d2), (u32)(d3), NULL, NULL)
#define Open(n, m)	dos_(-30, n, m, 0)
#define OLD		1005
#define NEW		1006
#define Close(f)	dos_(-36, f, 0, 0)
#define Read(f, p, n)	((int)dos_(-42, f, p, n))
#define Write(f, p, n)	((int)dos_(-48, f, p, n))
#define DeleteFile(n)	dos_(-72, n, 0, 0)
#define Rename(a, b)	dos_(-78, a, b, 0)
#define Lock(n)		dos_(-84, n, -2, 0)
#define UnLock(l)	dos_(-90, l, 0, 0)
#define Delay(t)	dos_(-198, t, 0, 0)

static u8 *me;			/* our process */
static u8 *wbmsg;		/* Workbench's message, if it started us */
static u32 con;			/* a window of our own, when there's no CLI's */

static int same(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return !*a && !*b;
}

static u32 min(u32 a, u32 b)
{
	return a < b ? a : b;
}

static int length(const char *s)
{
	int n = 0;

	while (s[n])
		n++;
	return n;
}

static u32 window(int in)
{
	u32 f;

	if (!wbmsg && (f = dos_(in ? -54 : -60, 0, 0, 0)))	/* Input, Output */
		return f;
	if (!con)
		con = Open("CON:20/30/600/150/Amiget Linux", NEW);
	return con;
}

static void say(const char *s)
{
	u32 f = window(0);

	if (f)
		Write(f, s, length(s));
}

static void say_n(u32 n)
{
	char b[12];
	int i = 11;

	b[i] = 0;
	do
		b[--i] = '0' + n % 10;
	while (n /= 10);
	say(b + i);
}

static int answer(char *b, int size)
{
	u32 f = window(1);
	int n = f ? Read(f, b, size - 1) : 0;

	if (n < 0)
		n = 0;
	while (n && b[n - 1] < ' ')
		n--;
	b[n] = 0;
	return n;
}

static int exists(const char *name)
{
	u32 l = Lock(name);

	if (l)
		UnLock(l);
	return !!l;
}

/* ---- the packed file, unpacked ---- */
/*
 * Amiget.base: "AmigetB2", ten longs (stage 2's bytes; the kernel, the root,
 * the disk's files: packed, unpacked; the three's sums), and the four, each from
 * a block's start (mkdist.py): read to odd words, with an A590's ROM, they came
 * wrong. And gzip's own checksum isn't looked at by the unpacker.
 */
static struct { char magic[8]; u32 s2, kgz, k, rgz, r, fgz, f, sum[3]; char pad[464]; } base;
static u32 bf, of;			/* (files: read, written) */
static u32 left, done, total, dots;
static int failed;			/* 1 a read, 2 a write, 3 the packing */
#define OBUF	0x8000
static u8 *obuf, *to_mem;
static u32 on, osum;

static void progress(u32 n)
{
	done += n;
	while (dots < 50 && done / 50 >= (total / 2500) * (dots + 1)) {
		say("#");
		dots++;
	}
}

static long fill(void *to, unsigned long n)
{
	if (n > left)
		n = left;
	if (n && Read(bf, to, n) != (int)n) {
		failed = 1;
		left = 0;
		return 0;
	}
	left -= n;
	return n;
}

static void put(const void *p, u32 n)
{
	if (!failed && Write(of, p, n) != (int)n)
		failed = 2;
	progress(n);
}

static long flush(void *p, unsigned long n)
{
	u32 m = n, k;
	u8 *s = p;

	if (to_mem) {
		memcpy(to_mem + on, p, n);
		on += n;
		return n;
	}
	while (m) {
		k = min(m, (u32)OBUF - on);
		memcpy(obuf + on, s, k);
		on += k, s += k, m -= k;
		if (on == OBUF) {
			osum = sum_of(obuf, on, osum);
			put(obuf, on);
			on = 0;
		}
	}
	return failed ? -1 : (long)n;
}

static void unpack_error(char *x)
{
	if (!failed)
		failed = 3;
}

/* gz bytes of the base, to the file or to mem */
static int unpack(u32 gz, u8 *mem, u32 sum)
{
	static u8 junk[64];

	left = gz;
	on = osum = 0;
	to_mem = mem;
	malloc_ptr = 0;
	malloc_count = 0;
	if (__decompress(NULL, 0, fill, flush, NULL, 0, NULL, unpack_error) && !failed)
		failed = 3;
	while (left && !failed)
		fill(junk, sizeof(junk));
	if (on)
		osum = sum_of(mem ? mem : obuf, on, osum);
	if (!mem && on)
		put(obuf, on);
	if (!failed && osum != sum)
		failed = 3;
	return failed;
}

/* ---- the image: pfs's format (lisa/pfs.c), made bigger ---- */
struct ent { char name[48]; u32 size; u16 first, mode; u8 kind, pad[7]; };
struct sb { char magic[8]; u32 nblocks, gen; u16 map_blocks, root; char name[32]; };
#define END	0xffff
#define RSV	0xfffe

/* each block number in the folder at b (the old map's) d further on */
static void folder(u8 *fs, const u16 *map, u32 nb, u32 b, int d)
{
	while (b && b < nb) {
		struct ent *e = (struct ent *)(fs + b * 512);
		int i;

		for (i = 0; i < 8; i++)
			if (e[i].name[0] && e[i].first) {
				if (e[i].kind == 'd')
					folder(fs, map, nb, e[i].first, d);
				e[i].first += d;
			}
		b = map[b];
	}
}

/*
 * fs, the base's small one, written as one of nb blocks: its map longer, so
 * all after it further on, and the numbers in the map and the folders with it
 */
static void grow(u8 *fs, u32 nb)
{
	struct sb *s = (struct sb *)fs;
	u16 *map = (u16 *)(fs + 512), *m = (u16 *)obuf;
	u32 nb0 = s->nblocks, mb0 = s->map_blocks, mb = (nb * 2 + 511) / 512, b, n;
	int d = mb - mb0;

	folder(fs, map, nb0, s->root, d);
	s->nblocks = nb;
	s->map_blocks = mb;
	s->root += d;
	put(fs, 512);
	for (b = 0; b < mb * 256 && !failed; b += n) {
		n = min(mb * 256 - b, (u32)OBUF / 2);
		for (u32 i = 0; i < n; i++) {
			u32 old = b + i - d;
			u16 v = b + i <= mb ? RSV : old < nb0 ? map[old] : 0;

			m[i] = v && v < RSV ? v + d : v;
		}
		put(m, n * 2);
	}
	for (b = 1 + mb0; b < nb0 && !failed; b += n) {
		n = min(nb0 - b, 64u);
		put(fs + b * 512, n * 512);
	}
	memset(obuf, 0, OBUF);
	for (b = nb0 + d; b < nb && !failed; b += n) {	/* (written: so they're the file's) */
		n = min(nb - b, (u32)OBUF / 512);
		put(obuf, n * 512);
	}
}

/* ---- the disk a lock is on ---- */
static struct {
	u8 *port;			/* the file system's */
	char device[32];
	u32 unit, flags, memtype, start, len, dostype;
} disk;

/* dos's list of devices, each file system on a disk: f(its port, its
 * startup message); 1 from it ends it */
static int each_disk(int (*f)(u8 *port, u8 *st, void *arg), void *arg)
{
	u8 *root = P(dos, 34), *info = BP(L(root, 24));
	u32 b, st;

	for (b = L(info, 4); b; b = L(BP(b), 0)) {
		u8 *dn = BP(b);

		st = L(dn, 28);
		if (L(dn, 4) || !L(dn, 8) || st < 64 || st > 0x3fffffff ||
		    !exec_(-534, 0, 0, NULL, BP(st)))		/* TypeOfMem */
			continue;
		if (f(P(dn, 8), BP(st), arg))
			return 1;
	}
	return 0;
}

static int this_disk(u8 *port, u8 *st, void *arg)
{
	u8 *name = BP(L(st, 4));
	u32 *env = (u32 *)BP(L(st, 8)), cyl;
	int i;

	if (port != disk.port || !L(st, 4) || !L(st, 8) || name[0] > 30 || !name[0])
		return 0;
	for (i = 0; i < name[0]; i++)
		disk.device[i] = name[1 + i];
	disk.device[i] = 0;
	disk.unit = L(st, 0);
	disk.flags = L(st, 12);
	disk.memtype = env[0] >= 12 ? env[12] & 7 : MEMF_PUBLIC;
	disk.dostype = env[0] >= 16 ? env[16] : 0x444F5300;
	cyl = env[3] * env[5];
	if (env[1] != 128 || env[4] > 1 || !cyl || env[10] < env[9] || env[10] + 1 > 0x7fffff / cyl)
		return 0;			/* (blocks of 512, below 4 GB) */
	disk.start = env[9] * cyl;
	disk.len = (env[10] + 1 - env[9]) * cyl;
	return 1;
}

static int find_disk(u32 lock)
{
	disk.port = P(BP(lock), 12);		/* fl_Task */
	return each_disk(this_disk, NULL);
}

/* the fast file systems: "DOS", and 1, 3, 5... */
static int ffs(void)
{
	return disk.dostype >> 8 == 0x444F53 && (disk.dostype & 1);
}

/* ---- the image's blocks ---- */
static struct a500_extent *ext;
static u32 ext_cap;
static struct host host;
static u8 *port, *io;
static int sig = -1;
static u8 *blk;				/* a block */

static int make_port(void)
{
	if (port)
		return sig >= 0;
	port = AllocMem(36 + 64, MEMF_PUBLIC | MEMF_CLEAR);
	sig = (signed char)exec_(-330, -1, 0, NULL, NULL);	/* AllocSignal */
	if (!port || sig < 0)
		return 0;
	io = port + 36;
	port[8] = 4;				/* NT_MSGPORT */
	port[15] = sig;
	P(port, 16) = me;
	P(port, 20) = port + 24;
	P(port, 28) = port + 20;
	P(io, 14) = port;
	W(io, 18) = 56;
	return 1;
}

static int get_block(u32 b)
{
	u32 sum = 0;
	int i;

	if (b < 2 || b >= disk.len)
		return 0;
	W(io, 28) = 2;				/* CMD_READ */
	io[30] = 0;
	L(io, 36) = 512;
	P(io, 40) = blk;
	L(io, 44) = (disk.start + b) << 9;
	if ((signed char)exec_(-456, 0, 0, NULL, io) || L(io, 32) != 512)	/* DoIO */
		return 0;
	for (i = 0; i < 128; i++)
		sum += ((u32 *)blk)[i];
	return !sum && L(blk, 4);		/* (its checksum; the caller the rest) */
}

/*
 * The blocks of the file locked, as the fast file system has them on the
 * disk: a header with the first 72 data blocks' numbers (from the last long
 * back), then extension blocks with 72 each. NULL if all's well.
 */
static const char *blocks_of(u32 lock, int *opened)
{
	static const char odd[] = "Amiget.img isn't on the disk as the fast file system keeps files.\n";
	u32 key = L(BP(lock), 4), b = key, n = 0, blocks = 0;
	int i, first = 1;

	if (!find_disk(lock))
		return "Amiget.img has to be on a hard disk (blocks of 512 bytes, in its first 4 GB).\n";
	blk = AllocMem(512, disk.memtype | MEMF_PUBLIC);
	if (!blk || !make_port())
		return "There isn't enough memory.\n";
	if ((signed char)exec_(-444, disk.unit, disk.flags, disk.device, io))	/* OpenDevice */
		return "The disk's driver can't be opened.\n";
	*opened = 1;
	do {
		if (!get_block(b) || L(blk, 4) != b || L(blk, 508) != (u32)-3 ||
		    L(blk, 0) != (first ? 2 : 16))
			return odd;
		if (first) {
			blocks = L(blk, 0x144) >> 9;
			if (!blocks || (L(blk, 0x144) & 511))
				return odd;
			ext_cap = blocks / 72 + 64;		/* (a gap at each extension, and some) */
			ext = (struct a500_extent *)AllocMem(ext_cap * sizeof(*ext), MEMF_PUBLIC);
			if (!ext)
				return "There isn't enough memory.\n";
		} else if (L(blk, 500) != key)		/* (its file's) */
			return odd;
		first = 0;
		for (i = 71; i >= 0 && n < blocks; i--, n++) {
			u32 at = L(blk, 24 + 4 * i);

			if (at < 2 || at >= disk.len)
				return odd;
			at += disk.start;
			if (host.n_ext) {
				struct a500_extent *e = &ext[host.n_ext - 1];

				if (at - e->disk == n - e->file)
					continue;
			}
			if (host.n_ext == ext_cap) {
				struct a500_extent *more = (struct a500_extent *)AllocMem(2 * ext_cap * sizeof(*ext), MEMF_PUBLIC);

				if (!more)
					return "Amiget.img is in too many pieces.\n";
				memcpy(more, ext, ext_cap * sizeof(*ext));
				FreeMem(ext, ext_cap * sizeof(*ext));
				ext = more;
				ext_cap *= 2;
			}
			ext[host.n_ext].file = n;
			ext[host.n_ext++].disk = at;
		}
		b = L(blk, 504);
	} while (n < blocks);
	/* (and what's there is ours: read past AmigaDOS) */
	W(io, 28) = 2;
	io[30] = 0;
	L(io, 36) = 512;
	P(io, 40) = blk;
	L(io, 44) = ext[0].disk << 9;
	if ((signed char)exec_(-456, 0, 0, NULL, io) || L(blk, 0) != 0x4E554750 ||	/* "NUGP" */
	    ((struct sb *)blk)->nblocks != blocks)
		return "Amiget.img isn't one of ours, or it isn't whole.\n";
	host.ext = ext;
	host.blocks = blocks;
	host.device = disk.device;
	host.unit = disk.unit;
	host.flags = disk.flags;
	host.memtype = disk.memtype;
	return NULL;
}

/* ---- AmigaDOS stopped ---- */
static u8 *handler[32];
static int nhandler;

static void packet(u8 *to, u32 type, u32 arg)
{
	static u8 pk[68] __attribute__((aligned(4)));

	memset(pk, 0, sizeof(pk));
	P(pk, 10) = pk + 20;			/* (the message's name: its packet) */
	P(pk, 14) = port;
	P(pk, 20) = pk;
	P(pk, 24) = port;
	L(pk, 28) = type;
	L(pk, 40) = arg;
	exec_(-366, 0, 0, to, pk);		/* PutMsg */
	exec_(-384, 0, 0, port, NULL);		/* WaitPort */
	exec_(-372, 0, 0, port, NULL);		/* GetMsg */
}

static int settle(u8 *p, u8 *st, void *arg)
{
	packet(p, 27, 0);			/* ACTION_FLUSH */
	packet(p, 31, -1);			/* ACTION_INHIBIT */
	return 0;
}

static int note_handler(u8 *p, u8 *st, void *arg)
{
	if (nhandler < 32)
		handler[nhandler++] = P(p, 16);		/* (the port's task) */
	return 0;
}

/* every other program, and what draws the screens and the pointer, never run
 * again; the disks' file systems only if they too */
static void stop_others(int handlers)
{
	static const short lists[2] = { 406, 420 };	/* (ready, waiting) */
	int i, k;

	exec_(-120, 0, 0, NULL, NULL);		/* Disable */
	for (i = 0; i < 2; i++) {
		u8 *t = P(EXEC, lists[i]), *next;

		for (; (next = P(t, 0)); t = next) {
			for (k = 0; k < nhandler && handler[k] != t; k++)
				;
			if ((k < nhandler && !handlers) || t == me)
				continue;
			if (t[8] != 13 &&		/* (a process; or this task) */
			    !(P(t, 10) && same((char *)P(t, 10), "input.device")))
				continue;
			P(P(t, 4), 0) = next;
			P(next, 4) = P(t, 4);
			t[15] = 6;			/* (TS_REMOVED) */
		}
	}
	exec_(-126, 0, 0, NULL, NULL);
}

static const char *word(const char *in, const char *w)	/* (is w in it?) */
{
	int k;

	for (; *in; in++) {
		for (k = 0; w[k] && in[k] == w[k]; k++)
			;
		if (!w[k])
			return in;
	}
	return NULL;
}

/*
 * from..to of the chip RAM, ours now, whoever's it was: pictures, and
 * everyone who drew in them is stopped. What of it was free, out of exec's
 * list of that.
 */
static void claim(u32 from, u32 to)
{
	u8 *mh;

	exec_(-132, 0, 0, NULL, NULL);		/* Forbid */
	for (mh = P(EXEC, 322); P(mh, 0); mh = P(mh, 0)) {
		u32 *prev = &L(mh, 16), c;

		if (from < L(mh, 20) || from >= L(mh, 24))
			continue;
		for (c = *prev; c; ) {
			u32 next = L(c, 0), end = c + L(c, 4);

			if (end <= from || c >= to) {
				prev = &L(c, 0);
				c = next;
				continue;
			}
			L(mh, 28) -= end - c;
			*prev = next;
			if (c < from) {
				L(c, 4) = from - c;
				L(mh, 28) += from - c;
				*prev = c;
				prev = &L(c, 0);
			}
			if (end > to) {
				L(to, 0) = next;
				L(to, 4) = end - to;
				L(mh, 28) += end - to;
				*prev = to;
				prev = &L(to, 0);
			}
			c = next;
		}
	}
	exec_(-138, 0, 0, NULL, NULL);		/* Permit */
}

/*
 * Kickstart 1.3 forgets all of it at a reset with more than 512 KB of chip RAM
 * (MaxLocMem over 0x80000: what SetPatch's r is for). But it calls ColdCapture
 * right before it looks, a5 where to go on, 0xFC0184: two instructions there
 * go on after the look. Its code has to be the one we know.
 * 0: as it is; 1: by ColdCapture; -1: can't, so no reset.
 */
static int capture(void)
{
	static const u16 look[] = {	/* at 0xFC0196 */
		0x266E, 0x003E, 0xB7FC, 0x0008, 0x0000, 0x622C,
		0xB7FC, 0x0004, 0x0000, 0x6524, 0x286E, 0x004E };
	int i;

	if (L(EXEC, 62) <= 0x80000 || W(EXEC, 20) >= 36)
		return 0;
	for (i = 0; i < 12; i++)
		if (W(0xFC0196, 2 * i) != look[i])
			return -1;
	return 1;
}

/*
 * The reset: what's to stay in exec's lists for it, and Kickstart from its
 * start. res: stage 2's module, in its place.
 */
static void __attribute__((noreturn)) again(u32 res, const struct host *h)
{
	static const u32 keep[4] = {
		STAGE2_ADDR, S2_MEM_END - STAGE2_ADDR, A500_CHIP_BASE, A500_CHIP_KEEP };
	u32 *m = (u32 *)(HOST_ADDR + sizeof(*h));	/* (after it: the device's name, then these) */
	struct host *to = (struct host *)HOST_ADDR;
	u8 *ml;
	int i;

	*to = *h;
	to->reset = 1;
	to->device = (char *)m;
	memcpy(m, disk.device, sizeof(disk.device));
	m += sizeof(disk.device) / 4;
	to->ext = (void *)HOST_EXT;
	memcpy(to->ext, h->ext, h->n_ext * sizeof(*h->ext));
	m[0] = res;				/* (the modules: one, and the end) */
	m[1] = 0;
	ml = (u8 *)(m + 2);			/* a MemList of two */
	memset(ml, 0, 14);
	ml[8] = 10;				/* NT_MEMORY */
	W(ml, 14) = 2;
	for (i = 0; i < 4; i++)
		L(ml, 16 + 4 * i) = keep[i];

	m = (u32 *)(ml + 32);
	m[0] = 0x266E003E;			/* movea.l MaxLocMem(a6),a3 */
	m[1] = 0x4EED0026;			/* jmp 0x26(a5): 0xFC01AA */

	exec_(-120, 0, 0, NULL, NULL);		/* Disable */
	if (capture() == 1) {
		u16 sum = 0;

		L(EXEC, 42) = (u32)m;		/* ColdCapture, in ExecBase's checksum */
		for (i = 34; i < 82; i += 2)
			sum += W(EXEC, i);
		W(EXEC, 82) = ~sum;
	}
	P(EXEC, 546) = ml;			/* KickMemPtr, KickTagPtr, KickCheckSum */
	P(EXEC, 550) = ml - 8;
	L(EXEC, 554) = exec_(-612, 0, 0, NULL, NULL);	/* SumKickData */
	exec_(-150, 0, 0, NULL, NULL);		/* SuperState */
	/* (Commodore's own way: the jump is fetched with the reset, which
	 * puts the ROM where the program was) */
	__asm__ volatile ("	move.w	#0x2700,%%sr\n"
			  "	lea	0x1000000,%%a0\n"
			  "	sub.l	-0x14(%%a0),%%a0\n"
			  "	move.l	4(%%a0),%%a0\n"
			  "	subq.l	#2,%%a0\n"
			  "	bra.s	1f\n"
			  "	nop\n"
			  "	.balignw 4,0x4e71\n"
			  "1:	reset\n"
			  "	jmp	(%%a0)" : : : "memory");
	__builtin_unreachable();
}

/* ---- the first time ---- */
#define DEFAULT_MB	8
#define MIN_MB		2
#define MAX_MB		31		/* (pfs's map: 65000 blocks) */

static const char *const why[] = { "", "Amiget.base can't be read.\n",
	"The disk is full, or it can't be written.\n", "Amiget.base is damaged.\n" };

/* 1: it's there, start; 0: not now; -1: it can't be, and why is said */
static int install(void)
{
	static u32 info[9] __attribute__((aligned(4)));
	u32 lock, room = 0, mb, need;
	int img = !exists("Amiget.img"), sys = !exists("Amiget.sys"), ok = -1;
	u8 *s2 = NULL, *fs = NULL, *heap = NULL;
	char b[40], *p;

	bf = Open("Amiget.base", OLD);
	if (!bf || Read(bf, &base, sizeof(base)) != sizeof(base) || L(base.magic, 0) != 0x416D6967 ||
	    L(base.magic, 4) != 0x65744232 || base.s2 != STAGE2_MAX) {
		say(why[3]);
		goto out;
	}
	lock = Lock("Amiget.base");
	if (!lock || !find_disk(lock) || !ffs()) {
		say("Amiget's drawer has to be on a hard disk partition with the fast file\n"
		    "system (FFS). Please copy it to one, and start it there.\n");
		if (lock)
			UnLock(lock);
		goto out;
	}
	if (dos_(-114, lock, info, 0))			/* Info */
		room = (info[3] - info[4]) * (info[5] == 512 ? 1 : 0) / 2048;
	UnLock(lock);
	say("\nWelcome to Amiget Linux!\n\n"
	    "This is its first start here: it makes two files in this drawer, its\n"
	    "system (1.5 MB) and a disk of its own, Amiget.img, for your files and\n"
	    "programs.\n");
	mb = 0;
	while (img && !mb) {
		say("\nHow many MB for Amiget.img, ");
		say_n(MIN_MB);
		say(" to ");
		say_n(MAX_MB);
		say("?\n(");
		say_n(room);
		say(" MB are free here. Return: ");
		say_n(DEFAULT_MB);
		say("; Q: not now) ");
		if (!answer(b, sizeof(b))) {
			mb = DEFAULT_MB;
		} else if ((b[0] | 32) == 'q') {
			ok = 0;
			goto out;
		}
		else
			for (p = b; *p >= '0' && *p <= '9' && mb < 1000; p++)
				mb = mb * 10 + *p - '0';
		need = mb + (sys ? 2 : 0) + mb / 64 + 1;	/* (the file system's own, too) */
		if (mb < MIN_MB || mb > MAX_MB) {
			say("That's not a size it can have.\n");
			mb = 0;
		} else if (need > room) {
			say("There isn't room for that here.\n");
			mb = 0;
			if (room < MIN_MB + (sys ? 3 : 1)) {
				say("Please make some first, and start it again.\n");
				goto out;
			}
		}
	}
	obuf = AllocMem(OBUF, MEMF_PUBLIC);
	heap = AllocMem(HEAP_BYTES, MEMF_PUBLIC);
	s2 = AllocMem(base.s2, MEMF_PUBLIC);
	fs = AllocMem(base.f, MEMF_PUBLIC);
	if (!obuf || !heap || !s2 || !fs) {
		say("There isn't enough memory free: please close some programs.\n");
		goto out;
	}
	free_mem_ptr = (u32)heap;
	free_mem_end_ptr = (u32)heap + HEAP_BYTES;
	total = (sys ? base.s2 + base.k + base.r : 0) + (mb << 20);
	say("\nUnpacking, a few minutes. Please leave the disk alone meanwhile.\n"
	    "0%                     50%                    100%\n");
	DeleteFile("Amiget.new");
	if (!sys)
		dos_(-66, bf, base.s2 + base.kgz + base.rgz, 0);	/* Seek, from here */
	else if (!(of = Open("Amiget.new", NEW)))
		failed = 2;
	else {
		if (Read(bf, s2, base.s2) != (int)base.s2)
			failed = 1;
		put(s2, base.s2);
		if (!failed)
			unpack(base.kgz, NULL, base.sum[0]);
		if (!failed)
			unpack(base.rgz, NULL, base.sum[1]);
		Close(of);
		of = 0;
		if (!failed && !Rename("Amiget.new", "Amiget.sys"))
			failed = 2;
	}
	if (!failed && img) {
		if (!unpack(base.fgz, fs, base.sum[2])) {
			of = Open("Amiget.new", NEW);
			if (!of)
				failed = 2;
			else {
				grow(fs, mb * 2048);
				Close(of);
				of = 0;
			}
		}
		if (!failed && !Rename("Amiget.new", "Amiget.img"))
			failed = 2;
	}
	say("\n\n");
	if (failed) {
		DeleteFile("Amiget.new");
		say(why[failed]);
		goto out;
	}
	ok = 1;
	lock = Lock("Amiget.img");
	if (lock) {			/* (all of it on the disk, before it's looked for there) */
		if (make_port())
			packet(P(BP(lock), 12), 27, 0);
		UnLock(lock);
	}
	Delay(150);
	say("It's all there. (Amiget.base isn't needed any more, unless you'd like\n"
	    "a new, empty disk some day: delete Amiget.img then, and start Amiget.)\n\n"
	    "Linux takes the whole machine: save your work, and close your programs.\n"
	    "To get back to AmigaDOS, reset.\n\n"
	    "Return: start Linux. Q: not now. ");
	if (answer(b, sizeof(b)) && (b[0] | 32) == 'q')
		ok = 0;
out:
	if (bf)
		Close(bf);
	if (obuf)
		FreeMem(obuf, OBUF);
	if (heap)
		FreeMem(heap, HEAP_BYTES);
	if (s2)
		FreeMem(s2, base.s2);
	if (fs)
		FreeMem(fs, base.f);
	return ok;
}

/* ---- the start ---- */
/* is p's memory where the chip RAM is claimed? */
static int in_way(const void *p)
{
	u32 a = (u32)p;

	return (a + 0x3000 > A500_CHIP_BASE && a < A500_CHIP_BASE + A500_CHIP_KEEP) ||
	       (a + 0x3000 > STAGE2_ADDR && a < S2_MEM_END);
}

/* straight to its place, a piece at a time */
static int load(u32 f, u32 to, u32 n)
{
	u32 k;

	for (; n; n -= k, to += k) {
		k = min(n, 0x10000u);
		if (Read(f, (void *)to, k) != (int)k)
			return 0;
	}
	return 1;
}

static char words[128];

static void add_words(const char *s, int n)
{
	int i = length(words);

	for (; n-- > 0 && *s >= ' ' && i < 126; s++)
		words[i++] = *s;
	words[i] = 0;
}

static void tool_types(void)
{
	u8 *icon = (u8 *)exec_(-408, 0, 0, NULL, "icon.library"), *o;
	char *t;

	if (!icon)
		return;
	o = (u8 *)lib(icon, -78, 0, 0, 0, 0, "Amiget", NULL);	/* GetDiskObject */
	if (o) {
		t = P(o, 54) ? (char *)lib(icon, -96, 0, 0, 0, 0, P(o, 54), "OPTIONS") : NULL;
		if (t)
			add_words(t, 126);
		lib(icon, -90, 0, 0, 0, 0, o, NULL);		/* FreeDiskObject */
	}
	exec_(-414, 0, 0, NULL, icon);
}

__attribute__((used)) int amiget_main(char *line, int len)
{
	static const struct { char magic[8]; } want = { "NugInfo" };
	const char *e = NULL;
	static const char nomem[] =
		"There isn't enough memory free: please close some programs, or reset first.\n";
	u32 lock, *info = NULL, root = 0, kmem = 0, rlen = 0, olddir = 0, fast_end = 0, sysf = 0;
	u8 *s2 = NULL, *mh;
	char *c, *c0, b[40];
	int i, k, opened = 0, have = 0;
	u32 res = 0;

	me = (u8 *)exec_(-294, 0, 0, NULL, NULL);	/* FindTask(0) */
	if (!L(me, 172)) {				/* (no CLI: Workbench) */
		exec_(-384, 0, 0, me + 92, NULL);
		wbmsg = (u8 *)exec_(-372, 0, 0, me + 92, NULL);
	}
	dos = (u8 *)exec_(-408, 0, 0, NULL, "dos.library");
	if (wbmsg) {
		if (L(wbmsg, 28) && P(wbmsg, 36))
			olddir = dos_(-126, L(P(wbmsg, 36), 0), 0, 0);	/* CurrentDir */
		tool_types();
	} else
		add_words(line, len);

	if ((!exists("Amiget.img") || !exists("Amiget.sys")) && exists("Amiget.base")) {
		i = install();
		if (i < 0)
			goto wait;
		if (!i)
			goto back;
	}
	lock = Lock("Amiget.img");
	if (lock) {
		e = blocks_of(lock, &opened);
		UnLock(lock);
		if (e)
			goto sorry;
	}
	sysf = Open("Amiget.sys", OLD);
	if (!sysf)
		sysf = Open("SYS:Amiget.sys", OLD);
	e = "Amiget.sys isn't here, or on SYS:.\n";
	if (!sysf)
		goto sorry;
	e = nomem;
	if (!make_port() || !(s2 = AllocMem(STAGE2_MAX, MEMF_PUBLIC)))
		goto sorry;
	if (Read(sysf, s2, STAGE2_MAX) == STAGE2_MAX)
		for (i = 0; i < STAGE2_MAX - 160; i += 2)
			if (L(s2, i) == L(want.magic, 0) && L(s2, i + 4) == L(want.magic, 4)) {
				info = (u32 *)(s2 + i);
				break;
			}
	for (i = 0; i < STAGE2_MAX - 32; i += 2)
		if (W(s2, i) == 0x4AFC && L(s2, i + 2) == STAGE2_ADDR + i)
			res = STAGE2_ADDR + i;
	if (!info || !res) {
		e = "Amiget.sys isn't whole.\n";
		goto sorry;
	}
	c0 = c = (char *)(info + 8);			/* (the words, after what it has) */
	k = length(c);
	if (words[0] && k < 126) {
		c[k++] = ' ';
		for (i = 0; words[i] && k < 127; i++)
			c[k++] = words[i];
		c[k] = 0;
	}

	/* the places it goes to, in the fast RAM: nobody else's, or not at all */
	kmem = (info[4] + 4095) & ~4095u;
	rlen = info[7];
	for (mh = P(EXEC, 322); P(mh, 0); mh = P(mh, 0))
		if (!(W(mh, 14) & 2) && L(mh, 20) <= KERNEL_ADDR && L(mh, 24) > KERNEL_ADDR)
			fast_end = L(mh, 24);
	root = (fast_end - rlen - 64) & ~4095u;
	if (!fast_end || root < KERNEL_ADDR + kmem) {
		e = "Amiget Linux needs 2 MB of fast RAM at $200000 (an A590's, say).\n";
		goto sorry;
	}
	if (host.n_ext * sizeof(*ext) > HOST_EXT_MAX) {
		e = "Amiget.img is in too many pieces: please copy it, and delete the old one.\n";
		goto sorry;
	}
	e = "Another program is in the part of the fast RAM that Linux needs: please close\n"
	    "some, or reset and start Amiget first.\n";
	if (!AllocAbs(kmem, KERNEL_ADDR))
		goto sorry;
	have = 1;
	if (!AllocAbs(fast_end - root, root))
		goto sorry;
	have = 2;
	each_disk(note_handler, NULL);
	for (i = 0; i < nhandler; i++)		/* (their stacks, and what they read into) */
		if (in_way(handler[i]))
			goto sorry;
	if (in_way(s2) || in_way(port) || in_way(ext) || in_way((void *)((u32)b - 0x1000)) ||
	    in_way(&host) || in_way(amiget_main) || in_way(blk))
		goto sorry;
	say(ext && !word(c0, "a500.direct") && capture() >= 0 ? "Starting Amiget Linux: a few seconds, and a reset...\n" :
	    "Starting Amiget Linux...\n");
	if (!load(sysf, KERNEL_ADDR, info[3]) || !load(sysf, root, rlen)) {
		e = "Amiget.sys can't be read, or it isn't whole.\n";
		goto sorry;
	}
	host.sum = sum_of((void *)root, rlen, sum_of((void *)KERNEL_ADDR, info[3], 0));
	Close(sysf);
	if (opened)
		exec_(-450, 0, 0, NULL, io);	/* CloseDevice */
	if (con)
		Close(con);
	con = 0;

	/* no way back from here */
	host.root = root;
	stop_others(0);
	each_disk(settle, NULL);
	stop_others(1);
	claim(A500_CHIP_BASE, A500_CHIP_BASE + A500_CHIP_KEEP);
	claim(STAGE2_ADDR, S2_MEM_END);
	memcpy((void *)STAGE2_ADDR, s2, STAGE2_MAX);
	if (ext && !word(c0, "a500.direct") && capture() >= 0)
		again(res, &host);
	{
		register void *a1 __asm__("a1") = NULL;
		register void *a2 __asm__("a2") = &host;

		__asm__ volatile ("jmp %c2" : : "a" (a1), "a" (a2), "i" (STAGE2_ADDR) : "memory");
		__builtin_unreachable();
	}

sorry:
	say(e);
wait:
	if (wbmsg) {
		say("\n(Return closes this window.) ");
		answer(b, sizeof(b));
	}
back:
	if (sysf)
		Close(sysf);
	if (s2)
		FreeMem(s2, STAGE2_MAX);
	if (have > 1)
		FreeMem(root, fast_end - root);
	if (have)
		FreeMem(KERNEL_ADDR, kmem);
	if (ext)
		FreeMem(ext, ext_cap * sizeof(*ext));
	if (opened)
		exec_(-450, 0, 0, NULL, io);		/* CloseDevice */
	if (blk)
		FreeMem(blk, 512);
	if (sig >= 0)
		exec_(-336, sig, 0, NULL, NULL);	/* FreeSignal */
	if (port)
		FreeMem(port, 36 + 64);
	if (con)
		Close(con);
	if (wbmsg) {
		if (L(wbmsg, 28) && P(wbmsg, 36))
			dos_(-126, olddir, 0, 0);
		exec_(-132, 0, 0, NULL, NULL);	/* (Forbid: Workbench unloads us) */
		exec_(-378, 0, 0, NULL, wbmsg);	/* ReplyMsg */
	}
	return e ? 20 : 0;
}
