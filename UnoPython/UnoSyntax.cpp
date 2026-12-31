#include "UnoVM.h"
#include <string.h>

UnoVM::Val UnoVM::slice(const Val& seq,const Val& first,const Val& last,const Val& stride){
 if(seq.t!=LIST&&seq.t!=STR&&seq.t!=BYTES){fail("slice requires list, str or bytes");return val();}
 if((first.t!=NONE&&!whole(first))||(last.t!=NONE&&!whole(last))||(stride.t!=NONE&&!whole(stride))){fail("slice indices must be integers or None");return val();}
 int64_t step=stride.t==NONE?1:(int64_t)stride.n;if(!step){fail("slice step cannot be zero");return val();}
 const int n=length(seq);
 auto bound=[&](const Val& v,bool start)->int64_t{
  if(v.t==NONE)return step>0?(start?0:n):(start?n-1:-1);
  int64_t i=(int64_t)v.n;if(i<0)i+=n;
  int64_t lo=step>0?0:-1,hi=step>0?n:n-1;
  return i<lo?lo:i>hi?hi:i;
 };
 int64_t a=bound(first,true),b=bound(last,false);
 auto keep=[&](int64_t i){return step>0?i<b:i>b;};
 if(seq.t==LIST){Val out=newCollection(LIST);if(err)return val();for(int64_t i=a;keep(i);i+=step){if(!addItem(out,iterationItem(seq,(int)i),val()))return val();}return out;}
 if(seq.t==BYTES){size_t count=0;for(int64_t i=a;keep(i);i+=step)++count;Val out=bytesBuffer(count);if(err)return val();for(int64_t i=a;keep(i);i+=step)out.bytes->data[out.bytes->len++]=seq.bytes->data[i];return out;}
 // A single string never exceeds MAX_PACKET bytes (literal, concatenation, decode).
 char tmp[MAX_PACKET+1];size_t used=0;const char* src=cstr(seq);
 for(int64_t i=a;keep(i);i+=step){if(used==MAX_PACKET){fail("slice too large");return val();}tmp[used++]=src[i];}
 tmp[used]=0;return str(tmp);
}

