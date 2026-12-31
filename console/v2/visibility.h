// Only touch the selected profile's icon rows. Keep restoration ownership
// outside Sony's schema. Both files commit under SQLite's rollback journal.
#include <sqlite3.h>
#ifdef __APPLE__
#define ICON_DB "app.db"
#else
#define ICON_DB "/system_data/priv/mms/app.db"
#endif
#define ICON_LOG FILEPATH ".visibility"
static int icon_child;
static unsigned icon_revision;
static int64_t icon_until;
static char icon_flags[CAP+1];

// Read actual flags, including apps hidden before Guardian was installed.
// Never create or recover the console database during dashboard polling.
static const char *icon_state(void) {
    int64_t now=now_ms(CLOCK_MONOTONIC);
    if(icon_child==CHILD && icon_revision==rules.revision && now<icon_until) return icon_flags;
    icon_child=CHILD; icon_revision=rules.revision; icon_until=now+12000;
    memset(icon_flags,'-',rules.count);
    icon_flags[rules.count]=0;
    sqlite3 *db=NULL;
    sqlite3_stmt *st=NULL;
    char sql[384];
    snprintf(sql,sizeof sql,"SELECT c.titleId,c.visible FROM tbl_iconinfo_%010d c "
        "JOIN tbl_iconinfo_%010d a ON a.titleId=c.titleId WHERE c.visible IN (0,1)",CHILD,ADULT);
    if(CHILD>0 && CHILD!=ADULT && sqlite3_open_v2(ICON_DB,&db,
        SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL)==SQLITE_OK &&
        sqlite3_exec(db,"PRAGMA trusted_schema=OFF",NULL,NULL,NULL)==SQLITE_OK &&
        sqlite3_prepare_v2(db,sql,-1,&st,NULL)==SQLITE_OK) {
        int rc;
        while((rc=sqlite3_step(st))==SQLITE_ROW) {
            const char *id=(const char *)sqlite3_column_text(st,0);
            if(id) for(int i=0;i<rules.count;i++)
                if(!strcmp(ids[i],id)) icon_flags[i]=sqlite3_column_int(st,1)?'0':'1';
        }
        if(rc!=SQLITE_DONE) memset(icon_flags,'-',rules.count);
    }
    sqlite3_finalize(st);
    sqlite3_close(db);
    return icon_flags;
}

static int icon_exec(sqlite3 *db,const char *sql) {
    return sqlite3_exec(db,sql,NULL,NULL,NULL)==SQLITE_OK;
}
static int icon_value(sqlite3 *db,const char *sql,const char *expected) {
    sqlite3_stmt *st=NULL;
    int ok=sqlite3_prepare_v2(db,sql,-1,&st,NULL)==SQLITE_OK &&
        sqlite3_step(st)==SQLITE_ROW && sqlite3_column_text(st,0) &&
        !strcmp((const char *)sqlite3_column_text(st,0),expected) && sqlite3_step(st)==SQLITE_DONE;
    return sqlite3_finalize(st)==SQLITE_OK && ok;
}

// A negative index restores all Guardian-owned rows before child removal.
// Never infer ownership from visible=0. Missing apps can have no row left.
static int icon_change(int index,int hide,int deleted) {
    sqlite3 *db=NULL;
    char sql[1024];
    struct stat st;
    int ok=0;
    icon_until=0;
    if(CHILD<=0 || ADULT<=0 || CHILD==ADULT || fault) return 0;
    if(index>=0 && (index>=rules.count || !title_id(ids[index]) || kind[index]>=MISSING)) return 0;
    if(index<0 && lstat(ICON_LOG,&st)) return errno==ENOENT;
    if(sqlite3_open_v2(ICON_LOG,&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW|
        SQLITE_OPEN_URI|(index>=0?SQLITE_OPEN_CREATE:0),NULL)!=SQLITE_OK) goto done;
    if(!icon_exec(db,"PRAGMA trusted_schema=OFF;PRAGMA synchronous=FULL;"
        "CREATE TABLE IF NOT EXISTS owned(child INTEGER,title TEXT,PRIMARY KEY(child,title))")) goto done;
    snprintf(sql,sizeof sql,"SELECT count(*) FROM owned WHERE child=%d",CHILD);
    if(index<0 && icon_value(db,sql,"0")) { ok=1; goto done; }
    if(!icon_exec(db,"ATTACH 'file:" ICON_DB "?mode=rw' AS apps;PRAGMA apps.synchronous=FULL") ||
       !icon_value(db,"PRAGMA main.journal_mode","delete") ||
       !icon_value(db,"PRAGMA apps.journal_mode","delete") ||
       !icon_exec(db,"BEGIN IMMEDIATE") ||
       !icon_value(db,"SELECT count(*) FROM apps.sqlite_master WHERE type='trigger' "
           "AND lower(sql) LIKE '%visible%'","0")) goto done;
    if(index<0) {
        snprintf(sql,sizeof sql,"SELECT count(*) FROM apps.sqlite_master WHERE type='table' "
            "AND name='tbl_iconinfo_%010d'",CHILD);
        if(!deleted || !icon_value(db,sql,"0")) {
            snprintf(sql,sizeof sql,"UPDATE apps.tbl_iconinfo_%010d SET visible=1 WHERE visible=0 "
                "AND titleId IN (SELECT title FROM owned WHERE child=%d)",CHILD,CHILD);
            if(!icon_exec(db,sql) || sqlite3_total_changes(db)!=sqlite3_changes(db)) goto done;
            snprintf(sql,sizeof sql,"SELECT count(*) FROM apps.tbl_iconinfo_%010d WHERE visible IS NOT 1 "
                "AND titleId IN (SELECT title FROM owned WHERE child=%d)",CHILD,CHILD);
            if(!icon_value(db,sql,"0")) goto done;
        }
        snprintf(sql,sizeof sql,"DELETE FROM owned WHERE child=%d",CHILD);
    } else {
        const char *id=ids[index];
        snprintf(sql,sizeof sql,"UPDATE apps.tbl_iconinfo_%010d SET visible=%d "
            "WHERE titleId='%s' AND visible=%d AND "
            "(SELECT count(*) FROM apps.tbl_iconinfo_%010d WHERE titleId='%s')=1",
            CHILD,!hide,id,hide,ADULT,id);
        if(!icon_exec(db,sql) || sqlite3_changes(db)!=1 || sqlite3_total_changes(db)!=1) goto done;
        snprintf(sql,sizeof sql,hide?"INSERT OR IGNORE INTO owned VALUES(%d,'%s')":
            "DELETE FROM owned WHERE child=%d AND title='%s'",CHILD,id);
    }
    ok=icon_exec(db,sql) && icon_exec(db,"COMMIT");
done:
    if(db && !sqlite3_get_autocommit(db)) icon_exec(db,"ROLLBACK");
    sqlite3_close(db);
    return ok;
}
