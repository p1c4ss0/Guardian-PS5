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

// 'p' means a PIN-confirmed hide is still saved but the icon is visible.
// Keep the actual flag on read errors. A blocked rule never implies ownership.
static void mark_pending(void) {
    sqlite3 *db=NULL;
    sqlite3_stmt *st=NULL;
    char pending[CAP+1];
    memcpy(pending,icon_flags,rules.count+1);
    if(sqlite3_open_v2(ICON_LOG,&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL)==SQLITE_OK &&
       sqlite3_exec(db,"PRAGMA trusted_schema=OFF",NULL,NULL,NULL)==SQLITE_OK &&
       sqlite3_prepare_v2(db,"SELECT title FROM owned WHERE child=?",-1,&st,NULL)==SQLITE_OK &&
       sqlite3_bind_int(st,1,CHILD)==SQLITE_OK) {
        int rc;
        while((rc=sqlite3_step(st))==SQLITE_ROW) {
            const char *id=(const char *)sqlite3_column_text(st,0);
            if(!id || sqlite3_column_bytes(st,0)!=9) continue;
            for(int i=0;i<rules.count;i++)
                if(pending[i]=='0' && !strcmp(ids[i],id)) pending[i]='p';
        }
        if(rc==SQLITE_DONE) memcpy(icon_flags,pending,rules.count+1);
    }
    sqlite3_finalize(st);
    sqlite3_close(db);
}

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
    if(strchr(icon_flags,'0')) mark_pending();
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

// The catalog and every child use the same stable title indexes. Require
// positive registration, even if a stale icon row survives an uninstall.
static int repair_candidate(int i) {
    return i<inventory.known && inventory.present[i]==1 && kind[i]<MISSING &&
        icon_flags[i]=='p' && title_id(ids[i]) && !strcmp(inventory.titles[i],ids[i]);
}

// A negative index restores all Guardian-owned rows before child removal.
// Never infer ownership from visible=0. Missing apps can have no row left.
static int icon_apply(int index,int hide,int deleted,int repair) {
    sqlite3 *db=NULL;
    char sql[1024];
    struct stat st;
    int ok=0;
    icon_until=0;
    if(CHILD<=0 || ADULT<=0 || CHILD==ADULT || fault) return 0;
    if(index>=0 && (index>=rules.count || !title_id(ids[index]) || kind[index]>=MISSING)) return 0;
    if(index<0 && lstat(ICON_LOG,&st)) return errno==ENOENT;
    if(sqlite3_open_v2(ICON_LOG,&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW|
        SQLITE_OPEN_URI|(index>=0 && !repair?SQLITE_OPEN_CREATE:0),NULL)!=SQLITE_OK) goto done;
    if(!icon_exec(db,"PRAGMA trusted_schema=OFF;PRAGMA synchronous=FULL")) goto done;
    if(!repair && !icon_exec(db,"CREATE TABLE IF NOT EXISTS owned(child INTEGER,title TEXT,PRIMARY KEY(child,title))")) goto done;
    snprintf(sql,sizeof sql,"SELECT count(*) FROM owned WHERE child=%d",CHILD);
    if(index<0 && icon_value(db,sql,"0")) { ok=1; goto done; }
    if(!icon_exec(db,"ATTACH 'file:" ICON_DB "?mode=rw' AS apps;PRAGMA apps.synchronous=FULL") ||
       !icon_value(db,"PRAGMA main.journal_mode","delete") ||
       !icon_value(db,"PRAGMA apps.journal_mode","delete") ||
       !icon_exec(db,"BEGIN IMMEDIATE") ||
       !icon_value(db,"SELECT count(*) FROM apps.sqlite_master WHERE type='trigger' "
           "AND lower(sql) LIKE '%visible%'","0")) goto done;
    if(repair) {
        // One transaction per affected child. Recheck ownership under lock.
        int changed=0;
        for(int i=0;i<rules.count;i++) {
            if(!repair_candidate(i)) continue;
            const char *id=ids[i];
            snprintf(sql,sizeof sql,"UPDATE apps.tbl_iconinfo_%010d SET visible=0 "
                "WHERE titleId='%s' AND visible=1 AND "
                "(SELECT count(*) FROM main.owned WHERE child=%d AND title='%s')=1 AND "
                "(SELECT count(*) FROM apps.tbl_iconinfo_%010d WHERE titleId='%s')=1 AND "
                "(SELECT count(*) FROM apps.tbl_iconinfo_%010d WHERE titleId='%s')=1",
                CHILD,id,CHILD,id,CHILD,id,ADULT,id);
            if(!icon_exec(db,sql) || sqlite3_changes(db)>1) goto done;
            changed+=sqlite3_changes(db);
        }
        ok=changed && sqlite3_total_changes(db)==changed && icon_exec(db,"COMMIT");
        goto done;
    }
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
        // Cancelling a pending hide only drops our intent. The console
        // row is already visible, so there is no reason to update it.
        snprintf(sql,sizeof sql,"SELECT count(*) FROM apps.tbl_iconinfo_%010d WHERE titleId='%s'",ADULT,id);
        if(!icon_value(db,sql,"1")) goto done;
        snprintf(sql,sizeof sql,"SELECT visible FROM apps.tbl_iconinfo_%010d WHERE titleId='%s'",CHILD,id);
        if(!hide && icon_value(db,sql,"1")) {
            snprintf(sql,sizeof sql,"SELECT count(*) FROM owned WHERE child=%d AND title='%s'",CHILD,id);
            if(!icon_value(db,sql,"1")) goto done;
        } else {
            if(!icon_value(db,sql,hide?"1":"0")) goto done;
            snprintf(sql,sizeof sql,"UPDATE apps.tbl_iconinfo_%010d SET visible=%d "
                "WHERE titleId='%s' AND visible=%d",CHILD,!hide,id,hide);
            if(!icon_exec(db,sql) || sqlite3_changes(db)!=1 || sqlite3_total_changes(db)!=1) goto done;
        }
        snprintf(sql,sizeof sql,hide?"INSERT OR IGNORE INTO owned VALUES(%d,'%s')":
            "DELETE FROM owned WHERE child=%d AND title='%s'",CHILD,id);
    }
    ok=icon_exec(db,sql) && icon_exec(db,"COMMIT");
done:
    if(db && !sqlite3_get_autocommit(db)) icon_exec(db,"ROLLBACK");
    sqlite3_close(db);
    return ok;
}
static int icon_change(int index,int hide,int deleted) {
    return icon_apply(index,hide,deleted,0);
}

// Called on the main thread with a completed inventory and fresh focus.
// A failed or locked write stays pending for the next automatic scan.
static void repair_icons(void) {
    if(fault || stopping || scan_running || tile_running || update_busy ||
       !shell_focused || (focus!=2 && focus!=3) || access(ICON_LOG,F_OK)) return;
    Profile list[16];
    int n=profiles(list),saved=slot;
    if(!listed(list,n,ADULT)) return;
    for(slot=0;slot<children;slot++) {
        if(!listed(list,n,CHILD)) continue;
        icon_until=0;
        icon_state();
        for(int i=0;i<inventory.known && i<rules.count;i++) {
            if(!repair_candidate(i)) continue;
            icon_apply(i,1,0,1);
            break;
        }
    }
    slot=saved;
}
