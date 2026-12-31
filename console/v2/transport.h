// Persistent TLS identity. The parent verifies the fingerprint on the TV.
#include <mbedtls/ssl.h>
#include <mbedtls/oid.h>
static struct in_addr dashboard_ip;
#include <mbedtls/sha256.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/constant_time.h>
#ifndef __APPLE__
extern int sceRandomGetRandomNumber(void *, size_t);
#endif
static int random_bytes(void *ctx,unsigned char *out,size_t len) {
    (void)ctx;
#ifdef __APPLE__
    arc4random_buf(out,len);
#else
    while (len) {
        size_t n=len>32 ? 32 : len;
        if (sceRandomGetRandomNumber(out,n)) return -1;
        out+=n; len-=n;
    }
#endif
    return 0;
}
static mbedtls_ssl_config config;
static mbedtls_ssl_context channel;
static char fingerprint[17];
#include "identity.h"
static mbedtls_pk_context key;
static mbedtls_x509_crt cert;
static void tls_close(void) {
    mbedtls_ssl_free(&channel);
    mbedtls_ssl_config_free(&config);
    mbedtls_x509_crt_free(&cert);
    mbedtls_pk_free(&key);
    fingerprint[0]=0;
}
static int require_existing_identity;
static int tls_load(Identity *identity) {
    static mbedtls_x509write_cert writer;
    static unsigned char der[2048];
    unsigned char serial[16], sum[32];
    mbedtls_pk_init(&key);
    mbedtls_x509_crt_init(&cert);
    mbedtls_x509write_crt_init(&writer);
    mbedtls_ssl_config_init(&config);
    mbedtls_ssl_init(&channel);
    int loaded=restore_identity(identity,&key,&cert);
    if(loaded<0 || (!loaded && require_existing_identity)) return -1;
    if(!loaded) {
    if (random_bytes(NULL,serial,sizeof serial) ||
        mbedtls_pk_setup(&key,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) ||
        mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(key),random_bytes,NULL)) return -1;
    mbedtls_x509write_crt_set_md_alg(&writer,MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&writer,&key);
    mbedtls_x509write_crt_set_issuer_key(&writer,&key);
    // Match the exact IPv4 address announced on TV. Keep a valid leaf even
    // when the network interface is still coming up during autoload.
    mbedtls_x509_san_list san={0};
    san.node.type=MBEDTLS_X509_SAN_IP_ADDRESS;
    san.node.san.unstructured_name.p=(unsigned char *)&dashboard_ip.s_addr;
    san.node.san.unstructured_name.len=sizeof dashboard_ip.s_addr;
    mbedtls_x509_san_list dns={0};
    dns.node.type=MBEDTLS_X509_SAN_DNS_NAME;
    dns.node.san.unstructured_name.p=(unsigned char *)"guardian.local";
    dns.node.san.unstructured_name.len=14;
    san.next=&dns;
    mbedtls_asn1_sequence usage={0};
    usage.buf.tag=MBEDTLS_ASN1_OID;
    usage.buf.p=(unsigned char *)MBEDTLS_OID_SERVER_AUTH;
    usage.buf.len=MBEDTLS_OID_SIZE(MBEDTLS_OID_SERVER_AUTH);
    time_t now=time(NULL),start=now-86400,end=now+365*86400;
    struct tm utc;
    char from[16],until[16];
    if (!gmtime_r(&start,&utc) || !strftime(from,sizeof from,"%Y%m%d%H%M%S",&utc) ||
        !gmtime_r(&end,&utc) || !strftime(until,sizeof until,"%Y%m%d%H%M%S",&utc)) return -1;
    if (mbedtls_x509write_crt_set_basic_constraints(&writer,0,-1) ||
        mbedtls_x509write_crt_set_key_usage(&writer,MBEDTLS_X509_KU_DIGITAL_SIGNATURE) ||
        mbedtls_x509write_crt_set_ext_key_usage(&writer,&usage) ||
        (dashboard_ip.s_addr && mbedtls_x509write_crt_set_subject_alternative_name(&writer,&san)) ||
        mbedtls_x509write_crt_set_serial_raw(&writer,serial,sizeof serial) ||
        mbedtls_x509write_crt_set_subject_name(&writer,"CN=Guardian") ||
        mbedtls_x509write_crt_set_issuer_name(&writer,"CN=Guardian") ||
        mbedtls_x509write_crt_set_validity(&writer,from,until)) return -1;
    int n=mbedtls_x509write_crt_der(&writer,der,sizeof der,random_bytes,NULL);
    mbedtls_x509write_crt_free(&writer);
    if (n<=0 ||
        mbedtls_x509_crt_parse_der(&cert,der+sizeof der-n,n) ||
        store_identity(identity,&key,der+sizeof der-n,n,end)) return -1;
    }
    if (mbedtls_sha256(cert.raw.p,cert.raw.len,sum,0) ||
        mbedtls_ssl_config_defaults(&config,MBEDTLS_SSL_IS_SERVER,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)) return -1;
    for (int i=0;i<8;i++) snprintf(fingerprint+2*i,3,"%02X",sum[i]);
    mbedtls_ssl_conf_rng(&config,random_bytes,NULL);
    static const int suites[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
    mbedtls_ssl_conf_ciphersuites(&config,suites);
    return mbedtls_ssl_conf_own_cert(&config,&cert,&key) || mbedtls_ssl_setup(&channel,&config);
}
static int tls_init(void) {
    static Identity identity;
    int result=tls_load(&identity);
    mbedtls_platform_zeroize(&identity,sizeof identity);
    return result;
}
static int64_t deadline;
static int transmit(void *fd,const unsigned char *buf,size_t n) {
    if (now_ms(CLOCK_MONOTONIC)>deadline) return -1;
    return (int)send(*(int *)fd,buf,n,0);
}
static int receive(void *fd,unsigned char *buf,size_t n) {
    if (now_ms(CLOCK_MONOTONIC)>deadline) return -1;
    return (int)recv(*(int *)fd,buf,n,0);
}
static int write_bytes(const void *data,size_t n) {
    const unsigned char *p=data;
    while (n) {
        int sent=mbedtls_ssl_write(&channel,p,n);
        if (sent<=0) return -1;
        p+=sent; n-=sent;
    }
    return 0;
}
static char cookie[160];
static void respond(int code,const char *type,const void *body,size_t n) {
    char head[768];
    int len=snprintf(head,sizeof head,"HTTP/1.1 %d %s\r\nContent-Type: %s\r\n"
        "Content-Length: %zu\r\nCache-Control: no-store\r\nX-Frame-Options: DENY\r\n"
        "Referrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\n%sConnection: close\r\n\r\n",
        code,code==200?"OK":"Error",type,n,cookie);
    if (len>0 && (size_t)len<sizeof head && !write_bytes(head,len)) write_bytes(body,n);
}
static void reply(int code,const char *body) {
    respond(code,"application/json",body,strlen(body));
}
