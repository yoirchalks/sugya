// Sugya 0.7.2 — two-pass compiler for x86-64 (System V and Windows) and ARM64.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib,"shell32")
#endif
#include <iostream>
#include <functional>
#include <string>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <map>
#include <set>
#include <vector>
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <stdexcept>
#include <cstring>
#include <cmath>
using namespace std;

#ifdef __APPLE__
const string prefix = "_";
#else
const string prefix = "";
#endif

// The kinds of numbers, as in runtime.c. A value always takes one 64-bit register or
// slot. Narrow integers are sign-extended, and a float has its bits in the low half.
enum Kind { NUM_INTEGER=1, NUM_NATURAL, NUM_SHORT, NUM_LONG, NUM_FLOAT, NUM_DOUBLE, NUM_DECIMAL, NUM_FIXED, NUM_INT };

// A backend. Expression results live in one register (RAX or X0), saved operands
// on the machine stack, and variables at a byte offset below the frame pointer.
struct Target {
    ostringstream code;
    // For exceptions. Only a program that uses them is catching. Then each call that can
    // throw stores where to continue, which landing() gives, and saved tells which of the
    // values on the stack are references that the continuation must release.
    bool catching=false;
    std::function<string(const string&)> landing;
    vector<bool> saved;
    void unsave() { if(!saved.empty()) saved.pop_back(); }
    void own() { if(!saved.empty()) saved.back()=true; }
    void mark(const string& label) {
        if(!catching) return;
        string pad=landing(label);
        if(!pad.empty()) expectThrow(pad,label.find("sugya_")!=string::npos);
    }
    virtual void expectThrow(string pad,bool runtime)=0;
    virtual void arrive(int bytes)=0;               // the stack is this far below the frame
    virtual void savedValue(int frame,size_t i)=0;  // value i on the stack to first argument
    virtual void unwind()=0;                        // continue in the caller
    virtual int savedBytes()=0;                     // of one value on the stack
    // Keep the registers that calls preserve, since an exception skips C functions that
    // would restore them. Only where C called the generated code.
    virtual int guardCount()=0;
    virtual void guard(int offset,bool save)=0;
    virtual string land()=0;                        // sugya_land and sugya_frame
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
    // Typed numbers. The operands have one kind, and are placed as by popOperands.
    virtual void operandArguments()=0;              // both operands to the first arguments
    virtual void fatal(string fn)=0;                // call a function that never returns
    virtual void checkedArithmetic(int kind,string op,string id)=0;
    virtual void unsignedDivide(bool remainder,string id)=0;
    virtual void unsignedCompare(string op)=0;
    virtual void floatArithmetic(bool wide,string op)=0;
    virtual void floatCompare(bool wide,string op)=0;
    virtual void numericNegate(int kind,string id)=0;
    virtual void floatTruth(bool wide)=0;           // nonzero unless the value is 0 or -0
    // Convert the result with instructions that keep the right operand, if possible.
    virtual bool convertInline(int from,int to)=0;
    virtual void saveRight()=0;
    virtual void restoreRight()=0;
    static bool isFloat(int kind) { return kind==NUM_FLOAT || kind==NUM_DOUBLE; }
    static bool isSigned(int kind) { return kind==NUM_INTEGER || kind==NUM_SHORT || kind==NUM_LONG || kind==NUM_INT; }
    void overflow(int kind) { argument(0,kind); fatal("sugya_numeric_overflow"); }
    void numericBinary(int kind,string op,string id) {
        static const map<string,int> slow={{"*",0},{"/",1},{"%",2}};
        bool arithmeticOp=op=="+" || op=="-" || slow.count(op);
        bool scaled=kind==NUM_DECIMAL || kind==NUM_FIXED;
        if((isFloat(kind) && op=="%") || (scaled && (op=="*" || op=="/"))) {
            operandArguments();
            argument(2,kind);
            argument(3,slow.at(op));
            runtime("sugya_numeric_binary");
        } else if(isFloat(kind)) {
            if(arithmeticOp) floatArithmetic(kind==NUM_DOUBLE,op);
            else floatCompare(kind==NUM_DOUBLE,op);
        } else if(!arithmeticOp) {
            if(kind==NUM_NATURAL) unsignedCompare(op); else compare(op);
        } else if(op=="/" || op=="%") {
            if(kind==NUM_NATURAL) unsignedDivide(op=="%",id);
            else {
                divide(op=="%",id);
                if(kind==NUM_SHORT || kind==NUM_INT) checkRange(kind,id);
            }
        } else if(kind==NUM_INTEGER) arithmetic(op);
        else checkedArithmetic(kind,op,id);
    }
    virtual void checkRange(int kind,string id)=0;  // of a narrow integer
    void numericConvert(int from,int to) {
        if(convertInline(from,to)) return;
        resultArgument();
        argument(1,from);
        argument(2,to);
        runtime("sugya_numeric_convert");
    }
    void convertLeft(int from,int to) {
        if(convertInline(from,to)) return;
        saveRight();
        numericConvert(from,to);
        restoreRight();
    }
    // Pass the result and its kind to a runtime function.
    void numericCall(string fn,int kind) {
        resultArgument();
        argument(1,kind);
        runtime(fn);
    }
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

    // Helpers of peephole(), which rewrites the text of the program by lines.
    static bool starts(const string& row,const string& start) { return row.compare(0,start.size(),start)==0; }
    static vector<string> split(const string& input) {
        vector<string> rows;
        istringstream in(input);
        string row;
        while(getline(in,row)) rows.push_back(row);
        return rows;
    }
    static string joined(const vector<string>& rows) {
        string result;
        for(auto& row:rows) result+=row+"\n";
        return result;
    }
    static bool constant(const string& text,long long& value) {
        size_t digits=text.size()>1 && text[0]=='-';
        if(text.empty() || text.find_first_not_of("0123456789",digits)!=string::npos) return false;
        errno=0;
        value=strtoll(text.c_str(),nullptr,10);
        return !errno;
    }
    static long long wrapped(char op,long long a,long long b) {
        unsigned long long x=a,y=b;
        return (long long)(op=='+'?x+y:op=='-'?x-y:x*y);
    }
    // Whether the result is not used after this row: a statement or a round ends.
    static bool finished(const vector<string>& rows,size_t i) {
        return i<rows.size() && (starts(rows[i],"  # line") || starts(rows[i],"  // line") ||
            starts(rows[i],"  jmp Lloop") || starts(rows[i],"  b Lloop"));
    }
    // Keep the most used variables of each function in registers that calls preserve.
    // The slot of such a variable, on the frame, holds what the register had before.
    // A function starts at the row enter. A slot is written as open, its offset and ].
    // frame starts the row that makes room for the slots, and leave is the row that
    // gives it back. move joins the two operands of a load or a store.
    struct Slots { string enter, frame, leave, open; vector<string> registers; };
    static bool slotAt(const string& row,const string& open,size_t& at,string& offset) {
        at=row.find(open);
        if(at==string::npos) return false;
        size_t end=row.find(']',at);
        offset=row.substr(at+open.size(),end-at-open.size());
        return true;
    }
    template<class Rewrite,class Save,class Restore>
    static vector<string> allocateRegisters(const vector<string>& rows,const Slots& slots,
            Rewrite rewrite,Save save,Restore restore) {
        vector<string> out;
        size_t at;
        string offset;
        for(size_t start=0;start<rows.size();) {
            size_t end=start+1;
            while(end<rows.size() && rows[end]!=slots.enter) ++end;
            // A use in a loop counts for more, and in a loop inside it for more again.
            map<string,size_t> last;
            for(size_t i=start;i<end;++i) {
                size_t loop=rows[i].find(" Lloop");
                if(loop!=string::npos) last[rows[i].substr(loop+1)+":"]=i;
            }
            vector<size_t> ends;
            map<string,long long> uses;
            for(size_t i=start;i<end;++i) {
                while(!ends.empty() && ends.back()<i) ends.pop_back();
                if(last.count(rows[i])) ends.push_back(last[rows[i]]);
                if(slotAt(rows[i],slots.open,at,offset)) uses[offset]+=1LL<<(3*min<size_t>(ends.size(),6));
            }
            vector<pair<long long,string>> order;
            // Saving and restoring the register costs two uses.
            for(auto& use:uses) if(use.second>=8) order.push_back({-use.second,use.first});
            sort(order.begin(),order.end());
            if(order.size()>slots.registers.size()) order.resize(slots.registers.size());
            map<string,string> chosen;
            for(size_t i=0;i<order.size();++i) chosen[order[i].second]=slots.registers[i];
            bool saved=false;
            for(size_t i=start;i<end;++i) {
                if(rows[i]==slots.leave)
                    for(auto& item:chosen) out.push_back(restore(item.second,slots.open+item.first+"]"));
                string row=rows[i];
                if(slotAt(row,slots.open,at,offset) && chosen.count(offset))
                    row=rewrite(row,slots.open+offset+"]",chosen[offset]);
                out.push_back(row);
                if(!saved && starts(rows[i],slots.frame)) {
                    saved=true;
                    for(auto& item:chosen) out.push_back(save(item.second,slots.open+item.first+"]"));
                }
            }
            start=end;
        }
        return out;
    }
    // Whether the result is not used at a label: Lend and Lthen follow a condition.
    static bool afterCondition(const string& label) { return starts(label,"Lend") || starts(label,"Lthen"); }
    // ובהדי and או jump to a label with the value of the condition so far. When the
    // whole condition only decides on a branch, jump to where that branch leads.
    // truth normalizes the result, and test comes before zero or nonzero, if any.
    static vector<string> threadConditions(vector<string> rows,const vector<string>& truth,
            const string& test,const string& zero,const string& nonzero) {
        map<string,size_t> jumps;
        vector<size_t> labels;
        for(size_t i=0;i<rows.size();++i) {
            if(starts(rows[i],"Lbool")) labels.push_back(i);
            for(auto& jump:{zero,nonzero})
                if(starts(rows[i],jump+"Lbool")) jumps[rows[i].substr(jump.size())]=i;
        }
        vector<bool> gone(rows.size());
        map<size_t,string> after; // labels to add behind a row
        // From the last, so that a condition inside another finds its final target.
        for(size_t k=labels.size();k--;) {
            size_t i=labels[k],next=i+1;
            string label=rows[i].substr(0,rows[i].size()-1);
            bool match=jumps.count(label);
            for(auto& row:truth) match=match && next<rows.size() && rows[next++]==row;
            // The labels and tests of conditions around this one may be gone.
            while(next<rows.size() && gone[next]) ++next;
            if(match && !test.empty()) match=next<rows.size() && rows[next++]==test;
            if(!match || next>=rows.size()) continue;
            bool ifZero=starts(rows[next],zero);
            if(!ifZero && !starts(rows[next],nonzero)) continue;
            string& jump=rows[jumps[label]];
            bool jumpZero=starts(jump,zero);
            string target=rows[next].substr((ifZero?zero:nonzero).size());
            if(jumpZero!=ifZero) {
                target="Lthen"+label.substr(5);
                after[next]=target+":\n"+(after.count(next)?after[next]:"");
            }
            jump=(jumpZero?zero:nonzero)+target;
            for(size_t j=i;j<=i+truth.size();++j) gone[j]=true;
        }
        vector<string> out;
        for(size_t i=0;i<rows.size();++i) {
            if(!gone[i]) out.push_back(rows[i]);
            if(after.count(i)) for(auto& row:split(after[i])) out.push_back(row);
        }
        return out;
    }
};

