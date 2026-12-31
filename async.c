// Async functions and promises, as in JavaScript. Only programs that use them are
// linked with this file.
//
// All tasks take turns on one thread. A task runs until it waits, so nothing here or
// in runtime.c needs a lock. Each has a stack of its own, since generated code keeps
// values on the stack and in registers while it waits.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { size_t refs,mask; intptr_t fields[1]; } Value; // as in runtime.c
extern void sugya_release(Value *v);
extern Value *sugya_retain(Value *v);
extern Value *sugya_object(size_t count,size_t mask);
extern Value *sugya_array(long long count,long long counted);
extern Value *sugya_extend(Value *a,intptr_t item);
extern intptr_t sugya_item(Value *a,long long i);
extern long long sugya_count(Value *a);
extern void sugya_fail(const char *message);
extern void sugya_die(const char *message);
#ifdef SUGYA_EXCEPTIONS
extern Value *sugya_error;      // see runtime.c
extern void *sugya_frame;
extern Value *sugya_catch(void);
extern Value *sugya_error_of(Value *message);
extern void sugya_throw(Value *error);
extern void sugya_die_of(Value *error);
#else
extern void sugya_fail_text(Value *message);
#endif

enum { MOST_ARGUMENTS=6, STACK_BYTES=1<<20, MOST_SPARE=256 };

static void *memory(void *old,size_t count,size_t bytes) {
    void *p=count>SIZE_MAX/2/bytes?NULL:realloc(old,count*bytes);
    if(!p) sugya_die("אין די זיכרון");
    return p;
}
static double seconds(void) {
#ifdef _WIN32
    LARGE_INTEGER now,rate;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&rate);
    return (double)now.QuadPart/(double)rate.QuadPart;
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (double)now.tv_sec+(double)now.tv_nsec/1e9;
#endif
}

// ---- Jobs: what continues once a promise has its result ----

typedef struct Job { struct Job *next; void (*run)(struct Job*); } Job;
// A queue is a ring, known by its last job.
static Job *ready;
static void enqueue(Job **last,Job *job) {
    if(*last) { job->next=(*last)->next; (*last)->next=job; }
    else job->next=job;
    *last=job;
}
static int run_job(void) {
    if(!ready) return 0;
    Job *job=ready->next;
    if(job==ready) ready=NULL; else ready->next=job->next;
    job->run(job);
    return 1;
}

// ---- Promises ----

// A promise is an object of three fields. The mask marks the result if it is counted,
// so releasing and collecting need to know nothing about promises.
enum { SETTLED, RESULT, WAITING };
// What SETTLED holds. The result of a promise that failed is the exception.
enum { NOT_YET, DONE, FAILED };
// One reference is for whoever settles the promise, and one for the program.
Value *sugya_task_promise(long long counted) {
    return sugya_retain(sugya_object(3,counted?(size_t)1<<RESULT:0));
}
static void settle(Value *promise,intptr_t result,int how) {
    promise->fields[RESULT]=result;
    promise->fields[SETTLED]=how;
    Job *last=(Job*)promise->fields[WAITING];
    promise->fields[WAITING]=0;
    if(last) {
        if(ready) {
            Job *first=last->next;
            last->next=ready->next;
            ready->next=first;
        }
        ready=last;
    }
    sugya_release(promise);
}
// Takes over the result and the reference of whoever settles.
void sugya_task_settle(Value *promise,intptr_t result) { settle(promise,result,DONE); }
#ifdef SUGYA_EXCEPTIONS
// Promises that failed while nothing waited for them. WAITING tells whether something
// did later. As in Node, the program ends if nothing does before all jobs are done.
static Value *unhandled;
static void reject(Value *promise,Value *error) {
    promise->mask|=(size_t)1<<RESULT;
    if(!promise->fields[WAITING]) {
        if(!unhandled) unhandled=sugya_array(0,1);
        sugya_extend(unhandled,(intptr_t)sugya_retain(promise));
    }
    settle(promise,(intptr_t)error,FAILED);
}
static void check_unhandled(void) {
    if(!unhandled) return;
    Value *all=unhandled;
    unhandled=NULL;
    for(long long i=0;i<sugya_count(all);++i) {
        Value *promise=(Value*)sugya_item(all,i);
        if(!promise->fields[WAITING]) sugya_die_of((Value*)promise->fields[RESULT]);
        sugya_release(promise);
    }
    sugya_release(all);
}
void sugya_task_fail(Value *promise,Value *message) { reject(promise,sugya_error_of(message)); }
#else
static void check_unhandled(void) {}
void sugya_task_fail(Value *promise,Value *message) { (void)promise; sugya_fail_text(message); }
#endif
static void when_settled(Value *promise,Job *job) {
    if(promise->fields[SETTLED]) {
        if(promise->fields[SETTLED]==FAILED) promise->fields[WAITING]=1;
        enqueue(&ready,job);
        return;
    }
    Job *last=(Job*)promise->fields[WAITING];
    enqueue(&last,job);
    promise->fields[WAITING]=(intptr_t)last;
}
// The result, with a reference for the caller.
static intptr_t result_of(Value *promise) {
    intptr_t result=promise->fields[RESULT];
    if(promise->mask&(size_t)1<<RESULT && result) sugya_retain((Value*)result);
    return result;
}

