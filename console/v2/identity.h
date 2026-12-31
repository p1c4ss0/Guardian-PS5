// One private identity per console. Never serve this file via the dashboard.
#include <mbedtls/platform_util.h>
#define IDENTITY FILEPATH ".tls"
typedef struct {
    uint32_t tag,ip;
    int64_t renew;
    int key_len,cert_len;
    unsigned char key[512],cert[2048],digest[32];
} Identity;
static int restore_identity(Identity *id,mbedtls_pk_context *key,mbedtls_x509_crt *cert) {
    int fd=open(IDENTITY,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return errno==ENOENT?0:-1;
    struct stat st;
    unsigned char sum[32];
    int ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && !(st.st_mode&077) &&
        st.st_size==sizeof *id && read(fd,id,sizeof *id)==sizeof *id;
    close(fd);
    if(!ok || id->tag!=0x47544901 || id->key_len<=0 || id->cert_len<=0 ||
       (size_t)id->key_len>sizeof id->key || (size_t)id->cert_len>sizeof id->cert ||
       mbedtls_sha256((unsigned char *)id,offsetof(Identity,digest),sum,0) ||
       memcmp(id->digest,sum,32)) return -1;
    if(id->ip!=dashboard_ip.s_addr || time(NULL)>=id->renew) return 0;
    if(mbedtls_pk_parse_key(key,id->key+sizeof id->key-id->key_len,id->key_len,NULL,0,random_bytes,NULL) ||
       mbedtls_x509_crt_parse_der(cert,id->cert,id->cert_len) ||
       mbedtls_pk_check_pair(&cert->pk,key,random_bytes,NULL)) return -1;
    return 1;
}
static int store_identity(Identity *id,mbedtls_pk_context *key,const unsigned char *der,int n,time_t end) {
    memset(id,0,sizeof *id);
    id->tag=0x47544901; id->ip=dashboard_ip.s_addr; id->renew=end-7*86400;
    id->key_len=mbedtls_pk_write_key_der(key,id->key,sizeof id->key);
    id->cert_len=n;
    memcpy(id->cert,der,n);
    if(id->key_len<=0 || mbedtls_sha256((unsigned char *)id,offsetof(Identity,digest),id->digest,0)) return -1;
    const char *tmp=IDENTITY ".tmp";
    if(unlink(tmp) && errno!=ENOENT) return -1;
    int fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
    if(fd<0) return -1;
    int ok=write(fd,id,sizeof *id)==sizeof *id && !fsync(fd);
    if(close(fd)||!ok||rename(tmp,IDENTITY)) { unlink(tmp); return -1; }
    return 0;
}
