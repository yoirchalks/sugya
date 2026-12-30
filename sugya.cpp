// Sugya 0.7.2 — two-pass compiler for x86-64 (System V and Windows) and ARM64.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib,"shell32")
#endif
#include <iostream>
#include <string>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <map>
#include <set>
#include <vector>
#include <cctype>
#include <stdexcept>
using namespace std;

#ifdef __APPLE__
const string prefix = "_";
#else
const string prefix = "";
#endif

// A backend. Expression results live in one register (RAX or X0), saved operands
// on the machine stack, and variables at a byte offset below the frame pointer.
struct Target {
    ostringstream code;
    int checks=0; // numbers the labels of requireObject
    virtual ~Target() {}
    void label(string name) { code<<name<<":\n"; }
    virtual string symbol(string name)=0;
    void runtime(string fn) { call(symbol(fn)); }
    virtual void line(int n)=0;
    virtual void push()=0;                          // save the result
    virtual void pop()=0;                           // restore the result
    virtual void popArgument(int i)=0;
    virtual void prepareCall(size_t count)=0;       // reserve ABI call frame
    virtual void popOperands()=0;                   // saved value on the left, result on the right
    virtual void call(string label)=0;
    virtual void number(long long value)=0;
    virtual void argument(int i,long long value)=0;
    virtual void resultArgument()=0;                // result to first argument
    virtual void variableArgument(int offset)=0;    // variable to first argument
    virtual void savedArgument()=0;                 // second saved value to first argument
    virtual void joinArguments(int flags)=0;
    virtual void stringArgument(string label)=0;
    virtual void drop()=0;                          // discard a saved value
    virtual void load(int offset)=0;
    virtual void loadField(int offset)=0;           // field of the object in the result
    virtual void popField(int offset)=0;            // saved value into a field of the result
    virtual void requireObject()=0;                 // stop the program if the result is null
    // Store the result in a variable, or in the field reached through path, which
    // stops the program if a field on the way is null.
    // When swapping, the previous value becomes the first argument.
    virtual void store(int offset,const vector<int>& path,bool swap)=0;
    virtual void storeParameter(int i,int offset)=0;
    virtual void negate()=0;
    virtual void invert()=0;
    virtual void truth()=0;                         // normalize the result to 0 or 1
    virtual void branch(bool nonzero,string label)=0;
    virtual void jump(string label)=0;
    virtual void compare(string op)=0;
    virtual void arithmetic(string op)=0;
    virtual void divide(bool remainder,string id)=0;
    virtual void printNumber()=0;
    virtual void leave()=0;
    virtual string function(string label,int variables)=0; // wrap code with a frame
    // Jump to the label for the class of the first argument, or to the last label.
    // The arguments stay in place, so the method returns directly to the caller.
    virtual string dispatch(string label,const map<int,string>& cases,string otherwise)=0;
    virtual string header()=0;
    virtual string footer()=0;
    virtual string literal(string label,string bytes)=0;
    virtual string note()=0;
    virtual string end()=0;
    virtual string peephole(string input)=0;
};

struct X86: Target {
    const vector<string> regs={"rdi","rsi","rdx","rcx","r8","r9"};
    int depth=0; // pending pushes, for 16-byte call alignment
    string symbol(string name) override { return prefix+name; }
    string variable(int offset) { return "[rbp - "+to_string(offset)+"]"; }
    void popTo(string reg) { code<<"  pop "<<reg<<"\n"; --depth; }
    void line(int n) override { code<<"  # line "<<n<<"\n"; }
    void push() override { code<<"  push rax\n"; ++depth; }
    void pop() override { popTo("rax"); }
    void popArgument(int i) override { popTo(regs[i]); }
    void prepareCall(size_t) override {}
    void popOperands() override { code<<"  mov rcx, rax\n"; pop(); }
    void call(string label) override {
        if (depth%2) code<<"  sub rsp, 8\n";
        code<<"  call "<<label<<"\n";
        if (depth%2) code<<"  add rsp, 8\n";
    }
    void number(long long value) override { code<<"  mov rax, "<<value<<"\n"; }
    void argument(int i,long long value) override { code<<"  mov "<<regs[i]<<", "<<value<<"\n"; }
    void resultArgument() override { code<<"  mov rdi, rax\n"; }
    void variableArgument(int offset) override { code<<"  mov rdi, "<<variable(offset)<<"\n"; }
    void savedArgument() override { code<<"  mov rdi, [rsp + 8]\n"; }
    void joinArguments(int flags) override {
        code<<"  mov rsi, rax\n"; popTo("rdi");
        code<<"  mov edx, "<<flags<<"\n";
    }
    void stringArgument(string label) override { code<<"  lea rdi, [rip + "<<label<<"]\n"; }
    void drop() override { popTo("rcx"); }
    void load(int offset) override { code<<"  mov rax, "<<variable(offset)<<"\n"; }
    void loadField(int offset) override { code<<"  mov rax, [rax + "<<offset<<"]\n"; }
    void popField(int offset) override {
        popTo("rcx");
        code<<"  mov [rax + "<<offset<<"], rcx\n";
    }
    void require(string object) {
        string done="Lset"+to_string(++checks);
        code<<"  test "<<object<<", "<<object<<"\n  jnz "<<done<<"\n";
        runtime("sugya_field_error");
        label(done);
    }
    void requireObject() override { require("rax"); }
    // The address of a variable, or of the field reached through path.
    string walk(int offset,const vector<int>& path) {
        string address=variable(offset);
        for(size_t i=0;i<path.size();++i) {
            code<<"  mov r11, "<<address<<"\n";
            if(i) require("r11"); // a variable always has its object
            address="[r11 + "+to_string(path[i])+"]";
        }
        return address;
    }
    void store(int offset,const vector<int>& path,bool swap) override {
        string address=walk(offset,path);
        if(swap) code<<"  mov rdi, "<<address<<"\n";
        code<<"  mov "<<address<<", rax\n";
    }
    void storeParameter(int i,int offset) override { code<<"  mov "<<variable(offset)<<", "<<regs[i]<<"\n"; }
    void negate() override { code<<"  neg rax\n"; }
    void invert() override { code<<"  test rax, rax\n  sete al\n  movzx eax, al\n"; }
    void truth() override { code<<"  test rax, rax\n  setne al\n  movzx eax, al\n"; }
    void branch(bool nonzero,string label) override {
        code<<"  test rax, rax\n  "<<(nonzero?"jnz ":"jz ")<<label<<"\n";
    }
    void jump(string label) override { code<<"  jmp "<<label<<"\n"; }
    void compare(string op) override {
        static const map<string,string> cc={{">","g"},{"<","l"},{"==","e"},{"!=","ne"},{">=","ge"},{"<=","le"}};
        code<<"  cmp rax, rcx\n  set"<<cc.at(op)<<" al\n  movzx eax, al\n";
    }
    void arithmetic(string op) override {
        code<<"  "<<(op=="*"?"imul":op=="+"?"add":"sub")<<" rax, rcx\n";
    }
    void divide(bool remainder,string id) override {
        code<<"  test rcx, rcx\n  jz Lerr"<<id<<"\n  cmp rcx, -1\n  jne Ldiv"<<id
            <<"\n  mov rdx, 0x8000000000000000\n  cmp rax, rdx\n  jne Ldiv"<<id
            <<"\nLerr"<<id<<":\n  and rsp, -16\n  call "<<prefix<<"sugya_div_error\n  ud2\nLdiv"
            <<id<<":\n  cqo\n  idiv rcx\n";
        if (remainder) code<<"  mov rax, rdx\n";
    }
    void printNumber() override {
        code<<"  mov rsi, rax\n  lea rdi, [rip + Lfmt]\n  xor eax, eax\n  call "<<prefix<<"printf\n";
    }
    void leave() override { code<<"  leave\n  ret\n"; }
    string function(string label,int variables) override {
        return label+":\n  push rbp\n  mov rbp, rsp\n  sub rsp, "+to_string(16*((variables+1)/2))
            +"\n"+code.str()+"  xor eax, eax\n  leave\n  ret\n";
    }
    string choose(string object,const map<int,string>& cases,string otherwise) {
        string result="  mov r11, ["+object+" + 8]\n  shr r11, 32\n";
        for(auto& item:cases) result+="  cmp r11, "+to_string(item.first)+"\n  je "+item.second+"\n";
        return result+"  jmp "+otherwise+"\n";
    }
    string dispatch(string label,const map<int,string>& cases,string otherwise) override {
        return label+":\n"+choose("rdi",cases,otherwise);
    }
    string header() override { return ".intel_syntax noprefix\n.text\n.globl "+prefix+"main\n"; }
    string footer() override { return ".data\nLfmt: .asciz \"%lld\\n\"\n"; }
    string literal(string label,string bytes) override {
        ostringstream result;
        result<<label<<":\n";
        for(unsigned char byte:bytes) result<<"  .byte "<<int(byte)<<"\n";
        result<<"  .byte 0\n";
        return result.str();
    }
    string note() override {
#ifndef __APPLE__
        return ".section .note.GNU-stack,\"\",@progbits\n";
#else
        return "";
#endif
    }
    string end() override { return ""; }
    string peephole(string input) override {
        vector<string> out;
        istringstream in(input);
        string row;
        bool dead=false;
        while (getline(in,row)) {
            // MASM marks procedures with PROC and ENDP instead of a label.
            if (!row.empty() && (row.back()==':' || row[0]!=' ')) dead=false;
            if (dead) continue;
            if (row=="  sub rsp, 0") continue;
            if (row.rfind("  pop ",0)==0 && !out.empty() && out.back()=="  push rax") {
                out.pop_back();
                string reg=row.substr(6);
                if (reg=="rax") continue;
                row="  mov "+reg+", rax";
            }
            if ((row=="  mov rdi, rax" || row=="  mov rcx, rax") &&
                !out.empty() && out.back().rfind("  mov rax, ",0)==0) {
                row=row.substr(0,11)+out.back().substr(11);
                out.pop_back();
            }
            // A comparison immediately used as a condition can branch on flags.
            size_t n=out.size();
            if (row.rfind("  jz Lend",0)==0 && n>=4 && out[n-1]=="  test rax, rax" &&
                out[n-2]=="  movzx eax, al" && out[n-3].rfind("  set",0)==0 && out[n-4]=="  cmp rax, rcx") {
                static const map<string,string> inverse={{"g","le"},{"ge","l"},{"l","ge"},{"le","g"},{"e","ne"},{"ne","e"}};
                string cond=out[n-3].substr(5,out[n-3].size()-8);
                row="  j"+inverse.at(cond)+row.substr(4);
                out.resize(n-3);
                if (n>=8 && out[n-5]=="  pop rax" && out[n-6]=="  mov rcx, 0" &&
                    out[n-7]=="  push rax" && out[n-8].rfind("  mov rax, [rbp",0)==0) {
                    string addr=out[n-8].substr(11);
                    out.resize(n-8);
                    out.push_back("  cmp qword ptr "+addr+", 0");
                }
            }
            out.push_back(row);
            dead=row=="  ret" || row.rfind("  jmp ",0)==0;
        }
        ostringstream result;
        for (auto& x:out) result<<x<<"\n";
        return result.str();
    }
};

