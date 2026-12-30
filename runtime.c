#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>
#include <string.h>
#include <stddef.h>
#include <limits.h>
#include <math.h>
#include <time.h>

// Text is UTF-8. A Windows console needs to be told, and is restored at exit.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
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
#endif

void sugya_div_error(void) {
    utf8_console();
    fputs("קשיא: חלוקה באפס או גלישה בחלוקה\n", stderr);
    exit(1);
}

// Whether s holds one integer, with optional whitespace around it.
static int parse_number(const char *s,long long *n) {
    char *end;
    errno=0;
    *n=strtoll(s,&end,10);
    if(errno || end==s) return 0;
    while(isspace((unsigned char)*end)) ++end;
    return !*end;
}

long long sugya_read(void) {
    char buf[256];
    long long n;
    fflush(stdout);
    if (fgets(buf,sizeof buf,stdin) && (strchr(buf,'\n') || feof(stdin)) && parse_number(buf,&n))
        return n;
    utf8_console();
    fputs("קשיא: נדרש מספר שלם\n",stderr);
    exit(1);
}

#include <stdint.h>
// Strings, objects and arrays start with a reference count and a field mask.
// fields[1] keeps the layout portable to MSVC's C compiler.
typedef struct { size_t refs,mask; intptr_t fields[1]; } Value;
enum { VALUE_HEADER=offsetof(Value,fields) };
static Value *alloc_value(size_t bytes,size_t mask) {
    if(bytes>SIZE_MAX-VALUE_HEADER) abort();
    Value *v=calloc(1,VALUE_HEADER+bytes);
    if(!v) abort();
    v->refs=1; v->mask=mask;
    if(getenv("SUGYA_TRACE")) fprintf(stderr,"new %p refs=1\n",(void*)v);
    return v;
}
// An array is an object of three fields: length, capacity and a separate buffer,
// so that it can grow while references to it stay valid. These mask bits are
// beyond the 30 fields of a class, and beyond its number, which the compiler puts
// in the upper half of the mask to select methods.
#define FIELDS (((size_t)1<<30)-1)
#define ARRAY ((size_t)1<<(sizeof(size_t)*8-1))
#define COUNTED_ITEMS (ARRAY>>1)
static void free_items(Value *v);
static void fail(const char *message);
Value *sugya_copy(const char *s);
Value *sugya_object(size_t count,size_t mask){return alloc_value(count*8,mask);}
// Only an object field that בנה has not set yet is null.
Value *sugya_retain(Value *v) {
    if(!v) fail("שדה ללא ערך");
    if(v->refs==SIZE_MAX) abort();
    ++v->refs;
    if(getenv("SUGYA_TRACE")) fprintf(stderr,"retain %p refs=%zu\n",(void*)v,v->refs);
    return v;
}
void sugya_release(Value *v) {
    if(!v) return;
    --v->refs;
    if(getenv("SUGYA_TRACE")) fprintf(stderr,"release %p refs=%zu\n",(void*)v,v->refs);
    if(v->refs) return;
    if(v->mask&ARRAY) { free_items(v); free(v); return; }
    for(size_t bits=v->mask&FIELDS,i=0;bits;bits>>=1,++i)
        if(bits&1) sugya_release((Value*)v->fields[i]);
    free(v);
}
static void fail(const char *message) {
    utf8_console();
    fprintf(stderr,"קשיא: %s\n",message);
    exit(1);
}
// Check a new object after בנה, so that no other code meets a null field.
Value *sugya_ready(Value *v) {
    for(size_t bits=v->mask&FIELDS,i=0;bits;bits>>=1,++i)
        if((bits&1) && !v->fields[i]) fail("בנה לא נתן ערך לכל השדות");
    return v;
}
// For window.c.
void sugya_fail(const char *message){fail(message);}
static intptr_t *items(Value *v){return (intptr_t*)v->fields[2];}
static void free_items(Value *v) {
    if(v->mask&COUNTED_ITEMS)
        for(intptr_t i=0;i<v->fields[0];++i) sugya_release((Value*)items(v)[i]);
    free(items(v));
}
static void append(Value *a,intptr_t item) {
    if(a->fields[0]==a->fields[1]) {
        size_t capacity=a->fields[1]?(size_t)a->fields[1]*2:4;
        if(capacity>SIZE_MAX/2/sizeof(intptr_t)) fail("אין די זיכרון");
        intptr_t *grown=realloc(items(a),capacity*sizeof *grown);
        if(!grown) fail("אין די זיכרון");
        a->fields[1]=(intptr_t)capacity;
        a->fields[2]=(intptr_t)grown;
    }
    items(a)[a->fields[0]++]=item;
}
static intptr_t *item_at(Value *a,long long i) {
    if(i<0 || i>=a->fields[0]) {
        char message[128];
        snprintf(message,sizeof message,"מקום %lld מחוץ לסדרא שאורכה %lld",i,(long long)a->fields[0]);
        fail(message);
    }
    return items(a)+i;
}
Value *sugya_array(long long count,long long counted) {
    if(count<0) fail("אורך סדרא שלילי");
    if((unsigned long long)count>SIZE_MAX/2/sizeof(intptr_t)) fail("אין די זיכרון");
    Value *a=alloc_value(3*sizeof(intptr_t),ARRAY|(counted?COUNTED_ITEMS:0));
    if(!count) return a;
    intptr_t *buffer=calloc((size_t)count,sizeof *buffer);
    if(!buffer) fail("אין די זיכרון");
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
// The functions below consume the array or object, and any value given.
// A returned element is owned by the caller.
long long sugya_length(Value *a) {
    long long n=a->fields[0];
    sugya_release(a);
    return n;
}
long long sugya_add(Value *a,intptr_t item){append(a,item);return sugya_length(a);}
intptr_t sugya_pop(Value *a) {
    if(!a->fields[0]) fail("אין לשלוף מסדרא ריקה");
    intptr_t item=items(a)[--a->fields[0]];
    sugya_release(a);
    return item;
}
intptr_t sugya_get(Value *a,long long i) {
    intptr_t item=*item_at(a,i);
    if(a->mask&COUNTED_ITEMS) sugya_retain((Value*)item);
    sugya_release(a);
    return item;
}
void sugya_set(Value *a,long long i,intptr_t item) {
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
Value *sugya_join(intptr_t a,intptr_t b,int flags) {
    char l[32],r[32];
    if(!(flags&1)) snprintf(l,sizeof l,"%lld",(long long)a);
    if(!(flags&2)) snprintf(r,sizeof r,"%lld",(long long)b);
    char *x=flags&1?data((Value*)a):l,*y=flags&2?data((Value*)b):r;
    size_t m=strlen(x),n=strlen(y);
    if(m>=SIZE_MAX-n) abort();
    Value *v=alloc_value(m+n+1,0);
    memcpy(data(v),x,m);
    memcpy(data(v)+m,y,n+1);
    if(flags&1) sugya_release((Value*)a);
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
    if(bytes && count>(SIZE_MAX/2-total)/bytes) fail("אין די זיכרון");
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
    if(!n) fail("אין להחליף מילתא ריקה");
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
    if(count<0) fail("מספר חזרות שלילי");
    size_t n=strlen(data(v));
    if(!n) return v;
    if((unsigned long long)count>SIZE_MAX/2) fail("אין די זיכרון");
    Value *result=alloc_value(grow(1,(size_t)count,n),0);
    for(long long i=0;i<count;++i) memcpy(data(result)+(size_t)i*n,data(v),n);
    sugya_release(v);
    return result;
}
long long sugya_text_number(Value *v) {
    long long n;
    if(!parse_number(data(v),&n)) fail("המילתא אינה מספר שלם");
    sugya_release(v);
    return n;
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
    unsigned long long quotient=0;
    for(int i=63;i>=0;--i) {
        unsigned long long carry=high>>63;
        high=high<<1|(low>>i&1);
        if(carry || high>=d) { high-=d; quotient|=1ULL<<i; }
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
    if(br==0 && bi==0) fail("חלוקה במרוכב אפס");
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

void sugya_print(Value *v){utf8_console();puts(data(v));sugya_release(v);}

// Used by the ARM64 and Windows backends, since variadic calls differ between systems.
void sugya_print_number(long long n){printf("%lld\n",n);}
