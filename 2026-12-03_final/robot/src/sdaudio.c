// sdaudio.c：极简只读 FAT32 + WAV 解析，配合 sound.c 的流式播放
//
// 只实现播放需要的最少功能：找到第一个分区（或整卡无分区）的 FAT32 → 在根目录找 DOGX 文件夹 →
// 在里面找 8.3 文件名 → 顺着簇链按顺序读。不支持长文件名、exFAT、写入。

#include "sdaudio.h"
#include "debug.h"
#include "sdcard.h"
#include "sound.h"

static uint8_t sec[512];         // 数据扇区缓存
static uint8_t fat_sec[512];     // FAT 表扇区缓存
static uint32_t sec_lba = 0xFFFFFFFFUL;
static uint32_t fat_sec_lba = 0xFFFFFFFFUL;

static uint8_t mounted = 0;
static uint32_t fat_lba;         // FAT 表起始扇区
static uint32_t data_lba;        // 数据区起始扇区（簇 2）
static uint32_t root_cluster;
static uint8_t spc;              // 每簇扇区数
static uint32_t dogx_cluster;    // DOGX 文件夹的起始簇

// 当前打开的文件（同一时间只放一个）
static uint32_t f_cluster;       // 当前簇
static uint32_t f_pos;           // 文件内位置（字节）
static uint32_t f_size;

static uint16_t
Rd16(const uint8_t *p)
{
    return (uint16_t) (p[0] | (p[1] << 8));
}

