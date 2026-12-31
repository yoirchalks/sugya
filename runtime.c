#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>
#include <string.h>
#include <stddef.h>
#include <stdarg.h>
#include <limits.h>
#include <math.h>
#include <time.h>

// Text is UTF-8. A Windows console needs to be told, and is restored at exit.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#pragma comment(lib,"shell32")
static UINT previous_page;
static void restore_console(void) {
    fflush(stdout);
    SetConsoleOutputCP(previous_page);
}
static void utf8_console(void) {
    static int ready;
    if(ready) return;
    ready=1;
    previous_page=GetConsoleOutputCP();
    if(previous_page && SetConsoleOutputCP(CP_UTF8)) atexit(restore_console);
}
#else
static void utf8_console(void) {}
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#ifdef __APPLE__
#include <crt_externs.h>
#endif
#endif

// Whether s holds one integer, with optional whitespace around it.
static int parse_number(const char *s,long long *n) {
    char *end;
    errno=0;
    *n=strtoll(s,&end,10);
    if(errno || end==s) return 0;
    while(isspace((unsigned char)*end)) ++end;
    return !*end;
}


#include <stdint.h>
#ifdef __APPLE__
#include <malloc/malloc.h>
#define BLOCK_SIZE malloc_size
#elif defined(_WIN32)
#include <malloc.h>
#define BLOCK_SIZE _msize
#else
#include <malloc.h>
#define BLOCK_SIZE malloc_usable_size
#endif
// Do not look for circles before this many bytes are held.
#define LEAST_LIMIT ((size_t)1<<20)
// Strings, objects and arrays start with a reference count and a field mask.
// fields[1] keeps the layout portable to MSVC's C compiler.
typedef struct { size_t refs,mask; intptr_t fields[1]; } Value;
enum { VALUE_HEADER=offsetof(Value,fields) };
// An array is an object of three fields: length, capacity and a separate buffer,
// so that it can grow while references to it stay valid. These mask bits are
// beyond the 30 fields of a class, and beyond its number, which the compiler puts
// in the upper half of the mask to select methods.
#define FIELDS (((size_t)1<<30)-1)
// An object that may lead back to itself, so that counting alone may not free it.
// The compiler decides this for each class.
#define CYCLIC ((size_t)1<<30)
// Used only inside collect().
#define SUSPECT ((size_t)1<<31)
#define ARRAY ((size_t)1<<(sizeof(size_t)*8-1))
#define COUNTED_ITEMS (ARRAY>>1)
// End the program with a message that no תירוץ receives.
void sugya_die(const char *message) {
    utf8_console();
    fflush(stdout);
    fprintf(stderr,"קשיא: %s\n",message);
    exit(1);
}
#ifdef SUGYA_EXCEPTIONS
// The program has exceptions, so an error continues at the closest תירוץ. This skips
// the C functions that are running, so one that owns references gives them up first.
#define LOSE(v) sugya_release(v)
void sugya_release(Value *v);
Value *sugya_object(size_t count,size_t mask);
Value *sugya_copy(const char *s);
// In the generated code: the frame that called the runtime, and a jump to the place
// where it continues after an exception.
extern void *sugya_frame;
extern void sugya_land(void *frame);
Value *sugya_error; // on its way to a תירוץ, or null
void sugya_throw(Value *error) {
    sugya_error=error;
    sugya_land(sugya_frame);
}
void sugya_rethrow(void) { sugya_land(sugya_frame); }
Value *sugya_catch(void) {
    Value *error=sugya_error;
    sugya_error=NULL;
    return error;
}
// A תקלה, which the compiler always makes the first class. It takes over the text.
Value *sugya_error_of(Value *message) {
    Value *error=sugya_object(1,(size_t)1<<32|1);
    error->fields[0]=(intptr_t)message;
    return error;
}
void sugya_throw_text(Value *message) { sugya_throw(sugya_error_of(message)); }
long long sugya_error_class(void) { return (long long)(sugya_error->mask>>32); }
void sugya_die_of(Value *error) { sugya_die((const char*)((Value*)error->fields[0])->fields); }
void sugya_uncaught(void) { sugya_die_of(sugya_error); }
static void fail(const char *message) { sugya_throw_text(sugya_copy(message)); }
// The message is a value of its own, which this takes over.
void sugya_fail_text(Value *message) { sugya_throw_text(message); }
#else
#define LOSE(v) ((void)0)
static void fail(const char *message) { sugya_die(message); }
void sugya_fail_text(Value *message) { fail((const char*)message->fields); }
#endif
void sugya_div_error(void) { fail("חלוקה באפס או גלישה בחלוקה"); }
// For window.c and others.
void sugya_fail(const char *message){fail(message);}
static void trace(const char *event,Value *v) {
    static int on=-1;
    if(on<0) on=getenv("SUGYA_TRACE")!=NULL;
    if(on) fprintf(stderr,"%s %p refs=%zu\n",event,(void*)v,v->refs);
}

// The size of all values and array buffers, which tells when to collect.
static size_t held;
static size_t size_of(void *block){return block?BLOCK_SIZE(block):0;}
static void *zeroed(size_t count,size_t bytes) {
    void *block=calloc(count,bytes);
    if(!block) sugya_die("אין די זיכרון");
    held+=size_of(block);
    return block;
}
static void discard(void *block) {
    held-=size_of(block);
    free(block);
}
// Each cyclic object has these in front of it, which join them all in a ring.
typedef struct Links { struct Links *previous,*next; } Links;
static Links ring={&ring,&ring};
static Links *links(Value *v){return (Links*)v-1;}
static Value *alloc_value(size_t bytes,size_t mask) {
    size_t front=mask&CYCLIC?sizeof(Links):0;
    if(bytes>SIZE_MAX-VALUE_HEADER-front) sugya_die("אין די זיכרון");
    Value *v=(Value*)((char*)zeroed(1,front+VALUE_HEADER+bytes)+front);
    v->refs=1; v->mask=mask;
    if(front) {
        Links *l=links(v);
        l->previous=ring.previous;
        l->next=&ring;
        l->previous->next=ring.previous=l;
    }
    trace("new",v);
    return v;
}
static intptr_t *items(Value *v){return (intptr_t*)v->fields[2];}
// Give back the memory of a value, but not the references that it holds.
static void free_value(Value *v) {
    if(v->mask&ARRAY) discard(items(v));
    if(v->mask&CYCLIC) {
        Links *l=links(v);
        l->previous->next=l->next;
        l->next->previous=l->previous;
        discard(l);
    } else discard(v);
}
// Visit each reference that a value holds. It may be null.
static void each(Value *v,void (*visit)(Value*)) {
    if(v->mask&ARRAY) {
        if(v->mask&COUNTED_ITEMS)
            for(intptr_t i=0;i<v->fields[0];++i) visit((Value*)items(v)[i]);
    } else for(size_t bits=v->mask&FIELDS,i=0;bits;bits>>=1,++i)
        if(bits&1) visit((Value*)v->fields[i]);
}
// Only an object field that בנה has not set yet is null, unless it is a דילמא.
void sugya_field_error(void){fail("שדה ללא ערך");}
Value *sugya_retain(Value *v) {
    if(!v) sugya_field_error();
    if(v->refs==SIZE_MAX) abort();
    ++v->refs;
    trace("retain",v);
    return v;
}
Value *sugya_retain_maybe(Value *v){return v?sugya_retain(v):v;}
// Values without references that still hold some. They wait in a list, linked by
// their count, since a long chain of objects would be too deep for recursion.
static Value *dead;
static void drop(Value *v) {
    if(!v) return;
    --v->refs;
    trace("release",v);
    if(v->refs) return;
    v->refs=(size_t)dead;
    dead=v;
}
void sugya_release(Value *v) {
    drop(v);
    while(dead) {
        v=dead;
        dead=(Value*)v->refs;
        each(v,drop);
        free_value(v);
    }
}
// Check a new object after בנה, so that no other code meets a null field. The bits
// of required are the fields that must hold an object.
Value *sugya_ready(Value *v,long long required) {
    for(size_t bits=(size_t)required,i=0;bits;bits>>=1,++i)
        if((bits&1) && !v->fields[i]) { LOSE(v); fail("בנה לא נתן ערך לכל השדות"); }
    return v;
}
// Check a דילמא before it is used as an object.
Value *sugya_present(Value *v) {
    if(!v) fail("אין כאן עצם, אלא ליכא");
    return v;
}
// Whether two references are to one object, or both to none.
long long sugya_same(Value *a,Value *b) {
    long long same=a==b;
    sugya_release(a);
    sugya_release(b);
    return same;
}
static void append(Value *a,intptr_t item) {
    if(a->fields[0]==a->fields[1]) {
        size_t capacity=a->fields[1]?(size_t)a->fields[1]*2:4;
        if(capacity>SIZE_MAX/2/sizeof(intptr_t)) sugya_die("אין די זיכרון");
        held-=size_of(items(a));
        intptr_t *grown=realloc(items(a),capacity*sizeof *grown);
        if(!grown) sugya_die("אין די זיכרון");
        held+=size_of(grown);
        a->fields[1]=(intptr_t)capacity;
        a->fields[2]=(intptr_t)grown;
    }
    items(a)[a->fields[0]++]=item;
}
static void bad_item(long long i,long long length) {
    char message[128];
    snprintf(message,sizeof message,"מקום %lld מחוץ לסדרא שאורכה %lld",i,length);
    fail(message);
}
static intptr_t *item_at(Value *a,long long i) {
    if(i<0 || i>=a->fields[0]) bad_item(i,a->fields[0]);
    return items(a)+i;
}
Value *sugya_copy(const char *s);
Value *sugya_array(long long count,long long counted) {
    if(count<0) fail("אורך סדרא שלילי");
    if((unsigned long long)count>SIZE_MAX/2/sizeof(intptr_t)) sugya_die("אין די זיכרון");
    Value *a=alloc_value(3*sizeof(intptr_t),ARRAY|(counted?COUNTED_ITEMS:0));
    if(!count) return a;
    intptr_t *buffer=zeroed((size_t)count,sizeof *buffer);
    a->fields[0]=a->fields[1]=(intptr_t)count;
    a->fields[2]=(intptr_t)buffer;
    if(counted) {
        // Text never changes in place, so all elements can share one empty text.
        Value *empty=sugya_copy("");
        empty->refs=(size_t)count;
        for(long long i=0;i<count;++i) buffer[i]=(intptr_t)empty;
    }
    return a;
}
// These two build a literal. Only the element is consumed.
Value *sugya_extend(Value *a,intptr_t item){append(a,item);return a;}
Value *sugya_array_of(intptr_t item,long long counted){return sugya_extend(sugya_array(0,counted),item);}