// Native Windows x64 uses the Microsoft ABI: RCX/RDX/R8/R9 arguments,
// 32 bytes of caller-owned shadow space, and stack arguments after it.
// This target emits MASM syntax for ml64 and the MSVC linker.
struct WindowsX86: X86 {
    int callReserve=0, callArguments=0;
    set<string> moduleCalls; // functions of imported modules
    string symbol(string name) override {
        for(string family:{"sugya_window_","sugya_math_","sugya_world_","sugya_file_","sugya_map_"})
            if(name.rfind(family,0)==0) moduleCalls.insert(name);
        return name;
    }
    string argumentRegister(int i) {
        static const vector<string> regs={"rcx","rdx","r8","r9"};
        return regs[i];
    }
    void line(int n) override { code<<"  ; line "<<n<<"\n"; }
    void prepareCall(size_t count) override {
        size_t stackArguments=count>4?count-4:0;
        // Both the saved values and the stack arguments affect alignment.
        callReserve=32+8*(stackArguments+(depth+stackArguments)%2);
        callArguments=8*count;
        code<<"  mov r11, rsp\n  sub rsp, "<<callReserve<<"\n";
    }
    void popArgument(int i) override {
        if(i<4) {
            code<<"  mov "<<argumentRegister(i)<<", [r11]\n";
            code<<"  add r11, 8\n";
        } else {
            code<<"  mov rax, [r11]\n  add r11, 8\n";
            code<<"  mov [rsp + "<<32+8*(i-4)<<"], rax\n";
        }
        --depth;
    }
    void call(string label) override {
        int reserve=callReserve;
        if(!reserve) reserve=32+(depth%2?8:0);
        if(!callReserve) code<<"  sub rsp, "<<reserve<<"\n";
        code<<"  call "<<label<<"\n";
        code<<"  add rsp, "<<reserve<<"\n";
        if(callArguments) code<<"  add rsp, "<<callArguments<<"\n";
        callReserve=callArguments=0;
    }
    void argument(int i,long long value) override {
        if(i<4) code<<"  mov "<<argumentRegister(i)<<", "<<value<<"\n";
        else throw runtime_error("Windows x64 supports only four register arguments");
    }
    void resultArgument() override { code<<"  mov rcx, rax\n"; }
    void variableArgument(int offset) override {
        code<<"  mov rcx, "<<variable(offset)<<"\n";
    }
    void savedArgument() override { code<<"  mov rcx, [rsp + 8]\n"; }
    void joinArguments(int flags) override {
        code<<"  mov rdx, rax\n";
        popTo("rcx");
        code<<"  mov r8d, "<<flags<<"\n";
    }
    void stringArgument(string label) override {
        code<<"  lea rcx, "<<label<<"\n";
    }
    void store(int offset,const vector<int>& path,bool swap) override {
        string address=walk(offset,path);
        if(swap) code<<"  mov rcx, "<<address<<"\n";
        code<<"  mov "<<address<<", rax\n";
    }
    void storeParameter(int i,int offset) override {
        if(i<4) code<<"  mov "<<variable(offset)<<", "<<argumentRegister(i)<<"\n";
        else {
            code<<"  mov r11, [rbp + "<<48+8*(i-4)<<"]\n";
            code<<"  mov "<<variable(offset)<<", r11\n";
        }
    }
    void printNumber() override {
        code<<"  mov rcx, rax\n";
        call("sugya_print_number");
    }
    void divide(bool remainder,string id) override {
        code<<"  test rcx, rcx\n  jz Lerr"<<id<<"\n  cmp rcx, -1\n  jne Ldiv"<<id
            <<"\n  mov rdx, 8000000000000000h\n  cmp rax, rdx\n  jne Ldiv"<<id
            <<"\nLerr"<<id<<":\n";
        call("sugya_div_error");
        code<<"  ud2\nLdiv"<<id<<":\n  cqo\n  idiv rcx\n";
        if(remainder) code<<"  mov rax, rdx\n";
    }
    string function(string label,int variables) override {
        // Windows commits stack pages in order, so touch each page of a large frame.
        // Argument registers must survive, and flags need not.
        string frame;
        int bytes=16*((variables+1)/2);
        for(;bytes>=4096;bytes-=4096) frame+="  sub rsp, 4096\n  test qword ptr [rsp], rsp\n";
        return label+" PROC\n  push rbp\n  mov rbp, rsp\n"+frame+"  sub rsp, "
            +to_string(bytes)+"\n"+code.str()
            +"  xor eax, eax\n  leave\n  ret\n"+label+" ENDP\n";
    }
    string dispatch(string label,const map<int,string>& cases,string otherwise) override {
        return label+" PROC\n"+choose("rcx",cases,otherwise)+label+" ENDP\n";
    }
    string header() override {
        // Only these are declared by use, since window.c is not always linked.
        string modules;
        for(auto& name:moduleCalls) modules+="EXTERN "+name+":PROC\n";
        return "OPTION CASEMAP:NONE\n.code\nPUBLIC main\n"
            "EXTERN sugya_object:PROC\n"
            "EXTERN sugya_ready:PROC\n"
            "EXTERN sugya_retain:PROC\n"
            "EXTERN sugya_retain_maybe:PROC\n"
            "EXTERN sugya_present:PROC\n"
            "EXTERN sugya_same:PROC\n"
            "EXTERN sugya_release:PROC\n"
            "EXTERN sugya_copy:PROC\n"
            "EXTERN sugya_join:PROC\n"
            "EXTERN sugya_print:PROC\n"
            "EXTERN sugya_read:PROC\n"
            "EXTERN sugya_div_error:PROC\n"
            "EXTERN sugya_field_error:PROC\n"
            "EXTERN sugya_print_number:PROC\n"
            "EXTERN sugya_array:PROC\n"
            "EXTERN sugya_array_of:PROC\n"
            "EXTERN sugya_extend:PROC\n"
            "EXTERN sugya_add:PROC\n"
            "EXTERN sugya_pop:PROC\n"
            "EXTERN sugya_length:PROC\n"
            "EXTERN sugya_get:PROC\n"
            "EXTERN sugya_set:PROC\n"
            "EXTERN sugya_set_field:PROC\n"
            "EXTERN sugya_text_compare:PROC\n"
            "EXTERN sugya_text_length:PROC\n"
            "EXTERN sugya_text_at:PROC\n"
            "EXTERN sugya_text_slice:PROC\n"
            "EXTERN sugya_text_find:PROC\n"
            "EXTERN sugya_text_contains:PROC\n"
            "EXTERN sugya_text_starts:PROC\n"
            "EXTERN sugya_text_ends:PROC\n"
            "EXTERN sugya_text_replace:PROC\n"
            "EXTERN sugya_text_trim:PROC\n"
            "EXTERN sugya_text_reverse:PROC\n"
            "EXTERN sugya_text_repeat:PROC\n"
            "EXTERN sugya_text_number:PROC\n"
            "EXTERN sugya_text_split:PROC\n"
            "EXTERN sugya_text_join:PROC\n"+modules;
    }
    string footer() override { return ".data\n"; }
    string literal(string label,string bytes) override {
        ostringstream result;
        result<<label;
        // MASM limits a line to 512 characters.
        for(size_t i=0;i<bytes.size();++i)
            result<<(i%16?",":i?"\n  db ":" db ")<<int((unsigned char)bytes[i]);
        result<<(bytes.empty()?" db 0\n":"\n  db 0\n");
        return result.str();
    }
    string note() override { return ""; }
    string end() override { return "END\n"; }
};

// Apple silicon, and any AAPCS64 system. X0 is both the result and the first
// argument. Each saved value takes 16 bytes, so SP is always aligned.
struct Arm64: Target {
    // Any 64-bit constant, 16 bits at a time.
    string symbol(string name) override { return prefix+name; }
    void immediate(string reg,unsigned long long value) {
        code<<"  mov "<<reg<<", #"<<(value&0xffff)<<"\n";
        for(int shift=16;shift<64;shift+=16) if((value>>shift)&0xffff)
            code<<"  movk "<<reg<<", #"<<((value>>shift)&0xffff)<<", lsl #"<<shift<<"\n";
    }
    // Unscaled offsets reach 256 bytes. Compute more distant addresses in X9.
    string variable(int offset) {
        if(offset<=256) return "[x29, #-"+to_string(offset)+"]";
        immediate("x9",offset);
        code<<"  sub x9, x29, x9\n";
        return "[x9]";
    }
    void line(int n) override { code<<"  // line "<<n<<"\n"; }
    void push() override { code<<"  str x0, [sp, #-16]!\n"; }
    void pop() override { popArgument(0); }
    void popArgument(int i) override { code<<"  ldr x"<<i<<", [sp], #16\n"; }
    void prepareCall(size_t) override {}
    void popOperands() override { code<<"  mov x1, x0\n"; pop(); }
    void call(string label) override { code<<"  bl "<<label<<"\n"; }
    void number(long long value) override { immediate("x0",value); }
    void argument(int i,long long value) override { immediate("x"+to_string(i),value); }
    void resultArgument() override {}
    void variableArgument(int offset) override { load(offset); }
    void savedArgument() override { code<<"  ldr x0, [sp, #16]\n"; }
    void joinArguments(int flags) override { popOperands(); immediate("x2",flags); }
    void stringArgument(string label) override {
#ifdef __APPLE__
        code<<"  adrp x0, "<<label<<"@PAGE\n  add x0, x0, "<<label<<"@PAGEOFF\n";
#else
        code<<"  adrp x0, "<<label<<"\n  add x0, x0, :lo12:"<<label<<"\n";
#endif
    }
    void drop() override { code<<"  add sp, sp, #16\n"; }
    void load(int offset) override { string address=variable(offset); code<<"  ldr x0, "<<address<<"\n"; }
    void loadField(int offset) override { code<<"  ldr x0, [x0, #"<<offset<<"]\n"; }
    void popField(int offset) override {
        popArgument(1);
        code<<"  str x1, [x0, #"<<offset<<"]\n";
    }
    void require(string object) {
        string done="Lset"+to_string(++checks);
        code<<"  cbnz "<<object<<", "<<done<<"\n";
        runtime("sugya_field_error");
        label(done);
    }
    void requireObject() override { require("x0"); }
    void store(int offset,const vector<int>& path,bool swap) override {
        string address=variable(offset);
        for(size_t i=0;i<path.size();++i) {
            code<<"  ldr x9, "<<address<<"\n";
            if(i) require("x9"); // a variable always has its object
            address="[x9, #"+to_string(path[i])+"]";
        }
        if(swap) code<<"  ldr x10, "<<address<<"\n";
        code<<"  str x0, "<<address<<"\n";
        if(swap) code<<"  mov x0, x10\n";
    }
    void storeParameter(int i,int offset) override { code<<"  str x"<<i<<", "<<variable(offset)<<"\n"; }
    void negate() override { code<<"  neg x0, x0\n"; }
    void invert() override { code<<"  cmp x0, #0\n  cset x0, eq\n"; }
    void truth() override { code<<"  cmp x0, #0\n  cset x0, ne\n"; }
    void branch(bool nonzero,string label) override {
        code<<"  "<<(nonzero?"cbnz":"cbz")<<" x0, "<<label<<"\n";
    }
    void jump(string label) override { code<<"  b "<<label<<"\n"; }
    void compare(string op) override {
        static const map<string,string> cc={{">","gt"},{"<","lt"},{"==","eq"},{"!=","ne"},{">=","ge"},{"<=","le"}};
        code<<"  cmp x0, x1\n  cset x0, "<<cc.at(op)<<"\n";
    }
    void arithmetic(string op) override {
        code<<"  "<<(op=="*"?"mul":op=="+"?"add":"sub")<<" x0, x0, x1\n";
    }
    // SDIV never traps, so both error cases are checked here as on x86.
    void divide(bool remainder,string id) override {
        code<<"  cbz x1, Lerr"<<id<<"\n  cmn x1, #1\n  b.ne Ldiv"<<id
            <<"\n  mov x2, #0x8000000000000000\n  cmp x0, x2\n  b.ne Ldiv"<<id
            <<"\nLerr"<<id<<":\n  bl "<<prefix<<"sugya_div_error\n  brk #1\nLdiv"<<id<<":\n";
        if (remainder) code<<"  sdiv x2, x0, x1\n  msub x0, x2, x1, x0\n";
        else code<<"  sdiv x0, x0, x1\n";
    }
    // Apple passes variadic arguments differently, so do not call printf directly.
    void printNumber() override { runtime("sugya_print_number"); }
    void leave() override { code<<"  mov sp, x29\n  ldp x29, x30, [sp], #16\n  ret\n"; }
    string function(string label,int variables) override {
        string body=code.str();
        code.str("");
        code<<label<<":\n  stp x29, x30, [sp, #-16]!\n  mov x29, sp\n";
        int bytes=16*((variables+1)/2);
        if(bytes>4095) { immediate("x9",bytes); code<<"  sub sp, sp, x9\n"; }
        else if(bytes) code<<"  sub sp, sp, #"<<bytes<<"\n";
        code<<body<<"  mov x0, #0\n";
        leave();
        return code.str();
    }
    string dispatch(string label,const map<int,string>& cases,string otherwise) override {
        code.str("");
        code<<label<<":\n  ldr x9, [x0, #8]\n  lsr x9, x9, #32\n";
        for(auto& item:cases) {
            immediate("x10",item.first);
            code<<"  cmp x9, x10\n  b.eq "<<item.second<<"\n";
        }
        code<<"  b "<<otherwise<<"\n";
        return code.str();
    }
    string header() override { return ".text\n.p2align 2\n.globl "+prefix+"main\n"; }
    string footer() override { return ".data\n"; }
    string literal(string label,string bytes) override {
        ostringstream result;
        result<<label<<":\n";
        for(unsigned char byte:bytes) result<<"  .byte "<<int(byte)<<"\n";
        result<<"  .byte 0\n";
        return result.str();
    }
    string note() override {
#ifndef __APPLE__
        return ".section .note.GNU-stack,\"\",@progbits\n";
#else
        return "";
#endif
    }
    string end() override { return ""; }
    string peephole(string input) override {
        const string save="  str x0, [sp, #-16]!",restore="  ldr x0, [sp], #16";
        vector<string> out;
        istringstream in(input);
        string row;
        bool dead=false;
        while (getline(in,row)) {
            if (!row.empty() && row.back()==':') dead=false;
            if (dead) continue;
            size_t n=out.size();
            // A value saved and restored at once only moves between registers.
            if (n && out[n-1]==save && row.rfind("  ldr x",0)==0 && row.size()>13 &&
                row.substr(row.size()-11)==", [sp], #16") {
                string reg=row.substr(6,row.size()-17);
                out.pop_back();
                if (reg=="x0") continue;
                row="  mov "+reg+", x0";
            }
            // Load a constant or variable on the right directly into X1.
            else if (row==restore && n>=3 && out[n-1]=="  mov x1, x0" && out[n-3]==save &&
                (out[n-2].rfind("  mov x0, #",0)==0 || out[n-2].rfind("  ldr x0, [x29",0)==0)) {
                string right=out[n-2];
                right[7]='1';
                out.resize(n-3);
                row=right;
            }
            // A comparison immediately used as a condition can branch on flags.
            else if (row.rfind("  cbz x0, Lend",0)==0 && n>=2 &&
                out[n-1].rfind("  cset x0, ",0)==0 && out[n-2].rfind("  cmp ",0)==0) {
                static const map<string,string> inverse={{"gt","le"},{"ge","lt"},{"lt","ge"},{"le","gt"},{"eq","ne"},{"ne","eq"}};
                row="  b."+inverse.at(out[n-1].substr(11))+row.substr(9);
                out.pop_back();
            }
            out.push_back(row);
            dead=row=="  ret" || row.rfind("  b ",0)==0;
        }
        ostringstream result;
        for (auto& x:out) result<<x<<"\n";
        return result.str();
    }
};

