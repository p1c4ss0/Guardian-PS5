// Guardian monitoring dashboard and local notification artwork.
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <poll.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "assets.h"
#define GUARDIAN_V2
#include "alerts.h"
#ifdef __APPLE__
#define FILEPATH "test-v2.bin"
#define DEVICE "Local test"
#else
#include <dlfcn.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#define FILEPATH "/data/guardian-v2.bin"
#define DEVICE "PS5"
extern int sceUserServiceInitialize(void *);
extern int sceUserServiceGetForegroundUser(int *);
extern int sceKernelOpenEventFlag(int *, const char *);
extern int sceKernelPollEventFlag(int, uint64_t, uint32_t, uint64_t *);
extern int sceKernelGetAppInfo(pid_t, void *);
#endif
#include <dirent.h>
#include <ifaddrs.h>
#include <mbedtls/sha256.h>
#define CAP 256
#define TAG 0x47553201u
typedef struct {
    uint32_t tag,revision;
    int wd,we,days[7],bonus,overrun_ms;
    int64_t day,used_ms;
    int child,adult,enabled,zone;
    unsigned char salt[16],hash[32];
    int count;
    char titles[CAP][10],allow[CAP+1];
    unsigned char checksum[32];
} Rules;
static Rules rules={.tag=TAG,.revision=1,.wd=-1,.we=-1,.days={-2,-2,-2,-2,-2,-2,-2}};
#define CHILD rules.child
#define ADULT rules.adult
#define ids rules.titles
#include "accounting.h"
static int approved(int i) { return i>=0 && i<rules.count && rules.allow[i]=='1'; }
static int utc_offset_ms(void) { return rules.zone*60000; }
static int title_id(const char *s) {
    return strlen(s)==9 && (!strncmp(s,"PPSA",4)||!strncmp(s,"CUSA",4)) &&
        strspn(s+4,"0123456789")==5;
}
static int valid(const Rules *r) {
    if (r->tag!=TAG || !r->revision || r->child<=0 || r->adult<=0 || r->child==r->adult ||
        r->zone < -720 || r->zone>840 || (unsigned)r->enabled>1 || (unsigned)r->count>CAP ||
        r->allow[r->count] || r->day<0 || r->used_ms<0 || r->used_ms>86400000 ||
        r->overrun_ms<0 || r->overrun_ms>r->used_ms || (r->overrun_ms && !r->bonus) ||
        (unsigned)r->bonus>1440 || r->wd < -1 || r->wd>1440 || r->we < -1 || r->we>1440) return 0;
    for (int i=0;i<7;i++) if (r->days[i]<-2 || r->days[i]>1440) return 0;
    for (int i=0;i<r->count;i++)
        if (r->titles[i][9] || !title_id(r->titles[i]) || (r->allow[i]!='0' && r->allow[i]!='1')) return 0;
    return 1;
}
static int persist(Rules next) {
    if (!valid(&next) || mbedtls_sha256((unsigned char *)&next,offsetof(Rules,checksum),next.checksum,0)) return -1;
    const char *tmp=FILEPATH ".tmp";
    int fd=open(tmp,O_CREAT|O_WRONLY|O_TRUNC|O_NOFOLLOW,0600);
    if (fd<0) return -1;
    int ok=write(fd,&next,sizeof next)==sizeof next && fsync(fd)==0;
    if (close(fd)||!ok||rename(tmp,FILEPATH)) return -1;
    rules=next;
    return 0;
}
static int load(void) {
    int fd=open(FILEPATH,O_RDONLY|O_NOFOLLOW);
    if (fd<0) return errno==ENOENT ? 0 : -1;
    Rules saved;
    unsigned char sum[32],extra;
    int ok=read(fd,&saved,sizeof saved)==sizeof saved && read(fd,&extra,1)==0;
    close(fd);
    if (!ok || !valid(&saved) || mbedtls_sha256((unsigned char *)&saved,offsetof(Rules,checksum),sum,0) ||
        memcmp(saved.checksum,sum,sizeof sum)) return -1;
    rules=saved;
    return 0;
}
#include "discovery.h"
#include "runtime.h"
#include "transport.h"
#include "access.h"
static void state(void) {
    static char json[73728];
    const int *d=rules.days;
    int size=snprintf(json,sizeof json,
        "{\"version\":\"2.0-beta\",\"counted\":%lld,\"grantRoom\":%d,\"bonus\":%d,\"limit\":%d,\"enforce\":%d,\"available\":%d,\"failed\":%d,\"notice\":%d,\"noticeRoute\":\"%s\","
        "\"activeName\":%s,\"childName\":%s,\"adultName\":%s,\"avatars\":{\"child\":\"/avatar/child\",\"adult\":\"/avatar/adult\"},\"today\":%d,\"days\":[%d,%d,%d,%d,%d,%d,%d],"
        "\"profile\":\"%s\",\"focus\":\"%s\",\"gameIndex\":%d,\"game\":%s,\"device\":\"" DEVICE "\","
        "\"used\":%lld,\"weekend\":%s,\"wd\":%d,\"we\":%d,\"allow\":\"%s\",\"rev\":%u,\"zone\":%d,\"full\":%d,\"names\":[",
        (long long)(counted_ms()/1000),grant_room(),rules.bonus,daily_limit(),enforce,suspend_app!=NULL && mapped(),suspend_error,notice_result,notice_route,
        profile_names[role],profile_names[1],profile_names[2],today,
        d[0],d[1],d[2],d[3],d[4],d[5],d[6],
        roles[role],states[focus],game,game>=0?names[game]:"null",(long long)rules.used_ms/1000,
        weekend?"true":"false",rules.wd,rules.we,rules.allow,rules.revision,rules.zone,full);
    if (size<=0 || (size_t)size>=sizeof json-66000) return reply(503,"State error");
    for (int i=0;i<rules.count;i++) {
        if (i) json[size++]=',';
        size_t len=strlen(names[i]);
        memcpy(json+size,names[i],len); size+=len;
    }
    strcpy(json+size,"]}");
    reply(200,json);
}
// Only serve fixed local image paths after parent authentication. Allocate
// briefly for one image so larger covers do not inflate the resident buffer.
static void send_image(const char *path) {
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if (fd<0) return reply(404,"Missing");
    struct stat st;
    if (fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size<8 || st.st_size>2*1024*1024) {
        close(fd);
        return reply(404,"Missing");
    }
    size_t size=(size_t)st.st_size,n=0;
    unsigned char *image=malloc(size);
    if (!image) { close(fd); return reply(503,"Unavailable"); }
    while (n<size) {
        ssize_t got=read(fd,image+n,size-n);
        if (got<0 && errno==EINTR) continue;
        if (got<=0) break;
        n+=(size_t)got;
    }
    close(fd);
    if (n==size && !memcmp(image,"\x89PNG\r\n\x1a\n",8)) respond(200,"image/png",image,n);
    else if (n==size && !memcmp(image,"\xff\xd8\xff",3)) respond(200,"image/jpeg",image,n);
    else reply(404,"Missing");
    free(image);
}
static void dashboard(char *buf) {
    if (route(buf,"GET /")) return respond(200,"text/html; charset=utf-8",page,sizeof page-1);
    if (fault) return reply(503,"Review storage or clock");
    if (route(buf,"GET /status")) return reply(200,!CHILD?"0":authorized(buf)?"2":"1");
    if (!strncmp(buf,"GET /cover/",11) || !strncmp(buf,"GET /avatar/",12)) {
        if (!CHILD || !authorized(buf)) return reply(403,"Locked");
        char path[160];
        int child=route(buf,"GET /avatar/child");
        if (child || route(buf,"GET /avatar/adult")) {
            if (!mapped()) return reply(404,"Missing");
            snprintf(path,sizeof path,PROFILE_CACHE "/0x%08X/avatar.png",(unsigned)(child?CHILD:ADULT));
        } else {
            int i,end=0;
            if (sscanf(buf,"GET /cover/%3d HTTP/1.1%n",&i,&end)!=1 || !end || strncmp(buf+end,"\r\n",2) ||
                i<0 || i>=rules.count) return reply(404,"Missing");
            snprintf(path,sizeof path,META "/%s/icon0.png",ids[i]);
        }
        return send_image(path);
    }
    if (!strcasestr(buf,"\r\nX-Guardian: v2\r\n")) return reply(403,"Forbidden");
    if (!CHILD || route(buf,"POST /login") || route(buf,"POST /lock")) return access_request(buf);
    if (!authorized(buf)) return reply(403,"Locked");
    if (route(buf,"GET /state")) return state();
    if (route(buf,"POST /scan")) {
        scan();
        if (persist(rules)) { fault=1; disarm(); return reply(503,"Save failed"); }
        return state();
    }
    int adding=0,end=0;
    unsigned revision=0;
    if (sscanf(buf,"POST /bonus/%9u/%4d HTTP/1.1%n",&revision,&adding,&end)==2 &&
        end && !strncmp(buf+end,"\r\n",2)) {
        if (revision!=rules.revision) return reply(409,"Stale");
        if (daily_limit()<0 || (adding!=15 && adding!=30 && adding!=45 && adding!=60))
            return reply(400,"Invalid grant");
        // Extend the existing deadline or grant exactly the preset from now.
        // Track any overrun separately so it never inflates a grant or erases usage.
        if (adding>grant_room()) return reply(400,"Day limit");
        Rules next=rules;
        int64_t excess=counted_ms()-(int64_t)daily_limit()*60000;
        if (excess>0) next.overrun_ms+=(int32_t)excess;
        next.bonus+=adding;
        next.revision++;
        if (persist(next)) {
            fault=1; disarm();
            return reply(503,"Save failed");
        }
        if (role==1) {
            char text[80];
            snprintf(text,sizeof text,"Extra time today: +%d min.",adding);
            notify(text,-1,1);
        }
    } else {
        Rules next=rules;
        int pos=0;
        char allow[CAP+1]={0};
        if (sscanf(buf,"POST /rules/%9u/%5d/%5d/b%256[01]/%1d%n",&revision,&next.wd,&next.we,allow,&next.enabled,&pos)!=5 ||
            !pos || (next.enabled && (!suspend_app || !mapped()))) return reply(400,"Invalid");
        if (revision!=rules.revision || (rules.count?(int)strlen(allow)!=rules.count:strcmp(allow,"0"))) return reply(409,"Stale");
        if (rules.count) strcpy(next.allow,allow);
        const char *tail=buf+pos;
        for (int i=0;i<7;i++) {
            int n=0;
            if (sscanf(tail,"/%5d%n",&next.days[i],&n)!=1 || !n) return reply(400,"Invalid day");
            tail+=n;
        }
        if (strncmp(tail," HTTP/1.1\r\n",11)) return reply(400,"Invalid");
        next.revision++;
        if (scheduled(&next)!=scheduled(&rules)) next.bonus=next.overrun_ms=0;
        if (!valid(&next)) return reply(400,"Invalid");
        if (persist(next)) { fault=1; disarm(); return reply(503,"Save failed"); }
        enforce=next.enabled;
        suspend_error=0;
    }
    state();
}
static int local_network(struct in_addr a) {
    unsigned ip=ntohl(a.s_addr);
    return ip>>24==10 || ip>>20==0xac1 || ip>>16==0xc0a8 || ip>>24==127;
}
static void serve(int fd) {
    struct sockaddr_in addr;
    socklen_t size=sizeof addr;
    char ip[32],host[80];
    if (getsockname(fd,(struct sockaddr *)&addr,&size) || !local_network(addr.sin_addr) ||
        !inet_ntop(AF_INET,&addr.sin_addr,ip,sizeof ip)) return;
    snprintf(host,sizeof host,"\r\nHost: %s:8765\r\n",ip);
    deadline=now_ms(CLOCK_MONOTONIC)+2500;
    if (mbedtls_ssl_session_reset(&channel)) return;
    mbedtls_ssl_set_bio(&channel,&fd,transmit,receive,NULL);
    if (mbedtls_ssl_handshake(&channel)) return;
    char buf[8192];
    size_t n=0;
    cookie[0]=0;
    while (n<sizeof buf-1) {
        int got=mbedtls_ssl_read(&channel,(unsigned char *)buf+n,sizeof buf-1-n);
        if (got<=0) break;
        n+=got; buf[n]=0;
        char *end=strstr(buf,"\r\n\r\n");
        if (!end) continue;
        end[2]=0;
        if (strcasestr(buf,host)) dashboard(buf);
        else reply(400,"Host");
        break;
    }
    mbedtls_ssl_close_notify(&channel);
}
#ifdef __APPLE__
static int simulate(unsigned id,int flags) {
    (void)id; (void)flags;
    close(creat("suspended",0600));
    return 0;
}
#endif
// Include the public certificate prefix for comparison via PS5Upload.
static void stage(const char *name, int err) {
    int fd=open(FILEPATH ".startup",O_WRONLY|O_NOFOLLOW|O_CREAT|O_TRUNC,0600);
    if (fd<0) return;
    char line[96];
    int len=snprintf(line,sizeof line,"Guardian v2.0-beta %s %d%s%s\n",name,err,
        fingerprint[0]?" SHA-256 prefix ":"",fingerprint);
    if (len>0 && (size_t)len<sizeof line) (void)write(fd,line,len);
    close(fd);
}