// Reference counting never frees objects that refer to each other in a circle.
// This finds them by trial deletion, after Lins, and Bacon and Rajan.
//
// First every reference from one of these values to another is subtracted. What is
// left in refs comes from outside: from variables, and from code that is running.
// A value with such references is in use, and so is everything that it leads to,
// so these get theirs back. The others are referred to only by each other.
static Value *found, *used; // plain arrays of values
// A value that leads nowhere cannot be part of a circle, and is only counted.
static int leaf(Value *v){return !(v->mask&(v->mask&ARRAY?COUNTED_ITEMS:FIELDS));}
static void suspect(Value *v) {
    v->mask|=SUSPECT;
    append(found,(intptr_t)v);
}
static void subtract(Value *v) {
    if(!v || leaf(v)) return;
    --v->refs;
    if(!(v->mask&SUSPECT)) suspect(v);
}
static void clear(Value *v) {
    v->mask&=~SUSPECT;
    append(used,(intptr_t)v);
}
static void restore(Value *v) {
    if(!v || leaf(v)) return;
    ++v->refs;
    if(v->mask&SUSPECT) clear(v);
}
static void release_leaf(Value *v){if(v && leaf(v)) sugya_release(v);}
static size_t limit; // how much may be held before the next collection
static void collect(void) {
    static int busy; // memory may run out here, and then exit() comes back
    if(busy) return;
    busy=1;
    found=sugya_array(0,0);
    used=sugya_array(0,0);
    for(Links *l=ring.next;l!=&ring;l=l->next) suspect((Value*)(l+1));
    // This also goes through what is added on the way, such as arrays.
    for(intptr_t i=0;i<found->fields[0];++i) each((Value*)items(found)[i],subtract);
    for(intptr_t i=0;i<found->fields[0];++i) {
        Value *v=(Value*)items(found)[i];
        if(v->refs && v->mask&SUSPECT) clear(v);
        while(used->fields[0]) each((Value*)items(used)[--used->fields[0]],restore);
    }
    // Their references to each other and to values in use are already subtracted.
    // Free nothing until all are done, since they are still read here.
    for(intptr_t i=0;i<found->fields[0];++i) {
        Value *v=(Value*)items(found)[i];
        if(v->mask&SUSPECT) each(v,release_leaf);
        else items(found)[i]=0;
    }
    for(intptr_t i=0;i<found->fields[0];++i) {
        Value *v=(Value*)items(found)[i];
        if(!v) continue;
        trace("release",v);
        free_value(v);
    }
    sugya_release(found);
    sugya_release(used);
    // Waiting until the size doubles keeps the total time in proportion to the
    // memory that the program asks for.
    static int always=-1;
    if(always<0) always=getenv("SUGYA_COLLECT")!=NULL;
    limit=always?0:held>LEAST_LIMIT/2?held*2:LEAST_LIMIT;
    busy=0;
}
// The only place that collects. Runtime functions may hold values in a state that
// collect() could not read, but none of them is running when a program calls this.
Value *sugya_object(size_t count,size_t mask) {
    if(mask&CYCLIC) {
        static int first=1;
        // Show in a trace what is never freed, and not only what is freed late.
        if(first && getenv("SUGYA_TRACE")) atexit(collect);
        first=0;
        if(held>limit) collect();
    }
    return alloc_value(count*8,mask);
}

// The functions below consume the array or object, and any value given.
// A returned element is owned by the caller.
long long sugya_length(Value *a) {
    long long n=a->fields[0];
    sugya_release(a);
    return n;
}
long long sugya_add(Value *a,intptr_t item){append(a,item);return sugya_length(a);}
intptr_t sugya_pop(Value *a) {
    if(!a->fields[0]) { LOSE(a); fail("אין לשלוף מסדרא ריקה"); }
    intptr_t item=items(a)[--a->fields[0]];
    sugya_release(a);
    return item;
}
// These two only borrow the array, which a variable holds.
long long sugya_count(Value *a){return a->fields[0];}
intptr_t sugya_item(Value *a,long long i) {
    intptr_t item=*item_at(a,i);
    if(a->mask&COUNTED_ITEMS) sugya_retain_maybe((Value*)item);
    return item;
}
// Give up the array before item_at() fails.
#define CHECK_ITEM(a,i) if(i<0 || i>=a->fields[0]) no_item(a,i)
static void no_item(Value *a,long long i) {
    long long length=a->fields[0];
    LOSE(a);
    bad_item(i,length);
}
intptr_t sugya_get(Value *a,long long i) {
    CHECK_ITEM(a,i);
    intptr_t item=sugya_item(a,i);
    sugya_release(a);
    return item;
}
void sugya_set(Value *a,long long i,intptr_t item) {
    if((i<0 || i>=a->fields[0]) && a->mask&COUNTED_ITEMS) LOSE((Value*)item);
    CHECK_ITEM(a,i);
    intptr_t *place=item_at(a,i),old=*place;
    *place=item;
    if(a->mask&COUNTED_ITEMS) sugya_release((Value*)old);
    sugya_release(a);
}
void sugya_set_field(Value *v,long long i,intptr_t value) {
    intptr_t old=v->fields[i];
    v->fields[i]=value;
    if(v->mask>>i&1) sugya_release((Value*)old);
    sugya_release(v);
}
static char *data(Value *v){return (char*)v+VALUE_HEADER;}
Value *sugya_copy(const char *s) {
    size_t n=strlen(s)+1;
    Value *v=alloc_value(n,0);
    memcpy(data(v),s,n);
    return v;
}
// A long text that is joined to keeps its length in the class number of its mask,
// which text does not use, as one more than it is. Zero means that it is not known.
#define LENGTH_SHIFT 32
#define LENGTH_LIMIT (((size_t)1<<30)-2)
// A new text, written as by printf.
Value *sugya_message(const char *format,...) {
    va_list values,again;
    va_start(values,format);
    va_copy(again,values);
    int n=vsnprintf(NULL,0,format,values);
    va_end(values);
    Value *v=alloc_value((size_t)(n<0?0:n)+1,0);
    if(n>0) vsnprintf(data(v),(size_t)n+1,format,again);
    va_end(again);
    return v;
}
static size_t length_of(Value *v) {
    size_t known=v->mask>>LENGTH_SHIFT;
    return known?known-1:strlen(data(v));
}
static void set_length(Value *v,size_t n){v->mask=n<LENGTH_LIMIT?(n+1)<<LENGTH_SHIFT:0;}
Value *sugya_join(intptr_t a,intptr_t b,int flags) {
    char l[32],r[32];
    if(!(flags&1)) snprintf(l,sizeof l,"%lld",(long long)a);
    if(!(flags&2)) snprintf(r,sizeof r,"%lld",(long long)b);
    char *x=flags&1?data((Value*)a):l,*y=flags&2?data((Value*)b):r;
    size_t m=flags&1?length_of((Value*)a):strlen(x),n=flags&2?length_of((Value*)b):strlen(y);
    if(m>=SIZE_MAX/4 || n>=SIZE_MAX/4) sugya_die("אין די זיכרון");
    // Nobody else can see a text whose only reference is given here, so it can grow
    // in place. Once it is long it gets room to spare, so that adding to it again
    // and again takes time in proportion to what is added.
    int alone=flags&1 && ((Value*)a)->refs==1;
    Value *v;
    if(alone && size_of((Value*)a)>=VALUE_HEADER+m+n+1) {
        v=(Value*)a;
        memcpy(data(v)+m,y,n+1);
    } else {
        v=alloc_value(alone && m>=64?2*(m+n)+1:m+n+1,0);
        memcpy(data(v),x,m);
        memcpy(data(v)+m,y,n+1);
        if(flags&1) sugya_release((Value*)a);
    }
    set_length(v,m+n);
    if(flags&2) sugya_release((Value*)b);
    return v;
}

