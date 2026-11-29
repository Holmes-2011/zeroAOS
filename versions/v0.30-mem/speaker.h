#ifndef SPEAKER_H
#define SPEAKER_H

/* v0.28：PC 扬声器（PIT 通道 2）—— 零度播放器用它放内置旋律。
   不依赖声卡，QEMU / 真机的 beeper 都能响（宿主静音时听不到但硬件在动）。 */

void speaker_init(void);
void speaker_tone(unsigned int hz);   /* hz = 0 表示关掉 */
void speaker_off(void);

#endif
