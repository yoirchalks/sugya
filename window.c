// The כוותא built-in: one window whose contents the program paints itself.
// The launcher links this file, and the backend of the system, only into
// programs that use it.
//
// The program describes the whole window in every frame. This file keeps what
// must outlive a frame: input, focus, scroll positions and an open list.
//
// With SUGYA_WINDOW_SCRIPT set there is no window: input comes from the script,
// one command per frame, and the window closes at its end. DEVELOPMENT.md lists
// the commands.
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include "window.h"

// The layout of runtime.c. Arrays have a length, a capacity and a buffer.
typedef struct { size_t refs,mask; intptr_t fields[1]; } Value;
extern void sugya_release(Value *v);
extern void sugya_die(const char *message);
extern Value *sugya_copy(const char *s);
extern Value *sugya_array(long long count,long long counted);
extern Value *sugya_object(size_t count,size_t mask);
extern Value *sugya_retain(Value *v);
extern Value *sugya_extend(Value *a,intptr_t item);
// Only a program with async functions is linked with a window.c built this way. See
// async.c.
#ifdef SUGYA_ASYNC
extern double sugya_task_left(void);
extern void sugya_task_run(void);
extern void sugya_task_pause(double seconds);
#endif
static const char *text_of(Value *v) { return (const char*)v->fields; }
static intptr_t item_of(Value *a,long long i) { return ((intptr_t*)a->fields[2])[i]; }

// The compiler passes this for all four positions of an automatic component.
#define AUTOMATIC (-4611686018427387904LL)
enum { MARGIN=16, GAP=10, HEIGHT=34, BAR=10, FONT=16, OPTION=30 };
enum { BLUE=0x2967CD, DARK=0x141820, GRAY=0xAAB0BA, LIGHT=0xE3E6EB, WHITE=0xFFFFFF, SELECTED=0xB4D5FE };

static void *allocate(void *old,size_t count,size_t bytes) {
    if(count>SIZE_MAX/2/bytes) sugya_die("אין די זיכרון");
    void *p=realloc(old,count*bytes+1);
    if(!p) sugya_die("אין די זיכרון");
    return p;
}
static char *duplicate(const char *s,size_t n) {
    char *copy=allocate(NULL,n+1,1);
    memcpy(copy,s,n);
    copy[n]=0;
    return copy;
}
static double at_most(double a,double b) { return a<b?a:b; }
static double at_least(double a,double b) { return a>b?a:b; }
static double between(double v,double low,double high) { return at_least(low,at_most(v,high)); }
static Area area(double x,double y,double w,double h) { Area r={x,y,w,h}; return r; }
static Area inset(Area r,double d) { return area(r.x+d,r.y+d,at_least(0,r.w-2*d),at_least(0,r.h-2*d)); }

// ---- State ----

static int opened,started,closed,visible,settle,width,height;
static char *script;
static unsigned color;
static int right_first=1; // rows begin at the right
static double frames;     // per second, or 0 to wait for input
static double opened_at,last_frame,script_time;

// Input of the current frame. A click counts when the button is released, and
// only for a component in which it was also pressed.
typedef struct { double x,y; } Point;
static Point mouse,pressed;
static int down,went_down,went_up;
static double wheel;
static Event *inputs,*queue;
static size_t input_count,input_space,queue_count,queue_space;
static unsigned char held[KEY_COUNT],released[KEY_COUNT];
static unsigned char kept[KEY_COUNT]; // held by the script
static int holding; // the program saw a held key, so frames must follow
static int moved;

// Components are recognized between frames by a number: made from the position
// when the program chose it, and otherwise from the place in the layout.
typedef uint64_t Id;
static Id dragged; // holds the mouse until the button is released
static double grab;
static Id focus,*focusable;
static size_t focusable_count,focusable_space;
static size_t caret,anchor; // bytes in the focused text; between them is the selection
static double shift;        // horizontal scroll of the focused field
static int select_all;

typedef struct { Id id; double offset; } Scroll;
static Scroll *scrolls;
static size_t scroll_count,scroll_space;

static struct {
    Id id;
    int open,seen,chosen,over;
    long long choice,count;
    char **options;
    Area r;
    double offset;
} list;
static int swallow; // the press closed the list, and must not reach a component

typedef enum { COLUMN, FLOW, GRID } Kind;
typedef struct {
    Kind kind;
    Area area;                  // its height is not used
    double y,line,used;         // next position, line height and line width
    int cell,cells,filled,child;
    double *weights;
    Id id;
    int placed;                 // at a position chosen by the program
    int scrolls;
    Area view;
} Box;
static Box boxes[32];
static int depth;
static Area clips[33];
static int clip_count;
static int placing;
static Area placement;
static Id placement_id;
static Id component; // the one placed last

static Id mix(Id a,Id b) {
    a^=b+0x9E3779B97F4A7C15ULL+(a<<6)+(a>>2);
    a*=0xFF51AFD7ED558CCDULL;
    return a^a>>32;
}
static void need_window(void) { if(!opened) sugya_fail("יש לקרוא תחילה לכוותא.התחל"); }
static void check_size(double w,double h) { if(w<1 || h<1) sugya_fail("מידות רכיב לא חוקיות"); }
static void check_font(double size) { if(size<1 || size>1000) sugya_fail("גודל אות לא חוקי"); }

