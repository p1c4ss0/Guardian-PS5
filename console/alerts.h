// One approval warning per confirmed foreground visit and per daily threshold, in memory only.
typedef struct {
    int64_t day;
    int limit, warned;
    unsigned session, previous;
    int attempted;
} Alerts;
typedef struct { const char *text; int suspend; } Decision;

static Decision decide(Alerts *a, int64_t day, int limit, int64_t used,
                       unsigned current, int ended, int approved, int enabled) {
    Decision d = {NULL, 0};
    if (a->day != day || a->limit != limit) {
        a->day=day; a->limit=limit; a->warned=0;
    }
    if (ended || approved) a->session=0;
    int stable=current && current==a->previous;
    a->previous=current;
    int64_t left=(int64_t)limit*60000-used;
    int expired=limit>=0 && left<=0;
    if (!stable || !enabled || (approved && !expired)) a->attempted=0;
    if (!stable) return d;
    if (!approved && current!=a->session) {
        a->session=current;
        d.text=expired ? "Game not approved. Daily time is up." : "This game is not approved.";
    }
    if (limit>=0) {
        int level=expired ? 4 : left<=60000 ? 3 : left<=300000 ? 2 : left<=600000 ? 1 : 0;
        static const char *messages[]={NULL,"10 minutes or less remaining.",
            "5 minutes or less remaining.","1 minute or less remaining.","Daily time is up."};
        if (level>a->warned && (!d.text || expired)) {
            if (!d.text) d.text=messages[level];
            a->warned=level;
        }
    }
    if (enabled && (!approved || expired) && !a->attempted) {
        d.suspend=1;
        a->attempted=1;
    }
    return d;
}
