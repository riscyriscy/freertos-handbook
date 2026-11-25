#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lfs.h"

/* Power loss on a flash model, on the host. The model is a block device in RAM with the rules of
   NOR flash: an erase sets every bit of a block to 1, a program can only clear bits, and the
   erases of each block are counted. The model can cut the power at the Nth erase or program since
   it was armed. The cut operation is applied halfway, an erase to the first half of the block and
   a program to the first half of its bytes, and every later call fails, as it does when the
   processor has no power. A test then restores the power, mounts again and checks what is left.
   Three stores take the same update: one record rewritten in place, two slots with a sequence
   number and a checksum, and a file in littlefs. */

enum { BLOCK = 4096, BLOCKS = 64, PROG = 16, RECORD = 200 };

static struct {
    uint8_t mem[BLOCKS * BLOCK];
    uint32_t erases[BLOCKS];
    uint32_t ops; /* erases and programs since the power was last switched on */
    uint32_t erase_ops;
    uint32_t prog_ops;
    uint32_t cut_at; /* the operation that loses the power, or 0 for none */
    bool dead;
} flash;

static void flash_reset(void)
{
    memset(flash.mem, 0xFF, sizeof flash.mem);
    memset(flash.erases, 0, sizeof flash.erases);
    flash.ops = 0;
    flash.erase_ops = 0;
    flash.prog_ops = 0;
    flash.cut_at = 0;
    flash.dead = false;
}

static void power_on(uint32_t cut_at)
{
    flash.ops = 0;
    flash.erase_ops = 0;
    flash.prog_ops = 0;
    flash.cut_at = cut_at;
    flash.dead = false;
}

static int flash_read(uint32_t block, uint32_t off, void *buffer, uint32_t size)
{
    if (flash.dead) {
        return LFS_ERR_IO;
    }
    memcpy(buffer, &flash.mem[block * BLOCK + off], size);
    return 0;
}

/* Returns true when this operation is the one that loses the power. */
static bool flash_count(void)
{
    flash.ops++;
    if (flash.cut_at != 0u && flash.ops == flash.cut_at) {
        flash.dead = true;
    }
    return flash.dead;
}

static int flash_prog(uint32_t block, uint32_t off, const void *buffer, uint32_t size)
{
    if (flash.dead) {
        return LFS_ERR_IO;
    }
    bool cut = flash_count();
    flash.prog_ops++;
    uint32_t n = cut ? size / 2u : size;
    const uint8_t *src = buffer;
    for (uint32_t i = 0; i < n; i++) {
        flash.mem[block * BLOCK + off + i] &= src[i];
    }
    return cut ? LFS_ERR_IO : 0;
}

static int flash_erase(uint32_t block)
{
    if (flash.dead) {
        return LFS_ERR_IO;
    }
    bool cut = flash_count();
    flash.erase_ops++;
    flash.erases[block]++;
    memset(&flash.mem[block * BLOCK], 0xFF, cut ? BLOCK / 2u : BLOCK);
    return cut ? LFS_ERR_IO : 0;
}

static int flash_sync(void)
{
    return flash.dead ? LFS_ERR_IO : 0;
}

/* ---- the record: 200 bytes whose content tells the version that wrote it */

static void fill_record(uint8_t *r, uint8_t version)
{
    for (unsigned i = 0; i < RECORD; i++) {
        r[i] = (uint8_t)(version + i);
    }
}

typedef enum { OLD, NEW, EMPTY, TORN } outcome_t;

static outcome_t classify(const uint8_t *r, uint8_t old_version, uint8_t new_version)
{
    uint8_t want[RECORD];
    fill_record(want, old_version);
    if (memcmp(r, want, RECORD) == 0) {
        return OLD;
    }
    fill_record(want, new_version);
    if (memcmp(r, want, RECORD) == 0) {
        return NEW;
    }
    for (unsigned i = 0; i < RECORD; i++) {
        if (r[i] != 0xFF) {
            return TORN;
        }
    }
    return EMPTY;
}

/* ---- store 1: one record in block 0, rewritten in place */