static double seconds(void) {
#ifdef _WIN32
    LARGE_INTEGER n,f;
    QueryPerformanceCounter(&n);
    QueryPerformanceFrequency(&f);
    return (double)n.QuadPart/(double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (double)t.tv_sec+(double)t.tv_nsec/1e9;
#endif
}

// ---- Positions ----

// Programs measure from the middle of the window, left and up, to the center of
// what they place. Inside this file, positions are from the top left corner.
static double middle_x(void) { return floor(width/2.0); }
static double middle_y(void) { return floor(height/2.0); }
static Area centered(long long left,long long up,double w,double h) {
    return area(floor(middle_x()-(double)left-w/2),floor(middle_y()-(double)up-h/2),w,h);
}

// ---- Input ----

void ui_event(const Event *e) {
    if(queue_count==queue_space) queue=allocate(queue,queue_space=queue_space*2+16,sizeof *queue);
    queue[queue_count++]=*e;
}
static void apply(const Event *e) {
    switch(e->type) {
        case EVENT_DOWN: mouse.x=e->x; mouse.y=e->y; pressed=mouse; down=went_down=1; break;
        case EVENT_UP: mouse.x=e->x; mouse.y=e->y; went_up=down; down=0; break;
        case EVENT_MOVE: mouse.x=e->x; mouse.y=e->y; break;
        case EVENT_WHEEL: wheel+=e->y; break;
        case EVENT_RESIZE: width=(int)between(e->x,1,10000); height=(int)between(e->y,1,10000); break;
        case EVENT_CLOSE: closed=1; break;
        case EVENT_BLUR: memset(held,0,sizeof held); break;
        case EVENT_KEY_UP:
            if(e->key>0 && e->key<KEY_COUNT) { released[e->key]=1; held[e->key]=0; }
            break;
        case EVENT_KEY: case EVENT_TEXT:
            if(input_count==input_space) inputs=allocate(inputs,input_space=input_space*2+16,sizeof *inputs);
            inputs[input_count]=*e;
            // With Command, macOS does not report when other keys are released.
            if(e->type==EVENT_KEY && e->key>0 && e->key<KEY_COUNT && !(e->mods&WITH_COMMAND)) {
                if(held[e->key]) inputs[input_count].mods|=WITH_REPEAT;
                held[e->key]=1;
            }
            ++input_count;
    }
}
// Each press or release needs a frame of its own.
static void apply_queue(void) {
    size_t i=0;
    while(i<queue_count) {
        apply(&queue[i++]);
        if(went_down || went_up) break;
    }
    queue_count-=i;
    memmove(queue,queue+i,queue_count*sizeof *queue);
}

// A key by the name that programs use, such as "ימין" or "פקודה+s".
static int parse_key(const char *name,int *mods) {
    static const struct { const char *name; int key; } names[]={
        {"ימין",KEY_RIGHT},{"שמאל",KEY_LEFT},{"מעלה",KEY_UP},{"מטה",KEY_DOWN},
        {"רווח",' '},{"כניסה",KEY_ENTER},{"ביטול",KEY_ESCAPE},{"מחיקה",KEY_BACKSPACE},
        {"טאב",KEY_TAB},{"התחלה",KEY_HOME},{"סיום",KEY_END}};
    const char *command="פקודה+",*shift_name="הזזה+";
    *mods=0;
    for(;;) {
        if(!strncmp(name,command,strlen(command))) { *mods|=WITH_COMMAND; name+=strlen(command); }
        else if(!strncmp(name,shift_name,strlen(shift_name))) { *mods|=WITH_SHIFT; name+=strlen(shift_name); }
        else break;
    }
    for(size_t i=0;i<sizeof names/sizeof *names;++i) if(!strcmp(name,names[i].name)) return names[i].key;
    if(name[0] && !name[1]) {
        if((name[0]>='a' && name[0]<='z') || (name[0]>='0' && name[0]<='9')) return name[0];
        if(name[0]>='A' && name[0]<='Z') return name[0]-'A'+'a';
    }
    sugya_fail("מקש לא מוכר");
    return 0;
}

static char *read_script(void) {
#ifdef _WIN32
    // getenv would lose Hebrew letters.
    DWORD n=GetEnvironmentVariableW(L"SUGYA_WINDOW_SCRIPT",NULL,0);
    if(!n) return NULL;
    WCHAR *wide=allocate(NULL,n,sizeof *wide);
    GetEnvironmentVariableW(L"SUGYA_WINDOW_SCRIPT",wide,n);
    char *s=allocate(NULL,n,4);
    WideCharToMultiByte(CP_UTF8,0,wide,-1,s,(int)n*4,NULL,NULL);
    free(wide);
    return s;
#else
    const char *s=getenv("SUGYA_WINDOW_SCRIPT");
    return s?duplicate(s,strlen(s)):NULL;
#endif
}
static const char *after(const char *command,const char *name) {
    size_t n=strlen(name);
    return strncmp(command,name,n)?NULL:command+n;
}
// Run one command of the script. Returns 0 at its end.
static int scripted_input(void) {
    static char *rest;
    static int release;
    Event e;
    memset(&e,0,sizeof e);
    e.x=mouse.x; e.y=mouse.y;
    memcpy(held,kept,sizeof held);
    if(release) { release=0; e.type=EVENT_UP; apply(&e); return 1; }
    if(!rest) rest=script;
    while(*rest) {
        char *command=rest+strspn(rest," \t\r\n"),*end=strchr(command,';');
        const char *value;
        double x=0,y=0;
        if(end) { *end=0; rest=end+1; } else rest=command+strlen(command);
        if(!*command) continue;
        if((value=after(command,"save "))) { ui_save(value); continue; }
        if((value=after(command,"type "))) {
            while(*value) {
                // Split between characters.
                size_t n=strlen(value);
                if(n>=sizeof e.text) {
                    n=sizeof e.text-1;
                    while(((unsigned char)value[n]&0xC0)==0x80) --n;
                }
                memcpy(e.text,value,n);
                e.text[n]=0;
                e.type=EVENT_TEXT;
                apply(&e);
                value+=n;
            }
            return 1;
        }
        if((value=after(command,"key "))) e.type=EVENT_KEY, e.key=parse_key(value,&e.mods);
        else if((value=after(command,"hold "))) e.type=EVENT_KEY, e.key=parse_key(value,&e.mods), kept[e.key]=1;
        else if((value=after(command,"let "))) e.type=EVENT_KEY_UP, e.key=parse_key(value,&e.mods), kept[e.key]=0;
        else if(!strcmp(command,"delete")) e.type=EVENT_KEY, e.key=KEY_BACKSPACE;
        else if(sscanf(command,"scroll %lf",&y)==1) e.type=EVENT_WHEEL, e.y=y;
        else if(sscanf(command,"wait %lf",&x)==1) {
            script_time+=x/1000;
#ifdef SUGYA_ASYNC
            sugya_task_pause(x/1000);
#endif
            return 1;
        }
        else if(sscanf(command,"resize %lf %lf",&x,&y)==2) e.type=EVENT_RESIZE, e.x=x, e.y=y;
        else if(sscanf(command,"click %lf %lf",&x,&y)==2) e.type=EVENT_DOWN, e.x=x, e.y=y, release=1;
        else if(sscanf(command,"press %lf %lf",&x,&y)==2) e.type=EVENT_DOWN, e.x=x, e.y=y;
        else if(sscanf(command,"release %lf %lf",&x,&y)==2) e.type=EVENT_UP, e.x=x, e.y=y;
        else if(sscanf(command,"move %lf %lf",&x,&y)==2) e.type=EVENT_MOVE, e.x=x, e.y=y;
        else sugya_fail("פקודה לא מוכרת ב־SUGYA_WINDOW_SCRIPT");
        apply(&e);
        return 1;
    }
    return 0;
}

static int contains(Area r,Point p) { return p.x>=r.x && p.y>=r.y && p.x<r.x+r.w && p.y<r.y+r.h; }
static int reachable(Point p) { return !clip_count || contains(clips[clip_count-1],p); }
static int over(Area r) { return !list.open && !swallow && contains(r,mouse) && reachable(mouse); }
static int clicked(Area r) { return went_up && over(r) && contains(r,pressed) && reachable(pressed); }
static int press_in(Area r) { return went_down && over(r); }

static void push_clip(Area r) {
    if(clip_count) {
        Area c=clips[clip_count-1];
        double x=at_least(r.x,c.x),y=at_least(r.y,c.y);
        r=area(x,y,at_least(0,at_most(r.x+r.w,c.x+c.w)-x),at_least(0,at_most(r.y+r.h,c.y+c.h)-y));
    }
    clips[clip_count++]=r;
    ui_clip(r);
}
static void pop_clip(void) { --clip_count; ui_unclip(); }

// ---- Text ----

static const char *next_character(const char *s) {
    ++s;
    while(((unsigned char)*s&0xC0)==0x80) ++s;
    return s;
}
static unsigned code_point(const char *s) {
    unsigned c=(unsigned char)*s;
    if(c<0x80) return c;
    int more=c>=0xF0?3:c>=0xE0?2:1;
    c&=0x3Fu>>more;
    while(more-- && ((unsigned char)s[1]&0xC0)==0x80) c=c<<6|((unsigned char)*++s&0x3F);
    return c;
}
// The first letter decides the direction of the whole line.
static int is_rtl(const char *s,int otherwise) {
    for(;*s;s=next_character(s)) {
        unsigned c=code_point(s);
        if((c>=0x590 && c<=0x8FF) || (c>=0xFB1D && c<=0xFEFC)) return 1;
        if((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>=0xC0 && c<0x2000 && c!=0xD7 && c!=0xF7) || (c>=0x2C00 && c<0xFB00)) return 0;
    }
    return otherwise;
}
static double width_of(const char *s,double size) { return *s?ui_width(s,is_rtl(s,0),size):0; }
static void draw_text(const char *s,double x,double y,double size,unsigned c) {
    if(*s) ui_text(s,is_rtl(s,0),x,y,size,c);
}
static void draw_centered(const char *s,Area r,double size,unsigned c) {
    draw_text(s,r.x+(r.w-width_of(s,size))/2,r.y+(r.h-ui_line_height(size))/2,size,c);
}

typedef struct { size_t start,end; } Line; // without the space or newline that ended it
// Break text into lines. With no limit, the whole text is one line.
static Line *break_lines(const char *s,double size,double limit,size_t *count) {
    Line *lines=NULL;
    size_t n=0,space=0,start=0,total=strlen(s);
#define ADD(from,to) do { \
    if(n==space) lines=allocate(lines,space=space*2+4,sizeof *lines); \
    lines[n].start=(from); lines[n++].end=(to); } while(0)
    if(limit<=0) { ADD(0,total); *count=n; return lines; }
    for(;;) {
        size_t end=start+strcspn(s+start,"\n");
        char *part=duplicate(s+start,end-start);
        size_t length=end-start,line=0,word=0;
        double *lead=allocate(NULL,length+1,sizeof(double)),*trail=allocate(NULL,length+1,sizeof(double));
        double used=0,since_word=0;
        if(length) ui_characters(part,is_rtl(part,right_first),size,lead,trail);
        for(size_t i=0;i<length;i=(size_t)(next_character(part+i)-part)) {
            double w=fabs(trail[i]-lead[i]);
            if(part[i]!=' ' && used+w>limit && i>line) {
                if(word>line) { ADD(start+line,start+word-1); line=word; used=since_word; }
                else { ADD(start+line,start+i); line=i; used=0; }
                since_word=used;
            }
            used+=w; since_word+=w;
            if(part[i]==' ') { word=i+1; since_word=0; }
        }
        ADD(start+line,end);
        free(lead); free(trail); free(part);
        if(end==total) break;
        start=end+1;
    }
#undef ADD
    *count=n;
    return lines;
}