static uint32_t
Rd32(const uint8_t *p)
{
    return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

static uint8_t
LoadSector(uint32_t lba)
{
    if (lba == sec_lba) {
        return 1;
    }
    if (!SdReadBlock(lba, sec)) {
        sec_lba = 0xFFFFFFFFUL;
        return 0;
    }
    sec_lba = lba;
    return 1;
}

static uint32_t
ClusterLba(uint32_t c)
{
    return data_lba + (c - 2U) * spc;
}

// 下一个簇；0 = 读失败，>= 0x0FFFFFF8 = 文件结束
static uint32_t
NextCluster(uint32_t c)
{
    uint32_t lba = fat_lba + (c * 4U) / 512U;
    if (lba != fat_sec_lba) {
        if (!SdReadBlock(lba, fat_sec)) {
            fat_sec_lba = 0xFFFFFFFFUL;
            return 0;
        }
        fat_sec_lba = lba;
    }
    return Rd32(&fat_sec[(c * 4U) % 512U]) & 0x0FFFFFFFUL;
}

// 在一个目录里找 11 字节的 8.3 名字，找到返回 1，并给出起始簇和大小
static uint8_t
FindEntry(uint32_t dir_cluster, const char name83[11], uint32_t *cluster, uint32_t *size, uint8_t want_dir)
{
    uint32_t c = dir_cluster;
    while (c >= 2U && c < 0x0FFFFFF8UL) {
        for (uint8_t s = 0; s < spc; s++) {
            if (!LoadSector(ClusterLba(c) + s)) {
                return 0;
            }
            for (uint16_t off = 0; off < 512; off += 32) {
                const uint8_t *e = &sec[off];
                if (e[0] == 0x00) {
                    return 0;   // 目录结束
                }
                if (e[0] == 0xE5 || e[11] == 0x0F || (e[11] & 0x08)) {
                    continue;   // 已删除、长文件名片段、卷标
                }
                uint8_t is_dir = (e[11] & 0x10) ? 1 : 0;
                if (is_dir != want_dir) {
                    continue;
                }
                uint8_t same = 1;
                for (uint8_t i = 0; i < 11; i++) {
                    if (e[i] != (uint8_t) name83[i]) {
                        same = 0;
                        break;
                    }
                }
                if (same) {
                    *cluster = ((uint32_t) Rd16(&e[20]) << 16) | Rd16(&e[26]);
                    *size = Rd32(&e[28]);
                    return 1;
                }
            }
        }
        c = NextCluster(c);
    }
    return 0;
}

// 从当前文件位置往后读 n 个字节，返回实际读到的数量
static uint16_t
FileRead(uint8_t *dst, uint16_t n)
{
    uint16_t got = 0;
    uint32_t cluster_bytes = (uint32_t) spc * 512U;
    while (got < n && f_pos < f_size) {
        uint32_t in_cluster = f_pos % cluster_bytes;
        if (f_pos != 0 && in_cluster == 0) {
            f_cluster = NextCluster(f_cluster);   // 跨簇
            if (f_cluster < 2U || f_cluster >= 0x0FFFFFF8UL) {
                break;
            }
        }
        if (!LoadSector(ClusterLba(f_cluster) + in_cluster / 512U)) {
            break;
        }
        uint16_t off = (uint16_t) (in_cluster % 512U);
        uint16_t take = (uint16_t) (512U - off);
        if (take > n - got) {
            take = n - got;
        }
        if (take > f_size - f_pos) {
            take = (uint16_t) (f_size - f_pos);
        }
        for (uint16_t i = 0; i < take; i++) {
            dst[got + i] = sec[off + i];
        }
        got += take;
        f_pos += take;
    }
    return got;
}

static uint8_t
FileSkip(uint32_t n)
{
    uint8_t tmp[64];
    while (n > 0) {
        uint16_t k = (n > sizeof tmp) ? sizeof tmp : (uint16_t) n;
        if (FileRead(tmp, k) != k) {
            return 0;
        }
        n -= k;
    }
    return 1;
}

static uint8_t
Mount(void)
{
    mounted = 0;
    sec_lba = 0xFFFFFFFFUL;
    fat_sec_lba = 0xFFFFFFFFUL;
    if (!LoadSector(0)) {
        return 0;
    }
    uint32_t part = 0;
    if (sec[510] != 0x55 || sec[511] != 0xAA) {
        DebugPuts("[sd] no boot signature in sector 0\n");
        return 0;
    }
    // 扇区 0 不是 FAT32 引导扇区，就当成 MBR，取第一个分区
    if (!(sec[82] == 'F' && sec[83] == 'A' && sec[84] == 'T' && sec[85] == '3' && sec[86] == '2')) {
        uint8_t type = sec[0x1C2];
        if (type != 0x0B && type != 0x0C) {
            DebugPuts("[sd] first partition is not FAT32 (exFAT / NTFS?), please format as FAT32\n");
            return 0;
        }
        part = Rd32(&sec[0x1C6]);
        if (!LoadSector(part)) {
            return 0;
        }
    }
    if (Rd16(&sec[11]) != 512) {
        DebugPuts("[sd] sector size is not 512\n");
        return 0;
    }
    spc = sec[13];
    uint16_t reserved = Rd16(&sec[14]);
    uint8_t nfats = sec[16];
    uint32_t fat_size = Rd32(&sec[36]);
    root_cluster = Rd32(&sec[44]);
    fat_lba = part + reserved;
    data_lba = fat_lba + (uint32_t) nfats * fat_size;

    uint32_t size;
    if (!FindEntry(root_cluster, "DOGX       ", &dogx_cluster, &size, 1)) {
        DebugPuts("[sd] folder DOGX not found in card root\n");
        return 0;
    }
    mounted = 1;
    return 1;
}

uint8_t
SdAudioInit(void)
{
    if (!SdInit()) {
        DebugPuts("[sd] card init failed: ");
        DebugPuts(SdLastError());
        DebugPuts("\n");
        return 0;
    }
    DebugPuts(SdIsHighCapacity() ? "[sd] card ok (SDHC/SDXC)\n" : "[sd] card ok (SDSC)\n");
    if (!Mount()) {
        return 0;
    }
    DebugPuts("[sd] FAT32 mounted, DOGX found, cluster = ");
    DebugPutInt((int32_t) spc / 2);
    DebugPuts(" KB\n");
    return 1;
}

uint8_t
SdAudioReady(void)
{
    return mounted;
}

static uint16_t
StreamRead(uint8_t *dst, uint16_t n)
{
    return FileRead(dst, n);
}

// 打开 DOGX/<name>.WAV，检查格式，停在 data 块开头；返回样本数，0 = 失败
static uint32_t
OpenWav(const char *name)
{
    if (!mounted && !SdAudioInit()) {
        return 0;
    }
    // "SONG" -> "SONG    WAV"
    char n83[11];
    for (uint8_t i = 0; i < 11; i++) {
        n83[i] = ' ';
    }
    for (uint8_t i = 0; i < 8 && name[i]; i++) {
        char ch = name[i];
        n83[i] = (ch >= 'a' && ch <= 'z') ? (char) (ch - 32) : ch;
    }
    n83[8] = 'W';
    n83[9] = 'A';
    n83[10] = 'V';

    SoundStop();   // 正在放的先停，下面要重新读卡
    uint32_t cluster;
    if (!FindEntry(dogx_cluster, n83, &cluster, &f_size, 0)) {
        DebugPuts("[sd] file not found: DOGX/");
        DebugPuts(name);
        DebugPuts(".WAV\n");
        return 0;
    }
    f_cluster = cluster;
    f_pos = 0;

    // WAV：RIFF 头 12 字节，后面一块一块找 fmt 和 data
    uint8_t h[12];
    if (FileRead(h, 12) != 12 || h[0] != 'R' || h[1] != 'I' || h[8] != 'W' || h[9] != 'A') {
        DebugPuts("[sd] not a WAV file\n");
        return 0;
    }
    uint8_t fmt_ok = 0;
    for (uint8_t guard = 0; guard < 16; guard++) {
        uint8_t ch[8];
        if (FileRead(ch, 8) != 8) {
            break;
        }
        uint32_t sz = Rd32(&ch[4]);
        if (ch[0] == 'f' && ch[1] == 'm' && ch[2] == 't') {
            uint8_t f[16];
            if (sz < 16 || FileRead(f, 16) != 16) {
                break;
            }
            fmt_ok = Rd16(&f[0]) == 1 && Rd16(&f[2]) == 1 && Rd32(&f[4]) == SOUND_RATE_HZ && Rd16(&f[14]) == 8;
            if (!fmt_ok) {
                DebugPuts("[sd] WAV must be PCM, mono, 11025 Hz, 8-bit\n");
                return 0;
            }
            if (!FileSkip(sz - 16 + (sz & 1U))) {
                break;
            }
        } else if (ch[0] == 'd' && ch[1] == 'a' && ch[2] == 't' && ch[3] == 'a') {
            if (!fmt_ok) {
                break;
            }
            uint32_t len = sz;
            if (len > f_size - f_pos) {
                len = f_size - f_pos;
            }
            return len;
        } else if (!FileSkip(sz + (sz & 1U))) {
            break;
        }
    }
    DebugPuts("[sd] WAV has no usable data chunk\n");
    return 0;
}

uint8_t
SdAudioPlay(const char *name)
{
    uint32_t len = OpenWav(name);
    return len ? SoundPlayStream(len, StreamRead) : 0;
}

// ======== 同一段放两遍，中间隔一小段静音（急促地叫两声）========
static uint32_t rep_cluster;   // 文件起始簇
static uint32_t rep_off;       // data 块在文件里的起始位置
static uint32_t rep_len;       // 一遍的样本数
static uint16_t rep_gap;       // 两遍之间的静音样本数
static uint32_t rep_pos;       // 已经交出去的样本数

static uint16_t
TwiceRead(uint8_t *dst, uint16_t n)
{
    uint16_t got = 0;
    while (got < n) {
        if (rep_pos < rep_len || rep_pos >= rep_len + rep_gap) {
            if (rep_pos == rep_len + rep_gap) {   // 第二遍开始：回到 data 块开头
                f_cluster = rep_cluster;
                f_pos = 0;
                if (!FileSkip(rep_off)) {
                    return got;
                }
            }
            uint32_t end = (rep_pos < rep_len) ? rep_len : 2U * rep_len + rep_gap;
            uint16_t want = (uint16_t) ((end - rep_pos < (uint32_t) (n - got)) ? end - rep_pos : (uint32_t) (n - got));
            uint16_t k = FileRead(dst + got, want);
            got += k;
            rep_pos += k;
            if (k < want) {
                return got;   // 读卡失败，提前结束
            }
        } else {
            dst[got++] = 128;   // 静音
            rep_pos++;
        }
    }
    return got;
}

uint8_t
SdAudioPlayTwice(const char *name, uint16_t gap_samples)
{
    uint32_t len = OpenWav(name);
    if (len == 0) {
        return 0;
    }
    rep_cluster = f_cluster;   // 刚打开，还在第一个簇里（WAV 头远小于一个簇）
    rep_off = f_pos;
    rep_len = len;
    rep_gap = gap_samples;
    rep_pos = 0;
    return SoundPlayStream(2U * len + gap_samples, TwiceRead);
}