// Text methods. Text never changes in place, so each result is a new text.
// Positions count Unicode code points. Every text or array given is consumed.
static const char *next_character(const char *s) {
    ++s;
    while(((unsigned char)*s&0xC0)==0x80) ++s;
    return s;
}
static long long characters(const char *s,const char *end) {
    long long n=0;
    for(;s<end;s=next_character(s)) ++n;
    return n;
}
static Value *new_text(const char *s,size_t n) {
    Value *v=alloc_value(n+1,0);
    memcpy(data(v),s,n);
    return v;
}
static size_t grow(size_t total,size_t count,size_t bytes) {
    if(bytes && count>(SIZE_MAX/2-total)/bytes) sugya_die("אין די זיכרון");
    return total+count*bytes;
}
long long sugya_text_compare(Value *a,Value *b) {
    int order=strcmp(data(a),data(b));
    sugya_release(a);
    sugya_release(b);
    return (order>0)-(order<0);
}
long long sugya_text_length(Value *v) {
    char *s=data(v);
    long long n=characters(s,s+strlen(s));
    sugya_release(v);
    return n;
}
Value *sugya_text_slice(Value *v,long long from,long long to) {
    const char *s=data(v),*end=s+strlen(s),*start=s;
    long long length=characters(s,end);
    if(from<0 || to<from || to>length) {
        char message[160];
        snprintf(message,sizeof message,"קטע %lld עד %lld מחוץ למילתא שאורכה %lld",from,to,length);
        LOSE(v);
        fail(message);
    }
    for(long long i=0;i<from;++i) start=next_character(start);
    end=start;
    for(long long i=from;i<to;++i) end=next_character(end);
    Value *result=new_text(start,(size_t)(end-start));
    sugya_release(v);
    return result;
}
Value *sugya_text_at(Value *v,long long i) {
    const char *s=data(v);
    long long length=characters(s,s+strlen(s));
    if(i<0 || i>=length) {
        char message[128];
        snprintf(message,sizeof message,"מקום %lld מחוץ למילתא שאורכה %lld",i,length);
        LOSE(v);
        fail(message);
    }
    return sugya_text_slice(v,i,i+1);
}
long long sugya_text_find(Value *v,Value *part) {
    const char *s=data(v),*found=strstr(s,data(part));
    long long i=found?characters(s,found):-1;
    sugya_release(v);
    sugya_release(part);
    return i;
}
long long sugya_text_contains(Value *v,Value *part){return sugya_text_find(v,part)>=0;}
static long long matches(Value *v,Value *part,int at_end) {
    size_t m=strlen(data(v)),n=strlen(data(part));
    long long same=n<=m && !memcmp(data(v)+(at_end?m-n:0),data(part),n);
    sugya_release(v);
    sugya_release(part);
    return same;
}
long long sugya_text_starts(Value *v,Value *part){return matches(v,part,0);}
long long sugya_text_ends(Value *v,Value *part){return matches(v,part,1);}
Value *sugya_text_replace(Value *v,Value *old,Value *new_part) {
    const char *s=data(v),*from=data(old),*to=data(new_part),*found;
    size_t n=strlen(from),m=strlen(to),count=0;
    if(!n) { LOSE(v); LOSE(old); LOSE(new_part); fail("אין להחליף מילתא ריקה"); }
    for(const char *p=s;(found=strstr(p,from));p=found+n) ++count;
    Value *result=alloc_value(grow(strlen(s)-count*n+1,count,m),0);
    char *out=data(result);
    for(;(found=strstr(s,from));s=found+n) {
        memcpy(out,s,(size_t)(found-s));
        out+=found-s;
        memcpy(out,to,m);
        out+=m;
    }
    memcpy(out,s,strlen(s)+1);
    sugya_release(v);
    sugya_release(old);
    sugya_release(new_part);
    return result;
}
Value *sugya_text_trim(Value *v) {
    // ASCII whitespace only, so the result does not depend on the locale.
    const char *space=" \t\n\r\v\f",*s=data(v);
    s+=strspn(s,space);
    size_t n=strlen(s);
    while(n && strchr(space,s[n-1])) --n;
    Value *result=new_text(s,n);
    sugya_release(v);
    return result;
}
Value *sugya_text_reverse(Value *v) {
    const char *s=data(v);
    size_t n=strlen(s);
    Value *result=alloc_value(n+1,0);
    char *out=data(result)+n;
    while(*s) {
        const char *next=next_character(s);
        out-=next-s;
        memcpy(out,s,(size_t)(next-s));
        s=next;
    }
    sugya_release(v);
    return result;
}
Value *sugya_text_repeat(Value *v,long long count) {
    if(count<0) { LOSE(v); fail("מספר חזרות שלילי"); }
    size_t n=strlen(data(v));
    if(!n) return v;
    if((unsigned long long)count>SIZE_MAX/2) sugya_die("אין די זיכרון");
    Value *result=alloc_value(grow(1,(size_t)count,n),0);
    for(long long i=0;i<count;++i) memcpy(data(result)+(size_t)i*n,data(v),n);
    sugya_release(v);
    return result;
}
long long sugya_text_number(Value *v) {
    long long n;
    if(!parse_number(data(v),&n)) { LOSE(v); fail("המילתא אינה מספר שלם"); }
    sugya_release(v);
    return n;
}
// A character, of the type אות, is its code point.
static long long decode(const char *text) {
    const unsigned char *s=(const unsigned char*)text;
    long long code=*s;
    int more=code>=0xF0?3:code>=0xE0?2:code>=0xC0?1:0;
    if(more) code&=0x3F>>more;
    for(int i=1;i<=more && s[i];++i) code=code<<6|(s[i]&0x3F);
    return code;
}
// אות("א"): the character of a text of one character.
long long sugya_text_code(Value *v) {
    const char *s=data(v);
    if(!*s || *next_character(s)) { LOSE(v); fail("אות צריך מילתא של אות אחת"); }
    long long code=decode(s);
    sugya_release(v);
    return code;
}
// ש.אות(נ): the character at a position.
long long sugya_text_code_at(Value *v,long long i) {
    const char *s=data(v);
    long long length=characters(s,s+strlen(s));
    if(i<0 || i>=length) {
        char message[128];
        snprintf(message,sizeof message,"מקום %lld מחוץ למילתא שאורכה %lld",i,length);
        LOSE(v);
        fail(message);
    }
    while(i--) s=next_character(s);
    long long code=decode(s);
    sugya_release(v);
    return code;
}
// אות(65): the character of a code point.
long long sugya_character(long long code) {
    if(code<=0 || code>0x10FFFF || (code>=0xD800 && code<=0xDFFF)) {
        char message[96];
        snprintf(message,sizeof message,"%lld אינו קוד של אות",code);
        fail(message);
    }
    return code;
}
// The text of a character, to join or print it.
Value *sugya_text_character(long long code) {
    char s[4];
    if(!code) return new_text("",0);
    if(code<0 || code>0x10FFFF) code=0xFFFD;
    size_t n=code<0x80?1:code<0x800?2:code<0x10000?3:4;
    if(n==1) s[0]=(char)code;
    else {
        for(size_t i=n-1;i>0;--i,code>>=6) s[i]=(char)(0x80|(code&0x3F));
        s[0]=(char)((0xF00>>n)|code);
    }
    return new_text(s,n);
}
// A decimal number as JSON writes it, with optional whitespace around it, and an
// optional + before it. Unlike strtod alone, this does not depend on the locale and
// accepts neither hexadecimal nor inf and nan.
long long sugya_text_fraction(Value *v) {
    const char *s=data(v);
    while(isspace((unsigned char)*s)) ++s;
    char digits[400];
    size_t n=0;
    const char *p=s;
    int valid=1;
    if(*p=='+' || *p=='-') { if(*p=='-') digits[n++]='-'; ++p; }
    if(!isdigit((unsigned char)*p)) valid=0;
    // Leading zeros are dropped, so that they cannot fill the buffer.
    while(*p=='0' && isdigit((unsigned char)p[1])) ++p;
    size_t whole=0;
    while(isdigit((unsigned char)*p)) { if(n<sizeof digits-40) digits[n++]=*p; ++whole; ++p; }
    if(*p=='.') {
        ++p;
        if(!isdigit((unsigned char)*p)) valid=0;
        if(n<sizeof digits-40) digits[n++]='.';
        while(isdigit((unsigned char)*p)) { if(n<sizeof digits-40) digits[n++]=*p; ++p; }
    }
    // Digits beyond the buffer change the result by less than its precision,
    // but a whole part that was cut must keep its size.
    long long scale=whole>sizeof digits-40?(long long)(whole-(sizeof digits-40)):0;
    if(*p=='e' || *p=='E') {
        ++p;
        int negative=*p=='-';
        if(*p=='+' || *p=='-') ++p;
        if(!isdigit((unsigned char)*p)) valid=0;
        long long e=0;
        while(isdigit((unsigned char)*p)) { if(e<100000) e=e*10+(*p-'0'); ++p; }
        scale+=negative?-e:e;
    }
    while(isspace((unsigned char)*p)) ++p;
    if(!valid || *p) { LOSE(v); fail("המילתא אינה מספר"); }
    snprintf(digits+n,40,"e%lld",scale);
    // strtod reads the point of the locale, which the program never changes from C.
    double value=strtod(digits,NULL);
    if(isinf(value)) { LOSE(v); fail("המספר גדול מדי"); }
    sugya_release(v);
    long long bits;
    memcpy(&bits,&value,sizeof bits);
    return bits;
}
// A map is an object of three arrays: its keys and values, in the order in which
// they were added, and a hash table. That table has a power of two places, each
// holding 0 or one more than a position in the other two.
enum { MAP_KEYS, MAP_VALUES, MAP_TABLE };
static Value *part(Value *m,int i){return (Value*)m->fields[i];}
Value *sugya_map_new(long long text_keys,long long counted) {
    Value *m=alloc_value(3*sizeof(intptr_t),7);
    m->fields[MAP_KEYS]=(intptr_t)sugya_array(0,text_keys);
    m->fields[MAP_VALUES]=(intptr_t)sugya_array(0,counted);
    m->fields[MAP_TABLE]=(intptr_t)sugya_array(8,0);
    return m;
}
static int text_keys(Value *m){return (part(m,MAP_KEYS)->mask&COUNTED_ITEMS)!=0;}
// The place of a key in the table, or the free place where it belongs.
static intptr_t *map_place(Value *m,intptr_t key) {
    int text=text_keys(m);
    uint64_t hash=1469598103934665603ULL;
    if(text) for(const char *s=data((Value*)key);*s;++s) hash=(hash^(unsigned char)*s)*1099511628211ULL;
    else hash=(uint64_t)key*0x9E3779B97F4A7C15ULL;
    hash^=hash>>32;
    size_t mask=(size_t)part(m,MAP_TABLE)->fields[0]-1,i=(size_t)hash&mask;
    intptr_t *table=items(part(m,MAP_TABLE)),*keys=items(part(m,MAP_KEYS));
    for(;table[i];i=(i+1)&mask) {
        intptr_t other=keys[table[i]-1];
        if(text?!strcmp(data((Value*)other),data((Value*)key)):other==key) break;
    }
    return table+i;
}
static void rebuild_table(Value *m,long long size) {
    sugya_release(part(m,MAP_TABLE));
    m->fields[MAP_TABLE]=(intptr_t)sugya_array(size,0);
    Value *keys=part(m,MAP_KEYS);
    for(intptr_t i=0;i<keys->fields[0];++i) *map_place(m,items(keys)[i])=i+1;
}
static void release_key(Value *m,intptr_t key){if(text_keys(m)) sugya_release((Value*)key);}
long long sugya_map_length(Value *m) {
    long long n=part(m,MAP_KEYS)->fields[0];
    sugya_release(m);
    return n;
}
long long sugya_map_contains(Value *m,intptr_t key) {
    long long found=*map_place(m,key)!=0;
    release_key(m,key);
    sugya_release(m);
    return found;
}
// Consumes the map and the key, but not the value at place.
static intptr_t take_value(Value *m,intptr_t key,intptr_t place) {
    Value *values=part(m,MAP_VALUES);
    intptr_t value=items(values)[place-1];
    if(values->mask&COUNTED_ITEMS) sugya_retain_maybe((Value*)value);
    release_key(m,key);
    sugya_release(m);
    return value;
}
intptr_t sugya_map_get(Value *m,intptr_t key) {
    intptr_t place=*map_place(m,key);
    if(!place) {
        Value *message=text_keys(m)?sugya_message("אין במילון מפתח %s",data((Value*)key)):
            sugya_message("אין במילון מפתח %lld",(long long)key);
        if(text_keys(m)) LOSE((Value*)key);
        LOSE(m);
        sugya_fail_text(message);
    }
    return take_value(m,key,place);
}
// The value of a key, or the other value if there is none.
intptr_t sugya_map_find(Value *m,intptr_t key,intptr_t other) {
    intptr_t place=*map_place(m,key);
    if(place) {
        if(part(m,MAP_VALUES)->mask&COUNTED_ITEMS) sugya_release((Value*)other);
        return take_value(m,key,place);
    }
    release_key(m,key);
    sugya_release(m);
    return other;
}
void sugya_map_set(Value *m,intptr_t key,intptr_t value) {
    Value *keys=part(m,MAP_KEYS),*values=part(m,MAP_VALUES);
    intptr_t *place=map_place(m,key);
    if(*place) {
        intptr_t *item=items(values)+*place-1,old=*item;
        *item=value;
        release_key(m,key);
        if(values->mask&COUNTED_ITEMS) sugya_release((Value*)old);
    } else {
        append(keys,key);
        append(values,value);
        *place=keys->fields[0];
        long long size=part(m,MAP_TABLE)->fields[0];
        if(keys->fields[0]>size/2) rebuild_table(m,size*2);
    }
    sugya_release(m);
}
// Remove an element and close the gap, returning what it held.
static intptr_t cut(Value *a,intptr_t i) {
    intptr_t *item=items(a)+i,old=*item;
    memmove(item,item+1,(size_t)(--a->fields[0]-i)*sizeof *item);
    return old;
}
// Whether the key was there. The order of the others remains, so this takes time
// in proportion to the size of the map.
long long sugya_map_remove(Value *m,intptr_t key) {
    intptr_t place=*map_place(m,key);
    release_key(m,key);
    if(place) {
        Value *values=part(m,MAP_VALUES);
        intptr_t old_key=cut(part(m,MAP_KEYS),place-1),old=cut(values,place-1);
        rebuild_table(m,part(m,MAP_TABLE)->fields[0]);
        release_key(m,old_key);
        if(values->mask&COUNTED_ITEMS) sugya_release((Value*)old);
    }
    sugya_release(m);
    return place!=0;
}
// A new array, so changing the map later does not change it.
Value *sugya_map_keys(Value *m) {
    Value *keys=part(m,MAP_KEYS),*result=sugya_array(0,text_keys(m));
    for(intptr_t i=0;i<keys->fields[0];++i) {
        intptr_t key=items(keys)[i];
        if(text_keys(m)) sugya_retain((Value*)key);
        append(result,key);
    }
    sugya_release(m);
    return result;
}

