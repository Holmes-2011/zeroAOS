#include "speaker.h"
#include "io.h"

#define PIT_FREQ 1193182U

void speaker_init(void) {
    speaker_off();
}

void speaker_tone(unsigned int hz) {
    unsigned int div;
    if (!hz) { speaker_off(); return; }
    div = PIT_FREQ / hz;
    if (!div) div = 1;
    outb(0x43, 0xB6);                          /* 通道 2，模式 3（方波），先写低字节 */
    outb(0x42, (unsigned char) (div & 0xFF));
    outb(0x42, (unsigned char) ((div >> 8) & 0xFF));
    outb(0x61, (unsigned char) (inb(0x61) | 0x03));   /* 打开扬声器 + 定时器 2 门 */
}

void speaker_off(void) {
    outb(0x61, (unsigned char) (inb(0x61) & ~0x03));
}
