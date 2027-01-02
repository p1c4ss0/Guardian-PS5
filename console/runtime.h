#ifdef GUARDIAN_V2
#include "v2/return_notice.h"
static ReturnNotice home_notice;
static int shell_focused;
#endif
#ifndef __APPLE__
static int screen(unsigned *owner) {
    static int event = -1;
    uint64_t bits = 0;
    if (event < 0 && sceKernelOpenEventFlag(&event,"SceShellCoreUtilAppFocus") != 0) {
        event = -1;
        return 0;
    }
    if (sceKernelPollEventFlag(event,UINT64_MAX,2,&bits) != 0) return 0;
    *owner = (unsigned)bits;
    return *owner != 0;
}

static void observe(void) {
    int first=0, last=0, found=-1, count=0;
    unsigned before=0, after=0, id=0;
    role=focus=app=0;
    game=-1;
    if (sceUserServiceGetForegroundUser(&first) || first <= 0) return;
    int have_focus = screen(&before);
#ifdef GUARDIAN_V2
    shell_focused=0;
#endif
    int mib[] = {CTL_KERN,KERN_PROC,KERN_PROC_PROC,0};
    size_t len=0;
    if (sysctl(mib,4,NULL,&len,NULL,0) || !len || len > 16777216) return;
    len += len/4;
    char *list = malloc(len);
    if (!list) return;
    if (sysctl(mib,4,list,&len,NULL,0)) { free(list); return; }
    size_t offset=0;
    const size_t minimum = offsetof(struct kinfo_proc,ki_pid) + sizeof(pid_t);
    while (len-offset >= minimum) {
        struct kinfo_proc *p = (void *)(list+offset);
        if (p->ki_structsize < (int)minimum || (size_t)p->ki_structsize > len-offset) break;
        offset += p->ki_structsize;
        struct { uint32_t id, reserved[3]; char title[16]; char padding[224]; } info = {0};
        if (p->ki_pid <= 0 || sceKernelGetAppInfo(p->ki_pid,&info)) continue;
        count++;
#ifdef GUARDIAN_V2
        if (info.id==before && (size_t)p->ki_structsize>=offsetof(struct kinfo_proc,ki_comm)+sizeof "SceShellUI" &&
            !memcmp(p->ki_comm,"SceShellUI",sizeof "SceShellUI")) shell_focused=1;
#endif
        info.title[15]=0;
#ifdef GUARDIAN_V2
        if (!title_id(info.title) || !info.id) continue;
        // A resident background app must not obscure the focused title.
        if(!standard_game(info.title) && (!have_focus || info.id!=before)) continue;
        int match=discover(info.title);
        if(match<0) continue;
        if(found>=0 && id==before && info.id!=before) continue;
        if(have_focus && info.id==before && id!=before) found=-1;
#else
        if (strncmp(info.title,"PPSA",4) && strncmp(info.title,"CUSA",4)) continue;
        int match=-1;
        for (int i=0;i<N;i++) if (!strcmp(info.title,ids[i])) match=i;
#endif
        if (match<0 || !info.id || (found>=0 && (match!=found || id!=info.id))) {
            found=-2; break;
        }
        found=match; id=info.id;
    }
    free(list);
    int stable = have_focus && screen(&after) && before==after;
    if (sceUserServiceGetForegroundUser(&last) || first!=last) return;
    role = (unsigned)first==(unsigned)CHILD ? 1 : (unsigned)first==(unsigned)ADULT ? 2 : 0;
    if (offset!=len || found==-2 || !count) return;
    game=found; app=id;
    if (stable) focus = found<0 ? 3 : id==after ? 1 : 2;
}
#else
// Native smoke test uses fabricated input, never a console session.
static void observe(void) {
    (void)ids; role=1; game=0; focus=1; app=1;
#ifdef GUARDIAN_V2
    shell_focused=!access("home",F_OK);
    if (shell_focused) { focus=3; game=-1; app=0; }
    if (!access("emulator",F_OK)) {
        game=discover("EMUL00001");
        app=2;
    }
    if (!access("adult",F_OK)) role=2;
    if (!access("unmapped",F_OK)) role=0;
    if (!access("background",F_OK)) focus=2;
#endif
}
#endif

