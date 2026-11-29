#ifndef VIRTIO_GPU_H
#define VIRTIO_GPU_H

/* v0.31.1：传统（legacy）virtio-gpu 2D 驱动。
   目标：在 QEMU/UTM 的 virtio-vga / virtio-gpu 下不再依赖 VBE 线性帧缓冲，
   而是把 guest 里的画布作为 GPU 资源 attach 上去，用 TRANSFER + FLUSH 显示。

   只实现 2D（无 virgl/3D）：扫出的就是 guest 内存，绘制仍在内核里做。 */

int  virtio_gpu_init(unsigned int width, unsigned int height,
                     const unsigned int *phys_pages, unsigned int page_count);
int  virtio_gpu_ready(void);
void virtio_gpu_flush(int x, int y, int w, int h);
const char *virtio_gpu_status(void);

#endif
