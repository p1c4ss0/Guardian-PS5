// A single-use, loopback-only rendezvous. The old process keeps the
// dashboard until the successor checks its settings, identity and services.
// No user data, executable path or credentials travel over this socket.
#define TICKET FILEPATH ".handoff"
typedef struct {
    int64_t until;
    unsigned build;
    uint16_t port;
    unsigned char nonce[24];
} Ticket;

static int timed_socket(int fd) {
    struct timeval tv={3,0};
    return setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv) ||
           setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
}
static int local_connect(uint16_t port) {
    int fd=socket(AF_INET,SOCK_STREAM,0);
    if(fd<0) return -1;
    struct sockaddr_in a={.sin_len=sizeof a,.sin_family=AF_INET,.sin_port=port};
    a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(timed_socket(fd)||connect(fd,(struct sockaddr *)&a,sizeof a)) {
        close(fd); return -1;
    }
    return fd;
}
static int receive_byte(int fd,char expected) {
    char c;
    return recv(fd,&c,1,0)==1 && c==expected;
}
static int candidate_ticket(Ticket *ticket) {
    int fd=open(TICKET,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return errno==ENOENT?0:-1;
    struct stat st;
    int ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && !(st.st_mode&077) &&
           st.st_size==sizeof *ticket && read(fd,ticket,sizeof *ticket)==sizeof *ticket;
    close(fd);
    if(!ok) return 0;
    int64_t now=now_ms(CLOCK_MONOTONIC);
    if(now<0) return -1;
    if(ticket->until<=now || ticket->until>now+15000) {
        unlink(TICKET);
        return 0;
    }
    return ticket->build==GUARDIAN_BUILD && ntohs(ticket->port)>1023?1:-1;
}

static int dashboard_listener(void) {
    int fd=socket(AF_INET,SOCK_STREAM,0);
    if(fd<0) return -1;
    int yes=1;
    struct sockaddr_in a={.sin_len=sizeof a,.sin_family=AF_INET,.sin_port=htons(8765)};
#ifdef __APPLE__
    a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
#endif
    if(setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes) ||
       bind(fd,(struct sockaddr *)&a,sizeof a) || listen(fd,5)) {
        close(fd); return -1;
    }
    return fd;
}

// A duplicate ordinary launch cannot take ownership. No scan, roster write,
// notification, mDNS announcement or enforcement before the commit byte.
static int accept_transfer(const Ticket *ticket) {
    int peer=local_connect(ticket->port);
    if(peer<0) return -1;
    int server=-1;
    if(send(peer,ticket->nonce,sizeof ticket->nonce,0)==sizeof ticket->nonce &&
       receive_byte(peer,'G')) {
        server=dashboard_listener();
        if(server>=0 && (send(peer,"R",1,0)!=1 || !receive_byte(peer,'C'))) {
            close(server);
            server=-1;
        }
    }
    close(peer);
    return server;
}