static void inplace_write(uint8_t version)
{
    uint8_t padded[RECORD + 8];
    memset(padded, 0xFF, sizeof padded);
    fill_record(padded, version);
    if (flash_erase(0) != 0) {
        return;
    }
    for (uint32_t off = 0; off < sizeof padded; off += PROG) {
        if (flash_prog(0, off, &padded[off], PROG) != 0) {
            return;
        }
    }
}

static outcome_t inplace_read(uint8_t old_version, uint8_t new_version)
{
    uint8_t r[RECORD];
    memcpy(r, flash.mem, RECORD);
    return classify(r, old_version, new_version);
}

/* ---- store 2: two slots in blocks 0 and 1. A slot holds a sequence number, the record and a
   checksum. An update writes the slot with the lower number, and a read takes the valid slot with
   the higher number. */

typedef struct {
    uint32_t seq;
    uint8_t data[RECORD];
    uint32_t crc;
} slot_t;

_Static_assert(sizeof(slot_t) % PROG == 0, "a slot is a whole number of program units");

static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

static bool slot_valid(const slot_t *s)
{
    return s->seq != 0xFFFFFFFFu && s->crc == crc32((const uint8_t *)s, 4u + RECORD);
}

static void slot_load(unsigned n, slot_t *s)
{
    memcpy(s, &flash.mem[n * BLOCK], sizeof *s);
}

static void twoslot_write(uint8_t version)
{
    slot_t cur[2];
    slot_load(0, &cur[0]);
    slot_load(1, &cur[1]);
    uint32_t seq0 = slot_valid(&cur[0]) ? cur[0].seq : 0u;
    uint32_t seq1 = slot_valid(&cur[1]) ? cur[1].seq : 0u;
    unsigned target = seq0 <= seq1 ? 0u : 1u;
    slot_t s;
    memset(&s, 0xFF, sizeof s);
    s.seq = (seq0 > seq1 ? seq0 : seq1) + 1u;
    fill_record(s.data, version);
    s.crc = crc32((const uint8_t *)&s, 4u + RECORD);
    if (flash_erase(target) != 0) {
        return;
    }
    for (uint32_t off = 0; off < sizeof s; off += PROG) {
        if (flash_prog(target, off, (const uint8_t *)&s + off, PROG) != 0) {
            return;
        }
    }
}

static outcome_t twoslot_read(uint8_t old_version, uint8_t new_version)
{
    slot_t s[2];
    slot_load(0, &s[0]);
    slot_load(1, &s[1]);
    bool v0 = slot_valid(&s[0]);
    bool v1 = slot_valid(&s[1]);
    if (!v0 && !v1) {
        return EMPTY;
    }
    const slot_t *best = (v0 && (!v1 || s[0].seq > s[1].seq)) ? &s[0] : &s[1];
    return classify(best->data, old_version, new_version);
}

/* ---- store 3: a file in littlefs */

static uint8_t read_buffer[PROG], prog_buffer[PROG], lookahead[16], file_buffer[PROG];

static const struct lfs_config lfs_cfg_template = {
    .read = NULL, /* set in lfs_config_make */
    .read_size = PROG,
    .prog_size = PROG,
    .block_size = BLOCK,
    .block_count = BLOCKS,
    .block_cycles = 100,
    .cache_size = PROG,
    .lookahead_size = sizeof lookahead,
};

static int lfs_read_cb(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, void *p,
                       lfs_size_t n)
{
    (void)c;
    return flash_read(b, o, p, n);
}

static int lfs_prog_cb(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, const void *p,
                       lfs_size_t n)
{
    (void)c;
    return flash_prog(b, o, p, n);
}

static int lfs_erase_cb(const struct lfs_config *c, lfs_block_t b)
{
    (void)c;
    return flash_erase(b);
}

static int lfs_sync_cb(const struct lfs_config *c)
{
    (void)c;
    return flash_sync();
}

