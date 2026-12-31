// JSON strings are also used as notification titles.
static void quote(char *dst,size_t cap,const char *src) {
    size_t n=0;
    dst[n++]='"';
    while (*src && n+3<cap) {
        unsigned char c=*src++;
        if (c=='"' || c=='\\') dst[n++]='\\';
        dst[n++]=c<32?' ':c;
    }
    dst[n++]='"'; dst[n]=0;
}
static char names[CAP][256],profile_names[3][160]={"null","null","null"};
static int full;
#ifndef __APPLE__
#define META "/user/appmeta"
#define SYSTEM_META "/system_data/priv/appmeta"
#define PROFILE_CACHE "/system_data/priv/cache/profile"
extern int sceUserServiceGetRegisteredUserIdList(void *);
extern int sceUserServiceGetUserName(int,char *,size_t);
#else
#define META "appmeta"
#define SYSTEM_META "system-meta"
#define PROFILE_CACHE "profile"
#endif
// PS4 metadata uses little-endian SFO entries. Reject truncated fields.
static uint32_t read_u32(const unsigned char *data) {
    uint32_t value;
    memcpy(&value,data,sizeof value);
    return value;
}
static int sfo_title(int i,const char *root) {
    char path[128];
    snprintf(path,sizeof path,"%s/%s/param.sfo",root,ids[i]);
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if (fd<0) return 0;
    static unsigned char data[65536];
    ssize_t n=read(fd,data,sizeof data);
    close(fd);
    if (n<20 || memcmp(data,"\0PSF",4)) return 0;
    size_t keys=read_u32(data+8),values=read_u32(data+12),count=read_u32(data+16);
    if (keys>values || values>(size_t)n || keys<20 || count>(keys-20)/16) return 0;
    for (size_t j=0;j<count;j++) {
        const unsigned char *entry=data+20+j*16;
        size_t key=keys+(read_u32(entry)&65535),off=values+read_u32(entry+12),len=read_u32(entry+4);
        if (key+6>values || memcmp(data+key,"TITLE",6) || len<2 || off+len>(size_t)n) continue;
        size_t used=strnlen((const char *)data+off,len);
        if (!used || used>=len || used>120) continue;
        quote(names[i],sizeof names[i],(const char *)data+off);
        return 1;
    }
    return 0;
}
static void title_name(int i) {
    char path[128];
    quote(names[i],sizeof names[i],ids[i]);
    if (!strncmp(ids[i],"CUSA",4) && !sfo_title(i,META))
        sfo_title(i,SYSTEM_META);
    snprintf(path,sizeof path,META "/%s/param.json",ids[i]);
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if (fd<0) return;
    static char data[65536];
    ssize_t n=read(fd,data,sizeof data-1);
    close(fd);
    if (n<=0) return;
    data[n]=0;
    const char *s=strstr(data,"\"titleName\"");
    if (!s || !(s=strchr(s,':'))) return;
    s++; s+=strspn(s," \r\n\t");
    if (*s++!='"') return;
    size_t len=strcspn(s,"\"\\");
    if (*s && len && len<120 && s[len]=='"') {
        char title[120];
        memcpy(title,s,len); title[len]=0;
        quote(names[i],sizeof names[i],title);
    }
}
static int discover(const char *title) {
    if (!title_id(title)) return -1;
    for (int i=0;i<rules.count;i++) if (!strcmp(title,ids[i])) return i;
    if (rules.count==CAP) { full=1; return -1; }
    int i=rules.count;
    for(int j=0;j<children;j++) {
        Rules *r=&family[j];
        memcpy(r->titles[i],title,10);
        r->allow[i]='0'; r->allow[i+1]=0;
        r->count++; r->revision++;
    }
    title_name(i);
    return i;
}
static void scan(void) {
    for (int i=0;i<rules.count;i++) title_name(i);
#ifdef __APPLE__
    discover("PPSA11111");
    discover("CUSA22222");
#endif
    const char *paths[]={META,"/user/app","/mnt/ext0/user/app","/mnt/ext1/user/app"};
    for (size_t i=0;i<sizeof paths/sizeof *paths;i++) {
        DIR *dir=opendir(paths[i]);
        if (!dir) continue;
        struct dirent *e;
        while ((e=readdir(dir))) discover(e->d_name);
        closedir(dir);
    }
}
typedef struct { int id; char name[160]; } Profile;
static int profiles(Profile *out) {
    int count=0;
#ifdef __APPLE__
    out[0]=(Profile){11,"\"Sky\""}; out[1]=(Profile){22,"\"River\""};
    count=2;
    if(!access("third",F_OK)) { out[2]=(Profile){33,"\"Lake\""}; count++; }
#else
    int users[64]={0};
    if (sceUserServiceGetRegisteredUserIdList(users)) return 0;
    for (int i=0;i<16;i++) {
        char name[64]={0};
        if (users[i]<=0 || sceUserServiceGetUserName(users[i],name,sizeof name) || !*name) continue;
        name[63]=0;
        out[count].id=users[i];
        quote(out[count++].name,sizeof out->name,name);
    }
#endif
    return count;
}
static int current_user(void) {
#ifdef __APPLE__
    return 11;
#else
    int u=0;
    return sceUserServiceGetForegroundUser(&u)?0:u;
#endif
}
static int mapped(void) {
    Profile list[16];
    int count=profiles(list),found=0;
    strcpy(profile_names[1],"null"); strcpy(profile_names[2],"null");
    for (int i=0;i<count;i++) {
        int r=list[i].id==CHILD?1:list[i].id==ADULT?2:0;
        if (r) { strcpy(profile_names[r],list[i].name); found|=r; }
    }
    return found==3;
}
