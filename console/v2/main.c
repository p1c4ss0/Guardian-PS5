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
extern int sceUserServiceTerminate(void);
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
enum { CONNECT_SETUP, CONNECT_ALWAYS, CONNECT_NOTIFY };

typedef struct {
    uint32_t tag,revision;
    int wd,we,days[7],bonus,overrun_ms;
    // Reuse four checksummed alignment bytes in v2.0.0 without shifting
    // existing fields. Unmarked legacy padding means first setup only.
    unsigned char connect,connect_mark[3];
    int64_t day,used_ms;
    int child,adult,enabled,zone;
    unsigned char salt[16],hash[32];
    int count;
    char titles[CAP][10],allow[CAP+1];
    unsigned char checksum[32];
} Rules;
_Static_assert(offsetof(Rules,connect)==52 && offsetof(Rules,day)==56 &&
               offsetof(Rules,checksum)==2957 && sizeof(Rules)==2992,"v2 rules layout");
enum { MAX_CHILDREN=15 };
static int slot,children=1;
static Rules family[MAX_CHILDREN]={{.tag=TAG,.revision=1,.wd=-1,.we=-1,.days={-2,-2,-2,-2,-2,-2,-2}}};
#define rules (family[slot])
static int child_slot(int uid) {
    for(int i=0;i<children;i++) if(uid>0 && family[i].child==uid) return i;
    return -1;
}
#define CHILD rules.child
#define ADULT rules.adult
#define ids rules.titles
#include "accounting.h"
static int approved(int i) { return i>=0 && i<rules.count && rules.allow[i]!='0'; }
static int utc_offset_ms(void) { return rules.zone*60000; }
static int untimed(int i) { return approved(i) && rules.allow[i]=='2'; }
// Extend the checksummed preference marker without moving legacy fields.
static int default_rule(const Rules *r) {
    return r->connect_mark[2]=='S'?1:r->connect_mark[2]=='T'?2:0;
}
static int title_id(const char *s) {
    return strlen(s)==9 && strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==9 &&
           strncmp(s,"NPXS",4) && strncmp(s,"NPXH",4) && strncmp(s,"SCE",3) &&
           strcmp(s,"GDCN00001");
}
static int valid(const Rules *r) {
    if (r->tag!=TAG || !r->revision || r->child<=0 || r->adult<=0 || r->child==r->adult ||
        r->zone < -720 || r->zone>840 || (unsigned)r->enabled>1 || (unsigned)r->count>CAP ||
        r->allow[r->count] || r->day<0 || r->used_ms<0 || r->used_ms>86400000 ||
        r->overrun_ms<0 || r->overrun_ms>r->used_ms || (r->overrun_ms && !r->bonus) ||
        (unsigned)r->bonus>1440 || r->wd < -1 || r->wd>1440 || r->we < -1 || r->we>1440) return 0;
    for (int i=0;i<7;i++) if (r->days[i]<-2 || r->days[i]>1440) return 0;
    for (int i=0;i<r->count;i++)
        if (r->titles[i][9] || !title_id(r->titles[i]) || (r->allow[i]<'0' || r->allow[i]>'2')) return 0;
    return 1;
}
#include "family.h"
#include "discovery.h"
static int stopping;
#include "runtime.h"
#include "transport.h"
#include "access.h"
static int live_slot;
static int local_network(struct in_addr);
#include "mdns.h"
#include "qr_icon.h"
#define GUARDIAN_VERSION "2.3.2"
#define GUARDIAN_BUILD 20302
#include "tile.h"
#include "updates.h"
#include "tv.h"
#include "visibility.h"
// Only one owner of AppInstUtil at a time. Keep the catalog walk off the
// accounting loop, and only write the family file when adding rule slots.
static int icons_due;
static void finish_scan(void) {
    if(!scan_running || !__atomic_load_n(&scan_done,__ATOMIC_ACQUIRE)) return;
    if(pthread_join(scan_thread,NULL)) return;
    scan_running=0;
    if(fault || stopping) return;
    int before=rules.count;
    apply_inventory(1);
    icons_due=1;
    if(before!=rules.count && persist(rules)) { fault=1; disarm(); }
}
static void poll_catalog(void) {
    static int64_t due;
    if(scan_running || fault || stopping || !CHILD) return;
    int64_t now=now_ms(CLOCK_MONOTONIC);
    if(!due) due=now+10000;
    if(now<due || tile_running) return;
    due=now+10000;
    prepare_inventory();
    __atomic_store_n(&scan_done,0,__ATOMIC_RELAXED);
    if(!pthread_create(&scan_thread,NULL,scan_worker,NULL)) scan_running=1;
}
static void state(void) {
    Profile list[16];
    int total=profiles(list);
    char roster[4096]="[";
    for(int i=0;i<total;i++) {
        int uid=list[i].id;
        if(uid==ADULT) continue;
        size_t at=strlen(roster);
        snprintf(roster+at,sizeof roster-at,"%s[%d,%d,%s]",at>1?",":"",child_slot(uid),uid,list[i].name);
    }
    if(listed(list,total,ADULT)) for(int i=0;i<children;i++) {
        if(listed(list,total,family[i].child)) continue;
        size_t at=strlen(roster);
        snprintf(roster+at,sizeof roster-at,"%s[%d,%d,\"Unavailable profile %d\",true,%u]",
            at>1?",":"",i,family[i].child,i+1,family[i].revision);
    }
    strcat(roster,"]");
    int available=suspend_app!=NULL && mapped();
    int other=role==1 && live_slot!=slot;
    const char *active=profile_names[role];
    if(other) {
        active="null";
        for(int i=0;i<total;i++) if(list[i].id==family[live_slot].child) active=list[i].name;
    }
    char categories[CAP+1]={0};
    for(int i=0;i<rules.count;i++) categories[i]='0'+kind[i];
    static char json[81920];
    const int *d=rules.days;
    int size=snprintf(json,sizeof json,
        "{\"hiddenIcons\":\"%s\",\"update\":\"%s\",\"autoUpdate\":%d,\"candidate\":%u,\"defaultRule\":%d,\"categories\":\"%s\",\"tile\":\"%s\",\"tileCode\":\"%08X\",\"discovery\":%d,\"children\":%s,\"slot\":%d,\"version\":\"" GUARDIAN_VERSION "\",\"connect\":%u,\"counted\":%lld,\"grantRoom\":%d,\"bonus\":%d,\"limit\":%d,\"enforce\":%d,\"available\":%d,\"failed\":%d,\"notice\":%d,\"noticeRoute\":\"%s\","
        "\"activeName\":%s,\"childName\":%s,\"adultName\":%s,\"avatars\":{\"child\":\"/avatar/child/%d\",\"adult\":\"/avatar/adult\"},\"today\":%d,\"days\":[%d,%d,%d,%d,%d,%d,%d],"
        "\"profile\":\"%s\",\"focus\":\"%s\",\"gameIndex\":%d,\"game\":%s,\"device\":\"" DEVICE "\","
        "\"used\":%lld,\"weekend\":%s,\"wd\":%d,\"we\":%d,\"allow\":\"%s\",\"rev\":%u,\"zone\":%d,\"utc\":%lld,\"full\":%d,\"names\":[",
        icon_state(),update_status,update_auto,update_version,default_rule(&rules),categories,tile_status,tile_result,mdns_fd>=0 && phase>=4,roster,slot,(unsigned)rules.connect,(long long)(counted_ms()/1000),grant_room(),rules.bonus,daily_limit(),rules.enabled && available,available,errors[slot],notice_result,notice_route,
        active,profile_names[1],profile_names[2],slot,today,
        d[0],d[1],d[2],d[3],d[4],d[5],d[6],
        other?"Other child":roles[role],states[focus],game,game>=0?names[game]:"null",(long long)rules.used_ms/1000,
        weekend?"true":"false",rules.wd,rules.we,rules.allow,rules.revision,rules.zone,(long long)(now_ms(CLOCK_REALTIME)/1000),full);
    if (size<=0 || (size_t)size>=sizeof json-66000) return reply(503,"State error");
    for (int i=0;i<rules.count;i++) {
        if (i) json[size++]=',';
        size_t len=strlen(names[i]);
        memcpy(json+size,names[i],len); size+=len;
    }
    strcpy(json+size,"]}");
    reply(200,json);
}
// Callers authorize fixed local paths before reading. Allocate
// briefly for one image so larger covers do not inflate the resident buffer.
static unsigned char *read_image(const char *path,size_t *length,const char **type) {
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if (fd<0) return NULL;
    struct stat st;
    if (fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size<8 || st.st_size>2*1024*1024) {
        close(fd);
        return NULL;
    }
    size_t size=(size_t)st.st_size,n=0;
    unsigned char *image=malloc(size);
    if (!image) { close(fd); return NULL; }
    while (n<size) {
        ssize_t got=read(fd,image+n,size-n);
        if (got<0 && errno==EINTR) continue;
        if (got<=0) break;
        n+=(size_t)got;
    }
    close(fd);
    if (n==size && !memcmp(image,"\x89PNG\r\n\x1a\n",8)) *type="image/png";
    else if (n==size && !memcmp(image,"\xff\xd8\xff",3)) *type="image/jpeg";
    else { free(image); return NULL; }
    *length=n;
    return image;
}
static void send_image(const char *path) {
    size_t n;
    const char *type;
    unsigned char *image=read_image(path,&n,&type);
    if (!image) return reply(404,"Missing");
    respond(200,type,image,n);
    free(image);
}
// A time zone edit relabels today's ledger. Only a real midnight starts a
// fresh allowance. A request racing the old midnight must wait for tick().
static int change_zone(int from,int to,int64_t utc) {
    if(from!=rules.zone || utc<1600000000000LL) return 409;
    int64_t old_day=(utc+utc_offset_ms())/86400000;
    for(int i=0;i<children;i++) if(family[i].day!=old_day) return 409;
    if(from==to) return 200;
    Rules next=rules;
    next.zone=to;
    next.day=(utc+to*60000)/86400000;
    next.revision++;
    if(persist(next)) return 503;
    today=(rules.day+3)%7;
    weekend=today>=5;
    return 200;
}
static void scoped_dashboard(char *buf) {
    if (route(buf,"GET /")) return respond(200,"text/html; charset=utf-8",page,sizeof page-1);
    if (fault) return reply(503,"Review storage or clock");
    if (route(buf,"GET /status")) return reply(200,!CHILD?"0":authorized(buf)?"2":"1");
    if (!strncmp(buf,"GET /cover/",11) || !strncmp(buf,"GET /avatar/",12)) {
        if (!CHILD || !authorized(buf)) return reply(403,"Locked");
        char path[160];
        int child=route(buf,"GET /avatar/child");
        int index,end_at=0;
        if(sscanf(buf,"GET /avatar/child/%2d HTTP/1.1%n",&index,&end_at)==1 && end_at &&
           !strncmp(buf+end_at,"\r\n",2) && index>=0 && index<children) {
            slot=index; child=1;
        }
        if (child || route(buf,"GET /avatar/adult")) {
            if (!mapped()) return reply(404,"Missing");
            snprintf(path,sizeof path,PROFILE_CACHE "/0x%08X/avatar.png",(unsigned)(child?CHILD:ADULT));
        } else {
            int i,end=0;
            if (sscanf(buf,"GET /cover/%3d HTTP/1.1%n",&i,&end)!=1 || !end || strncmp(buf+end,"\r\n",2) ||
                i<0 || i>=rules.count) return reply(404,"Missing");
            snprintf(path,sizeof path,META "/%s/icon0.png",ids[i]);
            if(access(path,R_OK)) snprintf(path,sizeof path,APP_ROOT "/%s/sce_sys/icon0.png",ids[i]);
        }
        return send_image(path);
    }
    if (!strcasestr(buf,"\r\nX-Guardian: v2\r\n")) return reply(403,"Forbidden");
    if (!CHILD || route(buf,"POST /login") || route(buf,"POST /lock")) return access_request(buf);
    if (!authorized(buf)) return reply(403,"Locked");
    if (!strncmp(buf,"POST /timezone/",15)) {
        int from,to,end=0;
        if(sscanf(buf,"POST /timezone/%4d/%4d HTTP/1.1%n",&from,&to,&end)!=2 ||
           !end || strncmp(buf+end,"\r\n",2) || to < -720 || to>840 || to%15)
            return reply(400,"Invalid time zone");
        if(now_ms(CLOCK_MONOTONIC)<blocked) return reply(429,"Wait");
        const char *pin=request_pin(buf);
        if(!pin || !correct_pin(pin)) return denied();
        failures=0;
        int status=change_zone(from,to,now_ms(CLOCK_REALTIME));
        return reply(status,status==200?"{}":status==409?"Refresh time zone":"Save failed");
    }
    if(route(buf,"POST /update/check")) {
        if(update_start(0)) return reply(409,"Unavailable");
        return reply(200,"{}");
    }
    if (route(buf,"POST /revoke") || route(buf,"POST /update/apply") ||
        route(buf,"POST /update/on") || route(buf,"POST /update/off")) {
        if(now_ms(CLOCK_MONOTONIC)<blocked) return reply(429,"Wait");
        const char *pin=request_pin(buf);
        if(!pin||!correct_pin(pin)) return denied();
        failures=0;
        if(!route(buf,"POST /revoke")) {
            if(!update_key[0]) return reply(409,"Unavailable");
            if(route(buf,"POST /update/apply")) {
                if(update_start(1)) return reply(409,"Not ready");
            } else if(auto_setting(route(buf,"POST /update/on"))) return reply(503,"Save failed");
            return reply(200,"{}");
        }
        if(revoke_others()) return reply(503,"Save failed");
        return reply(200,"{}");
    }
    if (route(buf,"POST /stop")) {
        if(update_busy) return reply(409,"Update busy");
        // A remembered browser still needs the parent PIN to end monitoring.
        if (now_ms(CLOCK_MONOTONIC)<blocked) return reply(429,"Wait");
        const char *pin=request_pin(buf);
        if (!pin || !correct_pin(pin)) return denied();
        failures=0;
        stopping=1;
        tick();
        if (fault || persist(rules)) {
            stopping=0;
            return reply(503,"Save failed");
        }
        disarm();
        lock_session();
        return reply(200,"{\"stopping\":true}");
    }
    if (route(buf,"GET /state")) return state();
    unsigned revision=0; int uid=0,finish=0;
    int index=-1,hide=-1;
    if(sscanf(buf,"POST /icon/%9u/%10d/%3d/%1d HTTP/1.1%n",&revision,&uid,&index,&hide,&finish)==4 &&
       finish && !strncmp(buf+finish,"\r\n",2)) {
        if(now_ms(CLOCK_MONOTONIC)<blocked) return reply(429,"Wait");
        const char *pin=request_pin(buf);
        if(!pin || !correct_pin(pin)) return denied();
        failures=0;
        if(uid!=CHILD || revision!=rules.revision || index<0 || (unsigned)hide>1 ||
           !mapped() || !icon_change(index,hide,0)) return reply(409,"Check visibility");
        return reply(200,"{}");
    }
    finish=0;
    int forget=!strncmp(buf,"POST /forget/",13);
    if(sscanf(buf,forget?"POST /forget/%9u/%10d HTTP/1.1%n":"POST /remove/%9u/%10d HTTP/1.1%n",&revision,&uid,&finish)==2 &&
       finish && !strncmp(buf+finish,"\r\n",2)) {
        if(now_ms(CLOCK_MONOTONIC)<blocked) return reply(429,"Wait");
        const char *pin=request_pin(buf);
        if(!pin || !correct_pin(pin)) return denied();
        failures=0;
        if(children<2 || uid!=CHILD || revision!=rules.revision) return reply(409,"Check profiles");
        Profile registered[16];
        int total=profiles(registered),remaining=0;
        for(int i=0;i<children;i++)
            if(i!=slot && listed(registered,total,family[i].child)) remaining++;
        int exists=listed(registered,total,uid);
        if((forget?exists:!exists) || role!=2 || current_user()!=ADULT ||
           !remaining || !listed(registered,total,ADULT))
            return reply(409,"Parent required");
        if(!icon_change(-1,0,forget)) return reply(503,"Visibility restore failed");
        if(fault || save_roster(rules,slot)) return reply(503,"Save failed");
        // Compact transient state only after the new roster is durable.
        size_t tail=children-slot;
        memmove(errors+slot,errors+slot+1,tail*sizeof *errors);
        memmove(warnings+slot,warnings+slot+1,tail*sizeof *warnings);
        errors[children]=0;
        memset(&warnings[children],0,sizeof *warnings);
        memset(&family[children],0,sizeof *family);
        if(live_slot==slot) live_slot=0;
        else if(live_slot>slot) live_slot--;
        slot=live_slot;
        lock_session();
        return reply(200,"{\"removed\":true}");
    }
    if(sscanf(buf,"POST /add/%9u/%10d HTTP/1.1%n",&revision,&uid,&finish)==2 &&
       finish && !strncmp(buf+finish,"\r\n",2)) {
        Profile list[16];
        int total=profiles(list),found=0;
        for(int i=0;i<total;i++) found+=list[i].id==uid;
        if(revision!=rules.revision || uid<=0 || uid==ADULT || child_slot(uid)>=0 ||
           found!=1 || children>=MAX_CHILDREN) return reply(409,"Check profiles");
        Rules added=rules;
        added.child=uid; added.connect_mark[2]='R';
        added.wd=added.we=-1;
        for(int i=0;i<7;i++) added.days[i]=-2;
        added.enabled=added.bonus=added.overrun_ms=0;
        added.used_ms=0;
        memset(added.allow,'0',added.count);
        added.revision++;
        family[children]=added;
        slot=children++;
        if(persist(added)) { children--; fault=1; disarm(); return reply(503,"Save failed"); }
        return state();
    }
    if (route(buf,"POST /scan")) {
        if(tile_running || scan_running) return reply(503,"Catalog busy");
        scan();
        if (persist(rules)) { fault=1; disarm(); return reply(503,"Save failed"); }
        return state();
    }
    int adding=0,end=0;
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
        if (role==1 && live_slot==slot) {
            char text[80];
            snprintf(text,sizeof text,"Extra time today: +%d min.",adding);
            notify(text,-1,1);
        }
    } else {
        Rules next=rules;
        int pos=0;
        char allow[CAP+1]={0};
        if (sscanf(buf,"POST /rules/%9u/%5d/%5d/b%256[012]/%1d%n",&revision,&next.wd,&next.we,allow,&next.enabled,&pos)!=5 ||
            !pos || (next.enabled && (!suspend_app || !mapped()))) return reply(400,"Invalid");
        if (revision!=rules.revision || (rules.count?(int)strlen(allow)!=rules.count:strcmp(allow,"0"))) return reply(409,"Stale");
        for(int i=0;i<rules.count;i++) if(kind[i]<SHORTCUT) next.allow[i]=allow[i];
        const char *tail=buf+pos;
        for (int i=0;i<7;i++) {
            int n=0;
            if (sscanf(tail,"/%5d%n",&next.days[i],&n)!=1 || !n) return reply(400,"Invalid day");
            tail+=n;
        }
        // Older dashboards omit the mode. Preserve the current preference.
        if (*tail=='/') {
            if (tail[1]<'0' || tail[1]>'2') return reply(400,"Invalid Connect mode");
            next.connect=tail[1]-'0';
            tail+=2;
            if (*tail=='/') {
                if(tail[1]<'0'||tail[1]>'2') return reply(400,"Invalid default");
                next.connect_mark[2]='R'+tail[1]-'0';
                tail+=2;
            }
        }
        if (strncmp(tail," HTTP/1.1\r\n",11)) return reply(400,"Invalid");
        next.revision++;
        if (scheduled(&next)!=scheduled(&rules)) next.bonus=next.overrun_ms=0;
        if (!valid(&next)) return reply(400,"Invalid");
        if (persist(next)) { fault=1; disarm(); return reply(503,"Save failed"); }
        if(slot==live_slot) enforce=next.enabled;
        suspend_error=0;
    }
    state();
}
// A request may inspect another child, but never changes the monitor target.
// Only allow explicitly scoped state, rules, bonus and enrollment operations.
static void dashboard(char *buf) {
    live_slot=slot;
    slot=0;
    char *path=strchr(buf,' ');
    if(path && !strncmp(path," /child/",8)) {
        char *tail=path+8;
        size_t digits=strspn(tail,"0123456789");
        if(!digits || digits>2 || atoi(tail)>=children ||
           (strncmp(tail+digits,"/state ",7) &&
            strncmp(tail+digits,"/icon/",6) && strncmp(tail+digits,"/rules/",7) && strncmp(tail+digits,"/bonus/",7) &&
            strncmp(tail+digits,"/add/",5) && strncmp(tail+digits,"/remove/",8) && strncmp(tail+digits,"/forget/",8) && strncmp(tail+digits,"/scan ",6))) {
            slot=live_slot; return reply(400,"Invalid child");
        }
        slot=atoi(tail);
        if(!strncmp(tail+digits,"/state ",7)) slot=present_slot(slot);
        else if(strncmp(tail+digits,"/remove/",8) && strncmp(tail+digits,"/forget/",8) && strncmp(tail+digits,"/add/",5) &&
                strncmp(tail+digits,"/scan ",6) && !mapped()) {
            slot=live_slot; return reply(409,"Profile missing");
        }
        memmove(path+1,tail+digits,strlen(tail+digits)+1);
    } else if (!strncmp(buf,"POST /icon/",11)) {
        slot=live_slot;
        return reply(400,"Select a child");
    } else if (route(buf,"POST /stop")) slot=live_slot;
    scoped_dashboard(buf);
    if(!stopping) slot=live_slot;
}
static int local_network(struct in_addr a) {
    unsigned ip=ntohl(a.s_addr);
    return ip>>24==10 || ip>>20==0xac1 || ip>>16==0xc0a8 || ip>>24==127;
}
#include "connect.h"
static void serve(int fd,struct in_addr peer) {
    struct sockaddr_in addr;
    socklen_t size=sizeof addr;
    char ip[32],host[80];
    if (getsockname(fd,(struct sockaddr *)&addr,&size) || !local_network(addr.sin_addr) ||
        !inet_ntop(AF_INET,&addr.sin_addr,ip,sizeof ip)) return;
    snprintf(host,sizeof host,"\r\nHost: %s:8765\r\n",ip);
    deadline=now_ms(CLOCK_MONOTONIC)+2500;
    unsigned char first;
    if (recv(fd,&first,1,MSG_PEEK)!=1) return;
    if (first>='A' && first<='Z') {
        if (addr.sin_addr.s_addr==htonl(INADDR_LOOPBACK) && peer.s_addr!=addr.sin_addr.s_addr) return;
        return redirect_browser(fd,ip,host);
    }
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
        if (strcasestr(buf,host) || strcasestr(buf,"\r\nHost: guardian.local:8765\r\n")) dashboard(buf);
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
    int len=snprintf(line,sizeof line,"Guardian v" GUARDIAN_VERSION " %s %d%s%s\n",name,err,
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
    strcpy(host,"127.0.0.1");
#else
    struct ifaddrs *list=NULL;
    if (!getifaddrs(&list)) {
        dashboard_ip.s_addr=0;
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

#ifndef __APPLE__
static char connect_debug[160];
static int debug_connect(const char *body) {
    (void)body;
    return debug_notice(connect_debug);
}
#endif

// Autoload may occur before a user signs in. Wait for a local display.
static int announced,quiet_start;
static void announce(void) {
    if (announced) return;
    if (!dashboard_ip.s_addr) return;
    char url[48];
    snprintf(url,sizeof url,"https://%s:8765/",host);
#ifdef __APPLE__
    if (!save_qr(url)) abort();
    open_tv(current_user(),url);
    puts(fingerprint); fflush(stdout);
#else
    int target=current_user();
    if (target<=0) return;
    if(quiet_start) {
        // Keep the Media shortcut available without launching a browser.
        if(save_qr(url)) tv_ready=prepare_tv(url,qr_png,sizeof qr_png);
        announced=1;
        quiet_start=0;
        return;
    }
    char title[64],body[96];
    snprintf(title,sizeof title,"\"%s\"",url);
    snprintf(body,sizeof body,"SHA-256 %s  %s",fingerprint,
        fault?"Review storage":!CHILD?"Parent setup required":enforce?"Suspension on":"Monitoring only");
    int qr_ready=save_qr(url);
    enum NoticeIcon icon=have_icon ? SHIELD_ICON : DEFAULT_ICON;
    snprintf(connect_debug,sizeof connect_debug,"%s  %s",url,body);
    notice_result=deliver_notice(target,title,body,native_send,icon,sceUserServiceGetForegroundUser,debug_connect);
    if (notice_result && current_user()!=target) return;
    if (qr_ready) open_tv(target,url);
#endif
    announced=1;
}
#include "relaunch.h"
int main(void) {
    Ticket ticket;
    int incoming=candidate_ticket(&ticket);
    if(incoming<0) return 1;
    quiet_start=incoming;
    if(!incoming) stage("entered",0);
#ifndef __APPLE__
    typedef int (*name_fn)(const char *);
    name_fn set_name=(name_fn)dlsym(RTLD_DEFAULT,"sceKernelSetProcessName");
    if (set_name) set_name("Guardian.elf");
#endif
    signal(SIGPIPE,SIG_IGN);
    int server=incoming?-1:dashboard_listener();
    if(!incoming && server<0) return fail("listen");
    if(!incoming) stage("listening",0);
    struct timeval timeout={1,0};
    // poll limits the listener wait. Only connected sockets need receive timeouts.
    if (load()) fault=1;
    else if(CHILD) load_trust();
    if(!incoming) stage(fault ? "storage-error" : "storage-ready",0);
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
    if(!fault && CHILD) slot=present_slot(slot);
    if(incoming && (fault || !CHILD || !mapped() || !suspend_app || !update_key[0])) return 1;
    if(!fault) { scan(); update_init(); }
    if(incoming) {
        select_address();
        require_existing_identity=1;
        if(!dashboard_ip.s_addr || tls_init()) return 1;
        require_existing_identity=0;
        server=accept_transfer(&ticket);
        if(server<0) return 1;
        mdns_start();
    }
    if(incoming) {
        stage("ready",0);
        update_status="updated";
    } else stage("waiting-for-network",0);
    int transferred=0;
    int64_t next=0,network_check=0;
    for (;;) {
        if (now_ms(CLOCK_MONOTONIC)>=next) {
            finish_scan();
            tick();
            if(icons_due) { icons_due=0; repair_icons(); }
            check_viewer();
            // Autoload can beat DHCP. Keep accounting while waiting for a
            // real address to use in the certificate, notification and QR.
            if (!dashboard_ip.s_addr || now_ms(CLOCK_MONOTONIC)>=network_check) {
                struct in_addr prior=dashboard_ip;
                select_address();
                network_check=now_ms(CLOCK_MONOTONIC)+15000;
                if(prior.s_addr && prior.s_addr!=dashboard_ip.s_addr) {
                    mdns_close();
                    tls_close();
                    memset(sessions,0,sizeof sessions);
                    tv_until=tv_ready=0;
                    announced=0;
                    stage("network-changed",0);
                }
                if (dashboard_ip.s_addr && dashboard_ip.s_addr!=prior.s_addr) {
                    if (tls_init()) return fail("tls");
                    mdns_start();
                    stage(fault ? "review" : "ready",0);
                }
            }
            if(!scan_running) tile_check();
            update_poll();
            if(server<0) server=dashboard_listener();
            if(server>=0 && relaunch_staged(&server)) {transferred=1;break;}
            poll_catalog();
            if(!announced) announce();
            next=now_ms(CLOCK_MONOTONIC)+850;
        }
        struct pollfd wait[2]={{.fd=server,.events=POLLIN},{.fd=mdns_fd,.events=POLLIN}};
        int ready=poll(wait,mdns_fd<0?1:2,mdns_fd>=0 && phase<5?50:850);
        if (ready<0 && errno!=EINTR) return fail("poll");
        if(wait[1].revents & (POLLERR|POLLHUP|POLLNVAL)) mdns_close();
        mdns_step(wait[1].revents & POLLIN);
        if (ready<=0 || !wait[0].revents) continue;
        if (!(wait[0].revents & POLLIN)) { stage("poll-events",wait[0].revents); return 4; }
        struct sockaddr_in peer={0};
        socklen_t size=sizeof peer;
        int fd;
#ifdef __APPLE__
        // Inject one aborted accept while a real loopback request is queued.
        static int injected;
        if (!injected && getenv("GUARDIAN_TEST_ABORT_ACCEPT")) {
            injected=1;
            fputs("accept aborted\n",stderr);
            fd=-1;
            errno=ECONNABORTED;
        } else
#endif
            fd=accept(server,(struct sockaddr *)&peer,&size);
        if (fd<0) {
            // A client can disconnect between poll and accept. Only that
            // connection is lost. Keep the listener and family timer running.
            if (errno==ECONNABORTED || errno==EAGAIN || errno==EINTR || errno==EWOULDBLOCK) continue;
            return fail("accept");
        }
        setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
        setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);
        finish_scan();
        if (dashboard_ip.s_addr && local_network(peer.sin_addr)) serve(fd,peer.sin_addr);
        close(fd);
        if (stopping) break;
    }
    if(!transferred && mdns_fd>=0 && phase>=4) mdns_send(0,0);
    mdns_close();
    if(server>=0) close(server);
    // Do not signal a clean shutdown while registration is still active.
    if(tile_running && pthread_join(tile_thread,NULL)) return fail("tile-join");
    if(scan_running && pthread_join(scan_thread,NULL)) return fail("scan-join");
    if(update_busy && pthread_join(update_thread,NULL)) return fail("update-join");
    free(bundle);
    if(!transferred) stage("stopped",0);
    tls_close();
#ifndef __APPLE__
    sceUserServiceTerminate();
#endif
    return 0;
}