static struct lfs_config lfs_config_make(int32_t block_cycles)
{
    struct lfs_config c = lfs_cfg_template;
    c.read = lfs_read_cb;
    c.prog = lfs_prog_cb;
    c.erase = lfs_erase_cb;
    c.sync = lfs_sync_cb;
    c.read_buffer = read_buffer;
    c.prog_buffer = prog_buffer;
    c.lookahead_buffer = lookahead;
    c.block_cycles = block_cycles;
    return c;
}

static const struct lfs_file_config file_cfg = {.buffer = file_buffer};

static int lfs_put(lfs_t *fs, const char *name, int flags, const void *data, lfs_size_t n)
{
    lfs_file_t f;
    int rc = lfs_file_opencfg(fs, &f, name, flags, &file_cfg);
    if (rc < 0) {
        return rc;
    }
    lfs_ssize_t w = lfs_file_write(fs, &f, data, n);
    int rc2 = lfs_file_close(fs, &f);
    return w < 0 ? (int)w : rc2;
}

static void lfs_write_version(uint8_t version)
{
    struct lfs_config c = lfs_config_make(100);
    lfs_t fs;
    uint8_t r[RECORD];
    fill_record(r, version);
    if (lfs_mount(&fs, &c) != 0) {
        return;
    }
    (void)lfs_put(&fs, "config", LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC, r, sizeof r);
    (void)lfs_unmount(&fs);
}

/* Returns the outcome, or -1 when the mount fails, or -2 when the file is missing. */
static int lfs_read_version(uint8_t old_version, uint8_t new_version)
{
    struct lfs_config c = lfs_config_make(100);
    lfs_t fs;
    lfs_file_t f;
    uint8_t r[RECORD];
    if (lfs_mount(&fs, &c) != 0) {
        return -1;
    }
    int rc = lfs_file_opencfg(&fs, &f, "config", LFS_O_RDONLY, &file_cfg);
    if (rc < 0) {
        (void)lfs_unmount(&fs);
        return -2;
    }
    lfs_ssize_t n = lfs_file_read(&fs, &f, r, sizeof r);
    (void)lfs_file_close(&fs, &f);
    (void)lfs_unmount(&fs);
    if (n != RECORD) {
        return TORN;
    }
    return classify(r, old_version, new_version);
}

/* ---- the cut test: restore the image, cut at operation k, power on, and read */

typedef struct {
    uint32_t points;
    uint32_t count[4];
    uint32_t mount_failed;
    uint32_t missing;
    uint32_t not_writable;
} result_t;

static uint8_t image[sizeof flash.mem];

static void run_cuts(const char *name, void (*write)(uint8_t), int (*read)(uint8_t, uint8_t),
                     void (*prepare)(void))
{
    result_t res = {0};
    flash_reset();
    prepare();
    memcpy(image, flash.mem, sizeof image);
    power_on(0);
    write('B');
    uint32_t total = flash.ops;
    uint32_t erase_ops = flash.erase_ops;
    uint32_t prog_ops = flash.prog_ops;
    /* The cut points are the operations 1 to total, and the point after the last operation, where
       the update is complete. */
    for (uint32_t k = 1; k <= total + 1u; k++) {
        memcpy(flash.mem, image, sizeof image);
        power_on(k);
        write('B');
        power_on(0);
        int o = read('A', 'B');
        res.points++;
        if (o == -1) {
            res.mount_failed++;
        } else if (o == -2) {
            res.missing++;
        } else {
            res.count[o]++;
        }
        /* After a cut the store must take the next update. */
        write('C');
        if (read('C', 'C') != (int)OLD) {
            res.not_writable++;
        }
    }
    printf("%-9s erases %2u  programs %2u  cuts %2u: old %2u  new %2u  empty %2u  torn %2u\n", name,
           (unsigned)erase_ops, (unsigned)prog_ops, (unsigned)res.points, (unsigned)res.count[OLD],
           (unsigned)res.count[NEW], (unsigned)res.count[EMPTY], (unsigned)res.count[TORN]);
    printf("          mount failed %u  file missing %u  next update failed %u\n",
           (unsigned)res.mount_failed, (unsigned)res.missing, (unsigned)res.not_writable);
}

static void prepare_inplace(void)
{
    inplace_write('A');
}