// ---- Layout ----

static void new_line(Box *b) {
    b->y+=b->line+GAP;
    b->line=b->used=0;
    b->cell=0;
}
// Choose the position and width of the next component. A negative width takes
// the rest of the line. The height follows in commit().
static Area reserve(double natural) {
    Box *b=&boxes[depth-1];
    double offset=0,w=b->area.w;
    component=mix(b->id,(Id)++b->child);
    if(b->kind==FLOW) {
        if(natural<0) {
            if(b->used && w-b->used<40) new_line(b);
            natural=w-b->used;
        }
        natural=at_least(1,at_most(natural,w));
        if(b->used && b->used+natural>w) new_line(b);
        offset=b->used;
        w=natural;
        b->used+=w+GAP;
    } else if(b->kind==GRID) {
        if(b->cell==b->cells) new_line(b);
        double all=0,before=0,room=at_least(b->cells,b->area.w-GAP*(b->cells-1));
        for(int i=0;i<b->cells;++i) all+=b->weights[i];
        for(int i=0;i<b->cell;++i) before+=b->weights[i];
        double left=floor(room*before/all),right=floor(room*(before+b->weights[b->cell])/all);
        offset=left+GAP*b->cell;
        w=at_least(1,right-left);
        ++b->cell;
    }
    b->filled=1;
    double x=right_first?b->area.x+b->area.w-offset-w:b->area.x+offset;
    return area(floor(x),b->y,at_least(1,w),0);
}
static void commit(double h) {
    Box *b=&boxes[depth-1];
    if(b->kind==COLUMN) b->y+=h+GAP;
    else b->line=at_least(b->line,h);
}
static int in_line(void) { return !placing && boxes[depth-1].kind!=COLUMN; }
static int take_placement(Area *r) {
    if(!placing) return 0;
    placing=0;
    *r=placement;
    component=placement_id;
    return 1;
}
static Area place(double natural,double h) {
    Area r;
    need_window();
    if(take_placement(&r)) return r;
    r=reserve(natural);
    r.h=h;
    commit(h);
    return r;
}
// The place of a component that may be given a position.
static Area locate(long long left,long long up,long long w,long long h,double natural) {
    need_window();
    if(left==AUTOMATIC) return place(natural,HEIGHT);
    check_size((double)w,(double)h);
    component=mix(mix(1,(Id)left),(Id)up);
    return centered(left,up,(double)w,(double)h);
}
static Box *open_box(Kind kind) {
    Area r;
    need_window();
    if(depth==(int)(sizeof boxes/sizeof *boxes)) sugya_fail("יותר מדי שורות ועמודות זו בתוך זו");
    int placed=take_placement(&r);
    if(!placed) r=reserve(-1);
    Box *b=&boxes[depth++];
    memset(b,0,sizeof *b);
    b->kind=kind;
    b->area=r;
    b->y=r.y;
    b->id=component;
    b->placed=placed;
    return b;
}
static double box_height(const Box *b) {
    if(!b->filled) return 0;
    return b->kind==COLUMN?b->y-GAP-b->area.y:b->y+b->line-b->area.y;
}

static double *scroll_offset(Id id) {
    for(size_t i=0;i<scroll_count;++i) if(scrolls[i].id==id) return &scrolls[i].offset;
    if(scroll_count==scroll_space) scrolls=allocate(scrolls,scroll_space=scroll_space*2+8,sizeof *scrolls);
    scrolls[scroll_count].id=id;
    scrolls[scroll_count].offset=0;
    return &scrolls[scroll_count++].offset;
}
static Area bar_of(Area view) { return area(right_first?view.x:view.x+view.w-BAR,view.y,BAR,view.h); }
// Scroll by the wheel or by dragging the bar, and draw the bar.
static void scroll_bar(Area view,Id id,double content) {
    double *offset=scroll_offset(id),most=at_least(0,content-view.h);
    if(wheel && over(view)) {
        double moved=between(*offset+wheel,0,most);
        // At its end, leave the wheel for a region around this one.
        if(moved!=*offset) { *offset=moved; wheel=0; }
    }
    *offset=between(*offset,0,most);
    if(!most) return;
    Area bar=bar_of(view);
    double thumb=at_most(view.h,at_least(24,view.h*view.h/content)),room=view.h-thumb;
    double top=bar.y+(room*(*offset))/most;
    id=mix(id,2);
    if(press_in(bar)) {
        dragged=id;
        grab=mouse.y>=top && mouse.y<top+thumb?mouse.y-top:thumb/2;
    }
    if(dragged==id && room>0) {
        *offset=between((mouse.y-grab-bar.y)/room*most,0,most);
        top=bar.y+(room*(*offset))/most;
    }
    ui_fill(area(bar.x+2,top,BAR-4,thumb),3,dragged==id?0x7C8492:GRAY);
}

// ---- Shapes ----

// Objects that are drawn in every frame, above the components, until they are
// removed. The fields are those that the compiler gives their classes. ימה and
// קדימה are the center of the shape, left and up from the middle of the window.
enum { LEFTWARD, UPWARD, SHOWN, COLOR, OWN }; // and three of its own
typedef enum { CIRCLE, RECTANGLE, IMAGE, TEXT } ShapeKind;
typedef struct { Value *v; ShapeKind kind; } Shown;
static Shown *shapes;
static size_t shape_count,shape_space;