// ---- Tasks ----

typedef intptr_t (*Function)(intptr_t,intptr_t,intptr_t,intptr_t,intptr_t,intptr_t);
typedef struct Task {
    Job job;                    // first, so that a job leads to its task
    void *stack;                // unless it is a fiber
    void *context;              // where it waits: a stack pointer, or a fiber
    void *caller;               // the same for whoever started or continued it
    Function function;
    intptr_t arguments[MOST_ARGUMENTS];
    int count,done;
    Value *receiver;            // דידי is borrowed by the function, so it is held here
    Value *promise;
    struct Task *next;          // of the spare ones
} Task;
static Task *current;           // NULL is the main program
static Task *spare;
static int spare_count;
static long long unfinished;

#ifdef _WIN32
static void switch_to(void **from,void *to) {
    *from=GetCurrentFiber();
    SwitchToFiber(to);
}
#else
// Save the registers that calls preserve, change the stack and restore them.
void sugya_task_switch(void **from,void *to);
#ifdef __APPLE__
#define SWITCH "_sugya_task_switch"
#define SWITCH_TYPE
#else
#define SWITCH "sugya_task_switch"
#ifdef __aarch64__
#define SWITCH_TYPE ".type sugya_task_switch, %function\n"
#else
#define SWITCH_TYPE ".type sugya_task_switch, @function\n"
#endif
#endif
#if defined(__x86_64__)
enum { SAVED=7, RETURN=6 };     // words, and which one is the return address
__asm__(".text\n.p2align 4\n.globl " SWITCH "\n" SWITCH_TYPE SWITCH ":\n"
    "  pushq %rbp\n  pushq %rbx\n  pushq %r12\n  pushq %r13\n  pushq %r14\n  pushq %r15\n"
    "  movq %rsp, (%rdi)\n  movq %rsi, %rsp\n"
    "  popq %r15\n  popq %r14\n  popq %r13\n  popq %r12\n  popq %rbx\n  popq %rbp\n"
    "  ret\n");
#elif defined(__aarch64__)
enum { SAVED=20, RETURN=11 };
__asm__(".text\n.p2align 4\n.globl " SWITCH "\n" SWITCH_TYPE SWITCH ":\n"
    "  sub sp, sp, #160\n"
    "  stp x19, x20, [sp]\n  stp x21, x22, [sp, #16]\n  stp x23, x24, [sp, #32]\n"
    "  stp x25, x26, [sp, #48]\n  stp x27, x28, [sp, #64]\n  stp x29, x30, [sp, #80]\n"
    "  stp d8, d9, [sp, #96]\n  stp d10, d11, [sp, #112]\n"
    "  stp d12, d13, [sp, #128]\n  stp d14, d15, [sp, #144]\n"
    "  mov x9, sp\n  str x9, [x0]\n  mov sp, x1\n"
    "  ldp x19, x20, [sp]\n  ldp x21, x22, [sp, #16]\n  ldp x23, x24, [sp, #32]\n"
    "  ldp x25, x26, [sp, #48]\n  ldp x27, x28, [sp, #64]\n  ldp x29, x30, [sp, #80]\n"
    "  ldp d8, d9, [sp, #96]\n  ldp d10, d11, [sp, #112]\n"
    "  ldp d12, d13, [sp, #128]\n  ldp d14, d15, [sp, #144]\n"
    "  add sp, sp, #160\n  ret\n");
