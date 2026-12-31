// The HTTP loop serializes session mutations. Only the browser gets a bearer
// token. A PIN change invalidates saved digests even across a restart.
#define TRUST_FILE FILEPATH ".trusted"
enum { SHORT_SLOTS=8, SESSION_COUNT=16, TRUST_SECONDS=30*86400 };
typedef struct { unsigned char digest[32]; int64_t until; } Session;
static Session sessions[SESSION_COUNT];
static int viewer=-1;
static int save_trust(void) {
    const char *tmp=TRUST_FILE ".tmp";
    if(unlink(tmp) && errno!=ENOENT) return -1;
    int fd=open(tmp,O_CREAT|O_EXCL|O_NOFOLLOW|O_WRONLY,0600);
    if(fd<0) return -1;
    size_t n=sizeof sessions[0]*(SESSION_COUNT-SHORT_SLOTS);
    int ok=write(fd,sessions+SHORT_SLOTS,n)==(ssize_t)n && !fsync(fd);
    if(close(fd)||!ok||rename(tmp,TRUST_FILE)) { unlink(tmp); return -1; }
    return 0;
}
static void load_trust(void) {
    int fd=open(TRUST_FILE,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return;
    struct stat st;
    Session saved[SESSION_COUNT-SHORT_SLOTS];
    if(!fstat(fd,&st) && S_ISREG(st.st_mode) && !(st.st_mode&077) &&
       st.st_size==sizeof saved && read(fd,saved,sizeof saved)==sizeof saved)
        memcpy(sessions+SHORT_SLOTS,saved,sizeof saved);
    close(fd);
}
static int active_session(int i) {
    int64_t now=now_ms(i<SHORT_SLOTS?CLOCK_MONOTONIC:CLOCK_REALTIME);
    return now>=0 && sessions[i].until>now &&
        (i<SHORT_SLOTS || sessions[i].until<=now+1000LL*TRUST_SECONDS);
}
static int session_digest(const char *text,unsigned char *out) {
    unsigned char input[96];
    memcpy(input,rules.hash,32);
    memcpy(input+32,text,64);
    int err=mbedtls_sha256(input,sizeof input,out,0);
    mbedtls_platform_zeroize(input,sizeof input);
    return err;
}
static int issue(int seconds) {
    int trusted=seconds==TRUST_SECONDS;
    int i=trusted?SHORT_SLOTS:0,end=trusted?SESSION_COUNT:SHORT_SLOTS;
    while(i<end && active_session(i)) i++;
    if(i==end) {
        // Retire the oldest session of the same class.
        i=trusted?SHORT_SLOTS:0;
        for(int j=i+1;j<end;j++) if(sessions[j].until<sessions[i].until) i=j;
    }
    unsigned char data[32];
    char token[65];
    if(random_bytes(NULL,data,sizeof data)) return -1;
    for(int j=0;j<32;j++) snprintf(token+2*j,3,"%02x",data[j]);
    Session old=sessions[i],next={0};
    if(session_digest(token,next.digest)) return -1;
    next.until=now_ms(trusted?CLOCK_REALTIME:CLOCK_MONOTONIC)+1000LL*seconds;
    sessions[i]=next;
    if(trusted && save_trust()) { sessions[i]=old; return -1; }
    snprintf(cookie,sizeof cookie,"Set-Cookie: __Host-guardian=%s; Path=/; HttpOnly; Secure; SameSite=Strict; Max-Age=%d\r\n",token,seconds);
    return 0;
}
static int authorized(char *buf) {
    viewer=-1;
    const char *p=strcasestr(buf,"\r\nCookie: ");
    if(!p) return 0;
    const char *end=strstr(p+2,"\r\n");
    if(!end) return 0;
    for(p+=10;p<end;) {
        if(end-p>=80 && !strncmp(p,"__Host-guardian=",16) && (p+80==end||p[80]==';')) {
            unsigned char digest[32];
            if(session_digest(p+16,digest)) return 0;
            for(int i=0;i<SESSION_COUNT;i++)
                if(active_session(i) && !mbedtls_ct_memcmp(digest,sessions[i].digest,32)) {
                    viewer=i; return 1;
                }
        }
        p+=strcspn(p,";\r");
        if(p<end) { p++; p+=strspn(p," "); }
    }
    return 0;
}
static int lock_session(void) {
    if(viewer>=0) {
        Session old=sessions[viewer];
        memset(&sessions[viewer],0,sizeof old);
        if(viewer>=SHORT_SLOTS && save_trust()) {sessions[viewer]=old; return -1;}
    }
    viewer=-1;
    strcpy(cookie,"Set-Cookie: __Host-guardian=; Path=/; Secure; HttpOnly; SameSite=Strict; Max-Age=0\r\n");
    return 0;
}
static int revoke_others(void) {
    Session old[SESSION_COUNT];
    memcpy(old,sessions,sizeof old);
    memset(sessions,0,sizeof sessions);
    if(viewer>=0) sessions[viewer]=old[viewer];
    if(!save_trust()) return 0;
    memcpy(sessions,old,sizeof old);
    return -1;
}