static Value *new_shape(ShapeKind kind,int count,long long left,long long up) {
    Value *v=sugya_object((size_t)(OWN+count),kind==IMAGE || kind==TEXT?(size_t)1<<OWN:0);
    v->fields[LEFTWARD]=(intptr_t)left;
    v->fields[UPWARD]=(intptr_t)up;
    v->fields[SHOWN]=1;
    v->fields[COLOR]=(intptr_t)color;
    if(shape_count==shape_space) shapes=allocate(shapes,shape_space=shape_space*2+16,sizeof *shapes);
    shapes[shape_count].v=sugya_retain(v);
    shapes[shape_count++].kind=kind;
    return v;
}
Value *sugya_window_new_circle(long long left,long long up,long long radius) {
    Value *v=new_shape(CIRCLE,1,left,up);
    v->fields[OWN]=(intptr_t)radius;
    return v;
}
Value *sugya_window_new_rectangle(long long left,long long up,long long w,long long h) {
    Value *v=new_shape(RECTANGLE,2,left,up);
    v->fields[OWN]=(intptr_t)w;
    v->fields[OWN+1]=(intptr_t)h;
    return v;
}
Value *sugya_window_new_image(Value *path,long long left,long long up,long long w,long long h) {
    Value *v=new_shape(IMAGE,3,left,up);
    v->fields[OWN]=(intptr_t)path;
    v->fields[OWN+1]=(intptr_t)w;
    v->fields[OWN+2]=(intptr_t)h;
    return v;
}
Value *sugya_window_new_text(Value *text,long long left,long long up,long long size) {
    Value *v=new_shape(TEXT,2,left,up);
    v->fields[OWN]=(intptr_t)text;
    v->fields[OWN+1]=(intptr_t)size;
    return v;
}
static void check_image(const char *path) {
    double w,h;
    if(ui_image_size(path,&w,&h) && w>=1 && h>=1) return;
    char message[600];
    snprintf(message,sizeof message,"אין לפתוח תמונה: %.500s",path);
    sugya_fail(message);
}
static Area shape_area(const Shown *shape) {
    const intptr_t *f=shape->v->fields,*own=f+OWN;
    double w,h;
    if(shape->kind==CIRCLE) w=h=2*(double)own[0];
    else if(shape->kind==RECTANGLE) { w=(double)own[0]; h=(double)own[1]; }
    else if(shape->kind==IMAGE) { w=(double)own[1]; h=(double)own[2]; }
    else {
        check_font((double)own[1]);
        w=width_of(text_of((Value*)own[0]),(double)own[1]);
        h=ui_line_height((double)own[1]);
    }
    return centered(f[LEFTWARD],f[UPWARD],w,h);
}
static void draw_shapes(void) {
    for(size_t i=0;i<shape_count;++i) {
        const intptr_t *f=shapes[i].v->fields;
        if(!f[SHOWN]) continue;
        Area r=shape_area(&shapes[i]);
        if(r.w<=0 || r.h<=0) continue;
        if(shapes[i].kind==IMAGE) {
            const char *path=text_of((Value*)f[OWN]);
            check_image(path);
            ui_image(path,r);
        } else if(shapes[i].kind==TEXT) draw_text(text_of((Value*)f[OWN]),r.x,r.y,(double)f[OWN+1],(unsigned)f[COLOR]);
        else ui_fill(r,shapes[i].kind==CIRCLE?r.w/2:0,(unsigned)f[COLOR]);
    }
}
static Shown *find_shape(Value *v) {
    for(size_t i=0;i<shape_count;++i) if(shapes[i].v==v) return &shapes[i];
    return NULL; // removed
}
static void remove_shape(Shown *shape) {
    Value *v=shape->v;
    size_t i=(size_t)(shape-shapes);
    memmove(shape,shape+1,(--shape_count-i)*sizeof *shape);
    sugya_release(v);
}
static unsigned make_color(long long r,long long g,long long b) {
    if(r<0 || g<0 || b<0 || r>255 || g>255 || b>255) sugya_fail("ערכי צבע הם מ־0 עד 255");
    return (unsigned)(r<<16|g<<8|b);
}
long long sugya_window_shape_color(Value *v,long long r,long long g,long long b) {
    v->fields[COLOR]=(intptr_t)make_color(r,g,b);
    sugya_release(v);
    return 0;
}
long long sugya_window_shape_clicked(Value *v) {
    Shown *shape=find_shape(v);
    need_window();
    int result=0;
    if(shape && v->fields[SHOWN] && went_up) {
        Area r=shape_area(shape);
        result=clicked(r);
        if(shape->kind==CIRCLE) result=result &&
            hypot(mouse.x-r.x-r.w/2,mouse.y-r.y-r.h/2)<=r.w/2 && hypot(pressed.x-r.x-r.w/2,pressed.y-r.y-r.h/2)<=r.w/2;
    }
    sugya_release(v);
    return result;
}
long long sugya_window_shape_remove(Value *v) {
    Shown *shape=find_shape(v);
    if(shape) remove_shape(shape);
    sugya_release(v);
    return 0;
}

// ---- Frames ----

static void close_list(void) {
    for(long long i=0;i<list.count;++i) free(list.options[i]);
    free(list.options);
    list.options=NULL;
    list.count=0;
    list.open=0;
}
static double list_content(void) { return (double)list.count*OPTION; }
// The open list is above everything, so it sees the input before the components.
static void list_input(void) {
    int choose=0;
    if(!list.open) return;
    double most=at_least(0,list_content()-list.r.h);
    if(wheel) { list.offset=between(list.offset+wheel,0,most); wheel=0; }
    // The mouse chooses only when it moves, so that it does not undo the arrows.
    static Point last;
    if(contains(list.r,mouse) && (went_down || went_up || mouse.x!=last.x || mouse.y!=last.y))
        list.over=(int)((mouse.y-list.r.y+list.offset)/OPTION);
    last=mouse;
    if(went_down && !contains(list.r,mouse)) { close_list(); swallow=1; return; }
    if(went_up && contains(list.r,mouse) && contains(list.r,pressed)) choose=1;
    for(size_t i=0;i<input_count;++i) if(inputs[i].type==EVENT_KEY) {
        int key=inputs[i].key;
        if(key==KEY_ESCAPE) { close_list(); break; }
        if(key==KEY_ENTER) choose=1;
        if(key==KEY_UP && list.over>0) --list.over;
        if(key==KEY_DOWN && list.over+1<list.count) ++list.over;
        list.offset=between(list.offset,(list.over+1.0)*OPTION-list.r.h,(double)list.over*OPTION);
    }
    input_count=0;
    if(list.open && choose && list.over>=0 && list.over<list.count) {
        list.choice=list.over;
        list.chosen=1;
        close_list();
        swallow=went_up;
    }
}
static void draw_list(void) {
    Area r=list.r;
    ui_fill(inset(r,-1),7,GRAY);
    ui_fill(r,6,WHITE);
    push_clip(r);
    for(long long i=0;i<list.count;++i) {
        Area row=area(r.x,r.y+(double)i*OPTION-list.offset,r.w,OPTION);
        if(row.y+row.h<r.y || row.y>r.y+r.h) continue;
        const char *s=list.options[i];
        int chosen=i==list.over;
        if(chosen) ui_fill(inset(row,2),5,BLUE);
        double x=right_first?row.x+row.w-12-width_of(s,FONT):row.x+12;
        draw_text(s,x,row.y+(OPTION-ui_line_height(FONT))/2,FONT,chosen?WHITE:DARK);
    }
    pop_clip();
}

static void begin_frame(void) {
    ui_begin(width,height);
    color=0;
    placing=0;
    clip_count=0;
    focusable_count=0;
    list.seen=0;
    depth=1;
    memset(boxes,0,sizeof *boxes);
    boxes[0].area=area(MARGIN,MARGIN,at_least(1,width-2*MARGIN),0);
    boxes[0].y=MARGIN;
    boxes[0].id=7;
    // A press outside every text field takes the focus away.
    if(went_down && !list.open) focus=0;
    list_input();
}
static void end_frame(void) {
    if(depth!=1) sugya_fail("חסר כוותא.סוף()");
    size_t at=focusable_count;
    for(size_t i=0;i<focusable_count;++i) if(focusable[i]==focus) at=i;
    if(at==focusable_count) focus=0;
    for(size_t i=0;i<input_count;++i) if(inputs[i].type==EVENT_KEY && inputs[i].key==KEY_TAB && focusable_count) {
        size_t n=focusable_count;
        if(inputs[i].mods&WITH_SHIFT) at=at==n || !at?n-1:at-1;
        else at=at==n?0:(at+1)%n;
        focus=focusable[at];
        shift=0;
        select_all=1;
    }
    draw_shapes();
    if(list.open && !list.seen) close_list();
    if(list.open) draw_list();
    list.chosen=0;
}

