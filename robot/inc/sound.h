// sound.h：喇叭播放，DAC1（PA4）→ PAM8302 功放，PB0 控制功放开关（SD，高 = 工作）
//
// 音频格式：8 位无符号单声道，11025 Hz（128 = 静音），存在 Flash 里的常量数组。
// TIM6 每 1/11025 s 发一次 DMA 请求，DMA1 通道 1 循环地从 RAM 缓冲区搬一个字节到 DAC。
// 主循环里 SoundManager() 查 DMA 的半满 / 全满标志，把下一半缓冲区从 Flash 补上（顺便乘音量）。
// 不用中断。缓冲区一半约 46 ms，主循环只要不卡 46 ms 以上就不会断音。

#ifndef SOUND_H
#define SOUND_H

#include <stdint.h>

#define SOUND_RATE_HZ 11025

typedef struct {
    uint32_t played;   // 本次已经播放的样本数
    uint32_t late;     // 补缓冲区不及时的次数（不为 0 说明主循环卡太久，会有爆音）
} SoundStats;

void SoundInit(void);
void SoundManager(void);
uint8_t SoundPlay(const uint8_t *clip, uint32_t len);   // 开始播放，正在放的会被打断；len = 0 返回 0
void SoundStop(void);
uint8_t SoundIsPlaying(void);
void SoundSetVolume(uint16_t vol);                      // 0..256，256 = 原始音量
void SoundGetStats(SoundStats *st);

// 音频片段（数据在 audio_song_data.c，由 tools/wav2c.py 生成；文件不存在时长度为 0，播放会被忽略）
extern const uint8_t audio_song[];
extern const uint32_t audio_song_len;

#endif