struct Compiler {
    Target& target;
    explicit Compiler(Target& t): target(t) {}
    map<string,int> slots;  // variables that exist at this point
    int variables=0;        // slots used so far by the function being emitted
    vector<string> tokens;
    size_t pos = 0;
    int line = 0, serial = 0;
    struct Block {
        string start, end; // start is where זיל goes, and is empty if not a loop
        int line;
        bool hasElse=false, before=false, thenReturns=false;
        string top="", counter=""; // of כל נ: where a round starts, and what counts
        vector<string> names={}, held={}; // variables of one round, and of all rounds
    };
    vector<Block> blocks;
    ostringstream literals;

    // A type is מנינא, מילתא, a class name, סדרא followed by any type, or מילון
    // followed by the type of its keys, which is מנינא or מילתא, and any type.
    // דילמא before a class is that object or ליכא, which is a null reference.
    // All but מנינא are counted references.
    using Type=string;
    struct Method { string runtime; vector<Type> args; Type returns; };
    const Type integer="מנינא", textual="מילתא";
    const Type arrayPrefix="סדרא ", mapPrefix="מילון ", maybePrefix="דילמא ";
    const Type nothing="ליכא"; // the type of ליכא itself, which fits any דילמא
    // Built-in objects, whose names exist only in a file that imports them. There
    // is one of each, so the value itself is empty.
    const Type window="כוותא", events="אירועים", mathematics="חושבנא", world="עלמא", files="כתבא";
    bool importable(const string& name) {
        return name==window || name==events || name==mathematics || name==world || name==files;
    }
    set<Type> imported;
    // Built-in classes that come with the window. A program may define its own
    // class or function with the same name instead.
    set<Type> shapes;
    bool managed(const Type& t) { return t!=integer; }
    bool isArray(const Type& t) { return t.rfind(arrayPrefix,0)==0; }
    bool isMap(const Type& t) { return t.rfind(mapPrefix,0)==0; }
    Type keyType(const Type& map) {
        return map.substr(mapPrefix.size(),map.find(' ',mapPrefix.size())-mapPrefix.size());
    }
    // The type of what an array or map holds, or the type itself.
    Type element(const Type& t) {
        if(isMap(t)) return t.substr(mapPrefix.size()+keyType(t).size()+1);
        return isArray(t)?t.substr(arrayPrefix.size()):t;
    }
    bool isMaybe(const Type& t) { return t.rfind(maybePrefix,0)==0; }
    // The type of the object, if there is one.
    Type certain(const Type& t) { return isMaybe(t)?t.substr(maybePrefix.size()):t; }
    bool isObject(const Type& t) { return classes.count(t) || interfaces.count(t); }
    // What remains after all arrays, maps and דילמא.
    Type innermost(Type t) {
        while(isArray(t) || isMap(t) || isMaybe(t)) t=isMaybe(t)?certain(t):element(t);
        return t;
    }
    bool known(const Type& t) {
        Type base=innermost(t);
        return base==integer || base==textual || classes.count(base) || interfaces.count(base) || imported.count(base);
    }
    // Objects and arrays cannot be printed or joined.
    void plain(const Type& t,string error) {
        if(t!=integer && t!=textual) throw runtime_error(error+t);
    }
    Type typeName() {
        string name=next();
        if(name=="סדרא") return arrayPrefix+typeName();
        if(name=="דילמא") {
            Type type=typeName();
            if(type==integer || type==textual || type!=innermost(type) || imported.count(type))
                throw runtime_error("דילמא מתאים רק למינא או לתנאי, ולא ל"+type);
            return maybePrefix+type;
        }
        if(name!="מילון") return name;
        Type key=next();
        if(key!=integer && key!=textual) throw runtime_error("מפתח של מילון הוא מנינא או מילתא, ולא "+key);
        return mapPrefix+key+" "+typeName();
    }
    // A field marked צניעא is private to the class that declares it.
    struct Variable { string name; Type type; string privateTo=""; };
    struct Function { string label; vector<Variable> args; Type returns; int line; bool hidden=false, abstract=false; };
    map<string,Function> functions;
    string current;
    bool returned=false; // whether every path to this point has returned
    static const size_t maxArguments=6;