long long sugya_window_open(Value *title,long long w,long long h) {
    if(opened) sugya_fail("כוותא כבר נפתחה");
    if(w<1 || h<1 || w>10000 || h>10000) sugya_fail("מידות כוותא לא חוקיות");
    script=read_script();
    visible=!script;
    width=(int)w; height=(int)h;
    mouse.x=mouse.y=-1;
    pressed=mouse;
    ui_open(text_of(title),width,height,visible);
    opened=1;
    opened_at=last_frame=seconds();
    begin_frame();
    sugya_release(title);
    return 0;
}

// Wait for input, at most this long, or forever if negative. Returns 0 at once if a
// task can go on, and may also return early when requests of the program need care.
static int wait_input(double wait) {
#ifdef SUGYA_ASYNC
    double left=sugya_task_left();
    if(!left) return 0;
    if(wait<0 || (left>0 && left<wait)) wait=left;
#endif
    ui_wait(wait);
    return 1;
}
// Show the finished frame, wait for input and begin the next frame. Returns 0
// once the window is closed. Tasks go on at the beginning of a frame, so they can
// draw, and the program draws after them.
long long sugya_window_active(void) {
    static int ended;
    need_window();
    if(ended) return 0;
    int first=!started;
    started=1;
    if(!first) {
        end_frame();
        if(visible) ui_show();
    }
    if(went_up) { swallow=0; dragged=0; }
    // Smooth movement needs frames for as long as a key is held.
    double rate=frames?frames:holding?60:0;
    Point before=mouse;
    holding=0;
    went_down=went_up=0;
    wheel=0;
    input_count=0;
    memset(released,0,sizeof released);
    // After input, draw once more without waiting, since a component may have
    // changed something that was drawn before it. An animation draws again anyway.
    if(first) settle=1;
    else if(settle && !rate) settle=0;
    else if(!closed) {
        settle=1;
        if(script) { if(!scripted_input()) closed=1; }
        else if(rate) {
            double next=last_frame+1/rate,left;
            ui_wait(0);
            while((left=next-seconds())>0) if(!wait_input(left)) ui_wait(left);
            last_frame=at_least(next,seconds()-1/rate);
            apply_queue();
        } else {
            while(!queue_count && wait_input(-1));
            apply_queue();
        }
    }
    moved=mouse.x!=before.x || mouse.y!=before.y;
    if(closed) {
        ended=1;
        while(shape_count) remove_shape(&shapes[shape_count-1]);
        if(visible) ui_close();
        return 0;
    }
    begin_frame();
#ifdef SUGYA_ASYNC
    sugya_task_run();
#endif
    return 1;
}
long long sugya_window_close(void) { need_window(); closed=1; settle=0; return 0; }
long long sugya_window_flexible(long long w,long long h) {
    need_window();
    if(w<1 || h<1 || w>10000 || h>10000) sugya_fail("מידות כוותא לא חוקיות");
    if(visible) ui_resizable((int)w,(int)h);
    return 0;
}
static Value *numbers(const double *n,int count) {
    Value *a=sugya_array(0,0);
    for(int i=0;i<count;++i) sugya_extend(a,(intptr_t)floor(n[i]));
    return a;
}
Value *sugya_window_size(void) {
    need_window();
    double n[]={width,height};
    return numbers(n,2);
}
long long sugya_window_animate(long long rate) {
    need_window();
    if(rate<0 || rate>120) sugya_fail("קצב הנפשה הוא מ־0 עד 120");
    if(!frames) last_frame=seconds();
    frames=(double)rate;
    return 0;
}
// Milliseconds since the window was opened.
long long sugya_window_time(void) {
    need_window();
    return (long long)floor((script?script_time:seconds()-opened_at)*1000+0.5);
}

// ---- Drawing ----

long long sugya_window_color(long long r,long long g,long long b) {
    need_window();
    color=make_color(r,g,b);
    return 0;
}
long long sugya_window_rounded(long long left,long long up,long long w,long long h,long long radius) {
    need_window();
    if(w>0 && h>0) ui_fill(centered(left,up,(double)w,(double)h),at_least(0,(double)radius),color);
    return 0;
}
long long sugya_window_rectangle(long long left,long long up,long long w,long long h) {
    return sugya_window_rounded(left,up,w,h,0);
}
long long sugya_window_circle(long long left,long long up,long long radius) {
    return sugya_window_rounded(left,up,2*radius,2*radius,radius);
}
long long sugya_window_line(long long left1,long long up1,long long left2,long long up2,long long w) {
    need_window();
    if(w<1) sugya_fail("עובי קו לא חוקי");
    ui_stroke(middle_x()-(double)left1,middle_y()-(double)up1,middle_x()-(double)left2,middle_y()-(double)up2,(double)w,color);
    return 0;
}
long long sugya_window_image(Value *path,long long left,long long up,long long w,long long h) {
    double iw,ih;
    Area r;
    need_window();
    check_image(text_of(path));
    ui_image_size(text_of(path),&iw,&ih);
    if(left!=AUTOMATIC) r=locate(left,up,w,h,0);
    else if(!take_placement(&r)) {
        // The size of the file, reduced to fit.
        r=reserve(iw);
        double scale=at_most(1,r.w/iw);
        if(right_first) r.x+=floor(r.w-iw*scale);
        r.w=iw*scale; r.h=floor(ih*scale);
        commit(r.h);
    }
    ui_image(text_of(path),r);
    sugya_release(path);
    return 0;
}
long long sugya_window_write(Value *text,long long left,long long up,long long size) {
    need_window();
    check_font((double)size);
    Area r=centered(left,up,width_of(text_of(text),(double)size),ui_line_height((double)size));
    draw_text(text_of(text),r.x,r.y,(double)size,color);
    sugya_release(text);
    return 0;
}
// A paragraph in the layout. Long text continues on the next line.
long long sugya_window_label_sized(Value *text,long long size) {
    const char *s=text_of(text);
    double f=(double)size,line,h;
    size_t count;
    Area r;
    need_window();
    check_font(f);
    line=ceil(ui_line_height(f));
    int row=in_line(),placed=take_placement(&r);
    // One pixel more, so that rounding cannot break the line.
    if(!placed) {
        double natural=0;
        if(row) {
            Line *lines=break_lines(s,f,1e9,&count);
            for(size_t i=0;i<count;++i) {
                char *part=duplicate(s+lines[i].start,lines[i].end-lines[i].start);
                natural=at_least(natural,width_of(part,f));
                free(part);
            }
            free(lines);
        }
        r=reserve(ceil(natural)+1);
    }
    Line *lines=break_lines(s,f,r.w,&count);
    h=(double)count*line;
    double top=r.y;
    if(!placed) {
        // Beside a button, text of one line stands in the middle.
        if(row && h<HEIGHT) { top+=floor((HEIGHT-h)/2); h=HEIGHT; }
        commit(h);
    }
    for(size_t i=0;i<count;++i) {
        char *part=duplicate(s+lines[i].start,lines[i].end-lines[i].start);
        draw_text(part,right_first?r.x+r.w-width_of(part,f):r.x,top+(double)i*line,f,color);
        free(part);
    }
    free(lines);
    sugya_release(text);
    return 0;
}
long long sugya_window_label(Value *text) { return sugya_window_label_sized(text,FONT); }
long long sugya_window_width(Value *text,long long size) {
    need_window();
    check_font((double)size);
    long long w=(long long)ceil(width_of(text_of(text),(double)size));
    sugya_release(text);
    return w;
}

// ---- Reading input ----

