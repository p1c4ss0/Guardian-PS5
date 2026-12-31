// Mac packet fixture. No sockets opened and no traffic sent.
#include <arpa/inet.h>
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static struct in_addr dashboard_ip;
static int64_t now_ms(int clock) { return clock; }
static int random_bytes(void *p,unsigned char *b,size_t n) {
    (void)p; memset(b,0,n); return 0;
}
static int local_network(struct in_addr a) { (void)a; return 1; }
static unsigned char packet[64],reply[512];
static int source,received,reply_port;
static ssize_t fake_recv(int fd,void *buf,size_t n,int flags,struct sockaddr *addr,socklen_t *sz) {
    (void)fd; (void)flags; (void)sz;
    assert(n>=32);
    ((struct sockaddr_in *)addr)->sin_port=htons(source);
    memcpy(buf,packet,32);
    return 32;
}
static ssize_t fake_send(int fd,const void *buf,size_t n,int flags,const struct sockaddr *addr,socklen_t sz) {
    (void)fd; (void)flags; (void)sz;
    assert(n<=sizeof reply);
    memcpy(reply,buf,n);
    reply_port=ntohs(((const struct sockaddr_in *)addr)->sin_port);
    received=(int)n;
    return n;
}
#define recvfrom fake_recv
#define sendto fake_send
#include "mdns.h"
int main(void) {
    (void)mdns_start; (void)mdns_step;
    dashboard_ip.s_addr=htonl(0xc0000201);
    packet[0]=0xab; packet[1]=0xcd; packet[2]=1;
    packet[5]=1;
    memcpy(packet+12,label,sizeof label);
    packet[29]=1; packet[31]=1;
    assert(mdns_parse(packet,32)==1);
    for(int n=0;n<32;n++) assert(!mdns_parse(packet,n));
    source=53123; mdns_fd=17; phase=3; mdns_due=10000;
    mdns_step(1); assert(!received);
    phase=5;
    mdns_step(1);
    assert(reply_port==source && received==62 && word(reply)==0xabcd);
    assert(word(reply+2)==0x8400 && word(reply+4)==1 && word(reply+6)==1);
    assert(!memcmp(reply+12,packet+12,20) && !memcmp(reply+32,label,sizeof label));
    assert(word(reply+50)==1 && word(reply+54)==10 && word(reply+56)==4);
    assert(!memcmp(reply+58,&dashboard_ip.s_addr,4));
    for(int n=0;n<32;n++) assert(!legacy_answer(reply,packet,n));
    source=5353; group.sin_port=htons(5353); last_sent=-2000;
    mdns_step(1);
    assert(reply_port==5353 && received==42 && word(reply)==0 && word(reply+30)==0x8001);
    packet[13]='G';
    packet[29]=255;
    assert(mdns_parse(packet,32)==1);
    assert(legacy_answer(reply,packet,32)==62);
    packet[29]=28;
    assert(!legacy_answer(reply,packet,32));
    assert(!mdns_parse(packet,32));
    packet[29]=1;
    packet[2]=132; packet[7]=1;
    packet[32]=192; packet[33]=12;
    packet[35]=1; packet[36]=128; packet[37]=1;
    packet[41]=120; packet[43]=4;
    packet[44]=10; packet[47]=1;
    assert(mdns_parse(packet,48)==-1);
    assert(!legacy_answer(reply,packet,48));
    memcpy(&dashboard_ip.s_addr,packet+44,4);
    assert(mdns_parse(packet,48)==0);
    packet[33]=32;
    assert(mdns_parse(packet,48)==0);
}