#else
#error "async.c supports x86-64 and ARM64"
#endif
static void switch_to(void **from,void *to) { sugya_task_switch(from,to); }
#endif

static void suspend(void) {
    Task *t=current;
    switch_to(&t->context,t->caller);
}
// Where each stack begins. It stays here, so that the next task can use it.
static void run_functions(void) {
    for(;;) {
        Task *t=current;
        intptr_t *a=t->arguments;
        intptr_t result=t->function(a[0],a[1],a[2],a[3],a[4],a[5]);
        if(t->receiver) sugya_release(t->receiver);
        t->done=1;
        --unfinished;
#ifdef SUGYA_EXCEPTIONS
        if(sugya_error) reject(t->promise,sugya_catch());
        else
#endif
        sugya_task_settle(t->promise,result);
        suspend();
    }
}
#ifdef _WIN32
static VOID CALLBACK fiber(LPVOID ignored) { (void)ignored; run_functions(); }
#endif
static Task *new_task(void) {
    if(spare) {
        Task *t=spare;
        spare=t->next;
        --spare_count;
        return t;
    }
    Task *t=memory(NULL,1,sizeof *t);
#ifdef _WIN32
    if(!IsThreadAFiber() && !ConvertThreadToFiberEx(NULL,FIBER_FLAG_FLOAT_SWITCH)) sugya_die("אין די זיכרון");
    t->context=CreateFiberEx(0,STACK_BYTES,FIBER_FLAG_FLOAT_SWITCH,fiber,NULL);
    if(!t->context) sugya_die("אין די זיכרון");
#else
    // Memory is used only when it is touched. The lowest page stays closed, so that a
    // recursion without end stops there.
    int flags=MAP_PRIVATE|MAP_ANON;
#ifdef MAP_NORESERVE
    flags|=MAP_NORESERVE;
#endif
    char *stack=mmap(NULL,STACK_BYTES,PROT_READ|PROT_WRITE,flags,-1,0);
    if(stack==MAP_FAILED || mprotect(stack,(size_t)sysconf(_SC_PAGESIZE),PROT_NONE)) sugya_die("אין די זיכרון");
    t->stack=stack;
    // As sugya_task_switch leaves it. A call also puts a return address on the x86-64
    // stack, which aligns it, and here is empty.
    void **saved=(void**)(stack+STACK_BYTES)-SAVED-(SAVED&1);
    saved[RETURN]=(void*)run_functions;
    t->context=saved;
#endif
    return t;
}
static void recycle(Task *t) {
    if(spare_count<MOST_SPARE) {
        t->next=spare;
        spare=t;
        ++spare_count;
        return;
    }
#ifdef _WIN32
    DeleteFiber(t->context);
#else
    munmap(t->stack,STACK_BYTES);
#endif
    free(t);
}
static void resume(Task *t) {
    Task *before=current;
    current=t;
    switch_to(&t->caller,t->context);
    current=before;
    if(t->done) recycle(t);
}
static void resume_job(Job *job) { resume((Task*)job); }