long long sugya_window_mouse_left(void) { need_window(); return (long long)(middle_x()-floor(mouse.x)); }
long long sugya_window_mouse_up(void) { need_window(); return (long long)(middle_y()-floor(mouse.y)); }
// Whether the area was clicked during this frame, for components written in Sugya.
long long sugya_window_clicked(long long left,long long up,long long w,long long h) {
    need_window();
    return clicked(centered(left,up,(double)w,(double)h));
}
// While a text field has the focus, the keys that edit it belong to it.
static int key_of(Value *name,int *mods) {
    need_window();
    int key=parse_key(text_of(name),mods);
    sugya_release(name);
    return focus && !(*mods&WITH_COMMAND) && key!=KEY_ENTER && key!=KEY_ESCAPE?0:key;
}
long long sugya_window_key(Value *name) {
    int mods,key=key_of(name,&mods);
    if(key) for(size_t i=0;i<input_count;++i)
        if(inputs[i].type==EVENT_KEY && inputs[i].key==key && !(inputs[i].mods&WITH_REPEAT) && (inputs[i].mods&(WITH_COMMAND|WITH_SHIFT))==mods) return 1;
    return 0;
}
long long sugya_window_held(Value *name) {
    int mods,key=key_of(name,&mods);
    if(!key) return 0;
    // A short press may begin and end between two frames.
    int down_now=held[key];
    for(size_t i=0;i<input_count;++i) if(inputs[i].type==EVENT_KEY && inputs[i].key==key) down_now=1;
    if(down_now) holding=1;
    return down_now;
}
long long sugya_window_released(Value *name) {
    int mods,key=key_of(name,&mods);
    return key && released[key];
}
// What was typed in this frame, unless it went to a text field.
Value *sugya_window_typed(void) {
    char *all=duplicate("",0);
    size_t n=0;
    need_window();
    if(!focus) for(size_t i=0;i<input_count;++i) if(inputs[i].type==EVENT_TEXT) {
        size_t m=strlen(inputs[i].text);
        all=allocate(all,n+m+1,1);
        memcpy(all+n,inputs[i].text,m+1);
        n+=m;
    }
    Value *result=sugya_copy(all);
    free(all);
    return result;
}
long long sugya_window_mouse_moved(void) { need_window(); return moved; }
static int mouse_free(void) { need_window(); return !list.open && !swallow; }
long long sugya_window_mouse_down(void) {
    if(!mouse_free() || !down) return 0;
    holding=1;
    return 1;
}
long long sugya_window_mouse_clicked(void) { return mouse_free() && went_up; }
long long sugya_window_mouse_wheel(void) { return mouse_free()?(long long)wheel:0; }

// ---- Layout calls ----

long long sugya_window_row(void) { open_box(FLOW); return 0; }
static double *grid(long long cells) {
    if(cells<1 || cells>100) sugya_fail("מספר התאים בשורה הוא מ־1 עד 100");
    Box *b=open_box(GRID);
    b->cells=(int)cells;
    return b->weights=allocate(NULL,(size_t)cells,sizeof(double));
}
long long sugya_window_row_equal(long long cells) {
    double *weights=grid(cells);
    for(long long i=0;i<cells;++i) weights[i]=1;
    return 0;
}
long long sugya_window_row_shares(Value *shares) {
    double *weights=grid(shares->fields[0]);
    for(long long i=0;i<shares->fields[0];++i) {
        weights[i]=(double)item_of(shares,i);
        if(weights[i]<1) sugya_fail("חלק בשורה חייב להיות חיובי");
    }
    sugya_release(shares);
    return 0;
}
long long sugya_window_column(void) { open_box(COLUMN); return 0; }
long long sugya_window_scroll(long long h) {
    need_window();
    if(h<1) sugya_fail("מידות רכיב לא חוקיות");
    Box *b=open_box(COLUMN);
    if(!b->placed) b->area.h=(double)h;
    b->scrolls=1;
    b->view=b->area;
    b->area.w=at_least(1,b->area.w-BAR-4);
    if(right_first) b->area.x+=BAR+4;
    // Whole pixels keep text sharp.
    b->y=b->area.y=b->view.y-floor(*scroll_offset(b->id));
    push_clip(b->view);
    return 0;
}
long long sugya_window_end(void) {
    need_window();
    if(depth<2) sugya_fail("כוותא.סוף() ללא פתיחה");
    Box *b=&boxes[depth-1];
    double h=box_height(b);
    if(b->scrolls) {
        pop_clip();
        scroll_bar(b->view,b->id,h);
        h=b->view.h;
    }
    free(b->weights);
    --depth;
    if(!b->placed) commit(h);
    return 0;
}
long long sugya_window_space(long long size) {
    need_window();
    if(size<0) sugya_fail("מידות רכיב לא חוקיות");
    Box *b=&boxes[depth-1];
    // The usual gap around a component is not added to an empty space.
    if(b->kind==COLUMN) b->y+=(double)size;
    else if(b->kind==FLOW) b->used+=(double)size;
    else { reserve(0); commit(0); }
    return 0;
}
long long sugya_window_direction(long long from_right) { need_window(); right_first=from_right!=0; return 0; }
// Give the next component, row or column a position.
long long sugya_window_place(long long left,long long up,long long w,long long h) {
    need_window();
    check_size((double)w,(double)h);
    placement=centered(left,up,(double)w,(double)h);
    placement_id=mix(mix(1,(Id)left),(Id)up);
    placing=1;
    return 0;
}
// Keep an area for the program to draw in.
Value *sugya_window_area(long long h) {
    if(h<1) sugya_fail("מידות רכיב לא חוקיות");
    Area r=place(-1,(double)h);
    // Rounded so that centered() gives exactly this area again.
    r.w=floor(r.w);
    double n[]={middle_x()-r.x-ceil(r.w/2),middle_y()-r.y-ceil(r.h/2),r.w,r.h};
    return numbers(n,4);
}

// ---- Components. They leave the current color unchanged. ----

static double font_for(Area r) { return at_least(1,at_most(FONT,r.h*0.5)); }

