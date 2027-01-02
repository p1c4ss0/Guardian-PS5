// One local page, served by the dashboard's existing listener. The QR
// contains the LAN address only. No login form or session data on the TV.
#include <mbedtls/base64.h>
static int64_t tv_until;
static char tv_page[16384];
static int tv_ready;

static int prepare_tv(const char *url,const unsigned char *png,size_t size) {
    static unsigned char encoded[4096];
    size_t n=0;
    if (mbedtls_base64_encode(encoded,sizeof encoded,&n,png,size) || n>=sizeof encoded) return 0;
    encoded[n]=0;
    static unsigned char shield[4096];
    if (mbedtls_base64_encode(shield,sizeof shield,&n,shield_png,sizeof shield_png) || n>=sizeof shield) return 0;
    shield[n]=0;
    int len=snprintf(tv_page,sizeof tv_page,
        "<!doctype html><html><head><meta charset=utf-8><title>Guardian Connect</title>"
        "<style>body{margin:0;background:#0c0e0f;color:#f9faf9;font:3vh sans-serif}"
        "main{display:flex;align-items:center;justify-content:center;height:100vh}"
        "figure{text-align:center;margin:0}figure img{width:52vh;height:52vh;image-rendering:pixelated}"
        "section{margin-left:6vw;width:41vw}section img{height:6vh;vertical-align:middle;margin-right:1vw}"
        ".version{display:inline-block;vertical-align:middle;margin-left:1.5vh;padding:.4vh 1vh;"
        "border-radius:1vh;background:#25321c;color:#bcfa76;font-size:2.4vh;white-space:nowrap}"
        "h1{font-size:5vh;margin:2vh 0}b{color:#bcfa76}p{margin:2.5vh 0;line-height:1.35}small{color:#bdc2c6}</style></head>"
        "<body><main><figure><img alt='Dashboard QR' src='data:image/png;base64,%s'><p>%s</p></figure>"
        "<section><img alt='' src='data:image/png;base64,%s'><b>GUARDIAN CONNECT</b>"
        "<span class='version'>v" GUARDIAN_VERSION "</span><h1>Connect your phone</h1>"
        "<p>1. Join the same home network as your PS5.</p><p>2. Scan the code with your camera.</p>"
        "<p>3. Check the certificate before continuing. SHA-256 should start with<br><b>%s</b></p>"
        "<p>4. Set up or enter your parent PIN on your phone.</p><button id='check' style='font:inherit;padding:0.6vh 1vw;border-radius:1vh;background:#bcfa76;border:none'>Check for updates</button> <small>Press Circle to close</small>"
        "<p id='result' role='status' style='font-size:2.6vh;min-height:7vh'></p></section></main>"
        "<script>var btn=document.getElementById('check'),msg=document.getElementById('result');"
        "function poll(n){fetch(n?'/guide/status':'/guide/check',{method:n?'GET':'POST',headers:{'X-Guardian':'v2'}})"
        ".then(function(r){if(!r.ok)throw Error();return r.text()}).then(function(t){"
        "msg.textContent=t;if(t==='Checking…'||t==='Saving…'){if(n<30){setTimeout(function(){poll(n+1)},1000);return;}"
        "msg.textContent='Still busy. See Guardian updates on your phone.';}btn.disabled=false;"
        "}).catch(function(){msg.textContent='Open Guardian updates on your phone to check the result.';btn.disabled=false;})}"
        "btn.onclick=function(){btn.disabled=true;msg.textContent='Checking…';poll(0)}</script></body></html>",
        encoded,url,shield,fingerprint);
    return len>0 && (size_t)len<sizeof tv_page;
}

static void open_tv(int target,const char *url) {
    tv_ready=!fault && prepare_tv(url,qr_png,sizeof qr_png);
    if (!tv_ready || target<=0 || rules.connect==CONNECT_NOTIFY ||
        (CHILD && (rules.connect!=CONNECT_ALWAYS || target!=ADULT || !mapped()))) return;
    // Before pairing no parent is known and tick() skips observation.
    if (!CHILD) observe();
    if (!shell_focused || focus!=3 || game>=0 || (CHILD && role!=2)) return;
    if (current_user()!=target) return;
    int64_t now=now_ms(CLOCK_MONOTONIC);
    if (now<0) return;
    tv_until=now+30000;
#ifndef __APPLE__
    extern int sceSystemServiceLaunchWebBrowser(const char *,void *);
    if (sceSystemServiceLaunchWebBrowser("http://127.0.0.1:8765/connect",NULL))
        tv_until=0;
#endif
}