struct X86: Target {
    const vector<string> regs={"rdi","rsi","rdx","rcx","r8","r9"};
    int depth=0; // pending pushes, for 16-byte call alignment
    string symbol(string name) override { return prefix+name; }
    string variable(int offset) { return "[rbp - "+to_string(offset)+"]"; }
    void popTo(string reg) { code<<"  pop "<<reg<<"\n"; --depth; unsave(); }
    void line(int n) override { code<<"  # line "<<n<<"\n"; }
    void push() override { code<<"  push rax\n"; ++depth; saved.push_back(false); }
    void pop() override { popTo("rax"); }
    void popArgument(int i) override { popTo(regs[i]); }
    void prepareCall(size_t) override {}
    void popOperands() override { code<<"  mov rcx, rax\n"; pop(); }
    void call(string label) override {
        mark(label);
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
            <<"\nLerr"<<id<<":\n";
        fatal("sugya_div_error");
        code<<"Ldiv"<<id<<":\n  cqo\n  idiv rcx\n";
        if (remainder) code<<"  mov rax, rdx\n";
    }
    void operandArguments() override { code<<"  mov rdi, rax\n  mov rsi, rcx\n"; }
    void fatal(string fn) override {
        mark(fn);
        code<<"  and rsp, -16\n  call "<<symbol(fn)<<"\n  ud2\n";
    }
    void unless(string condition,int kind,string id) {
        code<<"  j"<<condition<<" Lnum"<<id<<"\n";
        overflow(kind);
        code<<"Lnum"<<id<<":\n";
    }
    void checkRange(int kind,string id) override {
        code<<(kind==NUM_SHORT?"  movsx rcx, ax\n":"  movsxd rcx, eax\n")<<"  cmp rcx, rax\n";
        unless("e",kind,id);
    }
    void checkedArithmetic(int kind,string op,string id) override {
        if(kind==NUM_NATURAL && op=="*") code<<"  mul rcx\n";
        else arithmetic(op);
        if(kind==NUM_SHORT || kind==NUM_INT) checkRange(kind,id);
        else unless(kind==NUM_NATURAL && op!="*"?"nc":"no",kind,id);
    }
    void unsignedDivide(bool remainder,string id) override {
        code<<"  test rcx, rcx\n  jnz Lnum"<<id<<"\n";
        fatal("sugya_div_error");
        code<<"Lnum"<<id<<":\n  xor edx, edx\n  div rcx\n";
        if(remainder) code<<"  mov rax, rdx\n";
    }
    void unsignedCompare(string op) override {
        static const map<string,string> cc={{">","a"},{"<","b"},{"==","e"},{"!=","ne"},{">=","ae"},{"<=","be"}};
        code<<"  cmp rax, rcx\n  set"<<cc.at(op)<<" al\n  movzx eax, al\n";
    }
    void toFloats(bool wide) {
        code<<(wide?"  movq xmm0, rax\n  movq xmm1, rcx\n":"  movd xmm0, eax\n  movd xmm1, ecx\n");
    }
    void fromFloat(bool wide) { code<<(wide?"  movq rax, xmm0\n":"  movd eax, xmm0\n"); }
    void floatArithmetic(bool wide,string op) override {
        toFloats(wide);
        code<<"  "<<(op=="+"?"add":op=="-"?"sub":op=="*"?"mul":"div")<<(wide?"sd":"ss")<<" xmm0, xmm1\n";
        fromFloat(wide);
    }
    // Every comparison with NaN is false, except for !=.
    void floatCompare(bool wide,string op) override {
        toFloats(wide);
        bool swap=op[0]=='<';
        code<<(wide?"  ucomisd ":"  ucomiss ")<<(swap?"xmm1, xmm0\n":"xmm0, xmm1\n");
        if(op=="==") code<<"  sete al\n  setnp cl\n  and al, cl\n";
        else if(op=="!=") code<<"  setne al\n  setp cl\n  or al, cl\n";
        else code<<(op.size()==2?"  setae al\n":"  seta al\n");
        code<<"  movzx eax, al\n";
    }
    void numericNegate(int kind,string id) override {
        if(kind==NUM_DOUBLE) code<<"  btc rax, 63\n";
        else if(kind==NUM_FLOAT) code<<"  btc eax, 31\n";
        else if(kind==NUM_NATURAL) { code<<"  test rax, rax\n"; unless("z",kind,id); }
        else {
            negate();
            if(kind==NUM_SHORT || kind==NUM_INT) checkRange(kind,id);
            else if(kind!=NUM_INTEGER) unless("no",kind,id);
        }
    }
    // Shift the sign out.
    void floatTruth(bool wide) override { code<<(wide?"  add rax, rax\n":"  add eax, eax\n"); }
    bool convertInline(int from,int to) override {
        if(from==to) return true;
        if(isSigned(from)) {
            if(to==NUM_INTEGER || to==NUM_LONG || (from==NUM_SHORT && to==NUM_INT)) return true;
            if(!isFloat(to)) return false;
            code<<(to==NUM_DOUBLE?"  cvtsi2sd xmm0, rax\n":"  cvtsi2ss xmm0, rax\n");
        } else if(from==NUM_FLOAT && to==NUM_DOUBLE) code<<"  movd xmm0, eax\n  cvtss2sd xmm0, xmm0\n";
        else if(from==NUM_DOUBLE && to==NUM_FLOAT) code<<"  movq xmm0, rax\n  cvtsd2ss xmm0, xmm0\n";
        else return false;
        fromFloat(to==NUM_DOUBLE);
        return true;
    }
    void saveRight() override { code<<"  push rcx\n"; ++depth; saved.push_back(false); }
    void restoreRight() override { popTo("rcx"); }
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
    // Whether text can be the right operand of an instruction on 64 bits.
    static bool operand(const string& text) {
        long long value;
        if(constant(text,value)) return value>=-2147483647-1 && value<=2147483647;
        return text.find("rsp")==string::npos && (text[0]=='[' || (text[0]=='r' && text!="rax" && text!="rcx"));
    }
    // Registers for variables. Windows preserves these too, but was not tested.
    // An exception would lose variables in registers.
    virtual vector<string> variableRegisters() {
        return catching?vector<string>{}:vector<string>{"rbx","r12","r13","r14","r15"};
    }
    virtual string address(string label) { return "[rip + "+label+"]"; }
    void expectThrow(string pad,bool runtime) override {
        code<<"  lea r11, "<<address(pad)<<"\n  mov [rbp - 8], r11\n";
        if(runtime) code<<"  mov "<<address(symbol("sugya_frame"))<<", rbp\n";
    }
    void arrive(int bytes) override { code<<"  lea rsp, [rbp - "<<(bytes+15)/16*16<<"]\n"; }
    int savedBytes() override { return 8; }
    void savedValue(int frame,size_t i) override { variableArgument(frame+8*int(i+1)); }
    void unwind() override { code<<"  mov rbp, [rbp]\n  jmp qword ptr [rbp - 8]\n"; }
    virtual vector<string> preserved() { return {"rbx","r12","r13","r14","r15"}; }
    int guardCount() override { return preserved().size(); }
    void guard(int offset,bool save) override {
        for(auto& reg:preserved()) {
            code<<"  mov "<<(save?variable(offset)+", "+reg:reg+", "+variable(offset))<<"\n";
            offset+=8;
        }
    }
    string land() override {
        string name=symbol("sugya_land"), frame=symbol("sugya_frame");
        return ".globl "+name+"\n"+name+":\n  mov rbp, rdi\n  jmp qword ptr [rbp - 8]\n"
            ".data\n.p2align 3\n.globl "+frame+"\n"+frame+": .quad 0\n.text\n";
    }
    static bool variableRegister(const string& name) {
        return name=="rbx" || name=="r12" || name=="r13" || name=="r14" || name=="r15";
    }
    vector<string> withRegisters(const vector<string>& rows) {
        return allocateRegisters(rows,{"  push rbp","  sub rsp, ","  leave","[rbp - ",variableRegisters()},
            [](string row,const string& slot,const string& reg) { return row.replace(row.find(slot),slot.size(),reg); },
            [](const string& reg,const string& slot) { return "  mov "+slot+", "+reg; },
            [](const string& reg,const string& slot) { return "  mov "+reg+", "+slot; });
    }
    string peephole(string input) override {
        const string load="  mov rax, ";
        vector<string> rows=threadConditions(withRegisters(split(input)),{"  test rax, rax","  setne al","  movzx eax, al"},
            "  test rax, rax","  jz ","  jnz ");
        vector<string> out;
        // The operand that a row at the end of out puts in RAX, or nothing.
        auto loaded=[&](size_t back) {
            return out.size()>=back && starts(out[out.size()-back],load)?out[out.size()-back].substr(11):"";
        };
        bool dead=false;
        for(size_t i=0;i<rows.size();++i) {
            string row=rows[i];
            // MASM marks procedures with PROC and ENDP instead of a label.
            if (!row.empty() && (row.back()==':' || row[0]!=' ')) dead=false;
            if (dead) continue;
            if (row=="  sub rsp, 0") continue;
            // Calculate with constants, unless a jump depends on the flags.
            long long a,b;
            if (out.size()>=2 && !starts(row,"  j") && constant(loaded(2),a)) {
                string last=out.back();
                char op=starts(last,"  add rax, ")?'+':starts(last,"  sub rax, ")?'-':starts(last,"  imul rax, ")?'*':0;
                if (op && constant(last.substr(last.find(',')+2),b)) {
                    out.pop_back();
                    out.back()=load+to_string(wrapped(op,a,b));
                }
            }
            if (starts(row,"  pop ") && !out.empty() && out.back()=="  push rax") {
                out.pop_back();
                string reg=row.substr(6);
                if (reg=="rax") continue;
                row="  mov "+reg+", rax";
            }
            if ((row=="  mov rdi, rax" || row=="  mov rcx, rax") && !loaded(1).empty()) {
                row=row.substr(0,11)+loaded(1);
                out.pop_back();
            }
            // Only the last of two loads counts.
            if (starts(row,load) && !loaded(1).empty() && row.find("rax",11)==string::npos) out.pop_back();
            size_t n=out.size();
            // The right operand did not need RAX, so the left one can stay there.
            if (row=="  pop rax" && n>=2 && out[n-2]=="  push rax" && starts(out[n-1],"  mov rcx, ") &&
                out[n-1].find("rsp")==string::npos) {
                out.erase(out.end()-2);
                continue;
            }
            if (n && starts(out[n-1],"  mov rcx, ")) {
                string right=out[n-1].substr(11);
                // RCX is not used again after these.
                if ((row=="  add rax, rcx" || row=="  sub rax, rcx" || row=="  imul rax, rcx" || row=="  cmp rax, rcx") &&
                    operand(right)) {
                    row=row.substr(0,row.size()-3)+right;
                    out.pop_back();
                }
                // Division by a constant other than 0 and -1 needs no checks.
                else if (row=="  test rcx, rcx" && constant(right,b) && b && i+1<rows.size()) {
                    string end;
                    if (b!=-1 && starts(rows[i+1],"  jz Lerr")) end="Ldiv"+rows[i+1].substr(9)+":";
                    else if (starts(rows[i+1],"  jnz Lnum")) end=rows[i+1].substr(6)+":";
                    if (!end.empty()) {
                        while(rows[i]!=end) ++i;
                        continue;
                    }
                }
            }
            // A comparison immediately used as a condition can branch on flags, and
            // then its left operand needs no register.
            bool zero=starts(row,"  jz ");
            if ((zero || starts(row,"  jnz ")) && n && out[n-1]=="  test rax, rax" &&
                afterCondition(row.substr(zero?5:6))) {
                static const map<string,string> inverse={{"g","le"},{"ge","l"},{"l","ge"},{"le","g"},{"e","ne"},{"ne","e"},
                    {"a","be"},{"ae","b"},{"b","ae"},{"be","a"}};
                string target=row.substr(zero?5:6);
                if (n>=4 && out[n-2]=="  movzx eax, al" && starts(out[n-3],"  set") && (out[n-4]=="  test rax, rax" ||
                    starts(out[n-4],"  cmp rax, ") || starts(out[n-4],"  ucomis"))) {
                    string cond=out[n-3].substr(5,out[n-3].size()-8);
                    row="  j"+(zero?inverse.at(cond):cond)+" "+target;
                    out.resize(n-3);
                }
                string left=loaded(2), test=out.back();
                if (!left.empty() && !constant(left,a) && left.find("rsp")==string::npos) {
                    bool memory=left[0]=='[';
                    string right=test=="  test rax, rax"?memory?"0":"":starts(test,"  cmp rax, ")?test.substr(11):"rax";
                    if (right.empty()) test="  test "+left+", "+left;
                    else if (right.find("rax")==string::npos && !(memory && right[0]=='['))
                        test=(memory?"  cmp qword ptr ":"  cmp ")+left+", "+right;
                    if (test!=out.back()) {
                        out.pop_back();
                        out.back()=test;
                    }
                }
            }
            // Calculate in the register of a variable. The result is not used after
            // the statement, or after the round of a loop.
            size_t comma=row.find(", rax");
            if (starts(row,"  mov r") && comma!=string::npos && comma+5==row.size() &&
                variableRegister(row.substr(6,comma-6)) && finished(rows,i+1)) {
                string reg=row.substr(6,comma-6);
                if (!loaded(1).empty()) {
                    row="  mov "+reg+", "+loaded(1);
                    out.pop_back();
                } else if (loaded(2)==reg) {
                    string last=out.back();
                    size_t space=last.find(" rax, ");
                    if ((starts(last,"  add ") || starts(last,"  sub ") || starts(last,"  imul ")) &&
                        space!=string::npos && last.find("rax",space+5)==string::npos) {
                        row=last.replace(space+1,3,reg);
                        out.resize(out.size()-2);
                    }
                }
            }
            out.push_back(row);
            dead=row=="  ret" || starts(row,"  jmp ");
        }
        return joined(out);
    }
};