// An empty separator splits into characters.
Value *sugya_text_split(Value *v,Value *separator) {
    Value *result=sugya_array(0,1);
    const char *s=data(v),*by=data(separator),*found;
    size_t n=strlen(by);
    if(n) {
        for(;(found=strstr(s,by));s=found+n) append(result,(intptr_t)new_text(s,(size_t)(found-s)));
        append(result,(intptr_t)sugya_copy(s));
    } else while(*s) {
        const char *next=next_character(s);
        append(result,(intptr_t)new_text(s,(size_t)(next-s)));
        s=next;
    }
    sugya_release(v);
    sugya_release(separator);
    return result;
}
Value *sugya_text_join(Value *separator,Value *a) {
    size_t n=strlen(data(separator)),total=1;
    for(intptr_t i=0;i<a->fields[0];++i) {
        total=grow(total,1,strlen(data((Value*)items(a)[i])));
        if(i) total=grow(total,1,n);
    }
    Value *result=alloc_value(total,0);
    char *out=data(result);
    for(intptr_t i=0;i<a->fields[0];++i) {
        const char *s=data((Value*)items(a)[i]);
        size_t m=strlen(s);
        if(i) { memcpy(out,data(separator),n); out+=n; }
        memcpy(out,s,m);
        out+=m;
    }
    sugya_release(separator);
    sugya_release(a);
    return result;
}

