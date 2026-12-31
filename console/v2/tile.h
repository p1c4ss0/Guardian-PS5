#include <pthread.h>
// Guardian Connect is a link to the running server, not a second executable.
#define TILE_ID "GDCN00001"
#ifdef __APPLE__
#define TILE_BASE "./apps/"
#define TILE_CACHE "./appmeta/"
#else
#define TILE_BASE "/user/app/"
#define TILE_CACHE "/user/appmeta/"
#endif
#define TILE_ROOT TILE_BASE TILE_ID
#define TILE_SYS TILE_ROOT "/sce_sys"
#define TILE_PARAM TILE_SYS "/param.json"
#define TILE_ICON TILE_SYS "/icon0.png"
#define TILE_BOOT TILE_ROOT "/eboot.bin"
// Same inert browser-link marker used in the hardware-tested folder.
static const unsigned char tile_marker[]="Guardian Connect opens the local guide in the console browser.\n";
static const char *tile_status="waiting";
static unsigned tile_result;
// Worker-owned until join. No family state, network requests or TV actions.
static unsigned worker_code;

static int tile_matches(const char *path,const unsigned char *bytes,size_t len) {
    struct stat st;
    if(lstat(path,&st) || !S_ISREG(st.st_mode) || st.st_size!=(off_t)len) return 0;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0) return 0;
    unsigned char buf[512];
    size_t at=0;
    while(at<len) {
        size_t part=len-at>sizeof buf?sizeof buf:len-at;
        ssize_t n=read(fd,buf,part);
        if(n<=0 || memcmp(bytes+at,buf,n)) break;
        at+=(size_t)n;
    }
    close(fd);
    return at==len;
}
static int tile_write(const char *path,const unsigned char *bytes,size_t len) {
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0644);
    if(fd<0) return 0;
    int ok=write(fd,bytes,len)==(ssize_t)len && !fsync(fd);
    if(!close(fd) && ok) return 1;
    unlink(path);
    return 0;
}
typedef int (*tile_register_fn)(const char *,const char *,void *);
#ifdef __APPLE__
static int tile_fixture(const char *id,const char *base,void *arg) {
    if(strcmp(id,TILE_ID) || strcmp(base,TILE_BASE) || arg) abort();
    if(getenv("GUARDIAN_TILE_READONLY")) abort();
    if(getenv("GUARDIAN_TILE_SLOW")) {
        close(creat("tile.started",0600));
        for(int i=0;i<150 && access("tile.release",F_OK);i++) usleep(100000);
        if(access("tile.release",F_OK)) abort();
    }
    if(getenv("GUARDIAN_TILE_FAIL")) return 1;
    if(!getenv("GUARDIAN_TILE_PENDING")) close(creat("tile.registered",0600));
    return 0;
}
static int tile_exists(const char *id) {
    if(strcmp(id,TILE_ID)) return 0;
    return !access("tile.registered",F_OK);
}
#else
extern int sceAppInstUtilInitialize(void);
extern int sceAppInstUtilTerminate(void);
extern int sceAppInstUtilAppInstallTitleDir(const char *,const char *,void *) __attribute__((weak));
extern int sceAppInstUtilAppInstallAll(void *) __attribute__((weak));
extern int sceAppInstUtilAppExists(const char *,int *) __attribute__((weak));
static int tile_exists(const char *id) {
    int exists=0;
    if(!sceAppInstUtilAppExists || sceAppInstUtilAppExists(id,&exists)) return -1;
    return exists==0 || exists==1 ? exists : -1;
}
#endif