static int64_t now_ms(clockid_t clock) {
    struct timespec ts;
    if (clock_gettime(clock,&ts)) return -1;
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static int enforce, notice_result=-1;
#ifdef GUARDIAN_V2
static int errors[MAX_CHILDREN];
#define suspend_error errors[slot]
static Alerts warnings[MAX_CHILDREN];
#else
static int suspend_error;
#endif
typedef int (*suspend_fn)(unsigned, int);
static suspend_fn suspend_app;
#ifdef GUARDIAN_EXPERIMENTAL_SUSPENSION
static int testing;
static unsigned trial_app;
static int trial_game, attempted;
static int64_t trial_start, trial_day;
static Alerts trial_alerts;

static int eligible(void) {
    return !fault && suspend_app && !attempted && role==1 && focus==1 &&
        app && game>=0 && approved(game) && daily_limit()==-1;
}
#endif

#include "notifications.h"
#ifndef __APPLE__
static NativeSend native_send;
static int have_icon;
static void init_notifications(void) {
    void *lib=dlopen("libSceNotification.sprx",RTLD_LAZY);
    if (!lib) return;
    native_send=(NativeSend)dlsym(lib,"sceNotificationSend");
    if (!native_send) return;
    const char *tmp=SHIELD_PATH ".tmp";
    int fd=open(tmp,O_CREAT|O_WRONLY|O_TRUNC|O_NOFOLLOW,0644);
    if (fd<0) return;
    int ok=write(fd,shield_png,sizeof shield_png)==sizeof shield_png;
    if (!close(fd) && ok && !rename(tmp,SHIELD_PATH)) have_icon=1;
    else unlink(tmp);
}

static int debug_notice(const char *text) {
    typedef int (*notify_fn)(int,void *,size_t,int);
    notify_fn send_notice=(notify_fn)dlsym(RTLD_DEFAULT,"sceKernelSendNotificationRequest");
    static struct { char reserved[45]; char text[3075]; } message;
    memset(&message,0,sizeof message);
    snprintf(message.text,sizeof message.text,"Guardian: %s",text);
    return send_notice ? send_notice(0,&message,sizeof message,0) : -1;
}
#endif

static void notify(const char *text, int title, int child_only) {
#ifndef __APPLE__
    int target=CHILD;
    if (!child_only && sceUserServiceGetForegroundUser(&target)) return;
    notice_result=deliver_notice(target,title>=0 ? names[title] : "\"Guardian\"",text,
        native_send,have_icon,sceUserServiceGetForegroundUser,debug_notice);
#else
    (void)title; (void)child_only; (void)deliver_notice;
    puts(text);
#endif
}

static void check_rules(unsigned current) {
#ifdef GUARDIAN_V2
#define alerts warnings[slot]
#else
    static Alerts alerts;
#endif
    int limit=daily_limit();
#ifdef GUARDIAN_V2
    if(untimed(game)) limit=-1;
#endif
    int64_t used=counted_ms();
    Alerts *active=&alerts;
#ifdef GUARDIAN_EXPERIMENTAL_SUSPENSION
    if (testing && (!eligible() || current!=trial_app || game!=trial_game ||
                    trial_day!=rules.day || rules.used_ms<trial_start)) testing=0;
    if (testing) {
        limit=1;
        used=rules.used_ms-trial_start;
        active=&trial_alerts;
    }
#endif
    int armed=enforce;
#ifdef GUARDIAN_EXPERIMENTAL_SUSPENSION
    armed=armed || testing;
#endif
    Decision d=decide(active,rules.day,limit,used,
        current,role==2 || focus==3 || (role==1 && focus==2),game>=0 && approved(game),armed);
    static int last_role, pending_role;
    static unsigned launched, previous_app;
#ifdef GUARDIAN_V2
    static int prior=-1;
    if(prior!=slot) { last_role=pending_role=launched=previous_app=0; prior=slot; }
#endif
    int welcome=role==1 && pending_role==1 && last_role!=1;
    if (role && role==pending_role) last_role=role;
    pending_role=role;
    if (role==2 || focus==3) launched=0;
    int launch=current && current==previous_app && current!=launched;
    previous_app=current;
    if (launch) launched=current;
#ifdef GUARDIAN_V2
    int home=returned_to_shell(&home_notice,role==1?CHILD:0,
        current && approved(game) && !untimed(game) ? current : 0,
        shell_focused && (focus==2 || focus==3));
    if (home && !d.text && daily_limit()>=0) {
        int64_t left=(int64_t)daily_limit()*60000-counted_ms();
        if (left>0) {
            char message[80];
            long long seconds=(left+999)/1000;
            snprintf(message,sizeof message,"%lld min %02lld sec left today.",seconds/60,seconds%60);
            notify(message,-1,1);
        }
    }
#endif
    if (d.text) notify(d.text,game,1);
    else if (launch || (welcome && !current)) {
        char summary[96];
        const char *prefix=launch ? "Playing." : "Welcome!";
        int64_t left=(int64_t)daily_limit()*60000-counted_ms();
#ifdef GUARDIAN_V2
        if (launch && untimed(game)) snprintf(summary,sizeof summary,"Playing. This app is untimed.");
        else
#endif
        if (daily_limit()<0) snprintf(summary,sizeof summary,"%s No daily limit.",prefix);
        else snprintf(summary,sizeof summary,"%s %lld min left today.",prefix,
                      left>0 ? (long long)((left+59999)/60000) : 0LL);
        notify(summary,launch ? game : -1,1);
    }
    if (!d.suspend || !armed || !suspend_app) return;
#ifdef GUARDIAN_EXPERIMENTAL_SUSPENSION
    if (testing) { testing=0; attempted=1; }
#endif
    // Recheck the child and the exact foreground title immediately before acting.
    int target=game;
    observe();
    if (role!=1 || focus!=1 || app!=current || game!=target) {
        suspend_error=1;
        enforce=0;
        alerts.previous=0;
        return;
    }
    if (suspend_app(current,0)!=0) {
        suspend_error=1;
        enforce=0;
    }
}

static void disarm(void) {
    enforce=0;
#ifdef GUARDIAN_EXPERIMENTAL_SUSPENSION
    testing=0;
#endif
}

static void tick(void) {
    static int64_t previous, saved, last_utc;
    static unsigned active;
#ifdef GUARDIAN_V2
    if (!rules.child || fault) { disarm(); return; }
    int owner=current_user();
#ifdef __APPLE__
    owner=access("second",F_OK)?22:33;
#endif
    int index=child_slot(owner);
    if(index<0) index=present_slot(slot);
    if(index!=slot) {
        warnings[slot].previous=warnings[slot].session=0;
        // Keep the clock continuity check across a change of child.
        active=saved=0;
        slot=index;
    }
    if (!mapped()) {
        home_notice=(ReturnNotice){0};
        disarm(); role=focus=app=0; game=-1;
        if (active && !stopping && persist(rules)) fault=1;
        previous=active=0;
        return;
    }
    enforce=rules.enabled && suspend_app && !suspend_error;
#endif
    observe();
    // A parent can change the reset offset. Only a jump in the underlying
    // console clock should trip the continuity check.
    int64_t now=now_ms(CLOCK_MONOTONIC), utc=now_ms(CLOCK_REALTIME);
    int64_t wall=utc+utc_offset_ms();
    int64_t day=wall/86400000, dt=now-previous;
#ifdef GUARDIAN_V2
    // First setup can finish on the same millisecond as the next poll.
    if (previous && !dt) return;
#endif
    today=(day+3)%7;
    weekend=today>=5;
    if (now<0 || utc<1600000000000LL || day<rules.day ||
        (previous && (dt<=0 || llabs(utc-last_utc-dt)>1000))) fault=1;
    if (fault) { disarm(); return; }
#ifdef GUARDIAN_V2
    int selected=slot;
    for(slot=0;slot<children;slot++) {
        if(day<rules.day) { fault=1; break; }
        if(day!=rules.day) { new_day(day); saved=0; }
    }
    slot=selected;
    if(fault) { disarm(); return; }
#else
    if (day!=rules.day) { new_day(day); saved=0; }
#endif
    unsigned current = role==1 && focus==1 ? app : 0;
    unsigned billable=current;
#ifdef GUARDIAN_V2
    if (untimed(game)) billable=0;
#endif
    if (billable && billable==active && dt<=5000) {
        rules.used_ms += dt < wall%86400000 ? dt : wall%86400000;
#ifdef GUARDIAN_V2
        // Moving the reset west can lengthen one accounting day. Keep the
        // ledger inside the existing 24-hour storage limit until midnight.
        if(rules.used_ms>86400000) rules.used_ms=86400000;
#endif
    }
#ifdef GUARDIAN_V2
    // Stop takes a final sample and persists it without triggering suspension.
    if (stopping) {
        previous=now; last_utc=utc; active=billable;
        return;
    }
#endif
    if (!saved || (active && (active!=billable || now-saved>=15000))) {
        if (persist(rules)) fault=1;
        saved=now;
    }
    if (!fault) check_rules(current);
    else disarm();
#ifdef GUARDIAN_V2
    if (suspend_error && rules.enabled) {
        rules.enabled=0; rules.revision++;
        if (persist(rules)) fault=1;
    }
#endif
    previous=now; last_utc=utc; active=billable;
}