    map<string,vector<Variable>> classes;
    set<string> customConstructors;
    // A subclass starts with the fields of its parent, so it can stand in for it.
    struct Class { string parent; int id, line; set<string> interfaces; };
    map<string,Class> declared; // classes of the program
    // An interface is a type with methods but no objects of its own. Its methods are
    // in functions, marked abstract.
    set<string> interfaces;
    map<string,string> dispatchers; // methods called by the class of the object
    string parentOf(const Type& t) {
        auto found=declared.find(t);
        return found==declared.end()?"":found->second.parent;
    }
    // Whether a value of one type may be used where another is required. Arrays
    // must match exactly, since a subclass array cannot accept a parent object.
    bool fits(Type actual,const Type& required) {
        if(isMaybe(required)) return actual==nothing || fits(certain(actual),certain(required));
        for(;!actual.empty();actual=parentOf(actual)) {
            if(actual==required) return true;
            auto found=declared.find(actual);
            if(found!=declared.end() && found->second.interfaces.count(required)) return true;
        }
        return false;
    }
    // Whether the result can be given where a type is required. A דילמא can stand
    // for its object, and then the program checks that there is one.
    bool accept(const Type& actual,const Type& required) {
        if(fits(actual,required)) return true;
        if(!isMaybe(actual) || !fits(certain(actual),required)) return false;
        present();
        return true;
    }
    void present() {
        target.resultArgument();
        target.runtime("sugya_present");
    }
    // The nearest type that two values share, or empty if there is none.
    Type common(const Type& a,const Type& b) {
        if(a==nothing || b==nothing) {
            const Type& other=a==nothing?b:a;
            return isObject(other)?maybePrefix+other:isMaybe(other) || other==nothing?other:"";
        }
        Type shared=certain(a);
        while(!shared.empty() && !fits(certain(b),shared)) shared=parentOf(shared);
        return !shared.empty() && (isMaybe(a) || isMaybe(b))?maybePrefix+shared:shared;
    }
    // The function that a class uses for a method, its own or an inherited one.
    string findMethod(const Type& type,const string& member) {
        for(Type t=type;!t.empty();t=parentOf(t))
            if(functions.count(t+"."+member)) return t+"."+member;
        throw runtime_error("פעולה לא מוכרת "+type+"."+member);
    }
    // Only the methods of a class may use its private members, on any object.
    void checkAccess(const Type& owner,const string& member) {
        if(!owners.count(current) || owners.at(current)!=owner)
            throw runtime_error(member+" צניעא במינא "+owner);
    }
    void checkMethod(const string& name) {
        size_t dot=name.find('.');
        if(functions.at(name).hidden) checkAccess(name.substr(0,dot),name.substr(dot+1));
    }
    // The class whose בנה creates an object, or empty for the generated constructor.
    Type constructorOwner(Type type) {
        while(!type.empty() && !customConstructors.count(type)) type=parentOf(type);
        return type;
    }
    // Where to call a method, given the class known here. Only a method that some
    // subclass replaces needs to look at the object.
    string methodLabel(const Type& type,const string& member) {
        string name=findMethod(type,member), key=type+"."+member;
        if(member=="בנה") return functions.at(name).label;
        if(dispatchers.count(key)) return dispatchers.at(key);
        bool replaced=interfaces.count(type);
        for(auto& item:declared)
            replaced=replaced || (fits(item.first,type) && findMethod(item.first,member)!=name);
        if(replaced) {
            string label="Lany"+to_string(dispatchers.size());
            return dispatchers[key]=label;
        }
        return functions.at(name).label;
    }
    string emitDispatchers() {
        string result;
        for(auto& item:dispatchers) {
            size_t dot=item.first.find('.');
            Type type=item.first.substr(0,dot);
            string member=item.first.substr(dot+1), name=findMethod(type,member);
            map<int,string> cases;
            for(auto& c:declared) if(fits(c.first,type))
                cases[c.second.id]=functions.at(findMethod(c.first,member)).label;
            // An interface has no version of its own, so any class can come last. If
            // no class implements it, no object exists and this is never called.
            string otherwise=!functions.at(name).abstract?functions.at(name).label:
                             cases.empty()?item.second:cases.rbegin()->second;
            for(auto c=cases.begin();c!=cases.end();)
                if(c->second==otherwise) c=cases.erase(c); else ++c;
            result+=target.dispatch(item.second,cases,otherwise);
        }
        return result;
    }
    // Whether objects of a class can lead to an object of another. A field may also
    // hold any subclass of its type, or any class that implements it.
    bool reaches(const Type& from,const Type& goal,set<Type>& seen) {
        for(auto& field:classes.at(from)) for(auto& c:declared) {
            if(!fits(c.first,innermost(field.type))) continue;
            if(c.first==goal) return true;
            if(seen.insert(c.first).second && reaches(c.first,goal,seen)) return true;
        }
        return false;
    }
    // A replacement must accept the same call and return the same type.
    void checkReplacement(const string& name,const string& replaced) {
        auto &own=functions.at(name), &base=functions.at(replaced);
        if(own.hidden || base.hidden)
            throw runtime_error("פעולה צניעא אינה יכולה להחליף או להיות מוחלפת: "+name);
        bool same=own.returns==base.returns && own.args.size()==base.args.size();
        for(size_t i=1;same && i<own.args.size();++i) same=own.args[i].type==base.args[i].type;
        if(!same) throw runtime_error("החתימה של "+name+" שונה מזו של "+replaced);
    }
    // Classes whose objects can lead back to themselves. Counting references may
    // not free these, so the runtime also looks for circles of them.
    set<Type> cyclic;
    // The generated constructor needs an object for each field that has to hold one,
    // so a class that needs itself could never be created. בנה may use דידי instead.
    void checkCreation() {
        set<Type> possible;
        for(size_t before=string::npos;before!=possible.size();) {
            before=possible.size();
            for(auto& item:declared) {
                bool ready=true;
                if(constructorOwner(item.first).empty()) for(auto& field:classes.at(item.first)) {
                    if(!declared.count(field.type)) continue;
                    bool any=false;
                    for(auto& type:possible) any=any || fits(type,field.type);
                    ready=ready && any;
                }
                if(ready) possible.insert(item.first);
            }
        }
        for(auto& item:declared) if(!possible.count(item.first)) {
            line=item.second.line;
            throw runtime_error("אין דרך ליצור "+item.first+" ראשון, כי הוא צריך עצם שעוד לא נוצר. לשדה כזה יש להוסיף דילמא");
        }
    }
    void checkClasses() {
        for(auto& item:declared) {
            // Fields may name classes declared later. Those of the parent come first.
            line=item.second.line;
            auto& fields=classes.at(item.first);
            size_t own=item.second.parent.empty()?0:classes.at(item.second.parent).size();
            for(size_t i=own;i<fields.size();++i)
                if(!known(fields[i].type)) throw runtime_error("סוג לא מוכר "+innermost(fields[i].type));
        }
        checkCreation();
        for(auto& item:declared) {
            const Type& type=item.first;
            const string& parent=item.second.parent;
            line=item.second.line;
            set<Type> seen;
            if(reaches(type,type,seen)) cyclic.insert(type);
            for(auto& f:functions) {
                size_t dot=f.first.find('.');
                if(!f.second.abstract || !item.second.interfaces.count(f.first.substr(0,dot))) continue;
                string member=f.first.substr(dot+1), own;
                for(Type t=type;own.empty() && !t.empty();t=parentOf(t))
                    if(functions.count(t+"."+member)) own=t+"."+member;
                if(own.empty()) throw runtime_error("חסר ב"+type+" מהלך שנדרש בתנאי: "+f.first);
                checkReplacement(own,f.first);
            }
            if(parent.empty()) continue;
            if(classes.at(type).size()>classes.at(parent).size() && !customConstructors.count(type) &&
               !constructorOwner(parent).empty())
                throw runtime_error("ל"+parent+" יש בנה, ולכן גם "+type+" צריך בנה");
        }
        for(auto& item:functions) {
            size_t dot=item.first.find('.');
            if(dot==string::npos) continue;
            string member=item.first.substr(dot+1);
            if(member=="בנה") continue;
            for(Type t=parentOf(item.first.substr(0,dot));!t.empty();t=parentOf(t)) {
                line=item.second.line;
                if(functions.count(t+"."+member)) checkReplacement(item.first,t+"."+member);
            }
        }
    }
    // אב has been read: the parent's own version of a method, on this object.
    Type parentCall() {
        if(!owners.count(current) || parentOf(owners.at(current)).empty())
            throw runtime_error("אב מחוץ למינא שיש לו תולדת");
        Type parent=parentOf(owners.at(current));
        expect(".");
        string member=identifier();
        expect("(");
        if(member=="בנה" && constructorOwner(parent).empty()) {
            // The generated constructor only sets the fields.
            auto& fields=classes.at(parent);
            fieldValues(fields);
            for(size_t i=fields.size();i>0;--i) {
                bool counted=managed(fields[i-1].type);
                target.pop();
                target.store(slot("דידי"),{int(16+8*(i-1))},counted);
                if(counted) target.runtime("sugya_release");
            }
            target.number(0);
            return integer;
        }
        string name=findMethod(parent,member);
        checkMethod(name);
        target.load(slot("דידי"));
        callFunction(name,true);
        return functions.at(name).returns;
    }
    set<string> fixed;      // constants of the function being emitted
    // Constants of the main program with a simple value, which functions share.
    // Each use there evaluates these tokens again. Empty if it is not simple.
    map<string,vector<string>> constants;
    // קבוע is not reserved: only a declaration has a name directly after it.
    bool startsConstant() {
        static const set<string> others={"=",".","[","(","+","-"};
        return tokens.size()>1 && tokens[0]=="קבוע" && !others.count(tokens[1]);
    }
    void recordConstant() {
        static const set<string> simple={"(",")","+","-","*","/","%","==","!=","<",">","<=",">=","&&","||","!","צרף","אין","לאו"};
        if(tokens.size()<4 || constants.count(tokens[1])) return;
        vector<string> value(tokens.begin()+3,tokens.end());
        for(auto& token:value) {
            auto known=constants.find(token);
            if(token[0]!='"' && !isdigit((unsigned char)token[0]) && !simple.count(token) &&
               (known==constants.end() || known->second.empty())) { value.clear(); break; }
        }
        constants[tokens[1]]=value;
    }
    Type constant(string name) {
        auto value=constants.at(name);
        if(value.empty()) throw runtime_error("הערך של "+name+" מחושב, ולכן אינו מוכר בתוך פעולה");
        size_t position=pos,end=chainEnd;
        value.swap(tokens);
        pos=0; chainEnd=string::npos;
        Type type=expr();
        value.swap(tokens);
        pos=position; chainEnd=end;
        return type;
    }
    map<string,Type> types; // variables of the function being emitted
    map<string,string> owners;
    // Byte offset of a field, replacing type by the type of the field.
    int fieldOffset(Type& type,string key) {
        if(!classes.count(type)) throw runtime_error("אין שדות לסוג "+type);
        auto& fields=classes.at(type);
        for(size_t i=0;i<fields.size();++i) if(fields[i].name==key) {
            if(!fields[i].privateTo.empty()) checkAccess(fields[i].privateTo,key);
            type=fields[i].type;
            return 16+8*i;
        }
        throw runtime_error("שדה לא מוכר "+key);
    }
    void importShapes() {
        const vector<Variable> common={{"ימה",integer},{"קדימה",integer},{"מוצג",integer},{"צבע ",integer}};
        const map<string,vector<Variable>> own={
            {"עיגול",{{"רדיוס",integer}}},
            {"מלבן",{{"רוחב",integer},{"גובה",integer}}},
            {"תמונה",{{"קובץ",textual},{"רוחב",integer},{"גובה",integer}}},
            {"כיתוב",{{"תוכן",textual},{"גודל",integer}}}
        };
        // The order is that of the fields in window.c. The space keeps the color
        // out of reach, since צבע() sets it.
        for(auto& item:own) {
            if(classes.count(item.first) || interfaces.count(item.first) || functions.count(item.first)) continue;
            shapes.insert(item.first);
            auto& fields=classes[item.first]=common;
            fields.insert(fields.end(),item.second.begin(),item.second.end());
        }
    }
    void constructShape(string type) {
        static const map<string,Method> constructors={
            {"עיגול",{"circle",{integer,integer,integer},""}},
            {"מלבן",{"rectangle",{integer,integer,integer,integer},""}},
            {"תמונה",{"image",{textual,integer,integer,integer,integer},""}},
            {"כיתוב",{"text",{textual,integer,integer,integer},""}}
        };
        runtimeCall(type,"sugya_window_new_",constructors.at(type),0);
    }
    // The shape is an owned result, and the runtime consumes it.
    Type shapeMethod(string name) {
        static const map<string,Method> methods={
            {"צבע",{"color",{integer,integer,integer},integer}},
            {"נלחץ",{"clicked",{},integer}},
            {"הסר",{"remove",{},integer}}
        };
        if(!methods.count(name)) throw runtime_error("פעולה לא מוכרת "+name);
        target.push();
        return runtimeCall(name,"sugya_window_shape_",methods.at(name),1);
    }
    // Save one value for each field.
    void fieldValues(const vector<Variable>& fields) {
        for(size_t i=0;i<fields.size();++i) {
            if(i) expect(",");
            if(!accept(expr(),fields[i].type)) throw runtime_error("סוג שדה שגוי "+fields[i].name);
            target.push();
        }
        expect(")");
    }
    // Create an object from the saved field values. The upper half of the mask
    // holds the class, and bit 30 tells whether it can be part of a circle.
    void createObject(const Type& type) {
        auto& fields=classes.at(type);
        long long mask=(long long)declared.at(type).id<<32|(long long)cyclic.count(type)<<30;
        for(size_t i=0;i<fields.size();++i) if(managed(fields[i].type)) mask|=1LL<<i;
        target.argument(0,fields.size());
        target.argument(1,mask);
        target.runtime("sugya_object");
        for(size_t i=fields.size();i>0;--i) target.popField(16+8*(i-1));
    }
    void construct(string type) {
        if(shapes.count(type)) { constructShape(type); return; }
        auto& fields=classes.at(type);
        Type owner=constructorOwner(type);
        if(owner.empty()) {
            fieldValues(fields);
            createObject(type);
            return;
        }
        // Until בנה sets them, fields are zero, empty text, an empty array or ליכא.
        // There is no empty object, so sugya_ready checks that none is missing.
        long long required=0;
        for(size_t i=0;i<fields.size();++i) {
            auto& field=fields[i];
            if(field.type==textual) {
                string label="Lstr"+to_string(++serial);
                literals<<target.literal(label,"");
                target.stringArgument(label);
                target.runtime("sugya_copy");
            } else if(isArray(field.type)) {
                target.argument(0,0);
                target.argument(1,managed(element(field.type)));
                target.runtime("sugya_array");
            } else if(isMap(field.type)) newMap(field.type);
            else {
                if(managed(field.type) && !isMaybe(field.type)) required|=1LL<<i;
                target.number(0);
            }
            target.push();
        }
        createObject(type);
        target.push();
        callFunction(owner+".בנה",true);
        target.pop();
        if(required) {
            target.resultArgument();
            target.argument(1,required);
            target.runtime("sugya_ready");
        }
    }
    void newMap(const Type& type) {
        target.argument(0,keyType(type)==textual);
        target.argument(1,managed(element(type)));
        target.runtime("sugya_map_new");
    }
    // מילון has been read: its types follow.
    Type createMap() {
        --pos;
        Type type=typeName();
        if(!known(type)) throw runtime_error("סוג לא מוכר "+innermost(type));
        expect("("); expect(")");
        newMap(type);
        return type;
    }
    // The map is an owned result. The runtime consumes it and any key or value.
    Type mapMethod(const Type& type,string name) {
        const Type key=keyType(type), value=element(type);
        const map<string,Method> methods={
            {"מנין",{"length",{},integer}},
            {"מכיל",{"contains",{key},integer}},
            {"מחק",{"remove",{key},integer}},
            {"מצא",{"find",{key,value},value}},
            {"מפתחות",{"keys",{},arrayPrefix+key}}
        };
        if(!methods.count(name)) throw runtime_error("פעולה לא מוכרת "+type+"."+name);
        target.push();
        if(name=="מצא" && isObject(value)) {
            // The alternative may be ליכא, and then so may the result.
            if(!accept(expr(),key)) throw runtime_error("סוג ארגומנט שגוי, נדרש "+key);
            target.push();
            if(!take(",")) throw runtime_error("מספר ארגומנטים שגוי "+name);
            Type other=expr(), result=fits(other,value)?value:maybePrefix+value;
            if(!fits(other,result)) throw runtime_error("סוג ארגומנט שגוי, נדרש "+result);
            target.push();
            if(!take(")")) throw runtime_error("מספר ארגומנטים שגוי "+name);
            return finishCall("sugya_map_find",3,result);
        }
        return runtimeCall(name,"sugya_map_",methods.at(name),1);
    }
    // סדרא has been read: an element type and an optional initial length follow.
    Type createArray() {
        --pos;
        Type type=typeName(), item=element(type);
        if(!known(type)) throw runtime_error("סוג לא מוכר "+innermost(item));
        expect("(");
        if(take(")")) target.number(0);
        else {
            if(item!=integer && item!=textual) throw runtime_error("אין ערך התחלתי לסוג "+item);
            number(expr());
            expect(")");
        }
        target.resultArgument();
        target.argument(1,managed(item));
        target.runtime("sugya_array");
        return type;
    }
    // [ has been read. The first element decides the type.
    Type arrayLiteral() {
        if(peek()=="]") throw runtime_error("סדרא ריקה צריכה סוג, כגון סדרא מנינא()");
        Type item=expr();
        target.resultArgument();
        target.argument(1,managed(item));
        target.runtime("sugya_array_of");
        while(take(",")) {
            target.push();
            // Different subclasses make an array of the nearest class they share.
            Type shared=common(item,expr());
            if(shared.empty()) throw runtime_error("סוג איבר שגוי, נדרש "+item);
            item=shared;
            target.joinArguments(0);
            target.runtime("sugya_extend");
        }
        expect("]");
        if(item==nothing) throw runtime_error(untyped);
        return arrayPrefix+item;
    }
    // The array is an owned result, and the runtime consumes it.
    Type arrayMethod(const Type& type,string name) {
        Type item=element(type);
        if(name=="הוסף") {
            target.push();
            if(!accept(expr(),item)) throw runtime_error("סוג איבר שגוי, נדרש "+item);
            expect(")");
            target.joinArguments(0);
            target.runtime("sugya_add");
            return integer;
        }
        if(name!="מנין" && name!="שלוף") throw runtime_error("פעולה לא מוכרת "+type+"."+name);
        expect(")");
        target.resultArgument();
        target.runtime(name=="מנין"?"sugya_length":"sugya_pop");
        return name=="מנין"?integer:item;
    }
    // The text is an owned result. The runtime consumes it and any text arguments.
    Type textMethod(string name) {
        const Type list=arrayPrefix+textual;
        const map<string,Method> methods={
            {"מנין",{"length",{},integer}},
            {"קטע",{"slice",{integer,integer},textual}},
            {"מקום",{"find",{textual},integer}},
            {"מכיל",{"contains",{textual},integer}},
            {"פותח",{"starts",{textual},integer}},
            {"מסיים",{"ends",{textual},integer}},
            {"החלף",{"replace",{textual,textual},textual}},
            {"קצוץ",{"trim",{},textual}},
            {"הפוך",{"reverse",{},textual}},
            {"כפול",{"repeat",{integer},textual}},
            {"מספר",{"number",{},integer}},
            {"חלק",{"split",{textual},list}},
            {"חבר",{"join",{list},textual}}
        };
        if(!methods.count(name)) throw runtime_error("פעולה לא מוכרת "+textual+"."+name);
        target.push();
        return runtimeCall(name,"sugya_text_",methods.at(name),1);
    }
    // One name may have several forms, which differ in their arguments.
    Type importedMethod(Type module,string name) {
        const Type numbers=arrayPrefix+integer, texts=arrayPrefix+textual;
        // An automatic component leaves its position and size to the layout.
        struct Form { Method method; bool automatic=false; };
        using Forms=map<string,vector<Form>>;
        const Forms eventForms={
            {"לחוץ",{{{"held",{textual},integer}}}},
            {"נלחץ",{{{"key",{textual},integer}}}},
            {"שוחרר",{{{"released",{textual},integer}}}},
            {"הוקלד",{{{"typed",{},textual}}}},
            {"ימה",{{{"mouse_left",{},integer}}}},
            {"קדימה",{{{"mouse_up",{},integer}}}},
            {"זז",{{{"mouse_moved",{},integer}}}},
            {"עכבר",{{{"mouse_down",{},integer}}}},
            {"קליק",{{{"mouse_clicked",{},integer}}}},
            {"גלגל",{{{"mouse_wheel",{},integer}}}}
        };
        const Forms windowForms={
            {"התחל",{{{"open",{textual,integer,integer},integer}}}},
            {"פעיל",{{{"active",{},integer}}}},
            {"סגור",{{{"close",{},integer}}}},
            {"גמיש",{{{"flexible",{integer,integer},integer}}}},
            {"מידות",{{{"size",{},numbers}}}},
            {"הנפש",{{{"animate",{integer},integer}}}},
            {"זמן",{{{"time",{},integer}}}},
            {"צבע",{{{"color",{integer,integer,integer},integer}}}},
            {"מלבן",{{{"rectangle",{integer,integer,integer,integer},integer}}}},
            {"מעוגל",{{{"rounded",{integer,integer,integer,integer,integer},integer}}}},
            {"עיגול",{{{"circle",{integer,integer,integer},integer}}}},
            {"קו",{{{"line",{integer,integer,integer,integer,integer},integer}}}},
            {"תמונה",{{{"image",{textual},integer},true},
                      {{"image",{textual,integer,integer,integer,integer},integer}}}},
            {"כתוב",{{{"label",{textual},integer}},{{"label_sized",{textual,integer},integer}},
                     {{"write",{textual,integer,integer,integer},integer}}}},
            {"רוחב",{{{"width",{textual,integer},integer}}}},
            {"נלחץ",{{{"clicked",{integer,integer,integer,integer},integer}}}},
            {"שורה",{{{"row",{},integer}},{{"row_equal",{integer},integer}},{{"row_shares",{numbers},integer}}}},
            {"עמודה",{{{"column",{},integer}}}},
            {"גלילה",{{{"scroll",{integer},integer}}}},
            {"סוף",{{{"end",{},integer}}}},
            {"רווח",{{{"space",{integer},integer}}}},
            {"כיוון",{{{"direction",{integer},integer}}}},
            {"מקום",{{{"place",{integer,integer,integer,integer},integer}}}},
            {"שטח",{{{"area",{integer},numbers}}}},
            {"כפתור",{{{"button",{textual},integer},true},
                      {{"button",{textual,integer,integer,integer,integer},integer}}}},
            {"שדה",{{{"field",{textual},textual},true},
                    {{"field",{textual,integer,integer,integer,integer},textual}}}},
            {"עורך",{{{"editor",{textual,integer},textual}}}},
            {"סימון",{{{"check",{textual,integer},integer}}}},
            {"מחוון",{{{"slider",{integer,integer,integer},integer}}}},
            {"בחירה",{{{"choice",{texts,integer},integer}}}}
        };
        const Forms mathForms={
            {"פאי",{{{"pi",{integer},integer}}}},
            {"אלכסון",{{{"diagonal",{integer},integer}}}},
            {"אוילר",{{{"euler",{integer},integer}}}},
            {"אקראי",{{{"random",{integer,integer},integer}}}},
            {"זרע",{{{"seed",{integer},integer}}}},
            {"מוחלט",{{{"absolute",{integer},integer}}}},
            {"מזער",{{{"minimum",{integer,integer},integer}}}},
            {"מרב",{{{"maximum",{integer,integer},integer}}}},
            {"חזקה",{{{"power",{integer,integer},integer}}}},
            {"שורש",{{{"root",{integer},integer}}}},
            {"לוג",{{{"logarithm",{integer,integer},integer}}}},
            {"מחלק",{{{"divisor",{integer,integer},integer}}}},
            {"כפולה",{{{"multiple",{integer,integer},integer}}}},
            {"עצרת",{{{"factorial",{integer},integer}}}},
            {"ראשוני",{{{"prime",{integer},integer}}}},
            {"סינוס",{{{"sine",{integer,integer},integer}}}},
            {"קוסינוס",{{{"cosine",{integer,integer},integer}}}}
        };
        const Forms worldForms={
            {"ארגומנטים",{{{"arguments",{},texts}}}},
            {"שורה",{{{"line",{},textual}}}},
            {"נשאר",{{{"more",{},integer}}}},
            {"סביבה",{{{"variable",{textual},textual}}}},
            {"זמן",{{{"time",{},integer}}}},
            {"שגיאה",{{{"error",{textual},integer}}}},
            {"סיים",{{{"exit",{integer},integer}}}}
        };
        const Forms fileForms={
            {"קרא",{{{"read",{textual},textual}}}},
            {"כתוב",{{{"write",{textual,textual},integer}}}},
            {"הוסף",{{{"append",{textual,textual},integer}}}},
            {"קיים",{{{"exists",{textual},integer}}}},
            {"מחק",{{{"remove",{textual},integer}}}}
        };
        const Forms& methods=module==mathematics?mathForms:module==events?eventForms:
            module==world?worldForms:module==files?fileForms:windowForms;
        const string family=module==mathematics?"sugya_math_":module==world?"sugya_world_":
            module==files?"sugya_file_":"sugya_window_";
        if(!methods.count(name)) throw runtime_error("פעולה לא מוכרת "+module+"."+name);
        vector<Type> args;
        if(!take(")")) {
            do { args.push_back(expr()); target.push(); } while(take(","));
            expect(")");
        }
        bool counted=false;
        for(auto& form:methods.at(name)) {
            if(form.method.args!=args) { counted=counted||form.method.args.size()==args.size(); continue; }
            size_t count=args.size();
            if(form.automatic) for(int i=0;i<4;++i,++count) {
                target.number(-4611686018427387904LL); // AUTOMATIC in window.c
                target.push();
            }
            return finishCall(family+form.method.runtime,count,form.method.returns);
        }
        throw runtime_error((counted?"סוג ארגומנט שגוי ":"מספר ארגומנטים שגוי ")+name);
    }
    // Pass the saved values as arguments.
    Type finishCall(string function,size_t count,Type returns) {
        target.prepareCall(count);
        while(count) target.popArgument(--count);
        target.runtime(function);
        return returns;
    }
    // Call a runtime function whose first arguments may already be saved.
    Type runtimeCall(string name,string family,const Method& m,size_t saved) {
        for(size_t i=0;i<m.args.size();++i) {
            if(peek()==")" || (i && !take(","))) throw runtime_error("מספר ארגומנטים שגוי "+name);
            Type actual=expr();
            if(!accept(actual,m.args[i])) throw runtime_error("סוג ארגומנט שגוי, נדרש "+m.args[i]);
            target.push();
        }
        if(!take(")")) throw runtime_error("מספר ארגומנטים שגוי "+name);
        return finishCall(family+m.runtime,m.args.size()+saved,m.returns);
    }
    // Assign to an element, or to a field of an object reached through one.
    // The container is held while the index and then the value are evaluated.
    void assignThroughIndex(size_t start,size_t equals) {
        size_t last=equals-1;
        bool indexed=tokens[last]=="]";
        if(indexed) {
            for(int depth=1;depth && last>start;) {
                --last;
                if(tokens[last]=="]") ++depth;
                else if(tokens[last]=="[") --depth;
            }
        } else --last;
        if(last<=start || tokens[last]!=(indexed?"[":".")) throw runtime_error("יעד השמה לא חוקי");
        pos=start;
        chainEnd=last;
        Type type=primary();
        chainEnd=string::npos;
        if(pos!=last || calledInChain) throw runtime_error("יעד השמה לא חוקי");
        if(isMaybe(type)) { present(); type=certain(type); }
        target.push();
        ++pos;
        bool mapped=false;
        if(indexed) {
            if(!isArray(type) && !isMap(type)) throw runtime_error("אין איברים לסוג "+type);
            mapped=isMap(type);
            index(type);
            type=element(type);
        } else target.number((fieldOffset(type,identifier())-16)/8);
        target.push();
        expect("=");
        Type actual=expr();
        if(!accept(actual,type)) throw runtime_error("אין להשים "+actual+" במקום "+type);
        target.push();
        target.prepareCall(3);
        for(int i=2;i>=0;--i) target.popArgument(i);
        target.runtime(mapped?"sugya_map_set":indexed?"sugya_set":"sugya_set_field");
    }
    // [ has been read: a position, or a key of a map.
    void index(const Type& container) {
        Type actual=expr();
        if(!isMap(container)) number(actual);
        else if(actual!=keyType(container)) throw runtime_error("סוג מפתח שגוי, נדרש "+keyType(container));
        expect("]");
    }
    // Release the object saved on top of the stack, keeping the result.
    void releaseSaved() {
        target.push();
        target.savedArgument();
        target.runtime("sugya_release");
        target.pop();
        target.drop();
    }
    // A method receiver arrives as the result. The callee borrows it, so an owned
    // receiver is saved and released here. The callee owns all other arguments.
    // A method may be called at another label, which selects it by the object.
    void callFunction(string name,bool method=false,bool owned=false,string label="") {
        if (!functions.count(name)) throw runtime_error("פעולה לא מוכרת "+name);
        auto& f=functions.at(name);
        size_t count=0;
        if(method) {
            if(owned) target.push();
            target.push(); ++count;
        }
        if (!take(")")) {
            do {
                Type type=expr();
                if(count<f.args.size() && !accept(type,f.args[count].type))
                    throw runtime_error("סוג ארגומנט שגוי "+f.args[count].name);
                target.push(); ++count;
            } while (take(","));
            expect(")");
        }
        if (count!=f.args.size()) throw runtime_error("מספר ארגומנטים שגוי "+name);
        // Restore in reverse order so nested calls cannot overwrite earlier arguments.
        target.prepareCall(count);
        while (count) target.popArgument(--count);
        target.call(label.empty()?f.label:label);
        if(method && owned) releaseSaved();
    }
    string identifier() {
        string name=next();
        unsigned char c=name[0];
        if (!(isalpha(c)||c=='_'||c>=128) || name=="יהא" || name=="הדרן" ||
            name=="תא" || name=="כל" || name=="אי" || name=="מהלך" || name=="אמר" || name=="הדר" || name=="ואי" || name=="פוק" || name=="זיל" || name=="אין" || name=="לאו" || name=="בעי" || name=="צרף" || name=="מינא" || name=="סדרא" || name=="מילון" || name=="דילמא" || name=="ליכא" || name=="תולדת" || name=="אב" || name=="צניעא" || name=="תנאי" || name=="מקיים")
            throw runtime_error("שם לא חוקי");
        return name;
    }