// The functions of חושבנא. There are only integers, so a constant is given as a
// multiple of its argument. Results that do not fit stop the program.
static long long multiply(long long a,long long b) {
    long long product=(long long)((unsigned long long)a*(unsigned long long)b);
    if((a==-1 && b==LLONG_MIN) || (b==-1 && a==LLONG_MIN) ||
       (b && b!=-1 && product/b!=a)) fail("גלישה בחשבון");
    return product;
}
// The nearest integer, with halves away from zero.
static long long rounded(double x) {
    if(!(x>-9223372036854775808.0 && x<9223372036854775808.0)) fail("גלישה בחשבון");
    return llround(x);
}
// Sukkah 8a: whatever is three handbreadths around is one handbreadth across.
long long sugya_math_pi(long long n){return multiply(n,3);}
// Sukkah 8a: a cubit in the square is a cubit and two fifths in the diagonal.
long long sugya_math_diagonal(long long n) {
    long long rest=n%5*7,whole=multiply(n/5,7);
    rest=(rest+(rest<0?-2:2))/5;
    if(rest>0?whole>LLONG_MAX-rest:whole<LLONG_MIN-rest) fail("גלישה בחשבון");
    return whole+rest;
}
long long sugya_math_euler(long long n){return rounded((double)n*2.718281828459045235);}

// SplitMix64. Good for games and simulations, but not for secrets.
static unsigned long long random_state;
static int random_ready;
long long sugya_math_seed(long long n) {
    random_state=(unsigned long long)n;
    random_ready=1;
    return n;
}
static unsigned long long random_bits(void) {
    if(!random_ready) {
        struct timespec now={0};
        timespec_get(&now,TIME_UTC);
        sugya_math_seed((long long)((unsigned long long)now.tv_sec*1000000007ULL
            ^(unsigned long long)now.tv_nsec<<20^(unsigned long long)(uintptr_t)&now));
    }
    unsigned long long x=random_state+=0x9E3779B97F4A7C15ULL;
    x=(x^x>>30)*0xBF58476D1CE4E5B9ULL;
    x=(x^x>>27)*0x94D049BB133111EBULL;
    return x^x>>31;
}
// Both ends are possible.
long long sugya_math_random(long long low,long long high) {
    if(low>high) fail("המזער גדול מן המרב");
    unsigned long long count=(unsigned long long)high-(unsigned long long)low+1,x=random_bits();
    if(!count) return (long long)x; // every integer
    // Skip the first few values, which would make some results more likely.
    while(x<(0-count)%count) x=random_bits();
    return (long long)((unsigned long long)low+x%count);
}

long long sugya_math_absolute(long long n){return n<0?multiply(n,-1):n;}
long long sugya_math_minimum(long long a,long long b){return a<b?a:b;}
long long sugya_math_maximum(long long a,long long b){return a>b?a:b;}
long long sugya_math_power(long long base,long long exponent) {
    if(exponent<0) fail("מעריך שלילי");
    long long result=1;
    while(exponent) {
        if(exponent&1) result=multiply(result,base);
        exponent>>=1;
        if(exponent) base=multiply(base,base);
    }
    return result;
}
// Rounded down. The estimate is corrected, since a double holds only 53 bits.
long long sugya_math_root(long long n) {
    if(n<0) fail("אין שורש למספר שלילי");
    if(!n) return 0;
    long long root=(long long)sqrt((double)n);
    while(root>n/root) --root;
    while(root+1<=n/(root+1)) ++root;
    return root;
}
// Rounded down.
long long sugya_math_logarithm(long long n,long long base) {
    if(n<1 || base<2) fail("לוג צריך מספר חיובי ובסיס של 2 לפחות");
    long long result=0;
    while(n>=base) { n/=base; ++result; }
    return result;
}
long long sugya_math_divisor(long long a,long long b) {
    while(b) {
        long long rest=b==-1?0:a%b;
        a=b;
        b=rest;
    }
    return sugya_math_absolute(a);
}
long long sugya_math_multiple(long long a,long long b) {
    if(!a || !b) return 0;
    return sugya_math_absolute(multiply(a/sugya_math_divisor(a,b),b));
}
long long sugya_math_factorial(long long n) {
    if(n<0) fail("אין עצרת למספר שלילי");
    long long result=1;
    for(long long i=2;i<=n;++i) result=multiply(result,i);
    return result;
}
long long sugya_math_prime(long long n) {
    if(n<4) return n>1;
    if(n%2==0 || n%3==0) return 0;
    for(long long i=5;i<=n/i;i+=6) if(n%i==0 || n%(i+2)==0) return 0;
    return 1;
}
// Degrees are reduced to a quarter circle, so that symmetric angles agree and
// the exact values 0, 1/2 and 1 stay exact.
static double sine(long long degrees) {
    degrees%=360;
    if(degrees<0) degrees+=360;
    if(degrees>=180) return -sine(degrees-180);
    if(degrees>90) degrees=180-degrees;
    if(degrees==30) return 0.5;
    if(degrees==90) return 1;
    return sin((double)degrees*3.14159265358979323846/180);
}
long long sugya_math_sine(long long degrees,long long radius){return rounded(sine(degrees)*(double)radius);}
long long sugya_math_cosine(long long degrees,long long radius){return sugya_math_sine(degrees%360+90,radius);}

// Typed numbers, with the kinds of sugya.cpp. The compiler emits instructions for
// most operations, and calls these for the rest. Each value takes 64 bits: a float
// has its bits in the low half, עשרוני counts millionths, and קבוע counts units of
// 2^-32. מנינא wraps around on overflow, and every other whole number stops the program.
enum { NUM_INTEGER=1,NUM_NATURAL,NUM_SHORT,NUM_LONG,NUM_FLOAT,NUM_DOUBLE,NUM_DECIMAL,NUM_FIXED,NUM_INT };
#define MILLION 1000000LL
#define FIXED_ONE (1LL<<32)