static int fail(const char *step) {
    stage(step,errno);
    return 1;
}

static char host[32]="PS5-IP";
static void select_address(void) {
#ifdef __APPLE__
    dashboard_ip.s_addr=htonl(INADDR_LOOPBACK);
    (void)host;
#else
    struct ifaddrs *list=NULL;
    if (!getifaddrs(&list)) {
        for (struct ifaddrs *p=list;p;p=p->ifa_next) {
            if (!p->ifa_addr || p->ifa_addr->sa_family!=AF_INET) continue;
            struct in_addr addr=((struct sockaddr_in *)p->ifa_addr)->sin_addr;
            if (local_network(addr) && (ntohl(addr.s_addr)>>24)!=127 &&
                inet_ntop(AF_INET,&addr,host,sizeof host)) { dashboard_ip=addr; break; }
        }
        freeifaddrs(list);
    }
#endif
}

// Autoload may occur before a user signs in. Wait for a local display.
static void announce(void) {
    static int done;
    if (done) return;
#ifdef __APPLE__
    puts(fingerprint); fflush(stdout);
#else
    if (current_user()<=0) return;
    char message[180];
    snprintf(message,sizeof message,"SHA-256 %s  https://%s:8765  %s",fingerprint,host,
        fault?"Review storage":!CHILD?"Parent setup required":enforce?"Suspension on":"Monitoring only");
    notify(message,-1,0);
#endif
    done=1;
}
int main(void) {
    stage("entered",0);
#ifndef __APPLE__
    typedef int (*name_fn)(const char *);
    name_fn set_name=(name_fn)dlsym(RTLD_DEFAULT,"sceKernelSetProcessName");
    if (set_name) set_name("Guardian.elf");
#endif
    signal(SIGPIPE,SIG_IGN);
    int server=socket(AF_INET,SOCK_STREAM,0);
    if (server<0) return fail("socket");
    int yes=1;
    setsockopt(server,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes);
    struct sockaddr_in address={0};
    address.sin_len=sizeof address;
    address.sin_family=AF_INET; address.sin_port=htons(8765);
#ifdef __APPLE__
    address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
#endif
    if (bind(server,(struct sockaddr*)&address,sizeof address)) return fail("bind");
    if (listen(server,5)) return fail("listen");
    stage("listening",0);
    struct timeval timeout={1,0};
    // poll limits the listener wait. Only connected sockets need receive timeouts.
    if (load()) fault=1;
    stage(fault ? "storage-error" : "storage-ready",0);
#ifndef __APPLE__
    sceUserServiceInitialize(NULL);
    init_notifications();
    suspend_app=(suspend_fn)dlsym(RTLD_DEFAULT,"sceLncUtilSuspendApp");
    if (!suspend_app) {
        void *service=dlopen("libSceSystemService.sprx",RTLD_LAZY);
        if (service) suspend_app=(suspend_fn)dlsym(service,"sceLncUtilSuspendApp");
    }
#else
    suspend_app=simulate;
    (void)shield_png;
#endif
    if (!fault) scan();
    select_address();
    if (tls_init()) return fail("tls");
    tick();
    stage(fault ? "review" : "ready",0);
    announce();
    int64_t next=now_ms(CLOCK_MONOTONIC)+850;
    for (;;) {
        if (now_ms(CLOCK_MONOTONIC)>=next) {
            tick(); announce(); next=now_ms(CLOCK_MONOTONIC)+850;
        }
        struct pollfd wait = { .fd=server, .events=POLLIN };
        int ready=poll(&wait,1,900);
        if (ready<0 && errno!=EINTR) return fail("poll");
        if (ready<=0) continue;
        if (!(wait.revents & POLLIN)) { stage("poll-events",wait.revents); return 4; }
        struct sockaddr_in peer={0};
        socklen_t size=sizeof peer;
        int fd=accept(server,(struct sockaddr *)&peer,&size);
        if (fd<0) {
            if (errno==EAGAIN || errno==EINTR || errno==EWOULDBLOCK) continue;
            return fail("accept");
        }
        setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
        setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);
        if (local_network(peer.sin_addr)) serve(fd);
        close(fd);
    }
}