static const char *tv_result(void) {
    static char message[160];
    if (!strcmp(update_status,"checking")) return "Checking…";
    if (!strcmp(update_status,"saving")) return "Saving…";
    if (!strcmp(update_status,"none")) return "No signed update available.";
    if (!strcmp(update_status,"offline")) return "Could not reach GitHub. Try again later.";
    if (!strcmp(update_status,"invalid")) return "Verification failed. No update installed.";
    if (!strcmp(update_status,"ready") || !strcmp(update_status,"staged")) {
        snprintf(message,sizeof message,"v%u.%u.%u %s",update_version/10000,update_version/100%100,update_version%100,
            !strcmp(update_status,"ready")?"verified. On your phone, open Guardian updates → Install for next launch."
                                         :update_auto?"saved. Guardian will restart in the background.":"saved. It will run next time Guardian starts.");
        return message;
    }
    return "Check Guardian updates on your phone for manual installation.";
}

enum { TV_CHILD=3, TV_BALANCE, TV_AVATAR };
// The parent dashboard's browser session is independent of the TV profile.
static int tv_viewer;
static unsigned view_id;
static char balance[320], child_html[sizeof child_page];
// A guide belongs to one uninterrupted child view. Never select a slot
// from a URL or use a parent's most recently viewed dashboard record.
static void check_viewer(void) {
    if (tv_viewer && (tv_viewer!=CHILD || role!=1 || fault)) tv_viewer=0;
}
static int child_request(const char *request,int user) {
    if (user!=CHILD || role!=1 || !mapped() || current_user()!=user) return 0;
    if (route(request,"GET /guide")) {
        // A browser may preload or request the same guide twice. Keep the
        // current page valid until the active child actually changes.
        if (!tv_viewer && random_bytes(NULL,(unsigned char *)&view_id,sizeof view_id)) return 0;
        tv_viewer=user;
        memcpy(child_html,child_page,sizeof child_page);
        char *mark=strstr(child_html,"VIEW_TOKEN");
        if (!mark) return 0;
        char token[11];
        snprintf(token,sizeof token,"%010u",view_id);
        memcpy(mark,token,10);
        return TV_CHILD;
    }
    char path[64];
    if (user!=tv_viewer) return 0;
    snprintf(path,sizeof path,"GET /playtime/%010u/avatar",view_id);
    if (route(request,path)) return TV_AVATAR;
    snprintf(path,sizeof path,"GET /playtime/%010u",view_id);
    if (!route(request,path) || !strcasestr(request,"\r\nX-Guardian: v2\r\n")) return 0;
    int n=snprintf(balance,sizeof balance,
        "{\"name\":%s,\"limit\":%d,\"used\":%lld,\"counted\":%lld,\"running\":%d}",
        profile_names[1],daily_limit(),(long long)rules.used_ms,(long long)counted_ms(),
        focus==1 && app && !untimed(game));
    return n>0 && n<(int)sizeof balance ? TV_BALANCE : 0;
}

// A local tile opened mid-switch can arrive before the next profile sample.
// Say what to do without revealing either dashboard or suggesting a TLS error.
static const char tv_unavailable[]=
    "<!doctype html><meta charset=utf-8><title>Guardian Connect</title>"
    "<style>body{background:#0c0e0f;color:white;max-width:32em;margin:22vh auto;font:3.5vh/1.5 sans-serif}"
    "h1{color:#bcfa76;font-size:5vh}a{color:#bcfa76}</style>"
    "<h1>Guardian Connect</h1><p>Guardian couldn’t load this profile. If you just switched users, wait a moment and try again.</p>"
    "<p>Use the parent profile or a child added to Guardian.</p><a href='/guide'>Try again</a>";
static int tv_request(const char *request) {
    if (!tv_ready || fault) return 0;
    int user=current_user();
    if (user!=tv_viewer) tv_viewer=0;
    if (user>0 && user==CHILD) return child_request(request,user);
    if (user<=0 || (CHILD && (role!=2 || user!=ADULT || !mapped()))) return 0;
    // The tile is an explicit parent action, independent of startup preferences.
    if(CHILD && route(request,"POST /guide/check") && strcasestr(request,"\r\nX-Guardian: v2\r\n"))
        return update_busy || !strcmp(update_status,"staged") || !update_start(0) ? 2 : 0;
    if (CHILD && route(request,"GET /guide/status")) return 2;
    if (route(request,"GET /guide")) return 1;
    if (!route(request,"GET /connect")) return 0;
    int64_t now=now_ms(CLOCK_MONOTONIC);
    return now>=0 && now<tv_until;
}