long long sugya_numeric_overflow(long long kind) {
    static const char *const names[]={"","מנינא","טבעי","קצר","ארוך","צף","כפול","עשרוני","קבוע","שלם"};
    char message[64];
    snprintf(message,sizeof message,"גלישה במספר %s",names[kind]);
    fail(message);
    return 0;
}
static long long float_bits(float value) {
    unsigned int bits;
    memcpy(&bits,&value,sizeof value);
    return bits;
}
static float float_value(long long bits) {
    unsigned int low=(unsigned int)bits;
    float value;
    memcpy(&value,&low,sizeof value);
    return value;
}
static long long double_bits(double value) {
    long long bits;
    memcpy(&bits,&value,sizeof value);
    return bits;
}
static double double_value(long long bits) {
    double value;
    memcpy(&value,&bits,sizeof value);
    return value;
}
static unsigned long long magnitude(long long value) {
    return value<0?0-(unsigned long long)value:(unsigned long long)value;
}
// a*b/c with a 128-bit product, to the nearest integer with halves away from zero.
static long long scale(long long a,long long b,long long c,long long kind) {
    unsigned long long x=magnitude(a),y=magnitude(b),d=magnitude(c);
    unsigned long long x0=x&0xffffffff,x1=x>>32,y0=y&0xffffffff,y1=y>>32;
    unsigned long long low=x0*y0,middle=x1*y0+(low>>32),cross=x0*y1+(middle&0xffffffff);
    unsigned long long high=x1*y1+(middle>>32)+(cross>>32);
    int negative=(a<0)^(b<0)^(c<0);
    low=(cross<<32)|(low&0xffffffff);
    if(high>=d) return sugya_numeric_overflow(kind);
    // From here on, high is the remainder.
    unsigned long long quotient=0;
    if(!high) { quotient=low/d; high=low%d; }
    else {
#ifdef __SIZEOF_INT128__
        unsigned __int128 product=(unsigned __int128)high<<64|low;
        quotient=(unsigned long long)(product/d);
        high=low-quotient*d;
#else
        for(int i=63;i>=0;--i) {
            unsigned long long carry=high>>63;
            high=high<<1|(low>>i&1);
            if(carry || high>=d) { high-=d; quotient|=1ULL<<i; }
        }
#endif
    }
    unsigned long long limit=(unsigned long long)LLONG_MAX+(unsigned long long)negative;
    if(quotient>limit || (high>=d-high && quotient++==limit)) return sugya_numeric_overflow(kind);
    return (long long)(negative?0-quotient:quotient);
}
// The operators without instructions of their own: 0 is *, 1 is / and 2 is %.
long long sugya_numeric_binary(long long left,long long right,long long kind,long long op) {
    if(kind==NUM_FLOAT) return float_bits(fmodf(float_value(left),float_value(right)));
    if(kind==NUM_DOUBLE) return double_bits(fmod(double_value(left),double_value(right)));
    long long one=kind==NUM_DECIMAL?MILLION:FIXED_ONE;
    if(op==0) return scale(left,right,one,kind);
    if(!right) fail("חלוקה באפס");
    return scale(left,one,right,kind);
}
long long sugya_numeric_convert(long long value,long long from,long long to) {
    int floating=from==NUM_FLOAT || from==NUM_DOUBLE;
    double real=from==NUM_FLOAT?(double)float_value(value):from==NUM_DOUBLE?double_value(value):0;
    long long one=from==NUM_DECIMAL?MILLION:from==NUM_FIXED?FIXED_ONE:1;
    if(to==NUM_FLOAT || to==NUM_DOUBLE) {
        if(to==NUM_FLOAT && from==NUM_NATURAL) return float_bits((float)(unsigned long long)value);
        if(!floating) real=from==NUM_NATURAL?(double)(unsigned long long)value:(double)value/(double)one;
        return to==NUM_FLOAT?float_bits((float)real):double_bits(real);
    }
    if(to==NUM_DECIMAL || to==NUM_FIXED) {
        long long target=to==NUM_DECIMAL?MILLION:FIXED_ONE;
        if(floating) {
            real=round(real*(double)target);
            if(!(real>=-9223372036854775808.0 && real<9223372036854775808.0)) return sugya_numeric_overflow(to);
            return (long long)real;
        }
        if(from==NUM_NATURAL && value<0) return sugya_numeric_overflow(to);
        return scale(value,target,one,to);
    }
    // To a whole number, dropping any fraction.
    if(floating) {
        real=trunc(real);
        if(to==NUM_NATURAL) {
            if(!(real>=0 && real<18446744073709551616.0)) return sugya_numeric_overflow(to);
            return (long long)(unsigned long long)real;
        }
        if(!(real>=-9223372036854775808.0 && real<9223372036854775808.0)) return sugya_numeric_overflow(to);
        value=(long long)real;
    } else value/=one;
    if((value<0 && (from==NUM_NATURAL)!=(to==NUM_NATURAL)) ||
       (to==NUM_SHORT && (value<-32768 || value>32767)) ||
       (to==NUM_INT && (value<-2147483647-1 || value>2147483647))) return sugya_numeric_overflow(to);
    return value;
}
// A fraction of the given number of digits, without zeros at its end.
static void write_fraction(char *out,size_t size,int negative,unsigned long long whole,unsigned long long fraction,int digits) {
    int n=snprintf(out,size,"%s%llu",negative?"-":"",whole);
    if(!fraction) return;
    n+=snprintf(out+n,size-(size_t)n,".%0*llu",digits,fraction);
    while(out[n-1]=='0') out[--n]=0;
}
static void write_number(char *out,size_t size,long long value,long long kind) {
    unsigned long long size_of=magnitude(value);
    if(kind==NUM_FLOAT || kind==NUM_DOUBLE) {
        // Enough digits to read back as the same value. %g drops zeros at the end.
        double real=kind==NUM_FLOAT?(double)float_value(value):double_value(value);
        for(int digits=kind==NUM_FLOAT?6:15;digits<=17;++digits) {
            snprintf(out,size,"%.*g",digits,real);
            if(kind==NUM_FLOAT?strtof(out,NULL)==(float)real:strtod(out,NULL)==real) break;
        }
    } else if(kind==NUM_DECIMAL) write_fraction(out,size,value<0,size_of/MILLION,size_of%MILLION,6);
    else if(kind==NUM_FIXED) {
        // Nine digits tell apart all values, up to the last bit.
        unsigned long long whole=size_of>>32,fraction=((size_of&0xffffffff)*1000000000+(1ULL<<31))>>32;
        if(fraction==1000000000) { ++whole; fraction=0; }
        write_fraction(out,size,value<0 && (whole || fraction),whole,fraction,9);
    } else if(kind==NUM_NATURAL) snprintf(out,size,"%llu",(unsigned long long)value);
    else snprintf(out,size,"%lld",value);
}
Value *sugya_numeric_text(long long value,long long kind) {
    char text[64];
    write_number(text,sizeof text,value,kind);
    return sugya_copy(text);
}
void sugya_print_numeric(long long value,long long kind) {
    char text[64];
    write_number(text,sizeof text,value,kind);
    puts(text);
}

