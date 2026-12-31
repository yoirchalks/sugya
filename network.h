// What network.c shares with network_async.c.
#ifndef SUGYA_NETWORK_H
#define SUGYA_NETWORK_H
#include <curl/curl.h>
#include <stddef.h>

typedef struct { char *bytes; size_t length; const char *problem; } Answer;
typedef struct { CURL *curl; struct curl_slist *headers; Answer answer; char reason[CURL_ERROR_SIZE+32]; } Request;

// Prepare a request, a POST if there is a body. The body and the Request must stay
// where they are until net_end, which gives the reason if the request failed.
void sugya_net_prepare(Request *r,const char *url,const char *body,int only_ask);
const char *sugya_net_end(Request *r,CURLcode result);
// The message for a request that failed, as a new text.
void *sugya_net_message(const char *url,const char *problem);
#endif
