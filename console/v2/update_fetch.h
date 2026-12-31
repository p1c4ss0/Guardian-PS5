// Dedicated worker, fixed origin, no redirects or dashboard credentials.
#include <netdb.h>
#define FEED_HOST "raw.githubusercontent.com"
#define FEED_PATH "/p1c4ss0/Guardian-PS5/main/updates/" GUARDIAN_VERSION ".bin"
static int update_send(void *ctx,const unsigned char *p,size_t n) {
    return (int)send(*(int *)ctx,p,n,0);
}
static int update_receive(void *ctx,unsigned char *p,size_t n) {
    return (int)recv(*(int *)ctx,p,n,0);
}
static int download(unsigned char *out,size_t cap) {
#ifdef __APPLE__
    if(getenv("GUARDIAN_TEST_UPDATE")) {
        int f=open("fixture.bin",O_RDONLY|O_NOFOLLOW);
        if(f<0) return -1;
        int n=(int)read(f,out,cap);
        close(f);
        return n;
    }
#endif
    struct addrinfo hints={0},*address=NULL;
    hints.ai_family=AF_INET; hints.ai_socktype=SOCK_STREAM;
    if(getaddrinfo(FEED_HOST,"443",&hints,&address) || !address) return -1;
    int fd=socket(AF_INET,SOCK_STREAM,0),result=-1;
    struct timeval tv={4,0};
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config cfg;
    mbedtls_x509_crt roots;
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&cfg);
    mbedtls_x509_crt_init(&roots);
    if(fd<0 || setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv) ||
       setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv) ||
       fcntl(fd,F_SETFL,O_NONBLOCK)<0) goto done;
    if(connect(fd,address->ai_addr,address->ai_addrlen)) {
        struct pollfd p={.fd=fd,.events=POLLOUT};
        int err; socklen_t len=sizeof err;
        if(errno!=EINPROGRESS || poll(&p,1,4000)!=1 ||
           getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&len) || err) goto done;
    }
    if(fcntl(fd,F_SETFL,0)<0 || mbedtls_x509_crt_parse(&roots,update_roots,sizeof update_roots)<0 ||
       mbedtls_ssl_config_defaults(&cfg,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)) goto done;
    mbedtls_ssl_conf_rng(&cfg,random_bytes,NULL);
    mbedtls_ssl_conf_ca_chain(&cfg,&roots,NULL);
    mbedtls_ssl_conf_authmode(&cfg,MBEDTLS_SSL_VERIFY_REQUIRED);
    if(mbedtls_ssl_setup(&ssl,&cfg)||mbedtls_ssl_set_hostname(&ssl,FEED_HOST)) goto done;
    mbedtls_ssl_set_bio(&ssl,&fd,update_send,update_receive,NULL);
    if(mbedtls_ssl_handshake(&ssl)||mbedtls_ssl_get_verify_result(&ssl)) goto done;
    const unsigned char request[]="GET " FEED_PATH " HTTP/1.1\r\nHost: " FEED_HOST "\r\nConnection: close\r\nAccept-Encoding: identity\r\n\r\n";
    if(mbedtls_ssl_write(&ssl,request,sizeof request-1)!=sizeof request-1) goto done;
    size_t n=0,offset=0,length=0;
    int64_t end=now_ms(CLOCK_MONOTONIC)+20000;
    while(n<cap-1 && now_ms(CLOCK_MONOTONIC)<end) {
        int got=mbedtls_ssl_read(&ssl,out+n,cap-n-1);
        if(got<=0) break;
        n+=got;
        if(!offset) {
            out[n]=0;
            char *head=(char *)out,*sep=strstr(head,"\r\n\r\n");
            if(!sep) { if(n>16384) break; continue; }
            if(!strncmp(head,"HTTP/1.1 404 ",13)) { result=-2; break; }
            if(strncmp(head,"HTTP/1.1 200 ",13)) break;
            *sep=0;
            char *field=strcasestr(head,"\r\nContent-Length:");
            if(!field) break;
            length=strtoul(field+17,NULL,10);
            offset=sep+4-head;
            if(!length||length>cap-offset) break;
        }
        if(n-offset==length) {
            memmove(out,out+offset,length);
            result=(int)length; break;
        }
    }
done:
    if(fd>=0) close(fd);
    freeaddrinfo(address);
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&cfg);
    mbedtls_x509_crt_free(&roots);
    return result;
}