static Value *complex_value(double real,double imaginary) {
    Value *value=sugya_object(2,0);
    value->fields[0]=double_bits(real);
    value->fields[1]=double_bits(imaginary);
    return value;
}
Value *sugya_math_complex(long long real,long long imaginary) {
    return complex_value(double_value(real),double_value(imaginary));
}
// These consume their arguments, as the other functions do.
static long long complex_part(Value *value,int part) {
    long long bits=value->fields[part];
    sugya_release(value);
    return bits;
}
long long sugya_math_complex_real(Value *value){return complex_part(value,0);}
long long sugya_math_complex_imaginary(Value *value){return complex_part(value,1);}
static Value *complex_operation(Value *a,Value *b,char op) {
    double ar=double_value(a->fields[0]),ai=double_value(a->fields[1]);
    double br=double_value(b->fields[0]),bi=double_value(b->fields[1]);
    sugya_release(a);
    sugya_release(b);
    if(op=='+') return complex_value(ar+br,ai+bi);
    if(op=='-') return complex_value(ar-br,ai-bi);
    if(op=='*') return complex_value(ar*br-ai*bi,ar*bi+ai*br);
    if(br==0 && bi==0) { LOSE(a); LOSE(b); fail("חלוקה במרוכב אפס"); }
    // Divide by the larger part first, so that its square cannot overflow.
    if(fabs(br)>=fabs(bi)) {
        double ratio=bi/br,denominator=br+bi*ratio;
        return complex_value((ar+ai*ratio)/denominator,(ai-ar*ratio)/denominator);
    }
    double ratio=br/bi,denominator=br*ratio+bi;
    return complex_value((ar*ratio+ai)/denominator,(ai*ratio-ar)/denominator);
}
Value *sugya_math_complex_add(Value *a,Value *b){return complex_operation(a,b,'+');}
Value *sugya_math_complex_subtract(Value *a,Value *b){return complex_operation(a,b,'-');}
Value *sugya_math_complex_multiply(Value *a,Value *b){return complex_operation(a,b,'*');}
Value *sugya_math_complex_divide(Value *a,Value *b){return complex_operation(a,b,'/');}
// An angle is in degrees. Whole degrees use sine, whose main values are exact.
Value *sugya_math_complex_polar(long long size,long long angle) {
    double length=double_value(size),degrees=fmod(double_value(angle),360);
    if(degrees==trunc(degrees)) {
        long long whole=(long long)degrees;
        return complex_value(length*sine(whole+90),length*sine(whole));
    }
    double radians=degrees*3.14159265358979323846/180;
    return complex_value(length*cos(radians),length*sin(radians));
}
Value *sugya_math_complex_conjugate(Value *value) {
    double real=double_value(value->fields[0]),imaginary=double_value(value->fields[1]);
    sugya_release(value);
    return complex_value(real,-imaginary);
}
long long sugya_math_complex_magnitude(Value *value) {
    double real=double_value(value->fields[0]),imaginary=double_value(value->fields[1]);
    sugya_release(value);
    return double_bits(hypot(real,imaginary));
}
// From -180 to 180.
long long sugya_math_complex_angle(Value *value) {
    double real=double_value(value->fields[0]),imaginary=double_value(value->fields[1]);
    sugya_release(value);
    // Adding 0 turns -0 into 0, which would give -180 instead of 180.
    return double_bits(atan2(imaginary+0.0,real+0.0)*180/3.14159265358979323846);
}
long long sugya_math_complex_equal(Value *a,Value *b) {
    int equal=double_value(a->fields[0])==double_value(b->fields[0]) &&
              double_value(a->fields[1])==double_value(b->fields[1]);
    sugya_release(a);
    sugya_release(b);
    return equal;
}
// Repeated squaring, so that whole parts give whole results.
Value *sugya_math_complex_power(Value *base,long long exponent) {
    Value *result=complex_value(1,0);
    for(unsigned long long left=magnitude(exponent);left;) {
        if(left&1) result=complex_operation(result,sugya_retain(base),'*');
        left>>=1;
        if(left) base=complex_operation(sugya_retain(base),base,'*');
    }
    sugya_release(base);
    return exponent<0?complex_operation(complex_value(1,0),result,'/'):result;
}
// The root whose real part is not negative.
Value *sugya_math_complex_root(Value *value) {
    double real=double_value(value->fields[0]),imaginary=double_value(value->fields[1]);
    sugya_release(value);
    if(real==0 && imaginary==0) return complex_value(0,0);
    double part=sqrt(fabs(real)/2+hypot(real,imaginary)/2),other=fabs(imaginary)/(2*part);
    if(real>=0) return complex_value(part,imaginary<0?-other:other);
    return complex_value(other,imaginary<0?-part:part);
}
// For example 3+4i. A part that is -0 is written as 0.
Value *sugya_math_complex_text(Value *value) {
    double real=double_value(value->fields[0])+0.0,imaginary=double_value(value->fields[1])+0.0;
    char first[32],second[32],text[72];
    sugya_release(value);
    write_number(first,sizeof first,double_bits(real),NUM_DOUBLE);
    write_number(second,sizeof second,double_bits(imaginary),NUM_DOUBLE);
    snprintf(text,sizeof text,"%s%s%si",first,second[0]=='-'?"":"+",second);
    return sugya_copy(text);
}

// The fast Fourier transform. real[] and imaginary[] hold the values, and each
// function replaces them with the result.
//
// The point on the unit circle after k of n equal steps. It is reduced to an eighth
// of the circle, so that the quarters are exact and symmetric points agree.
static void circle_point(long long k,long long n,double *x,double *y) {
    long long quarter=4*k/n,rest=4*k%n,nearest=2*rest>n?n-rest:rest;
    double angle=(double)nearest/(double)n*(3.14159265358979323846/2);
    double wide=cos(angle),high=2*nearest==n?wide:sin(angle);
    if(nearest!=rest) { double swap=wide; wide=high; high=swap; }
    if(quarter&1) { double swap=wide; wide=-high; high=swap; }
    *x=quarter&2?-wide:wide;
    *y=quarter&2?-high:high;
}
// For a power of two: Cooley and Tukey, in place.
static void transform_halves(double *real,double *imaginary,long long n) {
    for(long long i=1,j=0;i<n;++i) {
        long long bit=n>>1;
        for(;j&bit;bit>>=1) j^=bit;
        j|=bit;
        if(i<j) {
            double swap=real[i]; real[i]=real[j]; real[j]=swap;
            swap=imaginary[i]; imaginary[i]=imaginary[j]; imaginary[j]=swap;
        }
    }
    double *x=zeroed((size_t)n,sizeof *x),*y=zeroed((size_t)n,sizeof *y);
    for(long long k=0;k<n/2;++k) circle_point(k,n,x+k,y+k);
    for(long long half=1;half<n;half*=2)
        for(long long start=0;start<n;start+=2*half)
            for(long long k=0;k<half;++k) {
                long long a=start+k,b=a+half,step=k*(n/(2*half));
                double r=real[b]*x[step]+imaginary[b]*y[step];
                double i=imaginary[b]*x[step]-real[b]*y[step];
                real[b]=real[a]-r; imaginary[b]=imaginary[a]-i;
                real[a]+=r; imaginary[a]+=i;
            }
    discard(x);
    discard(y);
}
// For any length: Bluestein, who turns it into a product of two transforms whose
// length is a power of two.
static void transform(double *real,double *imaginary,long long n) {
    if(n<2) return;
    if(!(n&(n-1))) { transform_halves(real,imaginary,n); return; }
    long long size=1;
    while(size<2*n-1) size*=2;
    double *x=zeroed((size_t)n,sizeof *x),*y=zeroed((size_t)n,sizeof *y);
    double *ar=zeroed((size_t)size,sizeof *ar),*ai=zeroed((size_t)size,sizeof *ai);
    double *br=zeroed((size_t)size,sizeof *br),*bi=zeroed((size_t)size,sizeof *bi);
    for(long long k=0,square=0;k<n;++k) {
        circle_point(square,2*n,x+k,y+k); // square is k*k, around the circle
        square=(square+2*k+1)%(2*n);
        ar[k]=real[k]*x[k]+imaginary[k]*y[k];
        ai[k]=imaginary[k]*x[k]-real[k]*y[k];
        br[k]=x[k]; bi[k]=y[k];
        if(k) { br[size-k]=x[k]; bi[size-k]=y[k]; }
    }
    transform_halves(ar,ai,size);
    transform_halves(br,bi,size);
    // Exchanging the two parts before and after makes this transform go back.
    for(long long k=0;k<size;++k) {
        double r=ar[k]*br[k]-ai[k]*bi[k],i=ar[k]*bi[k]+ai[k]*br[k];
        ar[k]=i; ai[k]=r;
    }
    transform_halves(ar,ai,size);
    for(long long k=0;k<n;++k) {
        double r=ai[k]/(double)size,i=ar[k]/(double)size;
        real[k]=r*x[k]+i*y[k];
        imaginary[k]=i*x[k]-r*y[k];
    }
    discard(x); discard(y);
    discard(ar); discard(ai);
    discard(br); discard(bi);
}
// kind is that of the elements, or 0 if they are complex.
static Value *transformed(Value *a,int kind,int back) {
    long long n=(long long)a->fields[0];
    double *real=zeroed((size_t)n+1,sizeof *real),*imaginary=zeroed((size_t)n+1,sizeof *imaginary);
    for(long long i=0;i<n;++i) {
        intptr_t item=items(a)[i];
        if(kind) real[i]=kind==NUM_DOUBLE?double_value(item):(double)item;
        else {
            real[i]=double_value(((Value*)item)->fields[0]);
            imaginary[i]=double_value(((Value*)item)->fields[1]);
        }
    }
    sugya_release(a);
    if(back) transform(imaginary,real,n);
    else transform(real,imaginary,n);
    double parts=back?(double)n:1;
    Value *result=sugya_array(0,1);
    for(long long i=0;i<n;++i) append(result,(intptr_t)complex_value(real[i]/parts,imaginary[i]/parts));
    discard(real);
    discard(imaginary);
    return result;
}
Value *sugya_math_transform(Value *a){return transformed(a,0,0);}
Value *sugya_math_transform_doubles(Value *a){return transformed(a,NUM_DOUBLE,0);}
Value *sugya_math_transform_integers(Value *a){return transformed(a,NUM_INTEGER,0);}
Value *sugya_math_transform_back(Value *a){return transformed(a,0,1);}

