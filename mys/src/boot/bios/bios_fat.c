/**
 * @file src/boot/bios/bios_fat.c
 * @brief read-only FAT12/16/32 reader (with VFAT long names) over BIOS ATA
 */
#include "bios_fat.h"

#define FAT_END 0xFFFFFFFFUL

static UINT16 rd16(const UINT8 *p)
{
    return (UINT16)(p[0] | ((UINT16)p[1] << 8));
}

static UINT32 rd32(const UINT8 *p)
{
    return (UINT32)p[0] | ((UINT32)p[1] << 8) | ((UINT32)p[2] << 16) | ((UINT32)p[3] << 24);
}

static UINT32 cluster_lba(const FatFs *fs, UINT32 cluster)
{
    return fs->data_lba + (cluster - 2) * fs->sectors_per_cluster;
}

static UINT32 fat_next(const FatFs *fs, UINT32 cluster)
{
    UINT8 sec[512];
    UINT32 off = fs->fat32 ? (cluster * 4) : (cluster * 2);
    UINT32 lba = fs->fat_lba + off / 512;
    UINT32 value;

    if (platform_disk_read(lba, sec) != 0) return FAT_END;
    off %= 512;
    if (fs->fat32) {
        value = rd32(sec + off) & 0x0FFFFFFF;
        return value >= 0x0FFFFFF8 ? FAT_END : value;
    }
    value = rd16(sec + off);
    return value >= 0xFFF8 ? FAT_END : value;
}

static int name_ci(const char *a, const char *b)
{
    while (*a && *b) {
        char ca = *a++;
        char cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return 0;
    }
    return *a == *b;
}

static void format83(const UINT8 *e, char *out, int cap)
{
    int n = 0, i;
    for (i = 0; i < 8 && e[i] != ' ' && n < cap - 1; ++i)
        out[n++] = (char)e[i];
    if (e[8] != ' ' && n < cap - 1) {
        out[n++] = '.';
        for (i = 8; i < 11 && e[i] != ' ' && n < cap - 1; ++i)
            out[n++] = (char)e[i];
    }
    out[n] = 0;
}

static void lfn_store(char *lfn, int cap, const UINT8 *e)
{
    int seq = e[0] & 0x1F;
    int base = (seq - 1) * 13;
    const UINT8 *p = e + 1;
    UINT16 chars[13];
    int i, k = 0;

    if (e[0] & 0x40)
        for (i = 0; i < cap; ++i) lfn[i] = 0;

    for (i = 0; i < 5; ++i) chars[k++] = rd16(p + i * 2);
    for (i = 0; i < 6; ++i) chars[k++] = rd16(e + 14 + i * 2);
    for (i = 0; i < 2; ++i) chars[k++] = rd16(e + 28 + i * 2);

    for (i = 0; i < 13; ++i) {
        UINT16 c = chars[i];
        int pos = base + i;
        if (pos >= cap - 1) break;
        if (c == 0 || c == 0xFFFF) { lfn[pos] = 0; break; }
        lfn[pos] = (char)(c < 128 ? c : '?');
    }
    lfn[cap - 1] = 0;
}

typedef int (*DirCb)(void *ctx, const char *name, UINT32 first, UINT32 size);

static int scan_dir(const FatFs *fs, UINT32 lba, UINT32 sectors, DirCb cb, void *ctx)
{
    UINT8 sec[512];
    char lfn[256];
    int have_lfn = 0;
    UINT32 s;
    int i;

    for (s = 0; s < sectors; ++s) {
        if (platform_disk_read(lba + s, sec) != 0) return -1;
        for (i = 0; i + 32 <= 512; i += 32) {
            UINT8 attr;
            char name[256];
            UINT32 first, size;

            if (sec[i] == 0x00) return 0;
            if (sec[i] == 0xE5) { have_lfn = 0; continue; }
            attr = sec[i + 11];

            if ((attr & 0x3F) == 0x0F) {
                if (!have_lfn) {
                    int j;
                    for (j = 0; j < (int)sizeof(lfn); ++j) lfn[j] = 0;
                    have_lfn = 1;
                }
                lfn_store(lfn, (int)sizeof(lfn), sec + i);
                continue;
            }
            if (attr & 0x08) { have_lfn = 0; continue; }

            if (have_lfn && lfn[0]) {
                int n = 0;
                while (lfn[n] && n < 255) { name[n] = lfn[n]; ++n; }
                name[n] = 0;
            } else {
                format83(sec + i, name, (int)sizeof(name));
            }

            first = (UINT32)rd16(sec + i + 26) | ((UINT32)rd16(sec + i + 20) << 16);
            size = rd32(sec + i + 28);
            have_lfn = 0;
            if (cb(ctx, name, first, size)) return 1;
        }
    }
    return 0;
}

typedef struct {
    const char *want;
    UINT32 first;
    UINT32 size;
    int found;
} FindCtx;