// A call of an async function: a new task, each of its arguments, and the start,
// which returns the promise once the function waits or ends.
Task *sugya_task_new(Function function,long long counted) {
    Task *t=new_task();
    t->job.run=resume_job;
    t->function=function;
    for(int i=0;i<MOST_ARGUMENTS;++i) t->arguments[i]=0;
    t->count=t->done=0;
    t->receiver=NULL;
    t->promise=sugya_task_promise(counted);
    return t;
}
Task *sugya_task_argument(Task *t,intptr_t value) {
    t->arguments[t->count++]=value;
    return t;
}
Task *sugya_task_receiver(Task *t,Value *object) {
    t->receiver=sugya_retain(object);
    return sugya_task_argument(t,(intptr_t)object);
}
Value *sugya_task_start(Task *t) {
    Value *promise=t->promise;
    ++unfinished;
    resume(t);
    return promise;
}

// ---- Time and input ----

typedef struct { double at; unsigned long long order; Value *promise; } Timer;
static Timer *timers;           // a heap: none is before its parent, at (i-1)/2
static size_t timer_count,timer_space;
static int before(const Timer *a,const Timer *b) { return a->at<b->at || (a->at==b->at && a->order<b->order); }
Value *sugya_task_sleep(long long milliseconds) {
    static unsigned long long order;
    Timer t={seconds()+(milliseconds>0?(double)milliseconds/1000:0),order++,sugya_task_promise(0)};
    if(timer_count==timer_space) timers=memory(timers,timer_space=timer_space?timer_space*2:16,sizeof *timers);
    size_t i=timer_count++;
    for(;i && before(&t,&timers[(i-1)/2]);i=(i-1)/2) timers[i]=timers[(i-1)/2];
    timers[i]=t;
    return t.promise;
}
static int timer_due(double now) {
    if(!timer_count || timers[0].at>now) return 0;
    Value *promise=timers[0].promise;
    Timer last=timers[--timer_count];
    size_t i=0;
    for(size_t child;(child=2*i+1)<timer_count;i=child) {
        if(child+1<timer_count && before(&timers[child+1],&timers[child])) ++child;
        if(!before(&timers[child],&last)) break;
        timers[i]=timers[child];
    }
    if(timer_count) timers[i]=last;
    sugya_task_settle(promise,0);
    return 1;
}
// network_async.c sets this while it has requests. It waits for them up to a time,
// settles those that ended, and returns how many are left.
int (*sugya_task_poll)(double seconds);
static void poll_requests(double wait) {
    if(sugya_task_poll && !sugya_task_poll(wait)) sugya_task_poll=NULL;
}
static void wait_for(double wait) {
    enum { LONGEST=1000 };
    if(wait<0 || wait>LONGEST) wait=LONGEST;
    fflush(stdout);
    if(sugya_task_poll) { poll_requests(wait); return; }
#ifdef _WIN32
    Sleep((DWORD)(wait*1000)+1);
#else
    struct timespec t;
    t.tv_sec=(time_t)wait;
    t.tv_nsec=(long)((wait-(double)t.tv_sec)*1e9);
    nanosleep(&t,NULL);
#endif
}
// Do one thing, or wait until there is something to do. Returns 0 if there never
// will be. Jobs come first, and each timer is followed by the jobs that it causes.
static int step(void) {
    if(run_job()) return 1;
    check_unhandled();
    poll_requests(0);
    if(ready || timer_due(seconds())) return 1;
    if(!timer_count && !sugya_task_poll) return 0;
    double left=timer_count?timers[0].at-seconds():-1;
    if(!timer_count || left>0) wait_for(left);
    return 1;
}

// ---- Waiting ----

static int main_continues;
static void continue_main(Job *job) { (void)job; main_continues=1; }
static void stuck(void) { sugya_die("המתן להבטחה שלא תתקיים לעולם"); }

