static int today;
static int scheduled(const Rules *r) {
    return r->days[today]==-2 ? (today>=5 ? r->we : r->wd) : r->days[today];
}
static int daily_limit(void) {
    int base=scheduled(&rules);
    return base<0 ? -1 : base+rules.bonus;
}
static int64_t counted_ms(void) {
    return rules.used_ms-rules.overrun_ms;
}
static int grant_room(void) {
    int64_t deadline=(int64_t)daily_limit()*60000+rules.overrun_ms;
    int64_t start=rules.used_ms>deadline ? rules.used_ms : deadline;
    return (int)((86400000-start)/60000);
}
static void new_day(int64_t day) {
    rules.day=day;
    rules.used_ms=0;
    rules.bonus=rules.overrun_ms=0;
    rules.revision++;
}
static int role, game = -1, focus, weekend, fault;
static unsigned app;
static const char *roles[] = {"Unmapped", "Child", "Adult"};
static const char *states[] = {"Unknown", "Foreground", "Background", "No recognised game"};