// Scan first item only. The real parser is still responsible for validation.
// This prevents evaluating an expression containing its not-yet-bound loop variable.
bool UnoVM::Parser::hasComprehension(char close)const{
 int depth=0;char quote=0;const char* q=p;
 for(;*q;q++){
  char c=*q;
  if(quote){if(c=='\\'&&q[1])q++;else if(c==quote)quote=0;continue;}
  if(c=='\''||c=='"'){quote=c;continue;}
  if(c=='('||c=='['||c=='{'){depth++;continue;}
  if(c==')'||c==']'||c=='}'){if(!depth)return false;depth--;continue;}
  if(!depth){if(c==','||c==close)return false;if(c=='f'&&(q==p||!identChar(q[-1]))&&q[1]=='o'&&q[2]=='r'&&!identChar(q[3]))return true;}
 }
 return false;
}
UnoVM::Val UnoVM::Parser::comprehension(bool dict,bool e){
 const char* output=p;expr(false);const char* value=nullptr;
 if(dict){if(!symbol(p,":")){m.fail("expected : in dictionary comprehension");return val();}value=p;expr(false);}
 char name[24];
 if(m.err||!word(p,"for")||!identifier(p,name,sizeof name)||!word(p,"in")){m.fail("expected for name in comprehension");return val();}
 Val iterable;int64_t start=0,stop=0,step=1;bool range=false;
 const char* saved=p;
 if(word(p,"range")&&symbol(p,"(")){
  range=true;Val args[3];int n=0;
  do{if(n==3){m.fail("range expects 1..3 arguments");return val();}args[n++]=expr(e);}while(!m.err&&symbol(p,","));
  if(m.err||!symbol(p,")")){m.fail("expected ) after range");return val();}
  if(e){for(int i=0;i<n;i++)if(!m.whole(args[i])){m.fail("range expects integers");return val();}start=n==1?0:(int64_t)args[0].n;stop=(int64_t)args[n==1?0:1].n;step=n==3?(int64_t)args[2].n:1;if(!step){m.fail("range step cannot be zero");return val();}}
 }else{
  p=saved;iterable=expr(e);
  if(e&&!m.err){stop=m.length(iterable);if(stop<0){m.fail("comprehension expects iterable");return val();}}
 }
 const char* filter=nullptr;if(word(p,"if")){filter=p;expr(false);}
 if(m.err||!symbol(p,dict?"}":"]")){m.fail("expected comprehension closing bracket");return val();}
 if(!e)return val();
 Val out=m.newCollection(dict?DICT:LIST);if(m.err)return val();
 // Python 3 comprehension variable must not leak. Save existing current-scope
 // binding (if present); otherwise remove the temporary slot when finished.
 Val* vars=m.frameCount?m.frames[m.frameCount-1].vars:m.globals;
 uint16_t* names=m.frameCount?m.frames[m.frameCount-1].names:m.globalNames;
 uint8_t& count=m.frameCount?m.frames[m.frameCount-1].count:m.globalCount;
 int old=-1;for(int i=0;i<count;i++)if(!strcmp(m.strings+names[i],name)){old=i;break;}
 Val previous=old>=0?vars[old]:val();uint8_t original=count;
 for(int64_t i=start;!m.err&&(step>0?i<stop:i>stop);i+=step){
  if(m.io.interrupted()){m.fail("KeyboardInterrupt");break;}
  if(!range&&iterable.t==DICT&&m.length(iterable)!=stop){m.fail("dictionary changed size during iteration");break;}
  Val item=range?val(INT,(double)i):(iterable.t==LIST||iterable.t==DICT)?m.iterationItem(iterable,(int)i):m.index(iterable,(int)i);
  if(m.err||!m.set(name,item))break;
  if(filter){Parser cond(m,filter);Val choice=cond.expr();if(m.err)break;if(!m.truth(choice))continue;}
  Parser exprOut(m,output);Val result=exprOut.expr();if(m.err)break;
  if(dict){Parser exprVal(m,value);Val v=exprVal.expr();if(m.err||!m.putItem(out,result,v))break;}
  else if(!m.addItem(out,result,val()))break;
 }
 if(old>=0)vars[old]=previous;else if(count>original){vars[original]=val();count=original;}
 return m.err?val():out;
}

int UnoVM::exceptionKind(const char* name){
 const char* names[]={"RuntimeError","ValueError","TypeError","IndexError","KeyError","NameError","ZeroDivisionError","OverflowError","OSError","KeyboardInterrupt","Exception"};
 for(int i=0;i<=E_ANY;i++)if(!strcmp(name,names[i]))return i;
 return -1;
}
UnoVM::ErrKind UnoVM::classifyError(const char* msg){
 if(!strcmp(msg,"KeyboardInterrupt"))return E_INTERRUPT;
 if(strstr(msg,"division by zero"))return E_ZERO;
 if(strstr(msg,"unknown name"))return E_NAME;
 if(strstr(msg,"dictionary key not found"))return E_KEY;
 if(strstr(msg,"index out of range"))return E_INDEX;
 if(strstr(msg,"overflow")||strstr(msg,"numeric result out of range")||strstr(msg,"numeric literal out of range"))return E_OVERFLOW;
 if(strstr(msg,"invalid numeric")||strstr(msg,"math domain")||strstr(msg,"step cannot be zero")||strstr(msg,"invalid DAC value")||strstr(msg,"invalid sleep"))return E_VALUE;
 if(strstr(msg,"expected number")||strstr(msg,"numeric operands")||strstr(msg,"not callable")||strstr(msg,"unhashable")||strstr(msg,"must be integer")||strstr(msg,"expects numeric"))return E_TYPE;
 if(strstr(msg,"socket timeout")||strstr(msg,"connect failed")||strstr(msg,"socket read failed")||strstr(msg,"socket write failed")||strstr(msg,"I2C scan bus error")||strstr(msg,"I2C write failed"))return E_IO;
 return E_RUNTIME;
}
UnoVM::Result UnoVM::raiseStatement(const char* p){
 Result bad={FAILED,val()};
 char name[24];if(!identifier(p,name,sizeof name)){fail("raise requires a supported exception name");return bad;}
 int kind=exceptionKind(name);if(kind<0){fail("unsupported exception type");return bad;}
 const char* msg="raised exception";
 if(symbol(p,"(")){if(!symbol(p,")")){Parser q(*this,p);Val v=q.expr();if(err)return bad;if(v.t!=STR||!symbol(q.p,")")){fail("raise expects a string message");return bad;}p=q.p;msg=cstr(v);}}
 if(!end(p)){fail("unexpected text after raise");return bad;}
 fail(msg);errKind=kind==E_ANY?E_RUNTIME:(ErrKind)kind;return bad;
}