// Native Windows x64 uses the Microsoft ABI: RCX/RDX/R8/R9 arguments,
// 32 bytes of caller-owned shadow space, and stack arguments after it.
// This target emits MASM syntax for ml64 and the MSVC linker.
struct WindowsX86: X86 {
    int callReserve=0, callArguments=0;
    vector<string> variableRegisters() override { return {}; }
    string address(string label) override { return label; }
    vector<string> preserved() override { return {"rbx","rsi","rdi","r12","r13","r14","r15"}; }
    string land() override {
        return "PUBLIC sugya_land\nsugya_land PROC\n  mov rbp, rcx\n  jmp qword ptr [rbp - 8]\nsugya_land ENDP\n"
            ".data\nPUBLIC sugya_frame\nsugya_frame dq 0\n.code\n";
    }
    set<string> moduleCalls; // functions of imported modules
    string symbol(string name) override {
        for(string family:{"sugya_window_","sugya_math_","sugya_world_","sugya_file_","sugya_map_","sugya_task_","sugya_throw","sugya_rethrow","sugya_catch","sugya_error_","sugya_uncaught"})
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
        unsave();
    }
    void call(string label) override {
        mark(label);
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
    void operandArguments() override { code<<"  mov rdx, rcx\n  mov rcx, rax\n"; }
    void fatal(string fn) override { call(symbol(fn)); code<<"  ud2\n"; }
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
            "EXTERN sugya_numeric_binary:PROC\n"
            "EXTERN sugya_numeric_convert:PROC\n"
            "EXTERN sugya_numeric_overflow:PROC\n"
            "EXTERN sugya_numeric_text:PROC\n"
            "EXTERN sugya_print_numeric:PROC\n"
            "EXTERN sugya_array:PROC\n"
            "EXTERN sugya_array_of:PROC\n"
            "EXTERN sugya_extend:PROC\n"
            "EXTERN sugya_add:PROC\n"
            "EXTERN sugya_pop:PROC\n"
            "EXTERN sugya_length:PROC\n"
            "EXTERN sugya_get:PROC\n"
            "EXTERN sugya_item:PROC\n"
            "EXTERN sugya_count:PROC\n"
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
            "EXTERN sugya_text_fraction:PROC\n"
            "EXTERN sugya_text_code:PROC\n"
            "EXTERN sugya_text_code_at:PROC\n"
            "EXTERN sugya_text_character:PROC\n"
            "EXTERN sugya_character:PROC\n"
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
    void push() override { code<<"  str x0, [sp, #-16]!\n"; saved.push_back(false); }
    void pop() override { popArgument(0); }
    void popArgument(int i) override { code<<"  ldr x"<<i<<", [sp], #16\n"; unsave(); }
    void prepareCall(size_t) override {}
    void popOperands() override { code<<"  mov x1, x0\n"; pop(); }
    void call(string label) override { mark(label); code<<"  bl "<<label<<"\n"; }
    void address(string reg,string label) {
#ifdef __APPLE__
        code<<"  adrp "<<reg<<", "<<label<<"@PAGE\n  add "<<reg<<", "<<reg<<", "<<label<<"@PAGEOFF\n";
#else
        code<<"  adrp "<<reg<<", "<<label<<"\n  add "<<reg<<", "<<reg<<", :lo12:"<<label<<"\n";
#endif
    }
    void expectThrow(string pad,bool runtime) override {
        address("x16",pad);
        code<<"  str x16, [x29, #-8]\n";
        if(!runtime) return;
        address("x16",symbol("sugya_frame"));
        code<<"  str x29, [x16]\n";
    }
    void arrive(int bytes) override { immediate("x9",bytes); code<<"  sub sp, x29, x9\n"; }
    int savedBytes() override { return 16; }
    void savedValue(int frame,size_t i) override { load(frame+16*int(i+1)); }
    void unwind() override { code<<"  ldr x29, [x29]\n  ldr x16, [x29, #-8]\n  br x16\n"; }
    int guardCount() override { return 10; }
    void guard(int offset,bool save) override {
        for(int i=19;i<29;++i,offset+=8) code<<(save?"  str x":"  ldr x")<<i<<", "<<variable(offset)<<"\n";
    }
    string land() override {
        string name=symbol("sugya_land"), frame=symbol("sugya_frame");
        return ".globl "+name+"\n"+name+":\n  mov x29, x0\n  ldr x16, [x29, #-8]\n  br x16\n"
            ".data\n.p2align 3\n.globl "+frame+"\n"+frame+": .quad 0\n.text\n.p2align 2\n";
    }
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
    void drop() override { code<<"  add sp, sp, #16\n"; unsave(); }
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
            <<"\nLerr"<<id<<":\n";
        fatal("sugya_div_error");
        code<<"Ldiv"<<id<<":\n";
        if (remainder) code<<"  sdiv x2, x0, x1\n  msub x0, x2, x1, x0\n";
        else code<<"  sdiv x0, x0, x1\n";
    }
    void operandArguments() override {}
    void fatal(string fn) override { runtime(fn); code<<"  brk #1\n"; }
    void unless(string condition,int kind,string id) {
        code<<"  b."<<condition<<" Lnum"<<id<<"\n";
        overflow(kind);
        code<<"Lnum"<<id<<":\n";
    }
    void checkRange(int kind,string id) override {
        code<<(kind==NUM_SHORT?"  sxth x2, w0\n":"  sxtw x2, w0\n")<<"  cmp x2, x0\n";
        unless("eq",kind,id);
    }
    void checkedArithmetic(int kind,string op,string id) override {
        if(kind==NUM_SHORT || kind==NUM_INT) { arithmetic(op); checkRange(kind,id); }
        else if(op=="*") {
            code<<(kind==NUM_NATURAL?"  umulh":"  smulh")<<" x2, x0, x1\n  mul x0, x0, x1\n"
                <<(kind==NUM_NATURAL?"  cmp x2, #0\n":"  cmp x2, x0, asr #63\n");
            unless("eq",kind,id);
        } else {
            code<<(op=="+"?"  adds":"  subs")<<" x0, x0, x1\n";
            unless(kind!=NUM_NATURAL?"vc":op=="+"?"cc":"cs",kind,id);
        }
    }
    void unsignedDivide(bool remainder,string id) override {
        code<<"  cbnz x1, Lnum"<<id<<"\n";
        fatal("sugya_div_error");
        code<<"Lnum"<<id<<":\n";
        if(remainder) code<<"  udiv x2, x0, x1\n  msub x0, x2, x1, x0\n";
        else code<<"  udiv x0, x0, x1\n";
    }
    void unsignedCompare(string op) override {
        static const map<string,string> cc={{">","hi"},{"<","lo"},{"==","eq"},{"!=","ne"},{">=","hs"},{"<=","ls"}};
        code<<"  cmp x0, x1\n  cset x0, "<<cc.at(op)<<"\n";
    }
    void toFloats(bool wide) {
        code<<(wide?"  fmov d0, x0\n  fmov d1, x1\n":"  fmov s0, w0\n  fmov s1, w1\n");
    }
    void fromFloat(bool wide) { code<<(wide?"  fmov x0, d0\n":"  fmov w0, s0\n"); }
    void floatArithmetic(bool wide,string op) override {
        toFloats(wide);
        code<<"  "<<(op=="+"?"fadd":op=="-"?"fsub":op=="*"?"fmul":"fdiv")
            <<(wide?" d0, d0, d1\n":" s0, s0, s1\n");
        fromFloat(wide);
    }
    // Every comparison with NaN is false, except for !=.
    void floatCompare(bool wide,string op) override {
        static const map<string,string> cc={{">","gt"},{"<","mi"},{"==","eq"},{"!=","ne"},{">=","ge"},{"<=","ls"}};
        toFloats(wide);
        code<<(wide?"  fcmp d0, d1\n":"  fcmp s0, s1\n")<<"  cset x0, "<<cc.at(op)<<"\n";
    }
    void numericNegate(int kind,string id) override {
        if(kind==NUM_DOUBLE) code<<"  eor x0, x0, #0x8000000000000000\n";
        else if(kind==NUM_FLOAT) code<<"  eor w0, w0, #0x80000000\n";
        else if(kind==NUM_NATURAL) { code<<"  cmp x0, #0\n"; unless("eq",kind,id); }
        else if(kind==NUM_INTEGER) negate();
        else if(kind==NUM_SHORT || kind==NUM_INT) { negate(); checkRange(kind,id); }
        else { code<<"  negs x0, x0\n"; unless("vc",kind,id); }
    }
    // Shift the sign out.
    void floatTruth(bool wide) override { code<<(wide?"  lsl x0, x0, #1\n":"  lsl w0, w0, #1\n"); }
    bool convertInline(int from,int to) override {
        if(from==to) return true;
        if(isSigned(from)) {
            if(to==NUM_INTEGER || to==NUM_LONG || (from==NUM_SHORT && to==NUM_INT)) return true;
            if(!isFloat(to)) return false;
            code<<(to==NUM_DOUBLE?"  scvtf d0, x0\n":"  scvtf s0, x0\n");
        } else if(from==NUM_FLOAT && to==NUM_DOUBLE) code<<"  fmov s0, w0\n  fcvt d0, s0\n";
        else if(from==NUM_DOUBLE && to==NUM_FLOAT) code<<"  fmov d0, x0\n  fcvt s0, d0\n";
        else return false;
        fromFloat(to==NUM_DOUBLE);
        return true;
    }
    void saveRight() override { code<<"  str x1, [sp, #-16]!\n"; saved.push_back(false); }
    void restoreRight() override { popArgument(1); }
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
        // An exception would lose variables in registers.
        const vector<string> registers=catching?vector<string>{}:vector<string>{"x19","x20","x21","x22","x23","x24"};
        // A load or a store becomes a move, written with the target first.
        auto move=[](string row,const string& slot,const string& reg) {
            string other=row.substr(6,row.find(',')-6);
            return starts(row,"  ldr ")?"  mov "+other+", "+reg:starts(row,"  str ")?"  mov "+reg+", "+other:
                row.replace(row.find(slot),slot.size(),reg);
        };
        auto held=[&](const string& name) { return std::count(registers.begin(),registers.end(),name)>0; };
        vector<string> rows=threadConditions(allocateRegisters(split(input),
                {"  stp x29, x30, [sp, #-16]!","  sub sp, sp, ","  mov sp, x29","[x29, #-",registers},move,
                [](const string& reg,const string& slot) { return "  str "+reg+", "+slot; },
                [](const string& reg,const string& slot) { return "  ldr "+reg+", "+slot; }),{"  cmp x0, #0","  cset x0, ne"},"","  cbz x0, ","  cbnz x0, ");
        vector<string> out;
        // The small constant that a row at the end of out puts in a register.
        auto small=[&](size_t back,const string& reg,long long& value) {
            string start="  mov "+reg+", #";
            return out.size()>=back && starts(out[out.size()-back],start) &&
                constant(out[out.size()-back].substr(start.size()),value);
        };
        // The register of a variable that a row at the end of out puts in another one.
        auto copied=[&](size_t back,const string& reg) {
            string start="  mov "+reg+", ";
            string from=out.size()>=back && starts(out[out.size()-back],start)?out[out.size()-back].substr(start.size()):"";
            return held(from)?from:"";
        };
        bool dead=false;
        for(size_t i=0;i<rows.size();++i) {
            string row=rows[i];
            if (!row.empty() && row[0]!=' ') dead=false; // a label or a directive
            if (dead) continue;
            size_t n=out.size();
            long long a,b;
            // A value saved and restored at once only moves between registers.
            if (n && out[n-1]==save && starts(row,"  ldr x") && row.size()>13 &&
                row.substr(row.size()-11)==", [sp], #16") {
                string reg=row.substr(6,row.size()-17);
                out.pop_back();
                if (reg=="x0") continue;
                row="  mov "+reg+", x0";
            }
            // Load a constant or variable on the right directly into X1.
            else if (row==restore && n>=3 && out[n-1]=="  mov x1, x0" && out[n-3]==save &&
                (starts(out[n-2],"  mov x0, #") || starts(out[n-2],"  ldr x0, [x29") || !copied(2,"x0").empty())) {
                string right=out[n-2];
                right[7]='1';
                out.resize(n-3);
                row=right;
            }
            // Only the last of two loads counts.
            else if (small(1,"x0",a) && (starts(row,"  mov x0, #") || starts(row,"  ldr x0, [x29"))) out.pop_back();
            else if (small(1,"x1",b)) {
                bool add=row=="  add x0, x0, x1", subtract=row=="  sub x0, x0, x1";
                if ((add || subtract || row=="  mul x0, x0, x1") && small(2,"x0",a) &&
                    a<65536 && b<65536 && a>=(subtract?b:0) && (add?a+b:subtract?a-b:a*b)<65536) {
                    out.resize(n-2);
                    row="  mov x0, #"+to_string(add?a+b:subtract?a-b:a*b);
                }
                // X1 is not used again after these.
                else if ((add || subtract || row=="  adds x0, x0, x1" || row=="  subs x0, x0, x1" || row=="  cmp x0, x1") &&
                    b<4096) {
                    out.pop_back();
                    row=row.substr(0,row.size()-2)+"#"+to_string(b);
                }
                // Division by a constant other than 0 needs no checks. It is not -1.
                else if (b && (starts(row,"  cbz x1, Lerr") || starts(row,"  cbnz x1, Lnum"))) {
                    string end=row[4]=='z'?"Ldiv"+row.substr(14)+":":row.substr(11)+":";
                    while(rows[i]!=end) ++i;
                    continue;
                }
            }
            else if (!copied(1,"x1").empty() && (row=="  add x0, x0, x1" || row=="  sub x0, x0, x1" ||
                row=="  mul x0, x0, x1" || row=="  adds x0, x0, x1" || row=="  subs x0, x0, x1" || row=="  cmp x0, x1")) {
                row=row.substr(0,row.size()-2)+copied(1,"x1");
                out.pop_back();
            }
            // Calculate in the register of a variable. The result is not used after
            // the statement, or after the round of a loop.
            size_t comma=row.find(", x0");
            if (starts(row,"  mov x") && comma!=string::npos && comma+4==row.size() &&
                held(row.substr(6,comma-6)) && finished(rows,i+1)) {
                string reg=row.substr(6,comma-6), last=out.empty()?"":out.back();
                if (small(1,"x0",a) || !copied(1,"x0").empty()) {
                    row="  mov "+reg+", "+last.substr(10);
                    out.pop_back();
                } else if (copied(2,"x0")==reg && (starts(last,"  add x0, x0, ") || starts(last,"  sub x0, x0, ") ||
                    starts(last,"  mul x0, x0, ")) && last.substr(14)!="x0") {
                    row=last.substr(0,6)+reg+", "+reg+", "+last.substr(14);
                    out.resize(out.size()-2);
                }
            }
            // A comparison immediately used as a condition can branch on flags, and
            // then its left operand can stay where it is.
            bool zero=starts(row,"  cbz x0, ");
            n=out.size();
            if ((zero || starts(row,"  cbnz x0, ")) && afterCondition(row.substr(zero?10:11)) && n>=2 &&
                starts(out[n-1],"  cset x0, ") && (starts(out[n-2],"  cmp ") || starts(out[n-2],"  fcmp "))) {
                static const map<string,string> inverse={{"gt","le"},{"ge","lt"},{"lt","ge"},{"le","gt"},{"eq","ne"},{"ne","eq"},
                    {"hi","ls"},{"hs","lo"},{"lo","hs"},{"ls","hi"},{"mi","pl"}};
                string cond=out[n-1].substr(11);
                row="  b."+(zero?inverse.at(cond):cond)+" "+row.substr(zero?10:11);
                out.pop_back();
                string left=copied(2,"x0");
                if (!left.empty() && starts(out.back(),"  cmp x0, ")) {
                    string right=out.back().substr(10);
                    out.pop_back();
                    out.back()="  cmp "+left+", "+right;
                }
            } else if ((zero || starts(row,"  cbnz x0, ")) && afterCondition(row.substr(zero?10:11)) && !copied(1,"x0").empty()) {
                row=(zero?"  cbz ":"  cbnz ")+copied(1,"x0")+row.substr(zero?8:9);
                out.pop_back();
            }
            out.push_back(row);
            dead=row=="  ret" || starts(row,"  b ");
        }
        return joined(out);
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
        // Of נסי. The labels are the next תירוץ, לבסוף after an exception, and לבסוף.
        // What לבסוף does at its end is in the held variables: 0 to go on, or an Exit.
        enum Phase { NONE, TRY, CATCH, FINALLY } phase=NONE;
        bool catches=false, catchesAll=false, finally=false, allReturn=true;
        string first="", next="", thrown="", last="";
        set<int> exits={};
        bool leavesThrough() const { return finally && phase!=FINALLY; }
    };
    vector<Block> blocks;
    ostringstream literals;

    // A type is a number, מילתא, a class name, סדרא followed by any type, or מילון
    // followed by the type of its keys, which is מנינא or מילתא, and any type.
    // דילמא before a class is that object or ליכא, which is a null reference.
    // הבטחה before any type is what an async function will return.
    // All but numbers are counted references.
    using Type=string;
    using Row=pair<int,vector<string>>; // a line number and its tokens
    struct Method { string runtime; vector<Type> args; Type returns; };
    const Type integer="מנינא", textual="מילתא";
    const Type character="אות"; // a code point, which is not counted
    const Type complex="מרוכב";
    const Type signedInteger="שלם", unsignedInteger="טבעי", shortInteger="קצר",
        longInteger="ארוך", floating="צף", doubleFloating="כפול",
        decimal="עשרוני", fixedPoint="קבוע";
    const set<Type> numericTypes={
        integer,signedInteger,unsignedInteger,shortInteger,longInteger,
        floating,doubleFloating,decimal,fixedPoint
    };
    const Type arrayPrefix="סדרא ", mapPrefix="מילון ", maybePrefix="דילמא ", promisePrefix="הבטחה ";
    const Type nothing="ליכא"; // the type of ליכא itself, which fits any דילמא
    // Built-in objects, whose names exist only in a file that imports them. There
    // is one of each, so the value itself is empty.
    const Type window="כוותא", events="אירועים", mathematics="חושבנא", world="עלמא", files="כתבא", network="רשתא";
    bool importable(const string& name) {
        return name==window || name==events || name==mathematics || name==world || name==files || name==network;
    }
    set<Type> imported;
    // Built-in classes that come with the window. A program may define its own
    // class or function with the same name instead.
    set<Type> shapes;
    bool numeric(const Type& t) {
        return numericTypes.count(t) && !classes.count(t) && !interfaces.count(t);
    }
    int numericKind(const Type& t) {
        static const map<Type,int> kinds={
            {integer,NUM_INTEGER},{signedInteger,NUM_INT},{unsignedInteger,NUM_NATURAL},
            {shortInteger,NUM_SHORT},{longInteger,NUM_LONG},{floating,NUM_FLOAT},
            {doubleFloating,NUM_DOUBLE},{decimal,NUM_DECIMAL},{fixedPoint,NUM_FIXED}
        };
        return kinds.at(t);
    }
    bool integral(const Type& t) {
        return numeric(t) && (numericKind(t)==NUM_NATURAL || Target::isSigned(numericKind(t)));
    }
    // The digits of the last expression when it is only a number, perhaps negative.
    // Such a number is converted here, exactly, and not while the program runs.
    string literal;
    // The bits of a literal as a value of the type, or false if it does not fit.
    bool encode(const string& text,const Type& type,long long& bits) {
        int kind=numericKind(type);
        if(kind==NUM_FLOAT || kind==NUM_DOUBLE) {
            double wide=strtod(text.c_str(),nullptr);
            float narrow=strtof(text.c_str(),nullptr);
            if(kind==NUM_DOUBLE?std::isinf(wide):std::isinf(narrow)) return false;
            bits=0;
            if(kind==NUM_DOUBLE) memcpy(&bits,&wide,sizeof wide);
            else {
                unsigned int low;
                memcpy(&low,&narrow,sizeof narrow);
                bits=low;
            }
            return true;
        }
        bool negative=text[0]=='-';
        size_t dot=text.find('.');
        string whole=text.substr(negative,dot==string::npos?dot:dot-negative);
        string fraction=dot==string::npos?"":text.substr(dot+1);
        const unsigned long long most=~0ULL;
        unsigned long long value=0;
        auto append=[&](int digit) {
            if(value>(most-digit)/10) return false;
            value=value*10+digit;
            return true;
        };
        for(char c:whole) if(!append(c-'0')) return false;
        if(kind==NUM_DECIMAL) {
            for(size_t i=0;i<6;++i) if(!append(i<fraction.size()?fraction[i]-'0':0)) return false;
            if(fraction.size()>6 && fraction[6]>='5' && !++value) return false;
        } else if(kind==NUM_FIXED) {
            if(value>1ULL<<31) return false;
            value=(value<<32)+(unsigned long long)(strtod(("0."+fraction+"0").c_str(),nullptr)*4294967296.0+0.5);
        } else if(fraction.find_first_not_of('0')!=string::npos) return false;
        if(kind==NUM_NATURAL) {
            if(negative && value) return false;
        } else {
            unsigned long long limit=kind==NUM_SHORT?1ULL<<15:kind==NUM_INT?1ULL<<31:1ULL<<63;
            if(value>limit-!negative) return false;
        }
        bits=(long long)(negative?0-value:value);
        return true;
    }
    void emitLiteral(const string& text,const Type& type) {
        long long bits;
        if(!encode(text,type,bits)) throw runtime_error("המספר "+text+" אינו מתאים לסוג "+type);
        target.number(bits);
    }
    // Convert the expression just evaluated. Types that are not numbers stay as they are.
    void convert(const Type& actual,const Type& required) {
        if(!numeric(actual) || !numeric(required) || actual==required) return;
        if(!literal.empty()) emitLiteral(literal,required);
        else target.numericConvert(numericKind(actual),numericKind(required));
        literal.clear();
    }
    // The type in which an operator works. A literal takes the type of the other
    // operand if it fits there.
    Type numericCommon(const Type& left,const string& leftLiteral,const Type& right,const string& rightLiteral) {
        if(left==right) return left;
        if(leftLiteral.empty()!=rightLiteral.empty()) {
            const Type& other=leftLiteral.empty()?left:right;
            const string& text=leftLiteral.empty()?rightLiteral:leftLiteral;
            long long bits;
            if(!integral(other)) return other;
            if(text.find('.')==string::npos && encode(text,other,bits)) return other;
        }
        for(auto& type:{doubleFloating,floating,decimal,fixedPoint,unsignedInteger,longInteger,integer,signedInteger})
            if(left==type || right==type) return type;
        return shortInteger;
    }
    // Built-in functions take whole numbers of any type, but never drop a fraction.
    bool accepts(const Type& actual,const Type& required) {
        return numeric(actual) && numeric(required) && (integral(actual) || !integral(required));
    }
    // A position or a length.
    void wholeNumber() {
        Type type=expr();
        number(type);
        if(!integral(type)) throw runtime_error("ציפיתי למספר שלם וקיבלתי "+type);
        convert(type,integer);
    }
    void condition(const Type& type) {
        number(type);
        if(type==floating || type==doubleFloating) target.floatTruth(type==doubleFloating);
    }
    bool isCharacter(const Type& t) {
        return t==character && !classes.count(t) && !interfaces.count(t);
    }
    bool managed(const Type& t) { return !numeric(t) && !isCharacter(t); }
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
    bool isPromise(const Type& t) { return t.rfind(promisePrefix,0)==0; }
    Type promised(const Type& t) { return t.substr(promisePrefix.size()); }
    bool isObject(const Type& t) { return classes.count(t) || interfaces.count(t); }
    // What remains after all arrays, maps, promises and דילמא.
    Type innermost(Type t) {
        while(isArray(t) || isMap(t) || isMaybe(t) || isPromise(t))
            t=isMaybe(t)?certain(t):isPromise(t)?promised(t):element(t);
        return t;
    }
    bool known(const Type& t) {
        Type base=innermost(t);
        return numeric(base) || isCharacter(base) || base==textual || classes.count(base) ||
            interfaces.count(base) || imported.count(base) || isComplex(base);
    }
    // Complex numbers belong to חושבנא. Only its functions calculate with them.
    bool isComplex(const Type& t) {
        return t==complex && imported.count(mathematics) && !classes.count(t) && !interfaces.count(t);
    }
    // Objects and arrays cannot be printed or joined.
    void plain(const Type& t,string error) {
        if(!numeric(t) && t!=textual && !isComplex(t) && !isCharacter(t))
            throw runtime_error(error+t+(isPromise(t)?". האם חסר המתן?":""));
    }
    Type typeName() {
        string name=next();
        if(name=="סדרא") return arrayPrefix+typeName();
        if(name==promise && !ownPromise) return promisePrefix+typeName();
        if(name=="דילמא") {
            Type type=typeName();
            if(numeric(type) || isComplex(type) || isCharacter(type) || type==textual || type!=innermost(type) || imported.count(type))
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
    // An async function returns a promise. Its label is that of a wrapper, which starts
    // a task that calls the body.
    struct Function {
        string label; vector<Variable> args; Type returns; int line; bool hidden=false, abstract=false, async=false;
        string body() const { return label+"Task"; }
    };
    map<string,Function> functions;
    string current;
    // What הדר needs in the current function.
    Type result() {
        const Function& f=functions.at(current);
        return f.async?promised(f.returns):f.returns;
    }
    // The words of async functions are not reserved. What a program calls by one of
    // these names comes first.
    const string async="אדהכי", waiting="המתן", promise="הבטחה";
    bool ownPromise=false; // a class or an interface
    bool named(const string& name) {
        return slots.count(name) || constants.count(name) || functions.count(name) || isObject(name);
    }
    bool tasks=false;        // whether the program calls async.c
    bool awaitsNetwork=false; // whether המתן is directly before the next call
    void taskCall(const string& name) {
        tasks=true;
        target.runtime("sugya_task_"+name);
    }
    // המתן has been read: a promise, or a call of רשתא.
    Type await() {
        if(!current.empty() && !functions.at(current).async)
            throw runtime_error("המתן שייך רק לתוכנית הראשית או ל"+async+" מהלך");
        awaitsNetwork=peek()==network && imported.count(network) && pos+1<tokens.size() && tokens[pos+1]==".";
        Type type=expr(6);
        if(!isPromise(type)) throw runtime_error("המתן צריך הבטחה, ולא "+type);
        target.resultArgument();
        taskCall("await");
        literal.clear();
        called=calledInChain=true;
        return promised(type);
    }
    // הבטחה.name( has been read.
    Type promiseMethod(const string& name) {
        if(name=="השהה") {
            wholeNumber();
            target.resultArgument();
            taskCall("sleep");
            expect(")");
            return promisePrefix+integer;
        }
        if(name!="כולם" && name!="ראשון") throw runtime_error("פעולה לא מוכרת "+promise+"."+name);
        Type type=expr();
        if(!isArray(type) || !isPromise(element(type)))
            throw runtime_error("סוג ארגומנט שגוי, נדרש "+arrayPrefix+promise+", ולא "+type);
        type=promised(element(type));
        expect(")");
        target.resultArgument();
        target.argument(1,managed(type));
        taskCall(name=="כולם"?"all":"race");
        return promisePrefix+(name=="כולם"?arrayPrefix+type:type);
    }
    // ---- Exceptions ----

    const string attempt="נסי", handler="תירוץ", lastly="לבסוף", objection="קשיא";
    const Type failure="תקלה"; // the built-in class, in a program with exceptions
    enum Exit { THROW=1, RETURN, BREAK, CONTINUE };
    // These words are not reserved either.
    bool isAttempt(const vector<string>& row) { return row.size()==1 && row[0]==attempt; }
    static bool isOther(const vector<string>& row,string symbols) {
        return row.size()>1 && row[1].size()==1 && symbols.find(row[1])!=string::npos;
    }
    bool isClause(const vector<string>& row) {
        return (row[0]==handler || row[0]==lastly) && !isOther(row,"=.([+-");
    }
    bool isThrow(const vector<string>& row) {
        return row.size()>1 && row[0]==objection && !isOther(row,"=.[+-") && !named(objection);
    }
    // Whether anything in the program needs exceptions, before names are known.
    bool usesExceptions(const vector<Row>& rows) {
        bool ownObjection=false, throws=false;
        for(auto& item:rows) {
            auto& row=item.second;
            if(isAttempt(row)) return true;
            for(size_t i=0;i+1<row.size();++i) {
                if(row[i]=="תולדת" && row[i+1]==failure) {
                    bool own=false;
                    for(auto& other:rows) own=own || (other.second.size()>1 && other.second[0]=="מינא" && other.second[1]==failure);
                    if(!own) return true;
                }
                if(i && row[i]==objection && row[i+1]=="(" && (row[0]=="מהלך" || row[0]=="אמר" || row[0]=="אדהכי")) ownObjection=true;
            }
            throws=throws || isThrow(row);
        }
        return throws && !ownObjection;
    }
    // A reference that must be released if an exception comes before it is used.
    void save(const Type& type) {
        target.push();
        if(managed(type)) target.own();
    }
    bool guarded=false; // C calls this function
    int guardOffset=0;
    void leaveFunction() {
        if(guarded) target.guard(guardOffset,false);
        target.leave();
    }
    // Where a function continues after an exception: it releases what it holds, and goes
    // to its own נסי or to its caller.
    struct Pad { vector<bool> saved; vector<int> slots; string to; };
    map<string,pair<string,Pad>> pads; // of the current function
    int padCount=0;
    string landingPad(const string& called) {
        static const set<string> safe={
            "release","copy","join","print","print_number","print_numeric","array_of","extend","length","count","add",
            "same","object","map_new","map_length","map_contains","map_find","map_set","map_remove","map_keys",
            "text_compare","text_length","text_find","text_contains","text_starts","text_ends","text_trim","text_reverse",
            "text_split","text_join","text_character","numeric_text","set_field","catch","error_class","uncaught",
            "task_new","task_argument","task_receiver","task_start","task_sleep","task_all","task_finish"};
        size_t at=called.find("sugya_");
        if(at!=string::npos && safe.count(called.substr(at+6))) return "";
        Pad pad;
        pad.saved=target.saved;
        vector<string> names;
        for(size_t i=blocks.size();i-->0 && pad.to.empty();) {
            auto& b=blocks[i];
            names.insert(names.end(),b.names.begin(),b.names.end());
            if(b.phase==Block::TRY) pad.to=b.catches?b.first:b.thrown;
            else if(b.phase==Block::CATCH && b.finally) pad.to=b.thrown;
            else names.insert(names.end(),b.held.begin(),b.held.end());
        }
        if(pad.to.empty()) {
            names.clear();
            for(auto& item:types) names.push_back(item.first);
        }
        for(auto& name:names) if(managed(types.at(name)) && !borrowed(name)) pad.slots.push_back(slot(name));
        string key=pad.to+"|";
        for(bool own:pad.saved) key+=own?'1':'0';
        for(int offset:pad.slots) key+=" "+to_string(offset);
        auto& found=pads[key];
        if(found.first.empty()) found={"Lpad"+to_string(++padCount),pad};
        return found.first;
    }
    void emitPads(const Function& f) {
        const int frame=16*((variables+1)/2);
        // Nothing here can throw, so this adds no other pads.
        for(auto& item:pads) {
            const Pad& pad=item.second.second;
            target.label(item.second.first);
            target.arrive(frame+target.savedBytes()*int(pad.saved.size()));
            for(size_t i=0;i<pad.saved.size();++i) if(pad.saved[i]) {
                target.savedValue(frame,i);
                target.runtime("sugya_release");
            }
            for(int offset:pad.slots) {
                target.variableArgument(offset);
                target.runtime("sugya_release");
            }
            if(!pad.to.empty()) {
                target.arrive(frame);
                target.jump(pad.to);
            } else if(current.empty()) target.runtime("sugya_uncaught");
            else if(f.async) {
                // async.c looks whether there is an exception.
                target.number(0);
                leaveFunction();
            } else target.unwind();
        }
        pads.clear();
    }
    void setHeld(const string& name,long long value) {
        target.number(value);
        target.store(slot(name),{},false);
    }
    // Take a reference out of a hidden variable.
    void moveHeld(const string& name) {
        target.load(slot(name));
        target.push();
        setHeld(name,0);
        target.pop();
    }
    // The names have a space, so no program can use them.
    static string held(const Block& b,const string& what) { return what+" "+b.last; }
    // Go to לבסוף of a block, and remember what to do after it.
    void leaveThrough(Block& b,int exit) {
        releaseVariables(b.names);
        setHeld(held(b,"יציאה"),exit);
        target.jump(b.last);
        b.exits.insert(exit);
    }
    void releaseBlock(const Block& b) {
        releaseVariables(b.names);
        if(b.phase!=Block::NONE) releaseVariables(b.held);
    }
    // The result is ready.
    void returnResult() {
        size_t i=blocks.size();
        while(i && !blocks[i-1].leavesThrough()) --i;
        if(!i) { cleanup(); leaveFunction(); return; }
        target.store(slot(held(blocks[i-1],"תוצאה")),{},false);
        for(size_t k=blocks.size();k>i;--k) { releaseVariables(blocks[k-1].names); releaseVariables(blocks[k-1].held); }
        leaveThrough(blocks[i-1],RETURN);
    }
    void leaveLoop(bool stop) {
        for(size_t i=blocks.size();i-->0;) {
            auto& b=blocks[i];
            if(b.leavesThrough()) { leaveThrough(b,stop?BREAK:CONTINUE); return; }
            releaseBlock(b);
            if(!b.start.empty()) { target.jump(stop?b.end:b.start); return; }
        }
        throw runtime_error("מחוץ ללולאה");
    }
    void beginAttempt() {
        string id=to_string(++serial);
        Block b{"","Lend"+id,line,false,returned};
        int depth=0;
        for(size_t i=rowAt+1;i<body->size();++i) {
            auto& row=(*body)[i].second;
            if(row[0]=="כל" || row[0]=="אי" || isAttempt(row)) ++depth;
            else if(row[0]=="הדרן") { if(!depth--) break; }
            else if(!depth && isClause(row)) (row[0]==lastly?b.finally:b.catches)=true;
        }
        if(!b.catches && !b.finally) throw runtime_error(attempt+" צריך "+handler+" או "+lastly);
        b.first=b.next="Lcatch"+id;
        b.thrown="Lthrown"+id;
        b.last="Lfinally"+id;
        if(b.finally) {
            target.number(0);
            declareHeld(b,held(b,"יציאה"),integer);
            declareHeld(b,held(b,"חריגה"),failure);
            if(!current.empty()) declareHeld(b,held(b,"תוצאה"),result());
        }
        b.phase=Block::TRY;
        blocks.push_back(b);
    }
    // The end of the part before a clause.
    void endPart(Block& b) {
        leaveScope(b.names);
        b.allReturn=b.allReturn && returned;
        returned=b.before;
        target.jump(b.finally?b.last:b.end);
    }
    void beginClause() {
        if(blocks.empty() || blocks.back().phase==Block::NONE) throw runtime_error(peek()+" ללא "+attempt);
        auto& b=blocks.back();
        if(b.phase==Block::FINALLY) throw runtime_error(lastly+" צריך להיות אחרון");
        endPart(b);
        if(take(lastly)) {
            if(b.catches && !b.catchesAll) target.label(b.next);
            target.label(b.thrown);
            target.runtime("sugya_catch");
            target.store(slot(held(b,"חריגה")),{},false);
            setHeld(held(b,"יציאה"),THROW);
            target.label(b.last);
            b.phase=Block::FINALLY;
            return;
        }
        next();
        if(b.catchesAll) throw runtime_error(handler+" אחרי "+handler+" שמקבל הכל");
        string id=to_string(++serial), after="Lcatch"+id;
        target.label(b.next);
        Type type=failure;
        // A type, a name, both, or nothing.
        if(pos+1<tokens.size() || classes.count(peek())) {
            type=typeName();
            if(!classes.count(type) || !fits(type,failure)) throw runtime_error(handler+" צריך "+failure+" או תולדת שלה, ולא "+type);
        }
        b.catchesAll=type==failure;
        if(!b.catchesAll) {
            for(auto& c:declared) if(fits(c.first,type)) {
                target.runtime("sugya_error_class");
                target.push();
                target.number(c.second.id);
                target.popOperands();
                target.compare("==");
                target.branch(true,"Lmatch"+id);
            }
            target.jump(after);
            target.label("Lmatch"+id);
        }
        b.next=after;
        b.phase=Block::CATCH;
        target.runtime("sugya_catch");
        if(peek().empty()) {
            target.resultArgument();
            target.runtime("sugya_release");
        } else {
            string name=identifier();
            checkNew(name);
            declareVariable(name,type);
        }
    }
    // הדרן of נסי. The block is no longer there, so what follows leaves from outside it.
    void endAttempt() {
        Block b=blocks.back();
        if(b.phase==Block::TRY) throw runtime_error(attempt+" צריך "+handler+" או "+lastly);
        if(b.phase==Block::CATCH) {
            endPart(b);
            blocks.pop_back();
            if(!b.catchesAll) {
                target.label(b.next);
                target.runtime("sugya_rethrow");
            }
            target.label(b.end);
            returned=b.before || b.allReturn;
            return;
        }
        bool lastReturns=returned;
        leaveScope(b.names);
        blocks.pop_back();
        b.exits.insert(THROW);
        for(int exit:b.exits) {
            string skip="Lend"+to_string(++serial);
            target.load(slot(held(b,"יציאה")));
            target.push();
            target.number(exit);
            target.popOperands();
            target.compare("==");
            target.branch(false,skip);
            if(exit==THROW) {
                moveHeld(held(b,"חריגה"));
                target.resultArgument();
                target.runtime("sugya_throw");
            } else if(exit==RETURN) {
                if(managed(result())) moveHeld(held(b,"תוצאה"));
                else target.load(slot(held(b,"תוצאה")));
                returnResult();
            } else leaveLoop(exit==BREAK);
            target.label(skip);
        }
        leaveScope(b.held);
        returned=b.before || b.allReturn || lastReturns;
    }
    void throwError() {
        next();
        Type type=expr();
        if(type==textual) {
            target.resultArgument();
            target.runtime("sugya_throw_text");
        } else {
            if(numeric(type) || !accept(type,failure))
                throw runtime_error(objection+" צריך "+textual+" או "+failure+", ולא "+type);
            target.resultArgument();
            target.runtime("sugya_throw");
        }
        returned=true;
    }
    const vector<Row>* body=nullptr; // of the current function
    size_t rowAt=0;
    // Move the arguments to a task that runs the body, and return its promise.
    void startTask(const Function& f) {
        for(size_t i=0;i<f.args.size();++i) target.storeParameter(i,8*(i+1));
        target.stringArgument(f.body());
        target.argument(1,managed(promised(f.returns)));
        taskCall("new");
        for(size_t i=0;i<f.args.size();++i) {
            target.push();
            target.load(8*(i+1));
            target.joinArguments(0);
            taskCall(f.args[i].name=="דידי"?"receiver":"argument");
        }
        target.resultArgument();
        taskCall("start");
        target.leave();
    }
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
        if(numeric(actual) && numeric(required)) return true;
        if(isMaybe(required)) return actual==nothing || fits(certain(actual),certain(required));
        for(;!actual.empty();actual=parentOf(actual)) {
            if(actual==required) return true;
            auto found=declared.find(actual);
            if(found!=declared.end() && found->second.interfaces.count(required)) return true;
        }
        return false;
    }
    // Whether the result can be given where a type is required. A דילמא can stand
    // for its object, and then the program checks that there is one. A number is
    // converted, so this must directly follow the expression.
    bool accept(const Type& actual,const Type& required) {
        if(fits(actual,required)) { convert(actual,required); return true; }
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
    map<string,Type> constantTypes; // of those declared with a type
    void recordConstant() {
        static const set<string> simple={"(",")","+","-","*","/","%","==","!=","<",">","<=",">=","&&","||","!","צרף","אין","לאו"};
        size_t equals=find(tokens.begin(),tokens.end(),"=")-tokens.begin();
        if(equals<2 || equals+1>=tokens.size() || constants.count(tokens[equals-1])) return;
        string name=tokens[equals-1];
        vector<string> value(tokens.begin()+equals+1,tokens.end());
        for(auto& token:value) {
            auto known=constants.find(token);
            if(token[0]!='"' && !isdigit((unsigned char)token[0]) && !simple.count(token) &&
               (known==constants.end() || known->second.empty())) { value.clear(); break; }
        }
        constants[name]=value;
        if(equals==3) constantTypes[name]=tokens[1];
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
        auto typed=constantTypes.find(name);
        if(typed!=constantTypes.end()) {
            convert(type,typed->second);
            type=typed->second;
        }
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
            save(fields[i].type);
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
            save(field.type);
        }
        createObject(type);
        save(type);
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
        save(type);
        if(name=="מצא" && isObject(value)) {
            // The alternative may be ליכא, and then so may the result.
            Type actual=expr();
            if((numeric(actual) && !accepts(actual,key)) || !accept(actual,key)) throw runtime_error("סוג ארגומנט שגוי, נדרש "+key);
            save(key);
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
            if(!numeric(item) && item!=textual) throw runtime_error("אין ערך התחלתי לסוג "+item);
            wholeNumber();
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
            save(arrayPrefix+item);
            // Different subclasses make an array of the nearest class they share.
            Type actual=expr(), shared=common(item,actual);
            if(shared.empty()) throw runtime_error("סוג איבר שגוי, נדרש "+item);
            item=shared;
            convert(actual,item);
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
            save(type);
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
            {"שבר",{"fraction",{},doubleFloating}},
            {"אות",{"code_at",{integer},character}},
            {"חלק",{"split",{textual},list}},
            {"חבר",{"join",{list},textual}}
        };
        if(!methods.count(name)) throw runtime_error("פעולה לא מוכרת "+textual+"."+name);
        save(textual);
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
            {"מרוכב",{{{"complex",{doubleFloating,doubleFloating},complex}}}},
            {"אמיתי",{{{"complex_real",{complex},doubleFloating}}}},
            {"דמיוני",{{{"complex_imaginary",{complex},doubleFloating}}}},
            {"חיבור",{{{"complex_add",{complex,complex},complex}}}},
            {"חיסור",{{{"complex_subtract",{complex,complex},complex}}}},
            {"כפל",{{{"complex_multiply",{complex,complex},complex}}}},
            {"חילוק",{{{"complex_divide",{complex,complex},complex}}}},
            {"אקראי",{{{"random",{integer,integer},integer}}}},
            {"זרע",{{{"seed",{integer},integer}}}},
            {"מוחלט",{{{"absolute",{integer},integer}}}},
            {"מזער",{{{"minimum",{integer,integer},integer}}}},
            {"מרב",{{{"maximum",{integer,integer},integer}}}},
            {"מקוטב",{{{"complex_polar",{doubleFloating,doubleFloating},complex}}}},
            {"צמוד",{{{"complex_conjugate",{complex},complex}}}},
            {"גודל",{{{"complex_magnitude",{complex},doubleFloating}}}},
            {"זווית",{{{"complex_angle",{complex},doubleFloating}}}},
            {"שוים",{{{"complex_equal",{complex,complex},integer}}}},
            {"חזקה",{{{"power",{integer,integer},integer}},{{"complex_power",{complex,integer},complex}}}},
            {"שורש",{{{"root",{integer},integer}},{{"complex_root",{complex},complex}}}},
            {"תדרים",{{{"transform",{arrayPrefix+complex},arrayPrefix+complex}},
                      {{"transform_doubles",{arrayPrefix+doubleFloating},arrayPrefix+complex}},
                      {{"transform_integers",{arrayPrefix+integer},arrayPrefix+complex}}}},
            {"דגימות",{{{"transform_back",{arrayPrefix+complex},arrayPrefix+complex}}}},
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
        const Forms networkForms={
            {"קרא",{{{"get",{textual},textual}}}},
            {"שלח",{{{"post",{textual,textual},textual}}}},
            {"קיים",{{{"exists",{textual},integer}}}}
        };
        const Forms& methods=module==mathematics?mathForms:module==events?eventForms:
            module==world?worldForms:module==files?fileForms:module==network?networkForms:windowForms;
        const string family=module==mathematics?"sugya_math_":module==world?"sugya_world_":
            module==files?"sugya_file_":module==network?"sugya_net_":"sugya_window_";
        if(!methods.count(name)) throw runtime_error("פעולה לא מוכרת "+module+"."+name);
        permit(module);
        bool start=awaitsNetwork;
        awaitsNetwork=false;
        vector<Type> args;
        if(!take(")")) {
            do {
                Type actual=expr();
                for(auto& form:methods.at(name)) {
                    auto& wanted=form.method.args;
                    if(args.size()<wanted.size() && numeric(wanted[args.size()]) && accepts(actual,wanted[args.size()])) {
                        convert(actual,wanted[args.size()]);
                        actual=wanted[args.size()];
                    }
                }
                args.push_back(actual);
                save(actual);
            } while(take(","));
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
            if(start) {
                tasks=true;
                return finishCall(family+"start_"+form.method.runtime,count,promisePrefix+form.method.returns);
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
            if((numeric(actual) && !accepts(actual,m.args[i])) || !accept(actual,m.args[i]))
                throw runtime_error("סוג ארגומנט שגוי, נדרש "+m.args[i]);
            save(m.args[i]);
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
        save(type);
        ++pos;
        bool mapped=false;
        if(indexed) {
            if(!isArray(type) && !isMap(type)) throw runtime_error("אין איברים לסוג "+type);
            mapped=isMap(type);
            const Type key=isMap(type)?keyType(type):integer;
            index(type);
            type=element(type);
            save(key);
        } else {
            target.number((fieldOffset(type,identifier())-16)/8);
            target.push();
        }
        expect("=");
        Type actual=expr();
        if(!accept(actual,type)) throw runtime_error("אין להשים "+actual+" במקום "+type);
        save(type);
        target.prepareCall(3);
        for(int i=2;i>=0;--i) target.popArgument(i);
        target.runtime(mapped?"sugya_map_set":indexed?"sugya_set":"sugya_set_field");
    }
    // [ has been read: a position, or a key of a map.
    void index(const Type& container) {
        if(!isMap(container)) wholeNumber();
        else {
            Type actual=expr(), key=keyType(container);
            if(integral(actual) && key==integer) convert(actual,key);
            else if(actual!=key) throw runtime_error("סוג מפתח שגוי, נדרש "+key);
        }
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
            if(owned) { target.push(); target.own(); }
            target.push(); ++count;
        }
        if (!take(")")) {
            do {
                Type type=expr();
                if(count<f.args.size() && !accept(type,f.args[count].type))
                    throw runtime_error("סוג ארגומנט שגוי "+f.args[count].name);
                if(count<f.args.size()) save(f.args[count].type); else target.push();
                ++count;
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
            bool decimalLiteral=w.size()>1 && isdigit((unsigned char)w.front()) &&
                w.find('.')!=string::npos &&
                w.find_first_not_of("0123456789.")==string::npos;
            if (w.front()!='"' && !decimalLiteral &&
                w.find_first_of("+-*/%=!<>&|")!=string::npos)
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
                    if (!(isalnum(d) || d=='_' || d>=128 ||
                          (isdigit(c) && d=='.'))) break;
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
        if (!numeric(type)) throw runtime_error("ציפיתי למספר וקיבלתי "+type);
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
            wholeNumber();
            target.push();
            expect("עד");
            wholeNumber();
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
            target.variableArgument(slot(list));
            target.runtime("sugya_count");
        }
        target.popOperands();
        target.compare("<");
        target.branch(false,block.end);
        blocks.push_back(block);
        if(!range) {
            target.load(slot(list));
            target.push();
            target.load(slot(counter));
            target.joinArguments(0);
            target.runtime("sugya_item");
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
    // Whether the next variable is replaced by the statement, and not used again before
    // that. Then sugya_join gets its only reference, and can add to the text in place.
    bool moving=false;
    // Whether any link of the last chain was a call.
    bool calledInChain=false;
    // Where to stop a chain early, for the container of an assigned element.
    size_t chainEnd=string::npos;
    // An operand followed by any chain of fields, elements and method calls.
    // Variables and their fields are borrowed until the end of the chain.
    Type primary() {
        Type type=integer;
        bool owned=false, variable=false, call=false, anyCall=false;
        string text; // of a literal
        if (take("(")) { type=expr(); text=literal; expect(")"); owned=managed(type); }
        else {
            string t=next();
            if (t=="-") {
                type=expr(6);
                number(type);
                if(literal.empty()) target.numericNegate(numericKind(type),to_string(++serial));
                else {
                    literal=literal[0]=='-'?literal.substr(1):"-"+literal;
                    if(type==unsignedInteger) type=integer;
                    emitLiteral(literal,type);
                }
                called=false;
                return type;
            }
            if (t=="!") {
                type=expr(6);
                condition(type);
                target.invert();
                literal.clear();
                called=false;
                return integer;
            }
            if (t==waiting && !named(t)) return await();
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
            } else if (t==character && peek()=="(" && !named(t)) {
                next();
                type=characterOf();
                call=true;
            } else if (t==promise && peek()=="." && !named(t)) {
                next();
                string name=identifier();
                expect("(");
                type=promiseMethod(name);
                owned=call=true;
            } else if (importable(t) && !slots.count(t) && peek()!="(") {
                throw runtime_error("כדי להשתמש ב"+t+" יש לכתוב בראש הקובץ: אייתי "+t);
            } else if (t=="אין" || t=="לאו") target.number(t=="אין");
            else if (isdigit((unsigned char)t[0])) {
                size_t dot=t.find('.');
                if(t.find_first_not_of("0123456789.")!=string::npos || t.back()=='.' ||
                   (dot!=string::npos && t.find('.',dot+1)!=string::npos)) throw runtime_error("מספר לא חוקי");
                long long bits;
                type=dot!=string::npos?doubleFloating:encode(t,integer,bits)?integer:unsignedInteger;
                emitLiteral(t,type);
                text=t;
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
                if(moving) {
                    // The variable gives its reference away, and gets a new value soon.
                    moving=false;
                    target.push();
                    target.number(0);
                    target.store(slot(t),{},false);
                    target.pop();
                    owned=true;
                }
            }
        }
        anyCall=call;
        while(pos!=chainEnd && (peek()=="." || peek()=="[")) {
            text.clear();
            if(take("[")) {
                bool character=type==textual;
                if(!character && !isArray(type) && !isMap(type)) throw runtime_error("אין איברים לסוג "+type);
                // A variable keeps its array, since an expression cannot assign to
                // it. A call in the index may replace a field that holds one.
                bool borrow=variable && !owned && isArray(type);
                if(!owned && !borrow) retain();
                save(borrow?integer:type);
                index(type);
                target.joinArguments(0);
                target.runtime(character?"sugya_text_at":isMap(type)?"sugya_map_get":borrow?"sugya_item":"sugya_get");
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
            } else if(isCharacter(type) && take("(")) {
                if(member!="קוד") throw runtime_error("פעולה לא מוכרת "+character+"."+member);
                expect(")");
                type=integer;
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
                if(owned) { target.push(); target.own(); }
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
        literal=text;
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
        for(bool first=true;;first=false) {
            if(!first) literal.clear();
            string op=peek();
            static const set<string> comparisons={">","<","==","!=",">=","<="};
            int prec=op=="||"?1:op=="&&"?2:comparisons.count(op)?3:(op=="+"||op=="-"||op=="צרף")?4:
                     (op=="*"||op=="/"||op=="%")?5:0;
            if (prec<minPrec) return type;
            if (op=="צרף") {
                next();
                plain(type,"אין לצרף ");
                joinable(type);
                save(type);
                Type right=expr(prec+1);
                plain(right,"אין לצרף ");
                joinable(right);
                target.joinArguments(int(managed(type))+2*int(managed(right)));
                target.runtime("sugya_join");
                type=textual;
                continue;
            }
            if (prec==3 && type==textual) {
                next();
                save(textual);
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
                save(type);
                checkComparable(type,expr(prec+1));
                target.joinArguments(0);
                target.runtime("sugya_same");
                if(op=="!=") target.invert();
                type=integer;
                continue;
            }
            if (prec==3 && isCharacter(type)) {
                next();
                target.push();
                if(!characterLiteral()) {
                    Type right=expr(prec+1);
                    if(!isCharacter(right)) throw runtime_error("אין להשוות "+character+" עם "+right);
                }
                target.popOperands();
                target.numericBinary(NUM_INTEGER,op,to_string(++serial));
                type=integer;
                continue;
            }
            number(type);
            next();
            if (prec<=2) {
                string label="Lbool"+to_string(++serial);
                condition(type);
                target.branch(op=="||",label);
                condition(expr(prec+1));
                type=integer;
                target.label(label);
                target.truth();
                continue;
            }
            string leftLiteral=literal;
            target.push();
            Type right=expr(prec+1);
            number(right);
            Type common=numericCommon(type,leftLiteral,right,literal);
            convert(right,common);
            target.popOperands();
            if(type!=common) {
                if(!leftLiteral.empty()) emitLiteral(leftLiteral,common);
                else target.convertLeft(numericKind(type),numericKind(common));
            }
            target.numericBinary(numericKind(common),op,to_string(++serial));
            type=prec==3?integer:common;
        }
    }
    // אות( has been read: a text of one character, or a code point.
    Type characterOf() {
        Type type=expr();
        if(type==textual) {
            target.resultArgument();
            target.runtime("sugya_text_code");
        } else {
            number(type);
            if(!integral(type)) throw runtime_error("ציפיתי למספר שלם וקיבלתי "+type);
            convert(type,integer);
            target.resultArgument();
            target.runtime("sugya_character");
        }
        expect(")");
        literal.clear();
        return character;
    }
    // A text of one character written in the program, compared with an אות, is its
    // code point.
    bool characterLiteral() {
        const string& t=peek();
        if(t.empty() || t.front()!='"') return false;
        string next=pos+1<tokens.size()?tokens[pos+1]:"";
        if(next=="." || next=="[" || next=="צרף") return false;
        string bytes=t.substr(1);
        if(bytes.empty()) return false;
        size_t n=1;
        while(n<bytes.size() && ((unsigned char)bytes[n]&0xC0)==0x80) ++n;
        if(n!=bytes.size()) return false;
        long long code=(unsigned char)bytes[0];
        int more=code>=0xF0?3:code>=0xE0?2:code>=0xC0?1:0;
        if(more) code&=0x3F>>more;
        for(size_t i=1;i<n;++i) code=code<<6|((unsigned char)bytes[i]&0x3F);
        ++pos;
        target.number(code);
        return true;
    }
    // sugya_join writes signed integers itself. Other numbers become text first.
    void joinable(Type& type) {
        if(isCharacter(type)) {
            target.resultArgument();
            target.runtime("sugya_text_character");
            type=textual;
            return;
        }
        if(isComplex(type)) {
            target.resultArgument();
            target.runtime("sugya_math_complex_text");
            type=textual;
            return;
        }
        if(!numeric(type) || Target::isSigned(numericKind(type))) return;
        target.numericCall("sugya_numeric_text",numericKind(type));
        type=textual;
    }
    void statement() {
        target.line(line);
        if (take("הדר")) {
            if (current.empty()) throw runtime_error("הדר מחוץ לפעולה");
            if(!accept(expr(),result())) throw runtime_error("סוג החזרה שגוי, נדרש "+result());
            returnResult();
            returned=true;
        } else if (isAttempt(tokens)) {
            next();
            beginAttempt();
        } else if (!blocks.empty() && blocks.back().phase!=Block::NONE && isClause(tokens)) {
            beginClause();
        } else if (isThrow(tokens)) {
            throwError();
        } else if (take("תא")) {
            expect("שמע"); expect("(");
            Type type=expr();
            plain(type,"אין להדפיס ");
            if(isComplex(type) || isCharacter(type)) joinable(type);
            if (type==textual) {
                target.resultArgument();
                target.runtime("sugya_print");
            } else if(type==integer) target.printNumber();
            else target.numericCall("sugya_print_numeric",numericKind(type));
            expect(")");
        } else if (take("ואי")) {
            expect("לאו");
            if (blocks.empty() || !blocks.back().start.empty() || blocks.back().hasElse || blocks.back().phase!=Block::NONE)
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
            leaveLoop(stop);
        } else if (take("הדרן")) {
            if (blocks.empty()) throw runtime_error("הדרן ללא פתיחה");
            if (blocks.back().phase!=Block::NONE) {
                endAttempt();
                if (!peek().empty()) throw runtime_error("מילה מיותרת "+peek());
                return;
            }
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
            condition(expr());
            target.branch(false,"Lend"+id);
        } else if (peek()==waiting && !named(waiting) && (tokens.size()<2 || tokens[1]!="=")) {
            if(managed(primary())) {
                target.resultArgument();
                target.runtime("sugya_release");
            }
        } else {
            bool constant=startsConstant();
            if(constant) ++pos;
            bool declare=constant || take("יהא");
            // The type may come before the name, as in a parameter.
            Type wanted;
            if(declare && pos+1<tokens.size() && tokens[pos+1]!="=") wanted=typeName();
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
                moving=path.empty() && type==textual && pos+1<tokens.size() && tokens[pos]==name &&
                    tokens[pos+1]=="צרף" && std::count(tokens.begin()+pos+1,tokens.end(),name)==0;
                Type actual=expr();
                moving=false;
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
    static bool importsFile(const vector<string>& row) {
        return row.size()>1 && row[0]=="אייתי" && row[1][0]=='"';
    }
    // The installed package that a file belongs to, and the project that installed it.
    // For a file of the project itself, there is no name.
    struct Package { filesystem::path project; string name; };
    static Package packageOf(const filesystem::path& file) {
        Package result;
        bool found=false;
        for(const auto& part:filesystem::absolute(file).lexically_normal()) {
            if(found) { result.name=part.u8string(); return result; }
            if(part=="sugya_packages") found=true;
            else result.project/=part;
        }
        result.project=result.project.parent_path();
        return result;
    }
    // "@NAME" is main.sugya of an installed package, and "@NAME/FILE" another file of it.
    static filesystem::path importedPath(const filesystem::path& from,const string& name) {
        const Package importer=packageOf(from);
        filesystem::path result, inside; // where a file of a package has to be
        if(name[0]!='@') {
            result=(from.parent_path()/filesystem::u8path(name)).lexically_normal();
            if(!importer.name.empty()) inside=importer.project/"sugya_packages"/filesystem::u8path(importer.name);
        } else {
            size_t slash=name.find('/');
            string package=name.substr(1,slash==string::npos?slash:slash-1);
            if(package.empty() || package[0]=='.') throw runtime_error("שם חבילה לא חוקי "+name);
            // Look in the folders above. A package uses the packages of its project.
            for(auto folder=importer.project;;folder=folder.parent_path()) {
                inside=folder/"sugya_packages"/filesystem::u8path(package);
                if(filesystem::is_directory(inside)) break;
                if(folder==folder.parent_path()) throw runtime_error("חבילה "+package+" לא מותקנת. להתקנה: sugya install");
            }
            result=(inside/filesystem::u8path(slash==string::npos?"main.sugya":name.substr(slash+1))).lexically_normal();
        }
        // Outside its folder, a file would no longer count as part of the package, and
        // permit() would not hold it back.
        if(!inside.empty()) {
            auto path=filesystem::absolute(result).lexically_normal();
            auto ends=mismatch(inside.begin(),inside.end(),path.begin(),path.end());
            if(ends.first!=inside.end()) throw runtime_error("חבילה לא יכולה לייבא קובץ שמחוץ לה: "+name);
        }
        return result;
    }
    // What reaches outside the program is closed to a package, unless sugya.package of
    // the project has a line for it: allow NAME files network world
    void permit(const Type& module) {
        const string permission=module==files?"files":module==world?"world":module==network?"network":"";
        if(permission.empty()) return;
        const Package package=packageOf(sources[sourceOf(line)].path);
        if(package.name.empty()) return;
        ifstream manifest(package.project/"sugya.package");
        string row, word;
        while(getline(manifest,row)) {
            istringstream words(row);
            if(!(words>>word) || word!="allow" || !(words>>word) || word!=package.name) continue;
            while(words>>word) if(word==permission) return;
        }
        throw runtime_error("לחבילה "+package.name+" אין רשות להשתמש ב"+module+". לאישור: sugya install --allow");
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
            read(importedPath(path,row.second[1].substr(1)),rows);
        }
        rows.insert(rows.end(),own.begin(),own.end());
    }
    int lines=0; // in all files so far
    void compile(const filesystem::path& path) {
        // First collect signatures and split bodies from the main program.
        map<string,vector<Row>> bodies;
        vector<Row> rows;
        read(path,rows);
        vector<bool> nesting; // whether each open block is נסי
        string owner;
        string contract; // the one being read
        bool braces=false;
        auto checkClosed=[&] {
            if (!owner.empty() || !contract.empty() || !current.empty() || !nesting.empty()) throw runtime_error(braces?"חסר }":"חסר הדרן");
        };
        for(auto& row:rows) if(row.second.size()>1 && row.second[1]==promise &&
            (row.second[0]=="מינא" || row.second[0]=="תנאי")) ownPromise=true;
        if(usesExceptions(rows)) {
            // The runtime creates these too, so this is always the first class.
            target.catching=true;
            classes[failure]={{"הודעה",textual}};
            declared[failure]={"",1,0,{}};
            target.landing=[this](const string& called) { return landingPad(called); };
        }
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
                if(name==network && dynamic_cast<WindowsX86*>(&target)) throw runtime_error(name+" עדיין לא נתמך ב-Windows");
                if(!peek().empty()) throw runtime_error("מילה מיותרת "+peek());
                if(!top) throw runtime_error("אייתי צריך להיות בראש הקובץ");
                // A file imported earlier may have used the name.
                if(classes.count(name) || interfaces.count(name) || functions.count(name)) throw runtime_error("שם כפול");
                bool again=!imported.insert(name).second;
                if(name==window && !again) importShapes();
                continue;
            }
            top=false;
            // The first word of a function, after צניעא.
            bool isAsync=false;
            size_t word=tokens[0]=="צניעא";
            if(word+1<tokens.size() && tokens[word]==async &&
               (tokens[word+1]=="מהלך" || tokens[word+1]=="אמר" || tokens[word+1]=="בנה")) {
                if(tokens[word+1]=="בנה") throw runtime_error(async+" אינו שייך לבנה");
                isAsync=true;
                tokens.erase(tokens.begin()+word);
            }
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
                    if(k+1<rows.size() && (rows[k+1].second.front()=="ואי" ||
                       (!nesting.empty() && nesting.back() && isClause(rows[k+1].second)))) {
                        ++k;
                        line=rows[k].first;
                        tokens=rows[k].second;
                    } else tokens={"הדרן"};
                } else if(peek()=="ואי") throw runtime_error("חסר } לפני ואי לאו");
                else if(peek()=="{") throw runtime_error("פתיחת בלוק לא צפויה");
                // A method of an interface has no body.
                bool body=contract.empty() && (peek()=="מהלך" || peek()=="אמר");
                if(body || peek()=="בנה" || peek()=="מינא" || peek()=="תנאי" ||
                   peek()=="כל" || peek()=="אי" || peek()=="ואי" || isAttempt(tokens) ||
                   (!nesting.empty() && nesting.back() && isClause(tokens))) {
                    if(k+1==rows.size() || rows[k+1].second.front()!="{")
                        throw runtime_error("חסר {");
                    ++k;
                }
            }
            if(take("תנאי")) {
                if(!nesting.empty() || !owner.empty() || !current.empty() || !contract.empty()) throw runtime_error("תנאי בתוך בלוק");
                contract=identifier();
                if(contract==integer || contract==textual || imported.count(contract) || (contract==complex && imported.count(mathematics))) throw runtime_error("שם לא חוקי");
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
                if(!nesting.empty() || !owner.empty() || !current.empty()) throw runtime_error("מינא בתוך בלוק");
                owner=identifier();
                if(owner==integer || owner==textual || imported.count(owner) || (owner==complex && imported.count(mathematics))) throw runtime_error("שם לא חוקי");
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
                if (!nesting.empty() || !current.empty()) throw runtime_error("פעולה בתוך בלוק");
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
                if(isAsync) returns=promisePrefix+returns;
                Function f{"Lfn"+to_string(functions.size()),{},returns,line,hidden,!contract.empty(),isAsync};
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
            if (peek()=="אי" || peek()=="כל" || isAttempt(tokens)) nesting.push_back(isAttempt(tokens));
            if (peek()=="הדרן") {
                if (!nesting.empty()) nesting.pop_back();
                else if (!current.empty() && tokens.size()==1) { current.clear(); continue; }
                else throw runtime_error("הדרן לא תקין");
            }
            if(current.empty() && nesting.empty() && startsConstant()) recordConstant();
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
        // The main program is emitted first, before it is known whether there are tasks.
        const string finish="@finish\n";
        auto emit=[&](string name, Function f) {
            current=name;
            slots.clear(); types.clear(); fixed.clear(); returned=false;
            // With exceptions, the first place tells where to continue after one.
            const int first=target.catching;
            variables=first+f.args.size();
            target.code.str("");
            target.saved.clear();
            for (size_t i=0;i<f.args.size();++i) {
                slots[f.args[i].name]=8*(first+i+1);
                types[f.args[i].name]=f.args[i].type;
                target.storeParameter(i,8*(first+i+1));
            }
            guarded=target.catching && (name.empty() || f.async);
            if(guarded) {
                guardOffset=8*(variables+1);
                variables+=target.guardCount();
                target.guard(guardOffset,true);
            }
            body=&bodies[name];
            for (rowAt=0;rowAt<body->size();++rowAt) {
                line=(*body)[rowAt].first;
                tokens=(*body)[rowAt].second; pos=0;
                statement();
            }
            Type returns=f.async?promised(f.returns):f.returns;
            if(managed(returns) && !returned) {
                line=f.line;
                throw runtime_error("לא כל המסלולים מחזירים "+returns);
            }
            cleanup();
            if(name.empty()) target.code<<finish;
            if(target.catching) {
                target.number(0);
                leaveFunction();
                emitPads(f);
            }
            output<<target.function(f.async?f.body():f.label,variables);
            if(!f.async) return;
            target.code.str("");
            startTask(f);
            output<<target.function(f.label,f.args.size());
        };
        emit("",{target.symbol("main"),{},integer,0});
        for (auto& item:functions) if(!item.second.abstract) emit(item.first,item.second);
        output<<emitDispatchers();
        if(target.catching) output<<target.land();
        string program=output.str();
        target.code.str("");
        if(tasks) taskCall("finish");
        program.replace(program.find(finish),finish.size(),target.code.str());
        // The header comes last, once it is known what the program calls.
        program=target.header()+program;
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
