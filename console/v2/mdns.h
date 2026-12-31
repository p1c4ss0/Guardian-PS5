// Minimal IPv4 mDNS responder for one name. No family data or service TXT.
static int mdns_fd=-1,phase;
static int64_t mdns_due,last_sent;
static struct sockaddr_in group;
static const unsigned char label[]="\010guardian\005local";
static unsigned word(const unsigned char *p) { return p[0]*256u+p[1]; }

// Bounded backwards compression pointers. Return the end on the wire.
static int dns_name(const unsigned char *p,int n,int at,int *ours) {
    int end=0,match=1,used=0;
    for(int steps=0;steps<32 && at<n;steps++) {
        int len=p[at++];
        if((len&192)==192) {
            if(at>=n) return -1;
            int jump=(len&63)*256+p[at];
            if(jump<12 || jump>=at-1) return -1;
            if(!end) end=at+1;
            at=jump;
            continue;
        }
        if(len>63 || at+len>n) return -1;
        if(!len) { *ours=match && used==(int)sizeof label-1; return end?end:at; }
        if(used+len>=(int)sizeof label || label[used]!=len ||
           strncasecmp((const char *)p+at,(const char *)label+used+1,len)) match=0;
        used+=1+len; at+=len;
    }
    return -1;
}
// -1 conflicting A record, 1 matching question, 0 unrelated or malformed.
static int mdns_parse(const unsigned char *p,int n) {
    if(n<12 || (p[2]&0x78) || (p[3]&15)) return 0;
    int q=word(p+4),records=word(p+6)+word(p+8)+word(p+10);
    int at=12,ask=0,conflict=0;
    for(int i=0;i<q+records;i++) {
        int ours=0;
        at=dns_name(p,n,at,&ours);
        if(at<0 || at+4>n) return 0;
        unsigned type=word(p+at),cls=word(p+at+2)&32767;
        at+=4;
        if(i<q) {
            if(ours && (type==1 || type==255) && (cls==1 || cls==255)) ask=1;
            continue;
        }
        if(at+6>n) return 0;
        unsigned len=word(p+at+4);
        int alive=word(p+at)||word(p+at+2);
        at+=6;
        if(at+(int)len>n) return 0;
        if(ours && alive && type==1 && cls==1 && len==4 &&
           ((p[2]&128) || i>=q+(int)word(p+6)) &&
           memcmp(p+at,&dashboard_ip.s_addr,4)) conflict=1;
        at+=(int)len;
    }
    return conflict?-1:ask && !(p[2]&128);
}
static void mdns_close(void) {
    if(mdns_fd>=0) close(mdns_fd);
    mdns_fd=-1; phase=0;
}
static void mdns_send(int probe,int ttl) {
    unsigned char data[80]={0};
    int pos=12;
    memcpy(data+pos,label,sizeof label); pos+=sizeof label;
    if(probe) {
        data[5]=1; data[9]=1;
        data[pos+1]=255; data[pos+3]=1; pos+=4;
        data[pos++]=192; data[pos++]=12;
    } else { data[2]=132; data[7]=1; }
    data[pos+1]=1; data[pos+2]=probe?0:128; data[pos+3]=1;
    data[pos+7]=ttl; data[pos+9]=4;
    memcpy(data+pos+10,&dashboard_ip.s_addr,4);
    if(sendto(mdns_fd,data,pos+14,MSG_DONTWAIT,(struct sockaddr *)&group,sizeof group)!=pos+14)
        mdns_close();
}
static void mdns_start(void) {
    mdns_close();
    if(ntohl(dashboard_ip.s_addr)>>24==127) return;
    group.sin_family=AF_INET; group.sin_len=sizeof group;
    group.sin_addr.s_addr=htonl(0xe00000fb); group.sin_port=htons(5353);
    struct sockaddr_in local=group;
    local.sin_addr.s_addr=INADDR_ANY;
    struct ip_mreq m={.imr_multiaddr=group.sin_addr,.imr_interface=dashboard_ip};
    int yes=1;
    unsigned char ttl=255,jitter;
    int fd=mdns_fd=socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0 || random_bytes(NULL,&jitter,1) ||
       setsockopt(fd,SOL_SOCKET,SO_REUSEPORT,&yes,sizeof yes) ||
       bind(fd,(struct sockaddr *)&local,sizeof local) ||
       setsockopt(fd,IPPROTO_IP,IP_MULTICAST_IF,&dashboard_ip,sizeof dashboard_ip) ||
       setsockopt(fd,IPPROTO_IP,IP_MULTICAST_TTL,&ttl,sizeof ttl) ||
       setsockopt(fd,IPPROTO_IP,IP_ADD_MEMBERSHIP,&m,sizeof m)) { mdns_close(); return; }
    mdns_due=now_ms(CLOCK_MONOTONIC)+jitter%251;
}
// RFC 6762 section 6.7. One-shot resolvers wait on their own source
// port. Echo the transaction and questions, with a short, non-flushing A RR.
static int legacy_answer(unsigned char out[512],const unsigned char *query,int n) {
    if(mdns_parse(query,n)!=1 || (query[2]&2)) return 0;
    int end=12;
    for(unsigned i=0;i<word(query+4);i++) {
        int match;
        end=dns_name(query,n,end,&match);
        if(end<0 || end+4>n) return 0;
        end+=4;
    }
    if(end+30>512) return 0;
    memcpy(out,query,end);
    out[2]=0x84; out[3]=0;
    memset(out+6,0,6); out[7]=1;
    memcpy(out+end,label,sizeof label);
    end+=sizeof label;
    static const unsigned char rr[]={0,1,0,1,0,0,0,10,0,4};
    memcpy(out+end,rr,sizeof rr);
    memcpy(out+end+sizeof rr,&dashboard_ip.s_addr,4);
    return end+sizeof rr+4;
}

static void mdns_step(int readable) {
    if(mdns_fd<0) return;
    int64_t now=now_ms(CLOCK_MONOTONIC);
    int ask=0;
    if(readable) {
        unsigned char data[1500];
        struct sockaddr_in from={0};
        socklen_t size=sizeof from;
        int n=recvfrom(mdns_fd,data,sizeof data,MSG_DONTWAIT,(struct sockaddr *)&from,&size);
        if(n>0 && from.sin_port && local_network(from.sin_addr)) {
            if(from.sin_port==htons(5353)) {
                ask=mdns_parse(data,n);
                if(ask<0) { mdns_close(); return; }
            } else if(phase>=4) {
                unsigned char reply[512];
                int len=legacy_answer(reply,data,n);
                // A failed unicast to one phone must not disable discovery.
                if(len>0) (void)sendto(mdns_fd,reply,len,MSG_DONTWAIT,
                                      (struct sockaddr *)&from,sizeof from);
            }
        }
    }
    if(phase<5 && now>=mdns_due) {
        int probe=phase++<3;
        mdns_send(probe,120);
        mdns_due=now+(probe?250:1000);
        last_sent=now;
    } else if(ask && phase>=4 && now-last_sent>=1000) {
        mdns_send(0,120); last_sent=now;
    }
}