static int inplace_read_any(uint8_t o, uint8_t n)
{
    return (int)inplace_read(o, n);
}

static void prepare_twoslot(void)
{
    twoslot_write('A');
}

static int twoslot_read_any(uint8_t o, uint8_t n)
{
    return (int)twoslot_read(o, n);
}

static void prepare_lfs(void)
{
    struct lfs_config c = lfs_config_make(100);
    lfs_t fs;
    (void)lfs_format(&fs, &c);
    lfs_write_version('A');
}

/* ---- the wear test: 20000 lines of 48 bytes in a file that is cut to zero at 2048 bytes */

enum { LINES = 20000, LINE = 48, FILE_LIMIT = 2048 };

static void report_wear(const char *name)
{
    uint32_t total = 0, used = 0, max = 0, min = 0xFFFFFFFFu;
    for (unsigned b = 0; b < BLOCKS; b++) {
        total += flash.erases[b];
        if (flash.erases[b] != 0u) {
            used++;
            max = flash.erases[b] > max ? flash.erases[b] : max;
            min = flash.erases[b] < min ? flash.erases[b] : min;
        }
    }
    printf("%-29s erases %5u  blocks %2u of %u  most %4u  fewest %4u\n", name, (unsigned)total,
           (unsigned)used, BLOCKS, (unsigned)max, (unsigned)(used ? min : 0u));
}

static void wear_naive(void)
{
    uint8_t line[LINE];
    uint32_t off = 0;
    flash_reset();
    memset(line, 'x', sizeof line);
    for (unsigned i = 0; i < LINES; i++) {
        if (off + LINE > BLOCK) {
            (void)flash_erase(2);
            off = 0;
        }
        for (uint32_t p = 0; p < LINE; p += PROG) {
            (void)flash_prog(2, off + p, &line[p], PROG);
        }
        off += LINE;
    }
    report_wear("ring in one block");
}

static void wear_lfs(unsigned lines_per_sync, const char *name)
{
    struct lfs_config c = lfs_config_make(100);
    lfs_t fs;
    flash_reset();
    (void)lfs_format(&fs, &c);
    (void)lfs_mount(&fs, &c);
    uint32_t size = 0;
    uint8_t batch[LINE * 16];
    for (unsigned i = 0; i < sizeof batch; i++) {
        batch[i] = 'x';
    }
    for (unsigned i = 0; i < LINES; i += lines_per_sync) {
        int flags = LFS_O_WRONLY | LFS_O_CREAT | (size >= FILE_LIMIT ? LFS_O_TRUNC : LFS_O_APPEND);
        if (size >= FILE_LIMIT) {
            size = 0;
        }
        if (lfs_put(&fs, "log", flags, batch, LINE * lines_per_sync) != 0) {
            printf("write failed at line %u\n", i);
            return;
        }
        size += LINE * lines_per_sync;
    }
    lfs_ssize_t used = lfs_fs_size(&fs);
    (void)lfs_unmount(&fs);
    report_wear(name);
    printf("%-29s blocks in use at the end: %d\n", "", (int)used);
}

int main(void)
{
    printf("flash model: %u blocks of %u bytes, program unit %u bytes, record %u bytes\n", BLOCKS,
           BLOCK, PROG, RECORD);
    printf("update of one record, power cut at every erase and program:\n");
    run_cuts("in place", inplace_write, inplace_read_any, prepare_inplace);
    run_cuts("two slots", twoslot_write, twoslot_read_any, prepare_twoslot);
    run_cuts("littlefs", lfs_write_version, lfs_read_version, prepare_lfs);
    printf("%u lines of %u bytes, in a file kept under %u bytes:\n", LINES, LINE, FILE_LIMIT);
    wear_naive();
    wear_lfs(1, "littlefs, sync each line");
    wear_lfs(16, "littlefs, sync each 16 lines");
    printf("littlefs buffers of the configuration: %u bytes\n",
           (unsigned)(sizeof read_buffer + sizeof prog_buffer + sizeof lookahead +
                      sizeof file_buffer));
    return 0;
}