    bool words=false;
    void lex(const string& s) {
        if (!words) { lexClassic(s); return; }
        tokens.clear();
        pos=0;
        static const map<string,string> aliases={
            {"ליהוי","="},{"אוסיף","+"},{"בציר","-"},{"זימני","*"},
            {"פליג","/"},{"שיורא","%"},{"שוי","=="},{"שאני","!="},
            {"טפי",">"},{"זוטר","<"},{"ובהדי","&&"},{"או","||"},
            {"לא","!"},{"פתח","("},{"סתום",")"},{"ותו",","},
            {"אפס","0"},{"חד","1"},{"תרין","2"},{"תלת","3"},{"ארבע","4"},
            {"חמש","5"},{"שית","6"},{"שבע","7"},{"תמני","8"},{"תשע","9"},{"עשר","10"}
        };
        istringstream input(s);
        string a,b,c;
        if (input>>a>>b>>c && a=="תא" && b=="שמע" && c=="מילתא") {
                string text;
                getline(input,text);
                if (!text.empty() && text.back()=='\r') text.pop_back();
                auto start=text.find_first_not_of(" \t");
                tokens={"תא","שמע","(","\""+(start==string::npos?string():text.substr(start)),")"};
                return;
             }
        lexClassic(s);
        vector<string> raw;
        raw.swap(tokens);
        for (const auto& w:raw) {
            if (w=="פירושא") break;
            if (w=="שוי" && tokens.size()>=2 && tokens.back()=="||" &&
                (tokens[tokens.size()-2]==">" || tokens[tokens.size()-2]=="<")) {
                tokens.pop_back();
                tokens.back()+= "=";
                continue;
            }
            if (w.front()!='"' && w.find_first_of("+-*/%=!<>&|")!=string::npos)
                throw runtime_error("בלשון ארמית יש להשתמש במילים");
            tokens.push_back(aliases.count(w)?aliases.at(w):w);
        }
        if (tokens.size()>=2 && tokens[0]=="תא" && tokens[1]=="שמע") {
            if (tokens.size()>=4 && tokens[2]=="(" && tokens[3].front()=='"') return;
            tokens.insert(tokens.begin()+2,"(");
            tokens.push_back(")");
        }
    }
    void lexClassic(const string& s) {
        tokens.clear();
        pos = 0;
        for (size_t i=0; i<s.size();) {
            unsigned char c=s[i];
            if (c=='#') break;
            if (isspace(c)) { ++i; continue; }
            size_t begin=i++;
            if (c=='"') {
                string value(1,'"');
                while (i<s.size() && s[i]!='"') {
                    char ch=s[i++];
                    if (ch=='\\') {
                        if (i==s.size()) throw runtime_error("חסר תו");
                        ch=s[i++];
                        if (ch=='n') ch='\n';
                        else if (ch=='t') ch='\t';
                        else if (ch!='"' && ch!='\\') throw runtime_error("תו לא מוכר");
                    }
                    if (!ch) throw runtime_error("תו אפס");
                    value+=ch;
                }
                if (i==s.size()) throw runtime_error("חסרות מרכאות");
                ++i;
                tokens.push_back(value);
                continue;
            }
            if (isalnum(c) || c=='_' || c>=128) {
                while (i<s.size()) {
                    unsigned char d=s[i];
                    if (!(isalnum(d) || d=='_' || d>=128)) break;
                    ++i;
                }
            } else if ((c=='&'||c=='|') && i<s.size() && s[i]==c) ++i;
            else if (string("<>=!").find(c)!=string::npos && i<s.size() && s[i]=='=') ++i;
            if (words && s.substr(begin,i-begin)=="פירושא") break;
            tokens.push_back(s.substr(begin,i-begin));
        }
    }
    string peek() { return pos<tokens.size()?tokens[pos]:""; }
    string next() {
        if (peek().empty()) throw runtime_error("חסר ביטוי");
        return tokens[pos++];
    }
    bool take(string s) {
        if (peek()!=s) return false;
        ++pos;
        return true;
    }
    void expect(string s) {
        if (!take(s)) throw runtime_error("ציפיתי ל־"+s);
    }
    int slot(string name) {
        if (!slots.count(name)) throw runtime_error("משתנה לא מוכר "+name);
        return slots.at(name);
    }
    // Every expression leaves its value as the result. Save left operands on the stack.
    void number(const Type& type) {
        if (type!=integer) throw runtime_error("ציפיתי למנינא וקיבלתי "+type);
    }
    bool borrowed(string name) { return name=="דידי" && owners.count(current); }
    void cleanup() {
        for (auto& v:types) if (managed(v.second) && !borrowed(v.first)) {
            target.push();
            target.variableArgument(slot(v.first));
            target.runtime("sugya_release");
            target.pop();
        }
    }
    void checkNew(const string& name) {
        if ((classes.count(name) && !shapes.count(name)) || interfaces.count(name) || slots.count(name) || imported.count(name)) throw runtime_error("משתנה כבר קיים");
    }
    // Give the result to a new variable, which lives until its block ends.
    void declareVariable(const string& name,const Type& type) {
        types[name]=type;
        int offset=8*(++variables);
        slots[name]=offset;
        target.store(offset,{},false);
        if(!blocks.empty()) blocks.back().names.push_back(name);
    }
    void releaseVariables(const vector<string>& names) {
        for(auto& name:names) if(managed(types.at(name))) {
            target.variableArgument(slot(name));
            target.runtime("sugya_release");
        }
    }
    void forget(vector<string>& names) {
        for(auto& name:names) { slots.erase(name); types.erase(name); fixed.erase(name); }
        names.clear();
    }
    // The end of a block: its variables exist no longer.
    void leaveScope(vector<string>& names) {
        releaseVariables(names);
        forget(names);
    }
    // כל has been read: a name, then either מן and עד, or בגו. The limit and the
    // array are evaluated once. Their names have a space, so no program can use them.
    void countedLoop() {
        string name=identifier(), id=to_string(++serial);
        string counter=name, limit="עד "+id, list="בגו "+id;
        checkNew(name);
        bool range=take("מן");
        Type type=integer;
        Block block{"Lnext"+id,"Lend"+id,line,false,returned};
        if(range) {
            number(expr());
            target.push();
            expect("עד");
            number(expr());
            declareHeld(block,limit,integer);
            target.pop();
        } else {
            if(!take("בגו")) throw runtime_error("ציפיתי ל־כמה, מן או בגו");
            type=expr();
            if(type==textual) {
                // Splitting once is faster than finding each position from the start.
                target.push();
                string label="Lstr"+id;
                literals<<target.literal(label,"");
                target.stringArgument(label);
                target.runtime("sugya_copy");
                target.joinArguments(0);
                target.runtime("sugya_text_split");
                type=arrayPrefix+textual;
            } else if(isMap(type)) {
                // The keys at this moment.
                target.resultArgument();
                target.runtime("sugya_map_keys");
                type=arrayPrefix+keyType(type);
            }
            if(!isArray(type)) throw runtime_error("אין איברים לסוג "+type);
            declareHeld(block,list,type);
            counter="מקום "+id;
            target.number(0);
        }
        declareHeld(block,counter,integer);
        fixed.insert(name);
        block.top="Lloop"+id;
        block.counter=counter;
        target.label(block.top);
        target.load(slot(counter));
        target.push();
        if(range) target.load(slot(limit));
        else {
            // The length may change during the loop.
            target.load(slot(list));
            retain();
            target.resultArgument();
            target.runtime("sugya_length");
        }
        target.popOperands();
        target.compare("<");
        target.branch(false,block.end);
        blocks.push_back(block);
        if(!range) {
            target.load(slot(list));
            retain();
            target.push();
            target.load(slot(counter));
            target.joinArguments(0);
            target.runtime("sugya_get");
            declareVariable(name,element(type));
        }
    }
    void declareHeld(Block& block,const string& name,const Type& type) {
        types[name]=type;
        slots[name]=8*(++variables);
        target.store(slots[name],{},false);
        block.held.push_back(name);
    }
    const string untyped="ליכא לבדו אינו קובע סוג. יש לכתוב אותו, כגון: יהא דילמא אדם א ליהוי ליכא";
    // Whether the last primary ended in a call and so may stand as a statement.
    bool called=false;
    // Whether any link of the last chain was a call.
    bool calledInChain=false;
    // Where to stop a chain early, for the container of an assigned element.
    size_t chainEnd=string::npos;
    // An operand followed by any chain of fields, elements and method calls.
    // Variables and their fields are borrowed until the end of the chain.
    Type primary() {
        Type type=integer;
        bool owned=false, variable=false, call=false, anyCall=false;
        if (take("(")) { type=expr(); expect(")"); owned=managed(type); }
        else {
            string t=next();
            if (t=="-" || t=="!") {
                number(expr(6));
                if (t=="-") target.negate(); else target.invert();
                called=false;
                return integer;
            }
            if (t.front()=='"') {
                type=textual; owned=true;
                string label="Lstr"+to_string(++serial);
                literals<<target.literal(label,t.substr(1));
                target.stringArgument(label);
                target.runtime("sugya_copy");
            } else if (t=="סדרא") { type=createArray(); owned=true; }
            else if (t=="מילון") { type=createMap(); owned=true; }
            else if (t==nothing) { target.number(0); type=nothing; owned=true; }
            else if (t=="[") { type=arrayLiteral(); owned=true; }
            else if (t=="בעי") {
                expect("("); expect(")");
                target.runtime("sugya_read");
            } else if (imported.count(t)) {
                if(take(".")) {
                    // Nothing to create when it is only used for a call.
                    string name=identifier();
                    expect("(");
                    type=importedMethod(t,name);
                    call=true;
                } else {
                    target.argument(0,0);
                    target.argument(1,0);
                    target.runtime("sugya_object");
                    type=t;
                }
                owned=managed(type);
            } else if (importable(t) && !slots.count(t) && peek()!="(") {
                throw runtime_error("כדי להשתמש ב"+t+" יש לכתוב בראש הקובץ: אייתי "+t);
            } else if (t=="אין" || t=="לאו") target.number(t=="אין");
            else if (isdigit((unsigned char)t[0])) {
                size_t n;
                auto value=stoll(t,&n);
                if (n!=t.size()) throw runtime_error("מספר לא חוקי");
                target.number(value);
            } else if (take("(")) {
                if(interfaces.count(t)) throw runtime_error("אין ליצור עצם מתנאי: "+t);
                if(classes.count(t)) { construct(t); type=t; }
                else { callFunction(t); type=functions.at(t).returns; call=true; }
                owned=managed(type);
            } else if (t=="אב") {
                type=parentCall();
                owned=managed(type);
                call=true;
            } else if (!slots.count(t) && !current.empty() && constants.count(t)) {
                type=constant(t);
                owned=managed(type);
            } else {
                target.load(slot(t));
                type=types.at(t);
                variable=true;
            }
        }
        anyCall=call;
        while(pos!=chainEnd && (peek()=="." || peek()=="[")) {
            if(take("[")) {
                bool character=type==textual;
                if(!character && !isArray(type) && !isMap(type)) throw runtime_error("אין איברים לסוג "+type);
                // The index may replace the variable or field holding the array.
                if(!owned) retain();
                target.push();
                index(type);
                target.joinArguments(0);
                target.runtime(character?"sugya_text_at":isMap(type)?"sugya_map_get":"sugya_get");
                type=element(type);
                owned=managed(type);
                variable=call=false;
                continue;
            }
            expect(".");
            string member=identifier();
            if(isMaybe(type)) { present(); type=certain(type); }
            if(imported.count(type)) {
                expect("(");
                if(owned) { target.resultArgument(); target.runtime("sugya_release"); }
                type=importedMethod(type,member);
                owned=managed(type);
                call=anyCall=true;
            } else if(shapes.count(type) && take("(")) {
                if(!owned) retain();
                type=shapeMethod(member);
                owned=false;
                call=anyCall=true;
            } else if((isArray(type) || isMap(type) || type==textual) && take("(")) {
                if(!owned) retain();
                type=type==textual?textMethod(member):isMap(type)?mapMethod(type,member):arrayMethod(type,member);
                owned=managed(type);
                call=anyCall=true;
            } else if(take("(")) {
                if(!classes.count(type) && !interfaces.count(type)) throw runtime_error("אין פעולות לסוג "+type);
                // The call may replace the field that holds a borrowed receiver.
                if(!owned && !variable) { retain(); owned=true; }
                string name=findMethod(type,member);
                checkMethod(name);
                callFunction(name,true,owned,methodLabel(type,member));
                type=functions.at(name).returns;
                owned=managed(type);
                call=anyCall=true;
            } else {
                int offset=fieldOffset(type,member);
                // This object may be a field that בנה has not set yet, also in other
                // code, since בנה can call a method or pass דידי to a function.
                if(!owned && !variable) target.requireObject();
                if(owned) target.push();
                target.loadField(offset);
                if(owned) {
                    if(managed(type)) retain(isMaybe(type));
                    releaseSaved();
                    owned=managed(type);
                }
                call=false;
            }
            variable=false;
        }
        if(managed(type) && !owned) retain(isMaybe(type));
        called=call;
        calledInChain=anyCall;
        return type;
    }
    // Without maybe, a null reference is a field that בנה has not set yet.
    void retain(bool maybe=false) {
        target.resultArgument();
        target.runtime(maybe?"sugya_retain_maybe":"sugya_retain");
    }
    // Objects are equal if they are the same one. An object that is always there
    // cannot be compared with ליכא, since its variable probably lacks a דילמא.
    void checkComparable(const Type& a,const Type& b) {
        const Type& other=a==nothing?b:a;
        if((a==nothing || b==nothing) && isObject(other))
            throw runtime_error("כאן תמיד יש "+other+". כדי שיהיה אפשר ליכא, הסוג צריך להיות דילמא "+other);
        Type x=certain(a), y=certain(b);
        bool related=a==nothing || b==nothing?isMaybe(other) || other==nothing:
            isObject(x) && isObject(y) && (fits(x,y) || fits(y,x) || interfaces.count(x) || interfaces.count(y));
        if(!related) throw runtime_error("אין להשוות "+a+" עם "+b);
    }
    // The result type of an expression. References are owned by the consumer.
    Type expr(int minPrec=1) {
        Type type=primary();
        while (true) {
            string op=peek();
            static const set<string> comparisons={">","<","==","!=",">=","<="};
            int prec=op=="||"?1:op=="&&"?2:comparisons.count(op)?3:(op=="+"||op=="-"||op=="צרף")?4:
                     (op=="*"||op=="/"||op=="%")?5:0;
            if (prec<minPrec) return type;
            if (op=="צרף") {
                next();
                target.push();
                Type right=expr(prec+1);
                for(auto& t:{type,right}) plain(t,"אין לצרף ");
                target.joinArguments(int(managed(type))+2*int(managed(right)));
                target.runtime("sugya_join");
                type=textual;
                continue;
            }
            if (prec==3 && type==textual) {
                next();
                target.push();
                Type right=expr(prec+1);
                if(right!=textual) throw runtime_error("אין להשוות "+textual+" עם "+right);
                target.joinArguments(0);
                target.runtime("sugya_text_compare");
                target.push();
                target.number(0);
                target.popOperands();
                target.compare(op);
                type=integer;
                continue;
            }
            if ((op=="==" || op=="!=") && (type==nothing || isObject(certain(type)))) {
                next();
                target.push();
                checkComparable(type,expr(prec+1));
                target.joinArguments(0);
                target.runtime("sugya_same");
                if(op=="!=") target.invert();
                type=integer;
                continue;
            }
            number(type);
            next();
            if (prec<=2) {
                string label="Lbool"+to_string(++serial);
                target.branch(op=="||",label);
                number(expr(prec+1));
                target.label(label);
                target.truth();
                continue;
            }
            target.push();
            number(expr(prec+1));
            target.popOperands();
            if (prec==3) target.compare(op);
            else if (op=="/" || op=="%") target.divide(op=="%",to_string(++serial));
            else target.arithmetic(op);
        }
    }
    void statement() {
        target.line(line);
        if (take("הדר")) {
            if (current.empty()) throw runtime_error("הדר מחוץ לפעולה");
            if(!accept(expr(),functions.at(current).returns)) throw runtime_error("סוג החזרה שגוי, נדרש "+functions.at(current).returns);
            cleanup();
            returned=true;
            target.leave();
        } else if (take("תא")) {
            expect("שמע"); expect("(");
            Type type=expr();
            plain(type,"אין להדפיס ");
            if (type==textual) {
                target.resultArgument();
                target.runtime("sugya_print");
            } else target.printNumber();
            expect(")");
        } else if (take("ואי")) {
            expect("לאו");
            if (blocks.empty() || !blocks.back().start.empty() || blocks.back().hasElse)
                throw runtime_error("ואי לאו ללא אי מתאים");
            auto& b=blocks.back();
            leaveScope(b.names);
            string done="Ldone"+to_string(++serial);
            target.jump(done);
            target.label(b.end);
            b.end=done;
            b.hasElse=true;
            b.thenReturns=returned;
            returned=b.before;
        } else if (peek()=="פוק" || peek()=="זיל") {
            bool stop=next()=="פוק";
            auto it=blocks.rbegin();
            while (it!=blocks.rend() && it->start.empty()) ++it;
            if (it==blocks.rend()) throw runtime_error("מחוץ ללולאה");
            for (auto inner=blocks.rbegin();;++inner) {
                releaseVariables(inner->names);
                if (inner==it) break;
            }
            target.jump(stop?it->end:it->start);
        } else if (take("הדרן")) {
            if (blocks.empty()) throw runtime_error("הדרן ללא פתיחה");
            auto b=blocks.back(); blocks.pop_back();
            leaveScope(b.names);
            if (!b.counter.empty()) {
                target.label(b.start);
                target.load(slot(b.counter));
                target.push();
                target.number(1);
                target.popOperands();
                target.arithmetic("+");
                target.store(slot(b.counter),{},false);
                target.jump(b.top);
            } else if (!b.start.empty()) target.jump(b.start);
            target.label(b.end);
            leaveScope(b.held);
            returned=b.before || (b.hasElse && b.thenReturns && returned);
        } else if (peek()=="כל" || peek()=="אי") {
            bool loop=next()=="כל";
            if (loop && peek()!="כמה") {
                countedLoop();
                if (!peek().empty()) throw runtime_error("מילה מיותרת "+peek());
                return;
            }
            if (loop) {
                expect("כמה");
                // כל כמה ש runs once in each round of the loop around it, which is
                // the window loop, for as long as the condition holds.
                if (take("ש")) {
                    loop=false;
                    bool inside=!current.empty();
                    for(auto& b:blocks) inside=inside||!b.start.empty();
                    if(!inside) throw runtime_error("כל כמה ש צריך להיות בתוך לולאת הכוותא");
                } else {
                    expect("ד");
                    // Events change only between frames, so this would never end.
                    bool frame=false;
                    for(auto& token:tokens) frame=frame||token=="פעיל";
                    for(size_t i=pos;i+1<tokens.size();++i)
                        if(!frame && tokens[i]==events && imported.count(events) && tokens[i+1]==".")
                            throw runtime_error("עם אירועים יש לכתוב כל כמה ש, בתוך לולאת הכוותא");
                }
            }
            string id=to_string(++serial);
            blocks.push_back({loop?"Lloop"+id:"","Lend"+id,line,false,returned});
            if (loop) target.label("Lloop"+id);
            number(expr());
            target.branch(false,"Lend"+id);
        } else {
            bool constant=startsConstant();
            if(constant) ++pos;
            bool declare=constant || take("יהא");
            // The type may come before the name, as in a parameter.
            Type wanted;
            if(declare && !constant && pos+1<tokens.size() && tokens[pos+1]!="=") wanted=typeName();
            size_t start=pos;
            bool parent=!declare && peek()=="אב"; // only its methods, below
            string name=parent?next():identifier();
            vector<string> path;
            if(!declare) while(take(".")) path.push_back(identifier());
            if(!declare && peek()=="[") {
                size_t equals=pos;
                while(equals<tokens.size() && tokens[equals]!="=") ++equals;
                if(equals<tokens.size()) {
                    assignThroughIndex(start,equals);
                    if(!peek().empty()) throw runtime_error("מילה מיותרת "+peek());
                    return;
                }
            }
            if(!declare && (peek()=="(" || peek()=="[")) {
                pos=start;
                Type type=primary();
                if(!called) throw runtime_error("ציפיתי לקריאה לפעולה");
                if(managed(type)) {
                    target.resultArgument();
                    target.runtime("sugya_release");
                }
                if(!peek().empty()) throw runtime_error("מילה מיותרת "+peek());
                return;
            }
            // א אוסיף 1 is short for א ליהוי א אוסיף 1.
            if(!declare && (peek()=="+" || peek()=="-")) {
                vector<string> repeated(tokens.begin()+start,tokens.begin()+pos);
                repeated.insert(repeated.begin(),"=");
                tokens.insert(tokens.begin()+pos,repeated.begin(),repeated.end());
            }
            // The plain assignment below cannot check for ליכא on the way.
            bool check=false;
            if(types.count(name)) {
                Type type=types.at(name);
                for(auto& key:path) {
                    check=check || isMaybe(type);
                    type=certain(type);
                    fieldOffset(type,key);
                }
            }
            if(check && peek()=="=") {
                assignThroughIndex(start,pos);
                if(!peek().empty()) throw runtime_error("מילה מיותרת "+peek());
                return;
            }
            expect("=");
            if (declare) {
                checkNew(name);
                Type type=expr();
                if(!wanted.empty()) {
                    if(!known(wanted)) throw runtime_error("סוג לא מוכר "+innermost(wanted));
                    if(!accept(type,wanted)) throw runtime_error("אין להשים "+type+" במקום "+wanted);
                    type=wanted;
                }
                if(type==nothing) throw runtime_error(untyped);
                declareVariable(name,type);
                if(constant) fixed.insert(name);
            } else {
                if(path.empty() && (fixed.count(name) || (!slots.count(name) && constants.count(name))))
                    throw runtime_error("אין לשנות קבוע: "+name);
                int offset=slot(name);
                Type type=types.at(name);
                if(path.empty() && borrowed(name)) throw runtime_error("אין להחליף את דידי");
                Type actual=expr();
                vector<int> fields;
                for(auto& key:path) fields.push_back(fieldOffset(type,key));
                if(!accept(actual,type)) throw runtime_error("אין להשים "+actual+" במקום "+type);
                // The path is walked only now, since the value may have replaced
                // objects along it.
                target.store(offset,fields,managed(type));
                if(managed(type)) target.runtime("sugya_release");
            }
        }
        if (!peek().empty()) throw runtime_error("מילה מיותרת "+peek());
    }
    bool optimize=false;
    // The program and the files that it imports. Lines are numbered through all of
    // them, so that a number is enough to find the file. The program comes first.
    struct Source { filesystem::path path; int start; bool braces=false; };
    vector<Source> sources;
    size_t sourceOf(int number) {
        size_t i=sources.size()-1;
        while(i && sources[i].start>=number) --i;
        return i;
    }
    string place() {
        if(sources.empty()) return "";
        size_t i=sourceOf(line);
        return (i?"בקובץ "+sources[i].path.u8string()+" ":"")+"בשורה "+to_string(line-sources[i].start);
    }
    using Row=pair<int,vector<string>>;
    static bool importsFile(const vector<string>& row) {
        return row.size()>1 && row[0]=="אייתי" && row[1][0]=='"';
    }
    // Read a file into rows, after the rows of the files that it imports. Each file
    // is read once, even if several others import it.
    void read(const filesystem::path& path,vector<Row>& rows) {
        for(auto& source:sources) {
            error_code ignored;
            if(source.path==path || filesystem::equivalent(source.path,path,ignored)) return;
        }
        ifstream src(path);
        if(!src || filesystem::is_directory(path)) throw runtime_error("אין לפתוח את "+path.u8string());
        size_t source=sources.size();
        int start=lines;
        sources.push_back({path,start});
        vector<Row> own;
        bool braces=false;
        string s;
        words=false;
        line=start;
        while (getline(src,s)) {
            ++line;
            lines=line;
            bool first=line==start+1;
            if (first && s.compare(0,3,"\xef\xbb\xbf")==0) s.erase(0,3);
            if (first && (s=="לשנא דארמית" || s=="לשנא דארמית\r")) {
                words=true;
                continue;
            }
            lex(s);
            if (tokens.empty()) continue;
            // Split at brace tokens only. Strings and comments stay intact.
            vector<string> part;
            auto flush=[&](){
                if(!part.empty()) own.push_back({line,part});
                part.clear();
            };
            for(auto& token:tokens) {
                if(token=="{" || token=="}") {
                    braces=true;
                    flush();
                    own.push_back({line,{token}});
                } else part.push_back(token);
            }
            flush();
        }
        sources[source].braces=braces;
        for(auto& row:own) if(importsFile(row.second)) {
            line=row.first;
            read((path.parent_path()/filesystem::u8path(row.second[1].substr(1))).lexically_normal(),rows);
        }
        rows.insert(rows.end(),own.begin(),own.end());
    }
    int lines=0; // in all files so far
    void compile(const filesystem::path& path) {
        // First collect signatures and split bodies from the main program.
        map<string,vector<Row>> bodies;
        vector<Row> rows;
        read(path,rows);
        int nesting=0; string owner;
        string contract; // the one being read
        bool braces=false;
        auto checkClosed=[&] {
            if (!owner.empty() || !contract.empty() || !current.empty() || nesting) throw runtime_error(braces?"חסר }":"חסר הדרן");
        };
        bool top=true; // only imports so far in this file
        size_t source=string::npos;
        for(size_t k=0;k<rows.size();++k) {
            if(sourceOf(rows[k].first)!=source) {
                checkClosed();
                source=sourceOf(rows[k].first);
                braces=sources[source].braces;
                top=true;
            }
            line=rows[k].first;
            tokens=rows[k].second;
            pos=0;
            if(importsFile(tokens)) {
                if(tokens.size()>2) throw runtime_error("מילה מיותרת "+tokens[2]);
                if(!top) throw runtime_error("אייתי צריך להיות בראש הקובץ");
                continue;
            }
            // אייתי is not reserved: only an import has a name directly after it.
            if(tokens[0]=="אייתי" && (tokens.size()==1 || (tokens[1]!="=" && tokens[1]!="." && tokens[1]!="[" && tokens[1]!="("))) {
                next();
                string name=identifier();
                if(!importable(name)) throw runtime_error("אין מה לייבא בשם "+name);
                if(!peek().empty()) throw runtime_error("מילה מיותרת "+peek());
                if(!top) throw runtime_error("אייתי צריך להיות בראש הקובץ");
                // A file imported earlier may have used the name.
                if(classes.count(name) || interfaces.count(name) || functions.count(name)) throw runtime_error("שם כפול");
                bool again=!imported.insert(name).second;
                if(name==window && !again) importShapes();
                continue;
            }
            top=false;
            bool hidden=take("צניעא");
            if(hidden) {
                if(owner.empty() || !current.empty() || (peek()!="מהלך" && peek()!="אמר"))
                    throw runtime_error("צניעא שייך רק לשדה או למהלך של מינא");
                tokens.erase(tokens.begin());
                pos=0;
            }
            if(braces) {
                if(peek()=="הדרן") throw runtime_error("יש לסגור בלוק בעזרת }");
                if(peek()=="}") {
                    if(k+1<rows.size() && rows[k+1].second.front()=="ואי") {
                        ++k;
                        line=rows[k].first;
                        tokens=rows[k].second;
                    } else tokens={"הדרן"};
                } else if(peek()=="ואי") throw runtime_error("חסר } לפני ואי לאו");
                else if(peek()=="{") throw runtime_error("פתיחת בלוק לא צפויה");
                // A method of an interface has no body.
                bool body=contract.empty() && (peek()=="מהלך" || peek()=="אמר");
                if(body || peek()=="בנה" || peek()=="מינא" || peek()=="תנאי" ||
                   peek()=="כל" || peek()=="אי" || peek()=="ואי") {
                    if(k+1==rows.size() || rows[k+1].second.front()!="{")
                        throw runtime_error("חסר {");
                    ++k;
                }
            }
            if(take("תנאי")) {
                if(nesting || !owner.empty() || !current.empty() || !contract.empty()) throw runtime_error("תנאי בתוך בלוק");
                contract=identifier();
                if(contract==integer || contract==textual || imported.count(contract)) throw runtime_error("שם לא חוקי");
                if(shapes.erase(contract)) classes.erase(contract);
                if(classes.count(contract) || interfaces.count(contract) || functions.count(contract)) throw runtime_error("שם כפול");
                if(!peek().empty()) throw runtime_error("חתימה לא חוקית");
                interfaces.insert(contract);
                continue;
            }
            if(!contract.empty() && peek()!="מהלך" && peek()!="אמר") {
                if(take("הדרן") && peek().empty()) { contract.clear(); continue; }
                throw runtime_error("בתנאי יש רק חתימות של מהלכים");
            }
            if(take("מינא")) {
                if(nesting || !owner.empty() || !current.empty()) throw runtime_error("מינא בתוך בלוק");
                owner=identifier();
                if(owner==integer || owner==textual || imported.count(owner)) throw runtime_error("שם לא חוקי");
                if(shapes.erase(owner)) classes.erase(owner);
                if(classes.count(owner) || interfaces.count(owner) || functions.count(owner)) throw runtime_error("שם כפול");
                auto& fields=classes[owner];
                int id=declared.size()+1;
                declared[owner]={"",id,line,{}};
                // The parent follows the fields, but its fields come first.
                size_t start=pos, end=pos;
                while(end<tokens.size() && tokens[end]!=")") ++end;
                pos=end+1;
                if(take("תולדת")) {
                    string parent=next();
                    if(parent==owner || !declared.count(parent))
                        throw runtime_error("תולדת צריכה מינא שהוגדר קודם: "+parent);
                    declared[owner].parent=parent;
                    fields=classes.at(parent);
                }
                if(take("מקיים")) do {
                    string name=next();
                    if(!interfaces.count(name)) throw runtime_error("מקיים צריך תנאי שהוגדר קודם: "+name);
                    declared[owner].interfaces.insert(name);
                } while(take(","));
                if(!peek().empty()) throw runtime_error("חתימה לא חוקית");
                if(end<tokens.size()) tokens.resize(end+1);
                pos=start;
                expect("(");
                if(!take(")")) {
                    do {
                        bool privateField=take("צניעא");
                        Type type=typeName();
                        string key=identifier();
                        for(auto& f:fields) if(f.name==key) throw runtime_error("שדה כפול");
                        if(fields.size()>=30) throw runtime_error("יותר מדי שדות");
                        fields.push_back({key,type,privateField?owner:""});
                    } while(take(","));
                    expect(")");
                }
                if(!peek().empty()) throw runtime_error("חתימה לא חוקית");
                continue;
            }
            if(!owner.empty() && current.empty() && peek()!="מהלך" && peek()!="אמר" && peek()!="בנה") {
                if(take("הדרן") && peek().empty()) { owner.clear(); continue; }
                throw runtime_error("נדרשת פעולה");
            }
            if (peek()=="מהלך" || peek()=="אמר" || peek()=="בנה") {
                if (nesting || !current.empty()) throw runtime_error("פעולה בתוך בלוק");
                bool constructor=peek()=="בנה";
                Type returns=integer;
                if(constructor) {
                    if(owner.empty()) throw runtime_error("בנה מחוץ למינא");
                    take("בנה");
                    current=owner+".בנה";
                    if(customConstructors.count(owner)) throw runtime_error("בונה כפול");
                    customConstructors.insert(owner);
                } else {
                    if (!take("מהלך")) { expect("אמר"); expect("רב"); }
                    if(pos+1<tokens.size() && tokens[pos+1]!="(") returns=typeName();
                    current=identifier();
                    if(!owner.empty()) { current=owner+"."+current; owners[current]=owner; }
                    if(!contract.empty()) current=contract+"."+current;
                }
                if(!owner.empty()) {
                    owners[current]=owner;
                } else {
                    if(shapes.erase(current)) classes.erase(current);
                    if(classes.count(current) || interfaces.count(current) || imported.count(current)) throw runtime_error("שם כפול");
                }
                if (functions.count(current)) throw runtime_error("פעולה כבר קיימת");
                Function f{"Lfn"+to_string(functions.size()),{},returns,line,hidden,!contract.empty()};
                if(!owner.empty()) f.args.push_back({"דידי",owner});
                if(f.abstract) f.args.push_back({"דידי",contract});
                expect("(");
                if (!take(")")) {
                    do {
                        Type type=integer;
                        if(pos+1<tokens.size() && tokens[pos+1]!="," && tokens[pos+1]!=")") type=typeName();
                        auto arg=identifier();
                        if(imported.count(arg)) throw runtime_error("שם כפול");
                        for (auto& a:f.args) if (a.name==arg) throw runtime_error("פרמטר כפול");
                        f.args.push_back({arg,type});
                    } while(take(","));
                    expect(")");
                }
                if (!peek().empty() || f.args.size()>maxArguments) throw runtime_error("חתימה לא חוקית");
                functions[current]=f;
                if(f.abstract) current.clear();
                continue;
            }
            if (peek()=="אי" || peek()=="כל") ++nesting;
            if (peek()=="הדרן") {
                if (nesting) --nesting;
                else if (!current.empty() && tokens.size()==1) { current.clear(); continue; }
                else throw runtime_error("הדרן לא תקין");
            }
            if(current.empty() && !nesting && startsConstant()) recordConstant();
            else if(current.empty() && source) throw runtime_error("בקובץ מיובא מותרות רק הכרזות של מהלך, מינא, תנאי וקבוע");
            bodies[current].push_back({line,tokens});
        }
        checkClosed();
        // Signatures may name classes declared later, so check them here.
        for(auto& item:functions) {
            line=item.second.line;
            auto check=[&](const Type& t) {
                if(!known(t)) throw runtime_error("סוג לא מוכר "+t);
            };
            check(item.second.returns);
            for(auto& a:item.second.args) check(a.type);
        }
        checkClasses();
        ostringstream output;
        auto emit=[&](string name, Function f) {
            current=name;
            slots.clear(); types.clear(); fixed.clear(); returned=false;
            variables=f.args.size();
            target.code.str("");
            for (size_t i=0;i<f.args.size();++i) {
                slots[f.args[i].name]=8*(i+1);
                types[f.args[i].name]=f.args[i].type;
                target.storeParameter(i,8*(i+1));
            }
            for (auto& row:bodies[name]) {
                line=row.first;
                tokens=row.second; pos=0;
                statement();
            }
            if(managed(f.returns) && !returned) {
                line=f.line;
                throw runtime_error("לא כל המסלולים מחזירים "+f.returns);
            }
            cleanup();
            output<<target.function(f.label,variables);
        };
        emit("",{target.symbol("main"),{},integer,0});
        for (auto& item:functions) if(!item.second.abstract) emit(item.first,item.second);
        output<<emitDispatchers();
        // The header comes last, once it is known what the program calls.
        string program=target.header()+output.str();
        cout<<(optimize?target.peephole(program):program)
            <<target.footer()<<literals.str()<<target.note()<<target.end();
    }
};

