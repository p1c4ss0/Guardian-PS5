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
enum { PS5_GAME, PS4_GAME, HOMEBREW, MEDIA, OTHER, SHORTCUT, MISSING };
static unsigned char kind[CAP];
static int catalog_open(void);
static int catalog_lookup(const char *);
static void catalog_close(void);
static int standard_game(const char *s) {
    return (!strncmp(s,"PPSA",4)||!strncmp(s,"CUSA",4)) && strspn(s+4,"0123456789")==5;
}
// Nonstandard titles must have a user installation. App metadata alone
// can also describe services and previously removed applications.
static int installed(const char *title) {
#ifdef __APPLE__
    const char *roots[]={"apps"};
#else
    const char *roots[]={"/user/app","/mnt/ext0/user/app","/mnt/ext1/user/app"};
#endif
    for(size_t i=0;i<sizeof roots/sizeof *roots;i++) {
        char path[128]; struct stat st;
        snprintf(path,sizeof path,"%s/%s/eboot.bin",roots[i],title);
        if(!lstat(path,&st) && S_ISREG(st.st_mode) && st.st_size>0) return 1;
    }
    return 0;
}
#ifndef __APPLE__
#define APP_ROOT "/user/app"
#define META "/user/appmeta"
#define SYSTEM_META "/system_data/priv/appmeta"
#define PROFILE_CACHE "/system_data/priv/cache/profile"
extern int sceUserServiceGetRegisteredUserIdList(void *);
extern int sceUserServiceGetUserName(int,char *,size_t);
#else
#define APP_ROOT "apps"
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
static int homebrew_name(const char *name) {
    // Some community apps use game IDs. Names only affect presentation.
    const char *known[]={"BlackBox","ProsperoStore","Padrino Store","Pegasus DL+","SpeedBreaker"};
    for(size_t k=0;k<sizeof known/sizeof *known;k++)
        if(!strcasecmp(name,known[k])) return 1;
    return 0;
}
static void title_name(int i) {
    char path[128];
    kind[i]=standard_game(ids[i])?(ids[i][0]=='P'?PS5_GAME:PS4_GAME):OTHER;
    // A catalog entry without an executable cannot be treated as a game.
    if(kind[i]==OTHER && !installed(ids[i])) kind[i]=SHORTCUT;
    quote(names[i],sizeof names[i],ids[i]);
    if (!strncmp(ids[i],"CUSA",4) && !sfo_title(i,META))
        sfo_title(i,SYSTEM_META);
    snprintf(path,sizeof path,META "/%s/param.json",ids[i]);
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if(fd<0) {
        snprintf(path,sizeof path,APP_ROOT "/%s/sce_sys/param.json",ids[i]);
        fd=open(path,O_RDONLY|O_NOFOLLOW);
    }
    if (fd<0) return;
    static char data[65536];
    ssize_t n=read(fd,data,sizeof data-1);
    close(fd);
    if (n<=0) return;
    data[n]=0;
    // Categories are display hints only, never authorization inputs.
    const char *category=strstr(data,"\"applicationCategoryType\"");
    if(strcasestr(data,"\"deeplinkUri\"") || strcasestr(data,"\"hubAppUri\"")) kind[i]=SHORTCUT;
    else if(kind[i]!=SHORTCUT && category && (category=strchr(category,':')) && (strtol(category+1,NULL,10)&65536)) kind[i]=MEDIA;
    else if(kind[i]!=SHORTCUT && (strcasestr(data,"homebrew") || strcasestr(data,"playden"))) kind[i]=HOMEBREW;
    const char *s=strstr(data,"\"titleName\"");
    if (!s || !(s=strchr(s,':'))) return;
    s++; s+=strspn(s," \r\n\t");
    if (*s++!='"') return;
    size_t len=strcspn(s,"\"\\");
    if (*s && len && len<120 && s[len]=='"') {
        char title[120];
        memcpy(title,s,len); title[len]=0;
        quote(names[i],sizeof names[i],title);
        if(kind[i]!=SHORTCUT && homebrew_name(title)) kind[i]=HOMEBREW;
    }
}
static int append_title(const char *title,int registered) {
    if (!title_id(title)) return -1;
    for (int i=0;i<rules.count;i++) if (!strcmp(title,ids[i])) return i;
    if (!registered && !standard_game(title) && !installed(title)) return -1;
    if (rules.count==CAP) { full=1; return -1; }
    int i=rules.count;
    for(int j=0;j<children;j++) {
        Rules *r=&family[j];
        memcpy(r->titles[i],title,10);
        r->allow[i]='0'+default_rule(r); r->allow[i+1]=0;
        r->count++; r->revision++;
    }
    title_name(i);
    return i;
}
static int discover(const char *title) {
    int i=append_title(title,0);
    return i>=0 && kind[i]<SHORTCUT ? i : -1;
}
// Only the main thread owns the live roster, names and permissions. The
// worker looks up a copy of the shared title IDs and collects additions.
#include <pthread.h>
static struct {
    int known,count,overflow;
    char titles[CAP][10];
    signed char present[CAP];
} inventory;
static pthread_t scan_thread;
static int scan_running,scan_done;

