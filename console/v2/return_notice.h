// Only announce a confirmed transition from a timed app to the system shell.
// Shell focus does not identify a particular Home row or system menu.
typedef struct { int owner; unsigned app; int armed, shell; } ReturnNotice;
static int returned_to_shell(ReturnNotice *r,int owner,unsigned timed_app,int shell) {
    if (!owner || owner!=r->owner || (!timed_app && !shell))
        *r=(ReturnNotice){.owner=owner};
    if (!owner) return 0;
    if (timed_app) {
        r->armed=r->app==timed_app;
        r->app=timed_app;
        r->shell=0;
    } else if (shell && r->armed && ++r->shell>=2) {
        *r=(ReturnNotice){0};
        return 1;
    }
    return 0;
}