// Input, one byte at a time. A Windows console gives Hebrew only as UTF-16, so a
// line typed there is read as such and converted.
static int peeked=-2; // -2 if no byte is waiting
static int read_byte(void) {
#ifdef _WIN32
    static char typed[4*1024];
    static int length,position;
    HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode,count;
    if(GetConsoleMode(input,&mode)) {
        if(position==length) {
            static WCHAR wide[1024];
            static int kept; // half of a character that did not fit
            if(!ReadConsoleW(input,wide+kept,1024-kept,&count,NULL) || !count) return EOF;
            int units=kept+(int)count;
            if(wide[0]==26) return EOF; // Control-Z
            kept=units>1 && IS_HIGH_SURROGATE(wide[units-1]);
            length=WideCharToMultiByte(CP_UTF8,0,wide,units-kept,typed,sizeof typed,NULL,NULL);
            if(kept) wide[0]=wide[units-1];
            position=0;
            if(!length) return EOF;
        }
        return (unsigned char)typed[position++];
    }
#endif
    return getchar();
}
static int peek_byte(void) {
    if(peeked==-2) peeked=read_byte();
    return peeked;
}
static int next_byte(void) {
    int c=peek_byte();
    if(c!=EOF) peeked=-2;
    return c;
}
// Bytes that will become a text.
typedef struct { char *bytes; size_t length,capacity; } Buffer;
static void add_byte(Buffer *b,int c) {
    if(!c) { free(b->bytes); fail("תו אפס אינו יכול להיות במילתא"); }
    if(b->length==b->capacity) {
        if(b->capacity>SIZE_MAX/4) sugya_die("אין די זיכרון");
        b->capacity=b->capacity?b->capacity*2:128;
        b->bytes=realloc(b->bytes,b->capacity);
        if(!b->bytes) sugya_die("אין די זיכרון");
    }
    b->bytes[b->length++]=(char)c;
}
static Value *buffer_text(Buffer *b) {
    Value *v=new_text(b->length?b->bytes:"",b->length);
    free(b->bytes);
    return v;
}
long long sugya_world_more(void){fflush(stdout);return peek_byte()!=EOF;}
// One line without its end.
Value *sugya_world_line(void) {
    Buffer b={0};
    int c;
    if(!sugya_world_more()) fail("אין עוד קלט");
    while((c=next_byte())!=EOF && c!='\n') add_byte(&b,c);
    if(b.length && b.bytes[b.length-1]=='\r') --b.length;
    return buffer_text(&b);
}
long long sugya_read(void) {
    long long n=0;
    int valid=0;
    if(sugya_world_more()) {
        Value *line=sugya_world_line();
        valid=parse_number(data(line),&n);
        sugya_release(line);
    }
    if(!valid) fail("נדרש מספר שלם");
    return n;
}

#ifdef _WIN32
// Windows takes and gives names as UTF-16.
static WCHAR *wide_text(const char *s) {
    int n=MultiByteToWideChar(CP_UTF8,0,s,-1,NULL,0);
    WCHAR *w=n?malloc((size_t)n*sizeof *w):NULL;
    if(!w) sugya_die("אין די זיכרון");
    MultiByteToWideChar(CP_UTF8,0,s,-1,w,n);
    return w;
}
static Value *from_wide(const WCHAR *w) {
    int n=WideCharToMultiByte(CP_UTF8,0,w,-1,NULL,0,NULL,NULL);
    if(!n) sugya_die("אין די זיכרון");
    Value *v=alloc_value((size_t)n,0);
    WideCharToMultiByte(CP_UTF8,0,w,-1,data(v),n,NULL,NULL);
    return v;
}
#endif
// The arguments of the program, without its own name.
Value *sugya_world_arguments(void) {
    Value *result=sugya_array(0,1);
#ifdef _WIN32
    int count;
    WCHAR **values=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!values) sugya_die("אין די זיכרון");
    for(int i=1;i<count;++i) append(result,(intptr_t)from_wide(values[i]));
    LocalFree(values);
#elif defined(__APPLE__)
    char **values=*_NSGetArgv();
    for(int i=1;i<*_NSGetArgc();++i) append(result,(intptr_t)sugya_copy(values[i]));
#else
    // Each argument in this file ends with a zero byte.
    FILE *f=fopen("/proc/self/cmdline","rb");
    if(!f) fail("אין גישה לארגומנטים");
    Buffer b={0};
    int c,first=1;
    while((c=getc(f))!=EOF) {
        if(c) { add_byte(&b,c); continue; }
        Value *v=buffer_text(&b);
        b=(Buffer){0};
        if(first) sugya_release(v); else append(result,(intptr_t)v);
        first=0;
    }
    free(b.bytes);
    fclose(f);
#endif
    return result;
}
// Empty if there is no such variable.
Value *sugya_world_variable(Value *name) {
#ifdef _WIN32
    WCHAR *w=wide_text(data(name)),*found=_wgetenv(w);
    Value *v=found?from_wide(found):sugya_copy("");
    free(w);
#else
    const char *found=getenv(data(name));
    Value *v=sugya_copy(found?found:"");
#endif
    sugya_release(name);
    return v;
}
// Milliseconds since the start of 1970.
long long sugya_world_time(void) {
#ifdef _WIN32
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    // Windows counts tenths of a microsecond since 1601.
    return (long long)((((unsigned long long)t.dwHighDateTime<<32|t.dwLowDateTime)-116444736000000000ULL)/10000);
#else
    struct timeval t;
    gettimeofday(&t,NULL);
    return (long long)t.tv_sec*1000+t.tv_usec/1000;
#endif
}
long long sugya_world_error(Value *v) {
    utf8_console();
    fflush(stdout);
    fprintf(stderr,"%s\n",data(v));
    sugya_release(v);
    return 0;
}
long long sugya_world_exit(long long status) {
    if(status<0 || status>255) fail("קוד הסיום צריך להיות בין 0 ל־255");
    exit((int)status);
}

static void file_fail(const char *action,Value *path) {
    Value *message=sugya_message("%s %s (%s)",action,data(path),strerror(errno));
    LOSE(path);
    sugya_fail_text(message);
}
static FILE *open_file(Value *path,const char *mode) {
#ifdef _WIN32
    WCHAR *name=wide_text(data(path)),*how=wide_text(mode);
    FILE *f=_wfopen(name,how);
    free(name);
    free(how);
    return f;
#else
    return fopen(data(path),mode);
#endif
}
Value *sugya_file_read(Value *path) {
    static const char action[]="אין לקרוא את";
    FILE *f=open_file(path,"rb");
    if(!f) file_fail(action,path);
    Buffer b={0};
    int c;
    while((c=getc(f))!=EOF) {
        if(!c) { fclose(f); LOSE(path); }
        add_byte(&b,c);
    }
    if(ferror(f)) { int reason=errno; fclose(f); free(b.bytes); errno=reason; file_fail(action,path); }
    fclose(f);
    sugya_release(path);
    return buffer_text(&b);
}
static long long write_file(Value *path,Value *text,const char *mode) {
    static const char action[]="אין לכתוב את";
    FILE *f=open_file(path,mode);
    if(!f) { LOSE(text); file_fail(action,path); }
    size_t n=strlen(data(text));
    // A full disk may be reported only when the file is closed.
    int written=fwrite(data(text),1,n,f)==n;
    if(fclose(f) || !written) { LOSE(text); file_fail(action,path); }
    sugya_release(path);
    sugya_release(text);
    return 0;
}
long long sugya_file_write(Value *path,Value *text){return write_file(path,text,"wb");}
long long sugya_file_append(Value *path,Value *text){return write_file(path,text,"ab");}
long long sugya_file_exists(Value *path) {
#ifdef _WIN32
    WCHAR *name=wide_text(data(path));
    int found=GetFileAttributesW(name)!=INVALID_FILE_ATTRIBUTES;
    free(name);
#else
    struct stat status;
    int found=!stat(data(path),&status);
#endif
    sugya_release(path);
    return found;
}
// A file, but not a folder.
long long sugya_file_remove(Value *path) {
#ifdef _WIN32
    WCHAR *name=wide_text(data(path));
    int failed=_wunlink(name);
    free(name);
#else
    int failed=unlink(data(path));
#endif
    if(failed) file_fail("אין למחוק את",path);
    sugya_release(path);
    return 0;
}

void sugya_print(Value *v){utf8_console();puts(data(v));sugya_release(v);}

// Used by the ARM64 and Windows backends, since variadic calls differ between systems.
void sugya_print_number(long long n){printf("%lld\n",n);}
