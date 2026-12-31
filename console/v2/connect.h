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
        int tv=tv_request(request,ip);
        if (tv) {
            const char *body=tv==2?tv_result():tv_page;
            len=snprintf(response,sizeof response,"HTTP/1.1 200 OK\r\nContent-Type: text/%s; charset=utf-8\r\n"
                "Cache-Control: no-store\r\nX-Frame-Options: DENY\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",tv==2?"plain":"html",strlen(body));
            if (transmit(&fd,(unsigned char *)response,len)!=len) return;
            size_t off=0;
            while (off<strlen(body)) {
                int sent=transmit(&fd,(unsigned char *)body+off,strlen(body)-off);
                if (sent<=0) return;
                off+=sent;
            }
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
