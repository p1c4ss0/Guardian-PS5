#include <pthread.h>
#include "update_fetch.h"
#ifdef __APPLE__
#define UPDATE_DIR "payloads"
#else
#define UPDATE_DIR "/data/pldmgr/payloads"
#endif
#define AUTO_FILE FILEPATH ".auto"
#define ELF_CAP (4*1024*1024)
static unsigned char *bundle;
static size_t bundle_size;
static unsigned update_version;
static int update_busy,update_done,update_auto;
static int64_t update_next;
static pthread_t update_thread;
static const char *update_status="idle",*worker_result;
static int verify_bundle(void) {
    // Signed little endian header, approved source digest, ELF, DER signature.
    if(!bundle||bundle_size<128||memcmp(bundle,"GUARD01",8)) return 0;
    unsigned version=read_u32(bundle+8),size=read_u32(bundle+12);
    if(version<=GUARDIAN_BUILD || version>99999999 || size<64 || size>ELF_CAP ||
       bundle_size<=48+size || bundle_size>48+size+80 ||
       memcmp(bundle+48,"\x7f""ELF\2\1",6)) return 0;
    unsigned char hash[32];
    mbedtls_pk_context pub;
    mbedtls_pk_init(&pub);
    int ok=!mbedtls_pk_parse_public_key(&pub,update_key,sizeof update_key) &&
        !mbedtls_sha256(bundle,48+size,hash,0) &&
        !mbedtls_pk_verify(&pub,MBEDTLS_MD_SHA256,hash,32,bundle+48+size,bundle_size-48-size);
    mbedtls_pk_free(&pub);
    return ok;
}
static int write_new(const char *path,const unsigned char *bytes,size_t n,int mode) {
    int fd=open(path,O_CREAT|O_EXCL|O_NOFOLLOW|O_WRONLY,mode);
    if(fd<0) return -1;
    int ok=write(fd,bytes,n)==(ssize_t)n && !fsync(fd);
    if(close(fd)||!ok) {unlink(path);return -1;}
    return 0;
}
// Support both <entry>/Guardian.elf and <source>/<entry>/Guardian.elf.
// Refuse partial inventories, links and ambiguous copies at either depth.
static int find_copy(const char *base,int depth,char path[512]) {
    DIR *dir=opendir(base);
    if(!dir) return -1;
    int result=-1;
    for(;;) {
        errno=0;
        struct dirent *e=readdir(dir);
        if(!e) { if(!errno) result=0; break; }
        if(!strcmp(e->d_name,".") || !strcmp(e->d_name,"..")) continue;
        char entry[512];
        int n=snprintf(entry,sizeof entry,"%s/%s",base,e->d_name);
        struct stat st;
        if(n<0 || (size_t)n>=sizeof entry || lstat(entry,&st) || S_ISLNK(st.st_mode)) break;
        if(!strcmp(e->d_name,"Guardian.elf")) {
            if(!depth || path[0] || !S_ISREG(st.st_mode)) break;
            strcpy(path,entry);
        } else if(depth<2 && S_ISDIR(st.st_mode) && find_copy(entry,depth+1,path)) break;
    }
    return closedir(dir) ? -1 : result;
}
// Set by the worker, read only after join. Keep both validated digests
// so recovery never overwrites a copy changed independently by the parent.
static char installed_path[512],previous_path[544];
static unsigned char prior_digest[32],next_digest[32];
static int install_bundle(void) {
    if(!verify_bundle()) return -1;
    struct stat st,after;
    char path[512]={0},tmp[544],backup[544];
    if(lstat(UPDATE_DIR,&st)||!S_ISDIR(st.st_mode)||
       find_copy(UPDATE_DIR,0,path)||!path[0]) return -1;
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return -1;
    unsigned char hash[32],*old=NULL;
    if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_nlink==1&&st.st_size>0&&st.st_size<=ELF_CAP)
        old=malloc(st.st_size);
    int ok=old && read(fd,old,st.st_size)==st.st_size &&
        !mbedtls_sha256(old,st.st_size,hash,0)&&!memcmp(hash,bundle+16,32);
    close(fd);
    snprintf(backup,sizeof backup,"%s." GUARDIAN_VERSION ".previous",path);
    snprintf(tmp,sizeof tmp,"%s.next",path);
    if(!ok || mbedtls_sha256(bundle+48,read_u32(bundle+12),next_digest,0) || write_new(tmp,bundle+48,read_u32(bundle+12),st.st_mode&0777)) {free(old);return -1;}
    ok=!write_new(backup,old,st.st_size,st.st_mode&0777);
    free(old);
    if(!ok || lstat(path,&after)||after.st_ino!=st.st_ino||after.st_size!=st.st_size||
       after.st_mtime!=st.st_mtime || rename(tmp,path)) {
        unlink(tmp); if(ok) unlink(backup); return -1;
    }
    strcpy(installed_path,path);
    strcpy(previous_path,backup);
    memcpy(prior_digest,hash,32);
    return 0;
}
static int auto_setting(int enable) {
    if(enable==update_auto) return 0;
    if(enable) {
        if(write_new(AUTO_FILE,rules.salt,16,0600)) return -1;
    } else if(unlink(AUTO_FILE)&&errno!=ENOENT) return -1;
    update_auto=enable;
    return 0;
}
static void update_init(void) {
    if(!update_key[0]) {update_status="disabled";return;}
    unsigned char hash[32];
    int f=open(AUTO_FILE,O_RDONLY|O_NOFOLLOW);
    if(f>=0) {
        update_auto=read(f,hash,32)==16 && !memcmp(hash,rules.salt,16);
        close(f);
    }
    update_next=now_ms(CLOCK_MONOTONIC)+60000;
}
static void *update_worker(void *apply) {
    if(apply) worker_result=install_bundle()?"manual":"staged";
    else {
        free(bundle);
        bundle=malloc(ELF_CAP+32768);
        int n=bundle?download(bundle,ELF_CAP+32768):-1;
        bundle_size=n>0?(size_t)n:0;
        worker_result=n==-2?"none":n<0?"offline":verify_bundle()?"ready":"invalid";
    }
    if(strcmp(worker_result,"ready")) {free(bundle);bundle=NULL;}
    __atomic_store_n(&update_done,1,__ATOMIC_RELEASE);
    return NULL;
}
static int update_start(int apply) {
    if(!strcmp(update_status,"recovery")||!update_key[0]||update_busy||!CHILD||fault||!strcmp(update_status,"staged")||
       (apply && strcmp(update_status,"ready"))) return -1;
    __atomic_store_n(&update_done,0,__ATOMIC_RELAXED);
    if(pthread_create(&update_thread,NULL,update_worker,apply?&update_busy:NULL)) return -1;
    update_busy=1;
    update_status=apply?"saving":"checking";
    update_next=now_ms(CLOCK_MONOTONIC)+86400000;
    return 0;
}
static void update_poll(void) {
    if(update_busy) {
        if(!__atomic_load_n(&update_done,__ATOMIC_ACQUIRE)||pthread_join(update_thread,NULL)) return;
        update_busy=0;
        update_status=worker_result;
        if(bundle) {
            update_version=read_u32(bundle+8);
            if(update_auto) update_start(1);
        }
    } else if(update_auto && strcmp(update_status,"staged") && strcmp(update_status,"recovery") && now_ms(CLOCK_MONOTONIC)>=update_next && !tile_running)
        update_start(0);
}
