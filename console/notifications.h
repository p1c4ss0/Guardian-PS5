// Single-threaded. The title is a JSON string literal from the local builder.
// Body text only contains Guardian constants and formatted minute counts.
#include <stdbool.h>
#include <time.h>
#define SHIELD_PATH "/data/guardian-shield-v16.png"
// The notification renderer sees the payload's /data under /user.
#define SHIELD_URL "/user" SHIELD_PATH
#ifdef __APPLE__
#define QR_PATH "guardian-connect.png"
#else
#define QR_PATH "/data/guardian-connect.png"
#endif
enum NoticeIcon { DEFAULT_ICON, SHIELD_ICON, QR_ICON };
typedef int (*NativeSend)(int, bool, const char *);

static int native_message(char *out, size_t cap, time_t now, const char *title,
                          const char *body, enum NoticeIcon art) {
    static unsigned last_id;
    struct tm utc;
    char stamp[32];
    if (now<=0 || !gmtime_r(&now,&utc) ||
        !strftime(stamp,sizeof stamp,"%Y-%m-%dT%H:%M:%S.000Z",&utc)) return -1;
    unsigned id=(unsigned)now;
    if (id<=last_id) id=last_id+1;
    last_id=id;
    const char *icon=art==QR_ICON ?
        "{\"type\":\"Url\",\"parameters\":{\"url\":\"/user" QR_PATH "\"}}" :
        art==SHIELD_ICON ?
        "{\"type\":\"Url\",\"parameters\":{\"url\":\"" SHIELD_URL "\"}}" :
        "{\"type\":\"Predefined\",\"parameters\":{\"icon\":\"download\"}}";
    int len=snprintf(out,cap,
        "{\"rawData\":{\"viewTemplateType\":\"InteractiveToastTemplateB\","
        "\"channelType\":\"Downloads\",\"useCaseId\":\"IDC\","
        "\"toastOverwriteType\":\"No\",\"isImmediate\":true,\"priority\":100,"
        "\"viewData\":{\"icon\":%s,\"message\":{\"body\":%s},"
        "\"subMessage\":{\"body\":\"Guardian: %s\"}},"
        "\"platformViews\":{\"previewDisabled\":{\"viewData\":{"
        "\"message\":{\"body\":\"Guardian\"}}}}},"
        "\"createdDateTime\":\"%s\",\"localNotificationId\":\"%u\"}",
        icon,title,body,stamp,id);
    return len>0 && (size_t)len<cap ? 0 : -1;
}

static const char *notice_route="none";
static int deliver_notice(int target, const char *title, const char *body,
                          NativeSend native, enum NoticeIcon art,
                          int (*foreground)(int *), int (*debug)(const char *)) {
    char json[2048];
    int user=0;
    notice_route="none";
    if (target<=0) return -1;
    if (native && !native_message(json,sizeof json,time(NULL),title,body,art)) {
        if (foreground(&user) || user!=target) return -1;
        notice_route="native";
        if (!native(user,true,json)) return 0;
    }
    // Suppress a global debug toast if the profile changed during delivery.
    if (foreground(&user) || user!=target) return -1;
    notice_route="debug";
    return debug(body);
}
