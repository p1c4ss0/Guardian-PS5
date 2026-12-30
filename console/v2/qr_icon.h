// Offline, URL only. A version 2 QR-L fits even the longest IPv4 URL.
// 25 modules plus four quiet modules per side at four pixels per module.
#include "qr/qrcodegen.h"
static void put32(unsigned char *p,uint32_t v) {
    v=htonl(v);
    memcpy(p,&v,4);
}
static unsigned char *png_chunk(unsigned char *p,const char *type,unsigned size) {
    put32(p,size);
    memcpy(p+4,type,4);
    uint32_t crc=0xffffffff;
    for (unsigned i=4;i<size+8;i++) {
        crc^=p[i];
        for (int j=0;j<8;j++) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    put32(p+8+size,~crc);
    return p+12+size;
}

static unsigned char qr_png[2444];
static int save_qr(const char *url) {
    enum { side=132, stride=1+(side+7)/8, raw=side*stride };
    unsigned char temp[qrcodegen_BUFFER_LEN_FOR_VERSION(2)],code[sizeof temp];
    if (!qrcodegen_encodeText(url,temp,code,qrcodegen_Ecc_LOW,2,2,qrcodegen_Mask_AUTO,true)) return 0;
    _Static_assert(raw+68==sizeof qr_png,"QR size");
    unsigned char *png=qr_png;
    memset(png,0,sizeof qr_png);
    memcpy(png,"\211PNG\r\n\032\n",8);
    put32(png+16,side);
    put32(png+20,side);
    png[24]=1; // 1-bit grayscale
    unsigned char *chunk=png_chunk(png+8,"IHDR",13);
    // zlib header and a single uncompressed DEFLATE block.
    unsigned char header[]={0x78,1,1,raw&255,raw>>8,255-(raw&255),255-(raw>>8)};
    memcpy(chunk+8,header,sizeof header);
    unsigned char *pixels=chunk+8+sizeof header;
    for (int y=0;y<side;y++) for (int x=0;x<side;x++)
        if (!qrcodegen_getModule(code,x/4-4,y/4-4))
            pixels[y*stride+1+x/8]|=128u>>(x%8);
    uint32_t a=1,b=0;
    for (int i=0;i<raw;i++) { a=(a+pixels[i])%65521; b=(b+a)%65521; }
    put32(pixels+raw,(b<<16)|a);
    chunk=png_chunk(chunk,"IDAT",raw+11);
    if (png_chunk(chunk,"IEND",0)!=png+sizeof qr_png) return 0;
    int fd=open(QR_PATH ".tmp",O_CREAT|O_TRUNC|O_WRONLY|O_NOFOLLOW,0644);
    if (fd<0) return 0;
    int ok=write(fd,png,sizeof qr_png)==sizeof qr_png;
    if (!close(fd) && ok && !rename(QR_PATH ".tmp",QR_PATH)) return 1;
    unlink(QR_PATH ".tmp");
    return 0;
}