// A library scan can register unrelated staged apps. Refuse unknown entries,
// symlinks, incomplete reads and any other title missing from the catalog.
static int tile_scan_clear(void) {
    DIR *dir=opendir(TILE_BASE);
    if(!dir) return 0;
    int clear=0;
    for(;;) {
        errno=0;
        struct dirent *e=readdir(dir);
        if(!e) { clear=!errno; break; }
        const char *id=e->d_name;
        if(!strcmp(id,".") || !strcmp(id,"..") || !strcmp(id,TILE_ID)) continue;
        char path[128];
        struct stat st;
        if(strlen(id)!=9 || strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=9) break;
        snprintf(path,sizeof path,TILE_BASE "%s",id);
        if(lstat(path,&st) || !S_ISDIR(st.st_mode)) break;
        if(tile_exists(id)==1) continue;
        // Some system directories have no installable application metadata.
        if(strncmp(id,"NPXS",4)) break;
        snprintf(path,sizeof path,TILE_BASE "%s/sce_sys",id);
        if(!lstat(path,&st) || errno!=ENOENT) break;
    }
    return !closedir(dir) && clear;
}
static int tile_files_match(int existing) {
    struct stat st;
    return !lstat(TILE_ROOT,&st) && S_ISDIR(st.st_mode) &&
           !lstat(TILE_SYS,&st) && S_ISDIR(st.st_mode) &&
           tile_matches(TILE_PARAM,tile_json,sizeof tile_json) &&
           tile_matches(TILE_ICON,shield_png,sizeof shield_png) &&
           // After a reboot the registered shortcut can retain only sce_sys.
           (tile_matches(TILE_BOOT,tile_marker,sizeof tile_marker-1) ||
            (existing && lstat(TILE_BOOT,&st)<0 && errno==ENOENT));
}
static const char *tile_stage(tile_register_fn one) {
    const char *failure="storage";
    if(!one && !tile_scan_clear()) return "blocked";
    if(mkdir(TILE_ROOT,0755)) return "storage";
    if(mkdir(TILE_SYS,0755)) goto root;
    if(!tile_write(TILE_ICON,shield_png,sizeof shield_png)) goto sys;
    if(!tile_write(TILE_BOOT,tile_marker,sizeof tile_marker-1)) goto icon;
    // Publish metadata last, only after both dependencies are complete.
    if(!tile_write(TILE_PARAM,tile_json,sizeof tile_json)) goto boot;
    if(!tile_files_match(0)) return "conflict";
    if(!one && !tile_scan_clear()) {
        failure="blocked";
        goto param;
    }
    if(one) worker_code=(unsigned)one(TILE_ID,TILE_BASE,NULL);
#ifdef __APPLE__
    else worker_code=(unsigned)tile_fixture(TILE_ID,TILE_BASE,NULL);
#else
    else worker_code=(unsigned)sceAppInstUtilAppInstallAll(NULL);
#endif
    int found=tile_exists(TILE_ID);
    if(found==1) { worker_code=0; return "installed"; }
    // A successful request can precede catalog visibility. Never remove
    // potentially live files or automatically submit a second request.
    if(!worker_code || found<0 || worker_code==0x80990002u) return "pending";
    failure="rejected";
param:
    if(!tile_files_match(0)) return "conflict";
    unlink(TILE_PARAM);
boot:
    unlink(TILE_BOOT);
icon:
    unlink(TILE_ICON);
sys:
    rmdir(TILE_SYS);
root:
    rmdir(TILE_ROOT);
    return failure;
}
// Read-only startup probe. No registration, writes, or changes to the TV.
// Only a missing directory can proceed to installation.
static const char *tile_recognize(void) {
    struct stat st;
    if(lstat(TILE_ROOT,&st)) return errno==ENOENT ? NULL : "storage";
    if(!tile_files_match(1)) return "conflict";
#ifdef __APPLE__
    if(getenv("GUARDIAN_TILE_NOAPI")) return "present";
#else
    worker_code=(unsigned)sceAppInstUtilInitialize();
    if(worker_code) return "present";
#endif
    int known=tile_exists(TILE_ID);
#ifndef __APPLE__
    sceAppInstUtilTerminate();
#endif
    return known==1 ? "installed" : "present";
}
static const char *tile_install(void) {
    const char *existing=tile_recognize();
    if(existing) return existing;
    struct stat st;
    if(!lstat(TILE_CACHE TILE_ID,&st)) return "conflict";
    if(errno!=ENOENT) return "storage";
#ifdef __APPLE__
    if(mkdir("./apps",0700) && errno!=EEXIST) return "storage";
    if(getenv("GUARDIAN_TILE_NOAPI")) return "unavailable";
    tile_register_fn one=getenv("GUARDIAN_TILE_SCAN")?NULL:tile_fixture;
#else
    worker_code=(unsigned)sceAppInstUtilInitialize();
    if(worker_code) return "init";
    tile_register_fn one=sceAppInstUtilAppInstallTitleDir;
#endif
    int known=tile_exists(TILE_ID);
    const char *status;
    if(known==1) status="conflict";
    else if(known<0) status="unavailable";
    else {
#ifndef __APPLE__
        void *module=NULL;
        if(!one) {
            module=dlopen("/system/common/lib/libSceAppInstUtil.sprx",RTLD_LAZY);
            if(!module) module=dlopen("libSceAppInstUtil.sprx",RTLD_LAZY);
            one=(tile_register_fn)dlsym(module?module:RTLD_DEFAULT,"sceAppInstUtilAppInstallTitleDir");
        }
        status=(one || sceAppInstUtilAppInstallAll)?tile_stage(one):"unavailable";
        if(module) dlclose(module);
#else
        status=tile_stage(one);
#endif
    }
#ifndef __APPLE__
    sceAppInstUtilTerminate();
#endif
    return status;
}