long long sugya_window_button(Value *label,long long left,long long up,long long w,long long h) {
    const char *s=text_of(label);
    need_window();
    Area r=locate(left,up,w,h,ceil(width_of(s,FONT))+32);
    int pushed=down && over(r) && contains(r,pressed);
    ui_fill(r,7,pushed?0x1848A0:over(r)?0x3E7CE2:BLUE);
    push_clip(r);
    draw_centered(s,r,font_for(r),WHITE);
    pop_clip();
    sugya_release(label);
    return clicked(r);
}
long long sugya_window_check(Value *label,long long on) {
    const char *s=text_of(label);
    need_window();
    double w=width_of(s,FONT),box=20;
    Area r=place(ceil(w)+box+9,HEIGHT);
    // Only the box and its label react, not the whole line.
    Area hot=area(right_first?r.x+r.w-at_most(r.w,w+box+8):r.x,r.y,at_most(r.w,w+box+8),r.h);
    if(clicked(hot)) on=!on;
    Area b=area(right_first?r.x+r.w-box:r.x,r.y+floor((r.h-box)/2),box,box);
    ui_fill(b,5,on?BLUE:over(hot)?0x7C8492:GRAY);
    if(!on) ui_fill(inset(b,1.5),4,WHITE);
    else {
        ui_stroke(b.x+5,b.y+10.5,b.x+8.5,b.y+14,2,WHITE);
        ui_stroke(b.x+8.5,b.y+14,b.x+15,b.y+6.5,2,WHITE);
    }
    draw_text(s,right_first?b.x-8-w:b.x+box+8,r.y+(r.h-ui_line_height(FONT))/2,FONT,DARK);
    sugya_release(label);
    return on!=0;
}
long long sugya_window_slider(long long value,long long low,long long high) {
    if(low>=high) sugya_fail("המזער במחוון חייב להיות קטן מהמרב");
    Area r=place(180,HEIGHT);
    double radius=9,room=at_least(1,r.w-2*radius),range=(double)high-(double)low;
    value=value<low?low:value>high?high:value;
    if(press_in(r)) dragged=component;
    if(dragged==component) {
        double part=between((mouse.x-r.x-radius)/room,0,1);
        if(right_first) part=1-part;
        value=part>=1?high:low+(long long)floor(part*range+0.5);
    }
    double part=((double)value-(double)low)/range;
    if(right_first) part=1-part;
    double x=r.x+radius+part*room,y=r.y+floor(r.h/2);
    ui_fill(area(r.x,y-2,r.w,4),2,0xCDD2DA);
    if(right_first) ui_fill(area(x,y-2,r.x+r.w-x,4),2,BLUE);
    else ui_fill(area(r.x,y-2,x-r.x,4),2,BLUE);
    ui_fill(area(x-radius,y-radius,2*radius,2*radius),radius,dragged==component?0x1848A0:BLUE);
    ui_fill(area(x-4,y-4,8,8),4,WHITE);
    return value;
}
// A list that opens on a click. Returns the number of the chosen option.
long long sugya_window_choice(Value *options,long long chosen) {
    long long count=options->fields[0];
    need_window();
    if(!count) sugya_fail("אין אפשרויות לבחירה");
    if(chosen<0 || chosen>=count) sugya_fail("הבחירה מחוץ לאפשרויות");
    double natural=0;
    if(in_line()) for(long long i=0;i<count;++i)
        natural=at_least(natural,width_of(text_of((Value*)item_of(options,i)),FONT));
    Area r=place(ceil(natural)+46,HEIGHT);
    Id id=component;
    if(list.chosen && list.id==id) { list.chosen=0; if(list.choice<count) chosen=list.choice; }
    int opening=clicked(r);
    if(opening) {
        close_list();
        list.id=id;
        list.open=1;
        list.over=(int)chosen;
        list.offset=0;
    }
    int open=list.open && list.id==id;
    if(open) {
        // The options may differ from those of the last frame.
        int over_option=list.over;
        close_list();
        list.open=list.seen=1;
        list.options=allocate(NULL,(size_t)count,sizeof(char*));
        for(;list.count<count;++list.count) {
            const char *s=text_of((Value*)item_of(options,list.count));
            list.options[list.count]=duplicate(s,strlen(s));
        }
        list.over=over_option<count?over_option:(int)count-1;
        double below=height-(r.y+r.h)-8,above=r.y-8,room=list_content();
        if(room<=below || below>=above) {
            room=at_least(OPTION,at_most(room,below));
            list.r=area(r.x,r.y+r.h+4,r.w,room);
        } else {
            room=at_least(OPTION,at_most(room,above));
            list.r=area(r.x,r.y-4-room,r.w,room);
        }
        double most=at_least(0,list_content()-list.r.h);
        if(opening) list.offset=(double)chosen*OPTION;
        list.offset=between(list.offset,0,most);
    }
    ui_fill(r,6,open?BLUE:over(r)?0x7C8492:GRAY);
    ui_fill(inset(r,open?2:1),5,WHITE);
    double arrow=right_first?r.x+18:r.x+r.w-18,y=r.y+floor(r.h/2);
    ui_stroke(arrow-5,y-2,arrow,y+3,2,0x5A6270);
    ui_stroke(arrow,y+3,arrow+5,y-2,2,0x5A6270);
    const char *s=text_of((Value*)item_of(options,chosen));
    push_clip(area(right_first?r.x+30:r.x+8,r.y,at_least(1,r.w-38),r.h));
    draw_text(s,right_first?r.x+r.w-10-width_of(s,FONT):r.x+10,r.y+(r.h-ui_line_height(FONT))/2,FONT,DARK);
    pop_clip();
    sugya_release(options);
    return chosen;
}

// ---- Text editing ----

typedef struct { char *s; size_t n; } Buffer;
static void replace(Buffer *b,size_t from,size_t to,const char *s) {
    size_t n=strlen(s);
    char *result=allocate(NULL,b->n-(to-from)+n+1,1);
    memcpy(result,b->s,from);
    memcpy(result+from,s,n);
    memcpy(result+from+n,b->s+to,b->n-to+1);
    free(b->s);
    b->s=result;
    b->n+=n-(to-from);
    caret=anchor=from+n;
}
// Marks belong to the letter before them, so the caret does not stop there.
static int is_mark(const char *s) {
    unsigned c=code_point(s);
    return (c>=0x300 && c<0x370) || (c>=0x591 && c<=0x5C7 && c!=0x5BE && c!=0x5C0 && c!=0x5C3 && c!=0x5C6) ||
        c==0x200D || (c>=0xFE00 && c<=0xFE0F);
}
static size_t step(const Buffer *b,size_t i,int forward) {
    do {
        if(forward) { if(i>=b->n) return b->n; i=(size_t)(next_character(b->s+i)-b->s); }
        else { if(!i) return 0; do --i; while(i && ((unsigned char)b->s[i]&0xC0)==0x80); }
    } while(i && i<b->n && is_mark(b->s+i));
    return i;
}
static size_t step_word(const Buffer *b,size_t i,int forward) {
    int word=0;
    for(;;) {
        size_t next=step(b,i,forward);
        if(next==i) return i;
        char c=b->s[forward?i:next];
        if(c!=' ' && c!='\n') word=1;
        else if(word) return i;
        i=next;
    }
}

// One line of the text as it is drawn.
typedef struct { char *s; size_t n; int rtl; double w,*lead,*trail; } Shape;
static Shape shape(const Buffer *b,Line line,double size) {
    Shape p;
    p.n=line.end-line.start;
    p.s=duplicate(b->s+line.start,p.n);
    p.rtl=is_rtl(p.s,right_first);
    p.lead=allocate(NULL,p.n+1,sizeof(double));
    p.trail=allocate(NULL,p.n+1,sizeof(double));
    p.w=0;
    if(p.n) {
        p.w=ui_width(p.s,p.rtl,size);
        ui_characters(p.s,p.rtl,size,p.lead,p.trail);
    }
    return p;
}
static void free_shape(Shape p) { free(p.s); free(p.lead); free(p.trail); }
static double caret_x(const Shape *p,size_t i) { return i<p->n?p->lead[i]:p->rtl?0:p->w; }
static size_t nearest(const Shape *p,double x) {
    Buffer b={p->s,p->n};
    size_t best=0;
    for(size_t i=0;;i=step(&b,i,1)) {
        if(fabs(caret_x(p,i)-x)<fabs(caret_x(p,best)-x)) best=i;
        if(i>=p->n) return best;
    }
}
static size_t line_at(const Line *lines,size_t count,size_t i) {
    size_t line=0;
    while(line+1<count && lines[line+1].start<=i) ++line;
    return line;
}

static char *own_clipboard; // for scripts, which must not touch the real one
static char *paste(void) {
    if(visible) return ui_paste();
    return own_clipboard?duplicate(own_clipboard,strlen(own_clipboard)):NULL;
}
static void copy_selection(const Buffer *b) {
    size_t from=caret<anchor?caret:anchor,to=caret<anchor?anchor:caret;
    char *s=duplicate(b->s+from,to-from);
    if(visible) { ui_copy(s); free(s); }
    else { free(own_clipboard); own_clipboard=s; }
}