static int find_cb(void *ctx, const char *name, UINT32 first, UINT32 size)
{
    FindCtx *f = (FindCtx*)ctx;
    if (name_ci(name, f->want)) {
        f->first = first;
        f->size = size;
        f->found = 1;
        return 1;
    }
    return 0;
}

static int find_entry(const FatFs *fs, const char *name, UINT32 *first, UINT32 *size)
{
    FindCtx f;
    UINT32 cluster;

    f.want = name;
    f.first = 0;
    f.size = 0;
    f.found = 0;

    if (!fs->fat32) {
        UINT32 root_sectors = (fs->root_entries * 32 + 511) / 512;
        scan_dir(fs, fs->root_lba, root_sectors, find_cb, &f);
    } else {
        cluster = fs->root_cluster;
        while (cluster >= 2 && cluster != FAT_END) {
            scan_dir(fs, cluster_lba(fs, cluster), fs->sectors_per_cluster, find_cb, &f);
            if (f.found) break;
            cluster = fat_next(fs, cluster);
        }
    }

    if (!f.found) return -1;
    if (first) *first = f.first;
    if (size) *size = f.size;
    return 0;
}

int fat_mount(FatFs *fs, UINT32 part_lba)
{
    UINT8 bs[512];
    UINT32 reserved, fat16, fat32, root_dir_sectors;

    if (!fs || platform_disk_read(part_lba, bs) != 0) return -1;
    if (bs[510] != 0x55 || bs[511] != 0xAA) return -1;

    fs->bytes_per_sector = rd16(bs + 11);
    fs->sectors_per_cluster = bs[13];
    reserved = rd16(bs + 14);
    fs->num_fats = bs[16];
    fs->root_entries = rd16(bs + 17);
    fat16 = rd16(bs + 22);
    fat32 = rd32(bs + 36);
    fs->fat_size = fat16 ? fat16 : fat32;
    fs->fat32 = (fat16 == 0);
    fs->part_lba = part_lba;
    fs->fat_lba = part_lba + reserved;
    fs->root_lba = fs->fat_lba + fs->num_fats * fs->fat_size;
    root_dir_sectors = fs->fat32 ? 0 : ((fs->root_entries * 32 + 511) / 512);
    fs->data_lba = fs->root_lba + root_dir_sectors;
    fs->root_cluster = fs->fat32 ? rd32(bs + 44) : 0;

    if (fs->bytes_per_sector != 512 || fs->sectors_per_cluster == 0 ||
        fs->fat_size == 0 || fs->num_fats == 0)
        return -1;
    return 0;
}

int fat_file_size(FatFs *fs, const char *name, UINT32 *size)
{
    if (!fs || !size) return -1;
    return find_entry(fs, name, 0, size);
}

int fat_read_file(FatFs *fs, const char *name, void *buf, UINTN cap, UINTN *out_size)
{
    UINT8 sec[512];
    UINT8 *dst = (UINT8*)buf;
    UINT32 first, size, cluster;
    UINTN got = 0;

    if (!fs || !buf) return -1;
    if (find_entry(fs, name, &first, &size) != 0) return -1;

    cluster = first;
    while (cluster >= 2 && cluster != FAT_END && got < size && got < cap) {
        UINT32 lba = cluster_lba(fs, cluster);
        UINT32 s;
        for (s = 0; s < fs->sectors_per_cluster; ++s) {
            UINTN n, i;
            if (platform_disk_read(lba + s, sec) != 0) break;
            n = 512;
            if (n > (UINTN)(size - got)) n = (UINTN)(size - got);
            if (n > cap - got) n = cap - got;
            for (i = 0; i < n; ++i) dst[got + i] = sec[i];
            got += n;
            if (got >= size || got >= cap) break;
        }
        cluster = fat_next(fs, cluster);
    }

    if (out_size) *out_size = got;
    return got >= size ? (int)got : -1;
}

typedef struct {
    FatListCb cb;
    void *ctx;
} ListCtx;

static int list_cb(void *ctx, const char *name, UINT32 first, UINT32 size)
{
    ListCtx *l = (ListCtx*)ctx;
    (void)first;
    l->cb(name, size, l->ctx);
    return 0;
}

int fat_list_root(FatFs *fs, FatListCb cb, void *ctx)
{
    ListCtx l;
    UINT32 cluster;

    if (!fs || !cb) return -1;
    l.cb = cb;
    l.ctx = ctx;

    if (!fs->fat32) {
        UINT32 root_sectors = (fs->root_entries * 32 + 511) / 512;
        return scan_dir(fs, fs->root_lba, root_sectors, list_cb, &l) < 0 ? -1 : 0;
    }

    cluster = fs->root_cluster;
    while (cluster >= 2 && cluster != FAT_END) {
        if (scan_dir(fs, cluster_lba(fs, cluster), fs->sectors_per_cluster,
                     list_cb, &l) < 0)
            return -1;
        cluster = fat_next(fs, cluster);
    }
    return 0;
}
