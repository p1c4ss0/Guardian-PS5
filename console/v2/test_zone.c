// Mac-only regression for a family clock edit, daily rollover and reload.
// Run each offset pair in its own temporary directory.
#include <assert.h>
#include <time.h>
#include <stdint.h>
static int64_t simulated_utc, monotonic_ms=1000000;
static int fixture_clock(clockid_t clock,struct timespec *t) {
    int64_t m=clock==CLOCK_REALTIME?simulated_utc:monotonic_ms;
    t->tv_sec=m/1000; t->tv_nsec=(m%1000)*1000000; return 0;
}
#define clock_gettime fixture_clock
#define main unused_guardian_main
#include "main.c"
#undef main
#undef clock_gettime

static void step(int64_t ms){
  monotonic_ms+=ms; simulated_utc+=ms; tick(); assert(!fault);
}
int main(int argc,char **argv) {
    assert(argc==3);
    char scratch[]="/tmp/guardian-zone-XXXXXX";
    assert(mkdtemp(scratch) && !chdir(scratch));
    int from=atoi(argv[1]),to=atoi(argv[2]);
    simulated_utc=1798868700000LL; // 2027-01-02 05:45 UTC
    rules.child=22;rules.adult=11;rules.zone=from;
    rules.wd=45;rules.we=60;rules.bonus=60;rules.used_ms=48LL*60000;rules.overrun_ms=180000;
    rules.day=(simulated_utc+from*60000)/86400000;
    family[1]=family[0]; family[1].child=33; family[1].used_ms=1000000;
    family[1].overrun_ms=0; family[1].bonus=15; family[1].days[5]=30;children=2;
    FILE *f=fopen("home","w");assert(f);fclose(f);
    step(1);
    int64_t old_day=rules.day;
    int64_t new_day_number=(simulated_utc+to*60000)/86400000;
    assert(change_zone(from,to,simulated_utc+86400000)==409);
    assert(change_zone(from,from,simulated_utc)==200);
    assert(rules.revision==1);
    assert(change_zone(from,to,simulated_utc)==200);
    assert(!load());
    for(int i=0;i<2;i++){
        assert(family[i].zone==to && family[i].revision==2 && family[i].day==new_day_number);
    }
    step(950);
    assert(today==(new_day_number+3)%7);
    assert(counted_ms()==45*60000 && rules.bonus==60 && rules.used_ms==48*60000);
    assert(family[1].used_ms==1000000 && family[1].bonus==15);
    assert(daily_limit()==(today==5?60:45)+60);
    assert(change_zone(from,to,simulated_utc)==409);
    assert(change_zone(to,from,simulated_utc)==200);
    step(950);
    assert(rules.day==old_day && counted_ms()==45*60000 && rules.bonus==60);
    assert(change_zone(from,to,simulated_utc)==200);
    int64_t boundary=(new_day_number+1)*86400000-to*60000;
    step(boundary-1-simulated_utc);
    assert(rules.used_ms==48*60000 && rules.bonus==60);
    step(1);
    assert(!load());
    for(int i=0;i<2;i++) {
        assert(family[i].day==new_day_number+1 && family[i].bonus==0 && family[i].used_ms==0 && family[i].overrun_ms==0);
    }
    assert(family[1].days[5]==30);
    assert(unlink("home")==0);
    step(1000);
    rules.used_ms=86399950;
    step(1000);
    assert(rules.used_ms==86400000 && persist(rules)==0 && !load());
    simulated_utc+=60000; monotonic_ms+=900; tick();assert(fault);
    assert(!unlink(FILEPATH) && !chdir("/") && !rmdir(scratch));
    printf("PASS %+d to %+d, day difference %lld, both ledgers preserved, new midnight applied once, real jump detected.\n",from,to,(long long)(new_day_number-old_day));
    return 0;
}