static void prepare_inventory(void) {
    inventory.known=inventory.count=rules.count;
    inventory.overflow=0;
    memcpy(inventory.titles,ids,rules.count*sizeof *ids);
}
static void read_inventory(int automatic) {
    int catalog=catalog_open();
    for(int i=0;i<inventory.known;i++)
        inventory.present[i]=catalog?catalog_lookup(inventory.titles[i]):-1;
    if(automatic && !catalog) return;
#ifdef __APPLE__
    const char *paths[]={META,APP_ROOT};
#else
    const char *paths[]={META,APP_ROOT,"/mnt/ext0/user/app","/mnt/ext1/user/app"};
#endif
    for(size_t i=0;i<sizeof paths/sizeof *paths;i++) {
        DIR *dir=opendir(paths[i]);
        if(!dir) continue;
        struct dirent *e;
        while((e=readdir(dir))) {
            const char *id=e->d_name;
            if(!title_id(id)) continue;
            int known=0;
            for(int k=0;k<inventory.count;k++) if(!strcmp(id,inventory.titles[k])) {known=1;break;}
            if(known) continue;
            int present=catalog?catalog_lookup(id):-1;
            // A staged folder alone is not a completed installation.
            if(present==0 || (automatic && present!=1)) continue;
            if(present<0 && !standard_game(id) && !installed(id)) continue;
            if(inventory.count==CAP) { inventory.overflow=1; break; }
            int n=inventory.count++;
            memcpy(inventory.titles[n],id,10);
            inventory.present[n]=present;
        }
        closedir(dir);
    }
    if(catalog) catalog_close();
}

static void apply_inventory(int automatic) {
    int changed=0;
    for(int i=0;i<inventory.known;i++) {
        int prior=kind[i],present=inventory.present[i];
        if(present==0) {
            // Retain a valid JSON string and the saved rule at this index,
            // even when there is no cached display name after startup.
            if(!names[i][0]) quote(names[i],sizeof names[i],ids[i]);
            kind[i]=MISSING;
        } else if(present==1 && prior==MISSING) title_name(i);
        else if(!automatic && prior!=MISSING) title_name(i);
        if(prior!=kind[i]) changed=1;
    }
    if(changed) for(int j=0;j<children;j++) family[j].revision++;
    // A title may already have been discovered in play during this scan.
    // append_title de-duplicates it and applies each child's current default.
    for(int i=inventory.known;i<inventory.count;i++)
        append_title(inventory.titles[i],inventory.present[i]==1);
    if(inventory.overflow) full=1;
}
static void scan(void) {
#ifdef __APPLE__
    discover("PPSA11111");
    discover("CUSA22222");
#endif
    prepare_inventory();
    read_inventory(0);
    apply_inventory(0);
}
static void *scan_worker(void *unused) {
    (void)unused;
    read_inventory(1);
    __atomic_store_n(&scan_done,1,__ATOMIC_RELEASE);
    return NULL;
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
        if (users[i]<=0) continue;
        // A missing display name does not mean the account was deleted.
        if (sceUserServiceGetUserName(users[i],name,sizeof name) || !*name)
            snprintf(name,sizeof name,"Local profile %d",i+1);
        name[63]=0;
        out[count].id=users[i];
        quote(out[count++].name,sizeof out->name,name);
    }
#endif
    return count;
}
static int current_user(void) {
#ifdef __APPLE__
    if (!access("tv-child",F_OK)) return access("second",F_OK)?22:33;
    return 11;
#else
    int u=0;
    return sceUserServiceGetForegroundUser(&u)?0:u;
#endif
}
static int listed(const Profile *list,int total,int uid) {
    for(int i=0;i<total;i++) if(list[i].id==uid) return 1;
    return 0;
}
// Never erase a profile after one missed read. Prefer a present sibling.
static int present_slot(int preferred) {
    Profile list[16];
    int n=profiles(list);
    if(!listed(list,n,ADULT) || listed(list,n,family[preferred].child)) return preferred;
    for(int i=0;i<children;i++) if(listed(list,n,family[i].child)) return i;
    return preferred;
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