// Prevalidate the clause layout before executing any of the bodies. The VM
// unwinds through Result, not C++ exceptions, so the implementation also works
// with Arduino's -fno-exceptions.
UnoVM::Result UnoVM::tryStatement(int& i,int last,int indent,const char* p){
 Result bad={FAILED,val()};
 const int head=i-1,bodyEnd=blockEnd(i,indent);
 if(!colon(p)||bodyEnd==i||bodyEnd>last){fail("expected try: and indented block");return bad;}
 int pos=bodyEnd,elsePos=-1,finallyPos=-1,handlers=0;bool bare=false;
 while(pos<last&&lines[pos].indent==indent){
  const char* q=sourceBase+lines[pos].offset;int next=blockEnd(pos+1,indent);
  if(word(q,"except")){
   if(bare||elsePos>=0||finallyPos>=0){fail("invalid except clause order");return bad;}
   if(symbol(q,":")){bare=true;if(!end(q)){fail("unexpected text after except");return bad;}}
   else {char name[24];if(!identifier(q,name,sizeof name)||exceptionKind(name)<0){fail("unsupported exception type");return bad;}if(word(q,"as")&&!identifier(q,name,sizeof name)){fail("expected exception alias");return bad;}if(!colon(q)){fail("expected : after except");return bad;}}
   handlers++;
  }else if(word(q,"else")){
   if(!handlers||elsePos>=0||finallyPos>=0||!colon(q)){fail("invalid try else clause");return bad;}elsePos=pos;
  }else if(word(q,"finally")){
   if(finallyPos>=0||!colon(q)){fail("invalid finally clause");return bad;}finallyPos=pos;
  }else break;
  if(next==pos+1||next>last){fail("expected indented exception block");return bad;}
  pos=next;if(finallyPos>=0)break;
 }
 if(!handlers&&finallyPos<0){fail("try requires except or finally");return bad;}
 i=pos;
 Result result=run(head+1,bodyEnd,lines[head+1].indent,false);
 if(err&&errKind!=E_INTERRUPT){
  for(int j=bodyEnd;j<pos&&handlers;j=blockEnd(j+1,indent),handlers--){
   const char* q=sourceBase+lines[j].offset;word(q,"except");
   int kind=E_ANY;char alias[24]={};
   if(!symbol(q,":")){char name[24];identifier(q,name,sizeof name);kind=exceptionKind(name);if(word(q,"as"))identifier(q,alias,sizeof alias);}
   if(kind==E_ANY||kind==errKind){
    const char* message=err;err=nullptr;errLine=0;currentLine=lines[j].num;
    if(*alias){Val v=str(message);if(err||!set(alias,v)){result=bad;break;}}
    int end=blockEnd(j+1,indent);result=run(j+1,end,lines[j+1].indent,false);break;
   }
  }
 }else if(!err&&result.flow==NORMAL&&elsePos>=0){
  int end=blockEnd(elsePos+1,indent);result=run(elsePos+1,end,lines[elsePos+1].indent,false);
 }
 // Do not swallow Ctrl+C, including bare except/finally. Other errors and
 // return/break/continue run finally, preserving their flow unless overridden.
 if(finallyPos>=0&&(!err||errKind!=E_INTERRUPT)){
  const char* prior=err;int line=errLine;ErrKind kind=errKind;err=nullptr;errLine=0;
  int end=blockEnd(finallyPos+1,indent);Result cleanup=run(finallyPos+1,end,lines[finallyPos+1].indent,false);
  if(err||cleanup.flow!=NORMAL)return cleanup;
  err=prior;errLine=line;errKind=kind;
 }
 return err?bad:result;
}
