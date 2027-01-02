// Keep the exact single-record v2.0 layout until a second child is enrolled.
// Multi-record files bind the whole roster to a digest and a distinct tag,
// so truncation to a single record cannot silently discard siblings.
#define MULTI_TAG 0x47553210u
static struct { Rules rows[MAX_CHILDREN]; unsigned char trailer[32]; } snapshot;
static int consistent(const Rules *r,int index) {
    const Rules *first=snapshot.rows;
    if(!valid(r) || r->connect>CONNECT_NOTIFY || r->adult!=first->adult ||
       r->zone!=first->zone || r->connect!=first->connect || r->count!=first->count ||
       memcmp(r->titles,first->titles,sizeof r->titles) ||
       memcmp(r->salt,first->salt,sizeof r->salt) || memcmp(r->hash,first->hash,sizeof r->hash)) return 0;
    for(int j=0;j<index;j++) if(r->child==first[j].child) return 0;
    return 1;
}
static int save_roster(Rules next,int omit) {
    unsigned char *bytes=(unsigned char *)&snapshot;
    int count=children-(omit>=0);
    // A sibling can move into a slot cached by another browser tab.
    unsigned newest=0;
    if(omit>=0) for(int i=0;i<children;i++)
        if(family[i].revision>newest) newest=family[i].revision;
    size_t length=count*sizeof(Rules);
    for(int i=0;i<count;i++) {
        int source=i+(omit>=0 && i>=omit);
        Rules *r=&snapshot.rows[i];
        *r=source==slot?next:family[source];
        if(omit>=0) r->revision=newest+1;
        if(r->connect!=next.connect) { r->connect=next.connect; r->revision++; }
        // Commit the family clock and all siblings' day labels in the same
        // rename. Never clear a child's playtime or grants on a zone edit.
        if(r->zone!=next.zone) {
            r->zone=next.zone; r->day=next.day; r->revision++;
        }
        memcpy(r->connect_mark,"GQ",2); r->connect_mark[2]='R'+default_rule(r);
        if(!consistent(r,i) || mbedtls_sha256((unsigned char *)r,offsetof(Rules,checksum),r->checksum,0)) return -1;
    }
    if(count>1) {
        snapshot.rows[0].tag=MULTI_TAG;
        if(mbedtls_sha256(bytes,length,bytes+length,0)) return -1;
        length+=32;
    }
    const char *tmp=FILEPATH ".tmp";
    int fd=open(tmp,O_CREAT|O_WRONLY|O_TRUNC|O_NOFOLLOW,0600);
    if(fd<0) return -1;
    int ok=write(fd,bytes,length)==(ssize_t)length && fsync(fd)==0;
    if(close(fd)||!ok||rename(tmp,FILEPATH)) return -1;
    snapshot.rows[0].tag=TAG;
    memcpy(family,snapshot.rows,count*sizeof(Rules));
    children=count;
    return 0;
}
static int persist(Rules next) { return save_roster(next,-1); }
static int load(void) {
    int fd=open(FILEPATH,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return errno==ENOENT?0:-1;
    unsigned char *bytes=(unsigned char *)&snapshot,sum[32],extra;
    ssize_t size=read(fd,bytes,sizeof snapshot);
    int ok=size>0 && read(fd,&extra,1)==0;
    close(fd);
    if(!ok) return -1;
    if(size!=sizeof(Rules)) {
        if(size<(ssize_t)(2*sizeof(Rules)+32) || (size-32)%sizeof(Rules) ||
           snapshot.rows[0].tag!=MULTI_TAG || mbedtls_sha256(bytes,size-32,sum,0) ||
           memcmp(sum,bytes+size-32,32)) return -1;
        snapshot.rows[0].tag=TAG;
    }
    int count=size/sizeof(Rules);
    for(int i=0;i<count;i++) {
        Rules *r=&snapshot.rows[i];
        if(mbedtls_sha256((unsigned char *)r,offsetof(Rules,checksum),sum,0) ||
           memcmp(sum,r->checksum,32)) return -1;
        if(memcmp(r->connect_mark,"GQ",2) || r->connect_mark[2]<'R' || r->connect_mark[2]>'T') {
            r->connect=CONNECT_SETUP;
            memcpy(r->connect_mark,"GQR",3);
        }
        if(!consistent(r,i)) return -1;
    }
    children=count;
    memcpy(family,snapshot.rows,count*sizeof(Rules));
    return 0;
}