intptr_t sugya_task_await(Value *promise) {
#ifdef SUGYA_EXCEPTIONS
    void *frame=sugya_frame;    // others change it
#endif
    if(current) {
        when_settled(promise,&current->job);
        suspend();
    } else {
        // The main program has no one to return to, so it does the work of others.
        static Job job={NULL,continue_main};
        main_continues=0;
        when_settled(promise,&job);
        while(!main_continues) if(!step()) stuck();
    }
    intptr_t result=result_of(promise);
#ifdef SUGYA_EXCEPTIONS
    int failed=promise->fields[SETTLED]==FAILED;
    sugya_release(promise);
    sugya_frame=frame;
    if(failed) sugya_throw((Value*)result);
#else
    sugya_release(promise);
#endif
    return result;
}
// The main program ended. As in JavaScript, everything that it started goes on.
void sugya_task_finish(void) {
    while(step());
    if(unfinished) stuck();
}

// הבטחה.כולם and הבטחה.ראשון wait for several promises.
struct Group;
typedef struct { Job job; struct Group *group; Value *promise; } Member;
typedef struct Group { Value *promise; int first,counted; long long count,left; Member members[1]; } Group;
static void member_settled(Job *job) {
    Member *m=(Member*)job;
    Group *g=m->group;
#ifdef SUGYA_EXCEPTIONS
    // The first failure is that of the group. Later ones are not reported.
    if(m->promise->fields[SETTLED]==FAILED && g->promise) {
        reject(g->promise,(Value*)result_of(m->promise));
        g->promise=NULL;
    }
#endif
    if(g->first && g->promise) {
        sugya_task_settle(g->promise,result_of(m->promise));
        g->promise=NULL;
    }
    if(--g->left) return;
    if(!g->first && g->promise) {
        Value *results=sugya_array(0,g->counted);
        for(long long i=0;i<g->count;++i) sugya_extend(results,result_of(g->members[i].promise));
        sugya_task_settle(g->promise,(intptr_t)results);
    }
    for(long long i=0;i<g->count;++i) sugya_release(g->members[i].promise);
    free(g);
}
static Value *group(Value *promises,int counted,int first) {
    long long count=sugya_count(promises);
    if(first && !count) {
#ifdef SUGYA_EXCEPTIONS
        sugya_release(promises);
#endif
        sugya_fail("הבטחה.ראשון צריך לפחות הבטחה אחת");
    }
    Value *promise=sugya_task_promise(first?counted:1);
    if(!count) {
        sugya_task_settle(promise,(intptr_t)sugya_array(0,counted));
    } else {
        Group *g=memory(NULL,sizeof *g/sizeof(Member)+1+(size_t)count,sizeof(Member));
        g->promise=promise;
        g->first=first;
        g->counted=counted;
        g->count=g->left=count;
        for(long long i=0;i<count;++i) {
            Member *m=&g->members[i];
            m->job.run=member_settled;
            m->group=g;
            m->promise=(Value*)sugya_item(promises,i);
            when_settled(m->promise,&m->job);
        }
    }
    sugya_release(promises);
    return promise;
}
Value *sugya_task_all(Value *promises,long long counted) { return group(promises,counted!=0,0); }
Value *sugya_task_race(Value *promises,long long counted) { return group(promises,counted!=0,1); }

// ---- For window.c, which waits for input by itself, when built with SUGYA_ASYNC ----

// How long until there is something to do: 0 if there already is, and negative if
// only input can change that. A window cannot wait for the network, so it asks often.
double sugya_task_left(void) {
    enum { REQUESTS_PER_SECOND=100 };
    poll_requests(0);
    if(ready) return 0;
    double left=timer_count?timers[0].at-seconds():-1;
    if(timer_count && left<0) left=0;
    if(sugya_task_poll && (left<0 || left>1.0/REQUESTS_PER_SECOND)) left=1.0/REQUESTS_PER_SECOND;
    return left;
}
// Only the timers that are due now, or those that they start could hold up a frame.
void sugya_task_run(void) {
#ifdef SUGYA_EXCEPTIONS
    void *frame=sugya_frame;
#endif
    double now=seconds();
    do {
        while(run_job());
        check_unhandled();
    } while(timer_due(now));
#ifdef SUGYA_EXCEPTIONS
    sugya_frame=frame;
#endif
}
void sugya_task_pause(double wait) {
    double end=seconds()+wait,left;
    while((left=end-seconds())>0) wait_for(left);
}
