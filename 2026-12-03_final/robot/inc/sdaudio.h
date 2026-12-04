// sdaudio.h：从 SD 卡的 DOGX 文件夹边读边放 WAV
//
// 卡要格式化成 FAT32（32 GB 以内的卡出厂就是）。文件放在卡根目录的 DOGX 文件夹里，
// 名字用 8.3 大写格式（如 SONG.WAV），格式：WAV，8 位无符号，单声道，11025 Hz。
// 只读，不会改动卡上的任何文件。WAV 末尾多出来的块（比如 C2PA 元数据）会被忽略，只放 data 块。

#ifndef SDAUDIO_H
#define SDAUDIO_H

#include <stdint.h>

uint8_t SdAudioInit(void);                 // 初始化卡并挂载 FAT32，1 = 成功；会打印结果
uint8_t SdAudioPlay(const char *name);     // 播放 DOGX/<name>.WAV，name 不带扩展名（如 "SONG"），1 = 开始播放
uint8_t SdAudioPlayTwice(const char *name, uint16_t gap_samples);   // 同一段连放两遍，中间隔 gap_samples 个样本的静音
uint8_t SdAudioReady(void);                // 1 = 卡已挂载

#endif