int main(int argc,char** argv) {
#ifdef _WIN32
    // Show Hebrew error messages, and leave the console as it was.
    struct Utf8Console {
        UINT previous=GetConsoleOutputCP();
        Utf8Console() { SetConsoleOutputCP(CP_UTF8); }
        ~Utf8Console() { if(previous) SetConsoleOutputCP(previous); }
    } console;
#endif
#if defined(__aarch64__) || defined(__arm64__)
    string arch="arm64";
#else
    string arch="x86_64";
#endif
    bool optimize=false,valid=argc>1;
    string platform;
#ifdef _WIN32
    platform="windows";
#else
    platform="native";
#endif
    for (int i=2;i<argc;++i) {
        string option=argv[i];
        if (option=="-O") optimize=true;
        else if (option=="--arch" && i+1<argc) arch=argv[++i];
        else if (option=="--platform" && i+1<argc) platform=argv[++i];
        else valid=false;
    }
    if (arch!="x86_64" && arch!="arm64") valid=false;
    if (platform!="native" && platform!="windows") valid=false;
    if (platform=="windows" && arch!="x86_64") valid=false;
    if (!valid) {
        cerr<<"usage: sugya file.sugya [-O] [--arch x86_64|arm64] "
               "[--platform native|windows] > file.s\n";
        return 1;
    }
    // Arguments in argv have lost what the Windows code page cannot express.
    filesystem::path file;
#ifdef _WIN32
    int count;
    if(wchar_t** wide=CommandLineToArgvW(GetCommandLineW(),&count)) {
        file=wide[1];
        LocalFree(wide);
    }
#else
    file=argv[1];
#endif
    if (!ifstream(file)) { cerr<<"Cannot open "<<file.u8string()<<"\n"; return 1; }
    X86 x86; WindowsX86 windows; Arm64 arm64;
    Target* target=&x86;
    if (platform=="windows") target=&windows;
    else if (arch=="arm64") target=&arm64;
    Compiler compiler(*target); compiler.optimize=optimize;
    try { compiler.compile(file); }
    catch (const exception& e) {
        cerr<<"קשיא "<<compiler.place()<<" — "<<e.what()<<"\n";
        return 1;
    }
}
