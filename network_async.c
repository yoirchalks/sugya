// Requests of the רשתא module that other tasks do not have to wait for. Only programs
// with המתן before such a request are linked with this file. See async.c.
#include "network.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#if LIBCURL_VERSION_NUM<0x074200
#error "המתן for the network needs libcurl 7.66 or newer"
#endif

typedef struct { size_t refs,mask; intptr_t fields[1]; } Value; // as in runtime.c
extern void sugya_release(Value *v);
extern Value *sugya_copy(const char *s);
extern void sugya_die(const char *message);
extern void sugya_task_fail(Value *promise,Value *message);
extern Value *sugya_task_promise(long long counted);
extern void sugya_task_settle(Value *promise,intptr_t result);
extern int (*sugya_task_poll)(double seconds);
static const char *text_of(Value *v) { return (const char*)v->fields; }

typedef struct { Request request; Value *url,*body,*promise; int only_ask; } Pending;
static CURLM *all;
static int active;

static void finish(Pending *p,CURLcode result) {
    curl_multi_remove_handle(all,p->request.curl);
    const char *problem=sugya_net_end(&p->request,result);
    intptr_t value=!problem;
    Value *message=NULL;
    if(!p->only_ask) {
        if(problem) message=sugya_net_message(text_of(p->url),problem);
        else value=(intptr_t)sugya_copy(p->request.answer.bytes?p->request.answer.bytes:"");
    }
    free(p->request.answer.bytes);
    sugya_release(p->url);
    if(p->body) sugya_release(p->body);
    if(message) sugya_task_fail(p->promise,message);
    else sugya_task_settle(p->promise,value);
    free(p);
    --active;
}
static int progress(double seconds) {
    int running,left;
    if((seconds>0 && curl_multi_poll(all,NULL,0,(int)(seconds*1000)+1,NULL)) ||
       curl_multi_perform(all,&running)) sugya_die("אין גישה לרשת");
    for(CURLMsg *m;(m=curl_multi_info_read(all,&left));) if(m->msg==CURLMSG_DONE) {
        // Removing the request also discards the message.
        CURLcode result=m->data.result;
        char *p;
        curl_easy_getinfo(m->easy_handle,CURLINFO_PRIVATE,&p);
        finish((Pending*)(void*)p,result);
    }
    return active;
}
static Value *start(Value *url,Value *body,int only_ask) {
    Pending *p=malloc(sizeof *p);
    if(!p) sugya_die("אין די זיכרון");
    p->url=url;
    p->body=body;
    p->only_ask=only_ask;
    p->promise=sugya_task_promise(!only_ask);
    Value *promise=p->promise;
    sugya_net_prepare(&p->request,text_of(url),body?text_of(body):NULL,only_ask);
    curl_easy_setopt(p->request.curl,CURLOPT_PRIVATE,(char*)p);
    if((!all && !(all=curl_multi_init())) || curl_multi_add_handle(all,p->request.curl)) sugya_die("אין גישה לרשת");
    ++active;
    sugya_task_poll=progress;
    return promise;
}
Value *sugya_net_start_get(Value *url) { return start(url,NULL,0); }
Value *sugya_net_start_post(Value *url,Value *body) { return start(url,body,0); }
Value *sugya_net_start_exists(Value *url) { return start(url,NULL,1); }