// Apply the keys of this frame to the focused text.
static void type_into(Buffer *b,double size,double limit) {
    for(size_t k=0;k<input_count;++k) {
        const Event *e=&inputs[k];
        size_t from=caret<anchor?caret:anchor,to=caret<anchor?anchor:caret;
        int many=limit>0,extend=e->mods&WITH_SHIFT;
        if(e->type==EVENT_TEXT) { replace(b,from,to,e->text); continue; }
        size_t next=caret;
        switch(e->key) {
            case KEY_BACKSPACE: case KEY_DELETE:
                if(from==to) {
                    int forward=e->key==KEY_DELETE;
                    size_t other=e->mods&WITH_WORD?step_word(b,caret,forward):step(b,caret,forward);
                    if(forward) to=other; else from=other;
                }
                replace(b,from,to,"");
                continue;
            case KEY_ENTER: if(many) replace(b,from,to,"\n"); continue;
            case KEY_LEFT: case KEY_RIGHT: case KEY_UP: case KEY_DOWN: case KEY_HOME: case KEY_END: {
                size_t count;
                Line *lines=break_lines(b->s,size,limit,&count);
                size_t line=line_at(lines,count,caret);
                Shape p=shape(b,lines[line],size);
                if(e->key==KEY_LEFT || e->key==KEY_RIGHT) {
                    int forward=(e->key==KEY_LEFT)==p.rtl;
                    if(e->mods&WITH_WORD) next=step_word(b,caret,forward);
                    else if(e->mods&WITH_COMMAND) next=forward?lines[line].end:lines[line].start;
                    else if(from!=to && !extend) next=forward?to:from;
                    else next=step(b,caret,forward);
                } else if(e->key==KEY_HOME) next=lines[line].start;
                else if(e->key==KEY_END) next=lines[line].end;
                else if(e->key==KEY_UP && !line) next=0;
                else if(e->key==KEY_DOWN && line+1==count) next=b->n;
                else {
                    // Keep the distance from the side where the lines begin.
                    size_t other=e->key==KEY_UP?line-1:line+1;
                    Shape q=shape(b,lines[other],size);
                    double x=caret_x(&p,caret-lines[line].start);
                    if(p.rtl) x=p.w-x;
                    if(q.rtl!=p.rtl) x=at_least(0,limit-x);
                    next=lines[other].start+nearest(&q,q.rtl?q.w-x:x);
                    free_shape(q);
                }
                free_shape(p);
                free(lines);
                break;
            }
            default:
                if(!(e->mods&WITH_COMMAND)) continue;
                if(e->key=='a') { anchor=0; caret=b->n; }
                if((e->key=='c' || e->key=='x') && from!=to) copy_selection(b);
                if(e->key=='x') replace(b,from,to,"");
                if(e->key=='v') {
                    char *s=paste(),*out=s;
                    if(!s) continue;
                    for(char *in=s;*in;++in) {
                        if(*in=='\r') continue;
                        if(*in=='\n') *out++=many?'\n':' ';
                        else if((unsigned char)*in>=32 && *in!=127) *out++=*in;
                        else if(*in=='\t') *out++=' ';
                    }
                    *out=0;
                    replace(b,from,to,s);
                    free(s);
                }
                continue;
        }
        caret=next;
        if(!extend) anchor=caret;
    }
}

// A field of one line, or an editor of several when many is set. Returns the
// edited text.
static Value *edit(Value *value,Area r,int many) {
    Id id=component;
    const double pad=8,size=many?FONT:font_for(r),row=many?ceil(ui_line_height(size)*1.15):r.h;
    Buffer b;
    b.n=strlen(text_of(value));
    b.s=duplicate(text_of(value),b.n);
    sugya_release(value);
    Area view=inset(r,many?3:0);
    Area inner=area(r.x+pad,many?r.y+6:r.y,at_least(1,r.w-2*pad),many?at_least(1,r.h-12):r.h);
    if(many) {
        inner.w=at_least(1,inner.w-BAR);
        if(right_first) inner.x+=BAR;
    }
    const double limit=many?inner.w:0;

    if(focusable_count==focusable_space)
        focusable=allocate(focusable,focusable_space=focusable_space*2+8,sizeof *focusable);
    focusable[focusable_count++]=id;
    int pick=press_in(r) && !(many && contains(bar_of(view),mouse));
    if(press_in(r)) {
        if(focus!=id) shift=0;
        focus=id;
        if(pick) dragged=id;
    }
    int active=focus==id;
    if(active) {
        if(select_all) { select_all=0; anchor=0; caret=b.n; }
        // The program may have given another text.
        if(caret>b.n) caret=b.n;
        if(anchor>b.n) anchor=b.n;
        while(caret && ((unsigned char)b.s[caret]&0xC0)==0x80) --caret;
        while(anchor && ((unsigned char)b.s[anchor]&0xC0)==0x80) --anchor;
        if(!list.open) type_into(&b,size,limit);
    }

    size_t count;
    Line *lines=break_lines(b.s,size,limit,&count);
    double *offset=many?scroll_offset(id):NULL,top=inner.y-(many?floor(*offset):0);
#define LEFT_OF(p) ((p).rtl?inner.x+inner.w-(p).w:inner.x)
    if(active && dragged==id && (pick || mouse.x!=pressed.x || mouse.y!=pressed.y)) {
        size_t line=(size_t)between(floor((mouse.y-top)/row),0,(double)count-1);
        if(!many) line=0;
        Shape p=shape(&b,lines[line],size);
        caret=lines[line].start+nearest(&p,mouse.x-LEFT_OF(p)-shift);
        if(pick) anchor=caret;
        free_shape(p);
    }
    size_t caret_line=line_at(lines,count,caret);
    if(active && many && (input_count || dragged==id)) {
        double y=(double)caret_line*row;
        if(*offset>y) *offset=y;
        if(*offset<y+row-inner.h) *offset=y+row-inner.h;
    }
    if(active && !many) {
        Shape p=shape(&b,lines[0],size);
        double x=LEFT_OF(p)+caret_x(&p,caret);
        if(p.w<=inner.w) shift=0;
        else shift=between(shift,inner.x-x,inner.x+inner.w-x);
        free_shape(p);
    }

    ui_fill(r,6,active?BLUE:GRAY);
    ui_fill(inset(r,active?2:1),5,WHITE);
    if(many) {
        scroll_bar(view,id,(double)count*row+r.h-inner.h-6);
        top=inner.y-floor(*scroll_offset(id));
    }
    push_clip(inset(r,at_most(3,r.w/2)));
    size_t from=caret<anchor?caret:anchor,to=caret<anchor?anchor:caret;
    double text_height=ui_line_height(size);
    for(size_t i=0;i<count;++i) {
        double y=top+(double)i*row;
        if(y+row<r.y || y>r.y+r.h) continue;
        Shape p=shape(&b,lines[i],size);
        double x=LEFT_OF(p)+(active?shift*!many:0),text_y=y+(row-text_height)/2;
        if(active && from!=to) for(size_t c=0;c<p.n;c=(size_t)(next_character(p.s+c)-p.s)) {
            size_t at=lines[i].start+c;
            if(at>=from && at<to) {
                double a=at_most(p.lead[c],p.trail[c]),w=fabs(p.lead[c]-p.trail[c]);
                // Whole pixels, so that no gaps appear between letters.
                double left=floor(x+a);
                ui_fill(area(left,text_y,ceil(x+a+w)-left,text_height),0,SELECTED);
            }
        }
        if(p.n) ui_text(p.s,p.rtl,x,text_y,size,DARK);
        if(active && i==caret_line) {
            size_t c=caret-lines[i].start;
            double at=x+caret_x(&p,c<p.n?c:p.n);
            ui_fill(area(floor(p.rtl?at-2:at),text_y,1.5,text_height),0,DARK);
        }
        free_shape(p);
    }
#undef LEFT_OF
    pop_clip();
    free(lines);
    Value *result=sugya_copy(b.s);
    free(b.s);
    return result;
}
Value *sugya_window_field(Value *value,long long left,long long up,long long w,long long h) {
    Area r=locate(left,up,w,h,180);
    return edit(value,r,0);
}
Value *sugya_window_editor(Value *value,long long rows) {
    need_window();
    if(rows<1 || rows>1000) sugya_fail("מספר שורות לא חוקי");
    Area r=place(-1,(double)rows*ceil(ui_line_height(FONT)*1.15)+12);
    return edit(value,r,1);
}