static pthread_t tile_thread;
static int tile_running, tile_done;
static const char *worker_status;
static int64_t confirm_at;

static void *tile_worker(void *confirm) {
    worker_code=0;
    if(confirm) {
        // One delayed catalog check. Never resubmit an installation.
        const char *status=tile_recognize();
        worker_status=status && !strcmp(status,"installed") ? status : "pending";
    } else {
        worker_status=tile_install();
    }
    __atomic_store_n(&tile_done,1,__ATOMIC_RELEASE);
    return NULL;
}

static void tile_check(void) {
    if(tile_running) {
        if(!__atomic_load_n(&tile_done,__ATOMIC_ACQUIRE)) return;
        if(pthread_join(tile_thread,NULL)) return;
        tile_running=0;
        tile_result=worker_code;
        tile_status=worker_status;
        if(!confirm_at && !strcmp(tile_status,"pending"))
            confirm_at=now_ms(CLOCK_MONOTONIC)+15000;
        else confirm_at=0;
        return;
    }
    if(fault || stopping || !CHILD) return;
    if(confirm_at) {
        if(now_ms(CLOCK_MONOTONIC)<confirm_at) return;
    } else if(strcmp(tile_status,"waiting")) return;
    __atomic_store_n(&tile_done,0,__ATOMIC_RELAXED);
    if(pthread_create(&tile_thread,NULL,tile_worker,confirm_at ? &confirm_at : NULL)) {
        tile_status="unavailable";
        confirm_at=0;
        return;
    }
    tile_running=1;
    if(!confirm_at) tile_status="installing";
}

// The worker owns AppInstUtil until joined. Never terminate its instance.
static int catalog_open(void) {
    if(tile_running) return 0;
#ifdef __APPLE__
    return 1;
#else
    return sceAppInstUtilAppExists && !sceAppInstUtilInitialize();
#endif
}
static int catalog_lookup(const char *id) {
#ifdef __APPLE__
    char path[96];
    snprintf(path,sizeof path,"catalog/%s",id);
    if(!access(path,F_OK)) return 1;
    snprintf(path,sizeof path,"missing/%s",id);
    return access(path,F_OK)?-1:0;
#else
    return tile_exists(id);
#endif
}
static void catalog_close(void) {
#ifndef __APPLE__
    sceAppInstUtilTerminate();
#endif
}
