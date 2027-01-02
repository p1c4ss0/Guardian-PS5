// Redirect only browser navigation to the root. Never forward an input
// path, Host, cookie or a POST into the encrypted dashboard.
static void redirect_browser(int fd, const char *ip, const char *host_header) {
    char request[8192],response[256];
    size_t used=0;
    while (used<sizeof request-1) {
        int n=receive(&fd,(unsigned char *)request+used,sizeof request-used-1);
        if (n<=0) return;
        used+=n;
        request[used]=0;
        char *end=strstr(request,"\r\n\r\n");
        if (!end) continue;
        end[2]=0;
        int alias=strcasestr(request,"\r\nHost: guardian.local:8765\r\n")!=NULL;
        int root=(!strncmp(request,"GET / HTTP/1.1\r\n",16) ||
                  !strncmp(request,"HEAD / HTTP/1.1\r\n",17)) &&
                  (alias || strcasestr(request,host_header));
        int len;
        int local=!strcmp(ip,"127.0.0.1") && strcasestr(request,"\r\nHost: 127.0.0.1:8765\r\n");
        int tv=local?tv_request(request):0;
        if (tv || (local && route(request,"GET /guide"))) {
            const char *body=!tv?tv_unavailable:tv==TV_CHILD?child_html:tv==TV_BALANCE?balance:tv==2?tv_result():tv_page;
            const char *type=tv==TV_BALANCE?"application/json":tv==2?"text/plain":"text/html; charset=utf-8";
            size_t length=strlen(body);
            unsigned char *image=NULL;
            if (tv==TV_AVATAR) {
                char path[160];
                snprintf(path,sizeof path,PROFILE_CACHE "/0x%08X/avatar.png",(unsigned)CHILD);
                image=read_image(path,&length,&type);
                if (!image) {
                    const char missing[]="HTTP/1.1 404 Not Found\r\nCache-Control: no-store\r\nContent-Length: 0\r\n\r\n";
                    transmit(&fd,(const unsigned char *)missing,sizeof missing-1);
                    return;
                }
                body=(const char *)image;
            }
            if (tv>=TV_CHILD && current_user()!=tv_viewer) { free(image); return; }
            len=snprintf(response,sizeof response,"HTTP/1.1 200 OK\r\nContent-Type: %s\r\n"
                "Cache-Control: no-store\r\nX-Frame-Options: DENY\r\nCross-Origin-Resource-Policy: same-origin\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",type,length);
            if (len>0 && len<(int)sizeof response && transmit(&fd,(unsigned char *)response,len)==len) {
                size_t off=0;
                while (off<length) {
                    int sent=transmit(&fd,(const unsigned char *)body+off,length-off);
                    if (sent<=0) break;
                    off+=sent;
                }
            }
            free(image);
            if (tv==1) tv_until=0;
            return;
        }
        if (root)
            len=snprintf(response,sizeof response,"HTTP/1.1 302 Found\r\nLocation: https://%s:8765/\r\n"
                "Cache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",alias?"guardian.local":ip);
        else
            len=snprintf(response,sizeof response,"HTTP/1.1 400 HTTPS Required\r\n"
                "Cache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        for (int off=0;off<len;) {
            int written=transmit(&fd,(unsigned char *)response+off,len-off);
            if (written<=0) return;
            off+=written;
        }
        return;
    }
}
