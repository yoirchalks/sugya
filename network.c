// The רשתא module: text over HTTP and HTTPS, with libcurl. Only programs that use
// it are linked with this file.
#include <curl/curl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { size_t refs,mask; intptr_t fields[1]; } Value; // as in runtime.c
extern void sugya_release(Value *v);
extern Value *sugya_copy(const char *s);
extern void sugya_fail(const char *message);
static const char *text_of(Value *v) { return (const char*)v->fields; }

enum { LARGEST=64<<20, CONNECT_SECONDS=15, SILENT_SECONDS=30 };
typedef struct { char *bytes; size_t length; const char *problem; } Answer;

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
// Send a request, a POST if there is a body. Returns the reason if it fails, in a
// buffer that the next request uses again.
static const char *request(const char *url,const char *body,int only_ask,Answer *answer) {
    static char reason[CURL_ERROR_SIZE+32];
    static int ready;
    if(!ready && curl_global_init(CURL_GLOBAL_DEFAULT)) sugya_fail("אין גישה לרשת");
    ready=1;
    CURL *c=curl_easy_init();
    if(!c) sugya_fail("אין גישה לרשת");
    reason[0]=0;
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
    curl_easy_setopt(c,CURLOPT_ERRORBUFFER,reason);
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
    curl_easy_setopt(c,CURLOPT_WRITEDATA,answer);
    if(only_ask) curl_easy_setopt(c,CURLOPT_NOBODY,1L);
    struct curl_slist *headers=NULL;
    if(body) {
        headers=curl_slist_append(NULL,"Content-Type: text/plain; charset=utf-8");
        curl_easy_setopt(c,CURLOPT_HTTPHEADER,headers);
        curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE_LARGE,(curl_off_t)strlen(body));
        curl_easy_setopt(c,CURLOPT_POSTFIELDS,body);
    }
    CURLcode result=curl_easy_perform(c);
    long status=0;
    curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
    curl_slist_free_all(headers);
    curl_easy_cleanup(c);
    if(answer->problem) return answer->problem;
    if(result) return reason[0]?reason:curl_easy_strerror(result);
    if(status<200 || status>299) {
        snprintf(reason,sizeof reason,"HTTP %ld",status);
        return reason;
    }
    return NULL;
}
static Value *fetch(Value *url,Value *body) {
    Answer answer={0};
    fflush(stdout);
    const char *problem=request(text_of(url),body?text_of(body):NULL,0,&answer);
    if(problem) {
        fprintf(stderr,"קשיא: אין תשובה מן %s (%s)\n",text_of(url),problem);
        exit(1);
    }
    Value *result=sugya_copy(answer.bytes?answer.bytes:"");
    free(answer.bytes);
    sugya_release(url);
    if(body) sugya_release(body);
    return result;
}
Value *sugya_net_get(Value *url) { return fetch(url,NULL); }
Value *sugya_net_post(Value *url,Value *body) { return fetch(url,body); }
// Whether there is something at the address. A program can ask this first, since a
// failure of the others ends it.
long long sugya_net_exists(Value *url) {
    Answer answer={0};
    fflush(stdout);
    int found=!request(text_of(url),NULL,1,&answer);
    sugya_release(url);
    return found;
}