static int file_matches(const char *path,const unsigned char digest[32]) {
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return 0;
    struct stat st;
    unsigned char block[4096],sum[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    int ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_nlink==1 &&
           st.st_size>0 && st.st_size<=ELF_CAP && !mbedtls_sha256_starts(&ctx,0);
    for(off_t left=ok?st.st_size:0;left>0;) {
        ssize_t n=read(fd,block,sizeof block);
        if(n<=0 || n>left || mbedtls_sha256_update(&ctx,block,n)) {ok=0;break;}
        left-=n;
    }
    ok=ok && read(fd,block,1)==0 && !mbedtls_sha256_finish(&ctx,sum) && !memcmp(sum,digest,32);
    mbedtls_sha256_free(&ctx);
    close(fd);
    return ok;
}
static int pair_matches(void) {
    char path[512]={0};
    return !find_copy(UPDATE_DIR,0,path) && !strcmp(path,installed_path) &&
           file_matches(previous_path,prior_digest) && file_matches(path,next_digest);
}
// PLDMGR API level 1. Only the unique, verified Guardian slot is eligible.
static int request_guardian(void) {
    const char *slot=installed_path+sizeof UPDATE_DIR;
    size_t n=strlen(slot);
    if(n<=13 || n>160 || strcmp(slot+n-13,"/Guardian.elf")) return -1;
    n-=13;
    if((strncmp(slot,"local/",6) && strncmp(slot,"repo/",5)) ||
       strspn(slot,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789@_./-")!=strlen(slot) ||
       strstr(slot,"..") || strchr(strchr(slot,'/')+1,'/')!=slot+n) return -1;
    char req[400];
    int length=snprintf(req,sizeof req,"POST /api/v1/launch?slot=%.*s HTTP/1.1\r\n"
        "Host: 127.0.0.1:8084\r\nX-PLDMGR-Request: 1\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",(int)n,slot);
    if(length<0 || (size_t)length>=sizeof req) return -1;
#ifdef __APPLE__
    // Host fixtures must never contact a real payload manager.
    const char *port=getenv("GUARDIAN_TEST_MANAGER");
    if(!port) return -1;
    int fd=local_connect(htons(atoi(port)));
#else
    int fd=local_connect(htons(8084));
#endif
    if(fd<0) return -1;
    char line[13];
    int ok=send(fd,req,length,0)==length && recv(fd,line,sizeof line,MSG_WAITALL)==sizeof line &&
           !memcmp(line,"HTTP/1.1 200 ",sizeof line);
    close(fd);
    return ok?0:-1;
}
static int can_transfer(void) {
    return !fault && CHILD && !tile_running && !scan_running && !update_busy && mapped();
}
static int transfer(int *server) {
    Ticket ticket={.until=now_ms(CLOCK_MONOTONIC)+15000,.build=update_version};
    int listen_fd=socket(AF_INET,SOCK_STREAM,0);
    if(listen_fd<0) return 0;
    int peer=-1,success=0;
    struct sockaddr_in a={.sin_len=sizeof a,.sin_family=AF_INET};
    socklen_t len=sizeof a;
    a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(random_bytes(NULL,ticket.nonce,sizeof ticket.nonce) ||
       bind(listen_fd,(struct sockaddr *)&a,sizeof a) || listen(listen_fd,1) ||
       getsockname(listen_fd,(struct sockaddr *)&a,&len)) goto done;
    ticket.port=a.sin_port;
    if(write_new(TICKET,(unsigned char *)&ticket,sizeof ticket,0600)) goto done;
    struct pollfd p={.fd=listen_fd,.events=POLLIN};
    if(request_guardian() || poll(&p,1,9000)!=1 || !(p.revents&POLLIN) ||
       fcntl(listen_fd,F_SETFL,O_NONBLOCK)<0) goto cleanup;
    peer=accept(listen_fd,NULL,NULL);
    unsigned char nonce[sizeof ticket.nonce];
    if(peer<0 || fcntl(peer,F_SETFL,0)<0 || timed_socket(peer) || recv(peer,nonce,sizeof nonce,MSG_WAITALL)!=sizeof nonce ||
       memcmp(nonce,ticket.nonce,sizeof nonce)) goto cleanup;
    if(!can_transfer() || now_ms(CLOCK_MONOTONIC)>=ticket.until) goto cleanup;
    close(*server); *server=-1;
    success=send(peer,"G",1,0)==1 && receive_byte(peer,'R') && send(peer,"C",1,0)==1;
cleanup:
    unlink(TICKET);
done:
    if(peer>=0) close(peer);
    close(listen_fd);
    return success;
}
static int relaunch_staged(int *server) {
    // No focus or profile-role gate. tick() just sampled the foreground.
    if(!update_auto || strcmp(update_status,"staged") || !can_transfer()) return 0;
    // Legacy flat files have no PLDMGR slot. Keep the manual next-launch flow.
    if(!strchr(installed_path+sizeof UPDATE_DIR,'/') ||
       strchr(installed_path+sizeof UPDATE_DIR,'/')==strrchr(installed_path,'/')) return 0;
    if(pair_matches() && !persist(rules)) {
        if(transfer(server)) return 1;
    }
    int restored=pair_matches() && !rename(previous_path,installed_path);
    update_status=restored?"rollback":"recovery";
    update_next=INT64_MAX;
    if(*server<0) *server=dashboard_listener();
    stage("ready",0);
    notify(restored?"Update failed. Previous Guardian restored.":"Update stopped. Check the installed Guardian copy.",-1,0);
    return 0;
}
