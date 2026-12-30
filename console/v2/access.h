static char pairing[7],token[65];
static int64_t pair_end,session_end,blocked;
static int failures;
static Profile choices[16];
static int nchoices,parent_id;
static int pin_hash(const char *pin,Rules *r,unsigned char *hash) {
    return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,(const unsigned char *)pin,6,
        r->salt,sizeof r->salt,600000,32,hash);
}
static int issue(int seconds) {
    unsigned char data[32];
    if (random_bytes(NULL,data,sizeof data)) return -1;
    for (int i=0;i<32;i++) snprintf(token+2*i,3,"%02x",data[i]);
    session_end=now_ms(CLOCK_MONOTONIC)+1000LL*seconds;
    snprintf(cookie,sizeof cookie,"Set-Cookie: __Host-guardian=%s; Path=/; HttpOnly; Secure; SameSite=Strict; Max-Age=%d\r\n",token,seconds);
    return 0;
}
static int authorized(char *buf) {
    const char *p=strcasestr(buf,"\r\nCookie: ");
    if (!p || !token[0] || session_end<=now_ms(CLOCK_MONOTONIC)) return 0;
    const char *end=strstr(p+2,"\r\n");
    p+=10;
    while (p<end) {
        if (end-p>=80 && !strncmp(p,"__Host-guardian=",16) &&
            !mbedtls_ct_memcmp(p+16,token,64) && (p+80==end || p[80]==';')) return 1;
        p+=strcspn(p,";\r");
        if (p<end) { p++; p+=strspn(p," "); }
    }
    return 0;
}
static void denied(void) {
    if (++failures>=5) { failures=0; blocked=now_ms(CLOCK_MONOTONIC)+300000; }
    reply(403,"Denied");
}
static int route(const char *buf,const char *path) {
    return !strncmp(buf,path,strlen(path)) && !strncmp(buf+strlen(path)," HTTP/1.1\r\n",11);
}
static void lock_session(void) {
    token[0]=0;
    session_end=0;
    strcpy(cookie,"Set-Cookie: __Host-guardian=; Path=/; Secure; HttpOnly; SameSite=Strict; Max-Age=0\r\n");
}
static const char *request_pin(const char *buf) {
    const char *p=strcasestr(buf,"\r\nX-Pin: ");
    if (!p || strspn(p+9,"0123456789")!=6 || strncmp(p+15,"\r\n",2)) return NULL;
    return p+9;
}
static int correct_pin(const char *pin) {
    unsigned char hash[32];
    return !pin_hash(pin,&rules,hash) && !mbedtls_ct_memcmp(hash,rules.hash,32);
}
static void access_request(char *buf) {
    int64_t now=now_ms(CLOCK_MONOTONIC);
    if (route(buf,"POST /lock")) {
        if (authorized(buf)) lock_session();
        return reply(200,"{}");
    }
    if (now<blocked) return reply(429,"Wait");
    if (!CHILD && route(buf,"POST /pair")) {
        if (pair_end>now+240000) return reply(429,"Wait");
        unsigned value;
        parent_id=current_user();
        if (parent_id<=0 || random_bytes(NULL,(unsigned char *)&value,sizeof value)) return reply(503,"No active user");
        snprintf(pairing,sizeof pairing,"%06u",value%1000000);
        pair_end=now+300000;
        token[0]=0;
#ifdef __APPLE__
        puts(pairing); fflush(stdout);
#else
        char notice[80];
        snprintf(notice,sizeof notice,"Parent setup code %s (5 minutes)",pairing);
        if (debug_notice(notice)) { pair_end=0; return reply(503,"No display"); }
#endif
        return reply(200,"{}");
    }
    const char *p=request_pin(buf);
    if (!p) return denied();
    if (!CHILD && route(buf,"POST /profiles")) {
        if (pair_end<=now || mbedtls_ct_memcmp(p,pairing,6) || parent_id!=current_user()) return denied();
        nchoices=profiles(choices);
        if (nchoices<2) return reply(409,"Profiles missing");
        char result[4096]="[[";
        int parent=-1;
        for (int i=0;i<nchoices;i++) {
            if (choices[i].id==parent_id) parent=i;
            if (i) strcat(result,",");
            strcat(result,choices[i].name);
        }
        if (parent<0 || issue(300)) return reply(503,"Setup unavailable");
        pair_end=0;
        snprintf(result+strlen(result),64,"],%d]",parent);
        return reply(200,result);
    }
    Rules next=rules;
    int remember=!!strcasestr(buf,"\r\nX-Remember: 1\r\n");
    if (!CHILD) {
        int a,c,z,end=0;
        if (!authorized(buf) || sscanf(buf,"POST /setup/%2d/%2d/%4d HTTP/1.1%n",&a,&c,&z,&end)!=3 ||
            !end || strncmp(buf+end,"\r\n",2) || a<0 || c<0 || a>=nchoices || c>=nchoices || a==c ||
            choices[a].id!=parent_id || parent_id!=current_user()) return reply(409,"Check profiles");
        next.child=choices[c].id; next.adult=parent_id; next.zone=z;
        if (random_bytes(NULL,next.salt,sizeof next.salt) || pin_hash(p,&next,next.hash) || !valid(&next))
            return reply(503,"Setup failed");
        if (current_user()!=parent_id || persist(next)) return reply(503,"Save failed");
        tick();
    } else {
        if (!route(buf,"POST /login") || !correct_pin(p)) return denied();
    }
    failures=0;
    if (issue(remember?43200:900)) return reply(503,"Session unavailable");
    reply(200,"{}");
}
