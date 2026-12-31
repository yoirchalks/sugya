// The רשתא module: text over HTTP and HTTPS, with libcurl. Only programs that use
// it are linked with this file.
#include "network.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { size_t refs,mask; intptr_t fields[1]; } Value; // as in runtime.c
extern void sugya_release(Value *v);
extern Value *sugya_copy(const char *s);
extern void sugya_fail(const char *message);
extern void sugya_fail_text(Value *message);
extern Value *sugya_message(const char *format,...);
static const char *text_of(Value *v) { return (const char*)v->fields; }

enum { LARGEST=64<<20, CONNECT_SECONDS=15, SILENT_SECONDS=30 };

static size_t receive(char *bytes,size_t one,size_t count,void *target) {
    Answer *a=target;
    size_t n=one*count;
    if(n>LARGEST-a->length) { a->problem="התשובה גדולה מדי"; return 0; }
    if(memchr(bytes,0,n)) { a->problem="התשובה אינה מילתא"; return 0; }
    char *more=realloc(a->bytes,a->length+n+1);
    if(!more) { a->problem="אין די זיכרון"; return 0; }
    a->bytes=more;
    memcpy(more+a->length,bytes,n);
    a->length+=n;
    more[a->length]=0;
    return n;
}
static size_t ignore(char *bytes,size_t one,size_t count,void *target) {
    (void)bytes; (void)target;
    return one*count;
}
void sugya_net_prepare(Request *r,const char *url,const char *body,int only_ask) {
    static int ready;
    if(!ready && curl_global_init(CURL_GLOBAL_DEFAULT)) sugya_fail("אין גישה לרשת");
    ready=1;
    memset(r,0,sizeof *r);
    CURL *c=curl_easy_init();
    if(!c) sugya_fail("אין גישה לרשת");
    r->curl=c;
    // Without this limit, an address could also name a file on this computer. What
    // started safely must not be redirected to an open connection.
    int safe=!curl_strnequal(url,"http:",5);
    CURLcode limited;
#if LIBCURL_VERSION_NUM>=0x075500
    limited=curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,safe?"https":"http,https");
    if(!limited) limited=curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS_STR,safe?"https":"http,https");
#else
    long protocols=safe?CURLPROTO_HTTPS:CURLPROTO_HTTP|CURLPROTO_HTTPS;
    limited=curl_easy_setopt(c,CURLOPT_PROTOCOLS,protocols);
    if(!limited) limited=curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS,protocols);
#endif
    if(limited) sugya_fail("אין גישה לרשת");
    curl_easy_setopt(c,CURLOPT_URL,url);
    curl_easy_setopt(c,CURLOPT_ERRORBUFFER,r->reason);
    curl_easy_setopt(c,CURLOPT_USERAGENT,"sugya");
    curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(c,CURLOPT_ACCEPT_ENCODING,"");
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);
    curl_easy_setopt(c,CURLOPT_MAXREDIRS,10L);
    // A long download may continue, but not one that has stopped.
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,(long)CONNECT_SECONDS);
    curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,1L);
    curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,(long)SILENT_SECONDS);
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,only_ask?ignore:receive);
    curl_easy_setopt(c,CURLOPT_WRITEDATA,&r->answer);
    if(only_ask) curl_easy_setopt(c,CURLOPT_NOBODY,1L);
    if(body) {
        r->headers=curl_slist_append(NULL,"Content-Type: text/plain; charset=utf-8");
        curl_easy_setopt(c,CURLOPT_HTTPHEADER,r->headers);
        curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE_LARGE,(curl_off_t)strlen(body));
        curl_easy_setopt(c,CURLOPT_POSTFIELDS,body);
    }
}
const char *sugya_net_end(Request *r,CURLcode result) {
    long status=0;
    curl_easy_getinfo(r->curl,CURLINFO_RESPONSE_CODE,&status);
    curl_slist_free_all(r->headers);
    curl_easy_cleanup(r->curl);
    if(r->answer.problem) return r->answer.problem;
    if(result) return r->reason[0]?r->reason:curl_easy_strerror(result);
    if(status<200 || status>299) {
        snprintf(r->reason,sizeof r->reason,"HTTP %ld",status);
        return r->reason;
    }
    return NULL;
}
void *sugya_net_message(const char *url,const char *problem) {
    return sugya_message("אין תשובה מן %s (%s)",url,problem);
}
static const char *request(Request *r,const char *url,const char *body,int only_ask) {
    fflush(stdout);
    sugya_net_prepare(r,url,body,only_ask);
    return sugya_net_end(r,curl_easy_perform(r->curl));
}
static Value *fetch(Value *url,Value *body) {
    Request r;
    const char *problem=request(&r,text_of(url),body?text_of(body):NULL,0);
    if(problem) {
        Value *message=sugya_net_message(text_of(url),problem);
        free(r.answer.bytes);
        sugya_release(url);
        if(body) sugya_release(body);
        sugya_fail_text(message);
    }
    Value *result=sugya_copy(r.answer.bytes?r.answer.bytes:"");
    free(r.answer.bytes);
    sugya_release(url);
    if(body) sugya_release(body);
    return result;
}
Value *sugya_net_get(Value *url) { return fetch(url,NULL); }
Value *sugya_net_post(Value *url,Value *body) { return fetch(url,body); }
// Whether there is something at the address. A program can ask this first, since a
// failure of the others ends it.
long long sugya_net_exists(Value *url) {
    Request r;
    int found=!request(&r,text_of(url),NULL,1);
    sugya_release(url);
    return found;
}
