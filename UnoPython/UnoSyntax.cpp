#include "UnoVM.h"
#include <string.h>

UnoVM::Val UnoVM::slice(const Val& seq,const Val& first,const Val& last,const Val& stride){
 if(seq.t!=LIST&&seq.t!=STR&&seq.t!=BYTES)return failed("slice requires list, str or bytes");
 if((first.t!=NONE&&!whole(first))||(last.t!=NONE&&!whole(last))||(stride.t!=NONE&&!whole(stride)))return failed("slice indices must be integers or None");
 int64_t step=stride.t==NONE?1:(int64_t)stride.integer();if(!step)return failed("slice step cannot be zero");
 const int n=length(seq);
 auto bound=[&](const Val& v,bool start)->int64_t{
  if(v.t==NONE)return step>0?(start?0:n):(start?n-1:-1);
  int64_t i=(int64_t)v.integer();if(i<0)i+=n;
  int64_t lo=step>0?0:-1,hi=step>0?n:n-1;
  return i<lo?lo:i>hi?hi:i;
 };
 int64_t a=bound(first,true),b=bound(last,false);
 auto keep=[&](int64_t i){return step>0?i<b:i>b;};
 if(seq.t==LIST){Val out=newCollection(LIST);if(err)return val();for(int64_t i=a;keep(i);i+=step){if(!addItem(out,iterationItem(seq,(int)i),val()))return val();}return out;}
 if(seq.t==BYTES){size_t count=0;for(int64_t i=a;keep(i);i+=step)++count;Val out=bytesBuffer(count);if(err)return val();for(int64_t i=a;keep(i);i+=step)byteData(*out.bytes())[out.bytes()->len++]=byteData(*seq.bytes())[i];return out;}
 // A single string never exceeds MAX_PACKET bytes (literal, concatenation, decode).
 char tmp[MAX_PACKET+1];size_t used=0;const char* src=cstr(seq);
 for(int64_t i=a;keep(i);i+=step){if(used==MAX_PACKET)return failed("slice too large");tmp[used++]=src[i];}
 tmp[used]=0;return str(tmp);
}

// Scan first item only. The real parser is still responsible for validation.
// This prevents evaluating an expression containing its not-yet-bound loop variable.
bool UnoVM::Parser::hasComprehension(char close)const{
 int depth=0;char quote=0;const char* q=p;
 for(;*q&&*q!='\n';q++){
  char c=*q;
  if(quote){if(c=='\\'&&q[1]&&q[1]!='\n')q++;else if(c==quote)quote=0;continue;}
  if(c=='#')return false;
  if(c=='\''||c=='"'){quote=c;continue;}
  if(c=='('||c=='['||c=='{'){depth++;continue;}
  if(c==')'||c==']'||c=='}'){if(!depth)return false;depth--;continue;}
  if(!depth){if(c==','||c==close)return false;if(c=='f'&&(q==p||!identChar(q[-1]))&&q[1]=='o'&&q[2]=='r'&&!identChar(q[3]))return true;}
 }
 return false;
}
UnoVM::Val UnoVM::Parser::comprehension(bool dict,bool e){
 const char* output=p;expr(false);const char* value=nullptr;
 if(dict){if(!symbol(p,":"))return m.failed("expected : in dictionary comprehension");value=p;expr(false);}
 char name[24];
 if(m.err||!word(p,"for")||!identifier(p,name,sizeof name)||!word(p,"in"))return m.failed("expected for name in comprehension");
 Val iterable;int64_t start=0,stop=0,step=1;bool range=false;
 const char* saved=p;
 if(word(p,"range")&&symbol(p,"(")){
  range=true;Val args[3];int n=0;
  do{if(n==3)return m.failed("range expects 1..3 arguments");args[n++]=expr(e);}while(!m.err&&symbol(p,","));
  if(m.err||!symbol(p,")"))return m.failed("expected ) after range");
  if(e){for(int i=0;i<n;i++)if(!m.whole(args[i]))return m.failed("range expects integers");start=n==1?0:(int64_t)args[0].integer();stop=(int64_t)args[n==1?0:1].integer();step=n==3?(int64_t)args[2].integer():1;if(!step)return m.failed("range step cannot be zero");}
 }else{
  p=saved;iterable=expr(e);
  if(e&&!m.err){stop=m.length(iterable);if(stop<0)return m.failed("comprehension expects iterable");}
 }
 const char* filter=nullptr;if(word(p,"if")){filter=p;expr(false);}
 if(m.err||!symbol(p,dict?"}":"]"))return m.failed("expected comprehension closing bracket");
 if(!e)return val();
 Val out=m.newCollection(dict?DICT:LIST);if(m.err)return val();
 // Python 3 comprehension variable must not leak. Save existing current-scope
 // binding (if present); otherwise remove the temporary slot when finished.
#if UNOPYTHON_DEMAND
 if(!m.frameCount&&!m.ensureTable(m.globals,GLOBALS))return val();
#endif
 Val* vars=m.frameCount?m.localFrame().vars:m.globals;
 uint8_t& count=m.frameCount?m.localFrame().count:m.globalCount;
 int old=-1;for(int i=0;i<count;i++)if(!strcmp(m.strings+vars[i].slotName,name)){old=i;break;}
 Val previous=old>=0?vars[old]:val();uint8_t original=count;
 for(int64_t i=start;!m.err&&(step>0?i<stop:i>stop);i+=step){
  if(m.io.interrupted()){m.fail("KeyboardInterrupt");break;}
  if(!range&&iterable.t==DICT&&m.length(iterable)!=stop){m.fail("dictionary changed size during iteration");break;}
  Val item=range?intVal((int32_t)i):(iterable.t==LIST||iterable.t==DICT)?m.iterationItem(iterable,(int)i):m.index(iterable,(int)i);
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
 return position(name,"RuntimeError ValueError TypeError IndexError KeyError NameError ZeroDivisionError OverflowError OSError KeyboardInterrupt Exception")-1;
}
UnoVM::ErrKind UnoVM::classifyError(const char* msg){
#ifdef UNOPYTHON_PACKED_ERRORS
 char buf[80];msg=unoExplain(msg,buf);
#endif
 // Each rule is the kind's digit and a part of the message; the first match counts.
 static const char rules[]=
  "9KeyboardInterrupt\0" "6division by zero\0" "5unknown name\0" "4dictionary key not found\0" "3index out of range\0"
  "7overflow\0" "7numeric result out of range\0" "7numeric literal out of range\0"
  "1invalid numeric\0" "1math domain\0" "1step cannot be zero\0" "1invalid DAC value\0" "1invalid sleep\0"
  "2expected number\0" "2numeric operands\0" "2not callable\0" "2unhashable\0" "2must be integer\0" "2expects numeric\0"
  "8socket timeout\0" "8connect failed\0" "8socket read failed\0" "8socket write failed\0" "8I2C scan bus error\0" "8I2C write failed\0"
  "8sensor did not answer\0" "8time server did not answer\0" "2colour needs\0" "1music note\0";
 static_assert(E_VALUE==1&&E_TYPE==2&&E_INDEX==3&&E_KEY==4&&E_NAME==5&&E_ZERO==6&&E_OVERFLOW==7&&E_IO==8&&E_INTERRUPT==9,"digits in the rules");
 for(const char* p=rules;*p;p+=strlen(p)+1)if(strstr(msg,p+1))return (ErrKind)(*p-'0');
 return E_RUNTIME;
}
UnoVM::Result UnoVM::raiseStatement(const char* p){
 char name[24];if(!identifier(p,name,sizeof name))return failure("raise requires a supported exception name");
 int kind=exceptionKind(name);if(kind<0)return failure("unsupported exception type");
 const char* msg="raised exception";
 if(symbol(p,"(")){if(!symbol(p,")")){Parser q(*this,p);Val v=q.expr();if(err)return failure();if(v.t!=STR||!symbol(q.p,")"))return failure("raise expects a string message");p=q.p;msg=cstr(v);}}
 if(!end(p))return failure("unexpected text after raise");
 fail(msg);errKind=kind==E_ANY?E_RUNTIME:(ErrKind)kind;return failure();
}

// Prevalidate the clause layout before executing any of the bodies. The VM
// unwinds through Result, not C++ exceptions, so the implementation also works
// with Arduino's -fno-exceptions.
UnoVM::Result UnoVM::tryStatement(int& i,int last,int indent,const char* p){
 const int head=i-1,bodyEnd=blockEnd(i,indent);
 if(!colon(p)||bodyEnd==i||bodyEnd>last)return failure("expected try: and indented block");
 int pos=bodyEnd,elsePos=-1,finallyPos=-1,handlers=0;bool bare=false;
 while(pos<last&&lines[pos].indent()==indent){
  const char* q=lineText(pos);int next=blockEnd(pos+1,indent);
  if(word(q,"except")){
   if(bare||elsePos>=0||finallyPos>=0)return failure("invalid except clause order");
   if(symbol(q,":")){bare=true;if(!end(q))return failure("unexpected text after except");}
   else {char name[24];if(!identifier(q,name,sizeof name)||exceptionKind(name)<0)return failure("unsupported exception type");if(word(q,"as")&&!identifier(q,name,sizeof name))return failure("expected exception alias");if(!colon(q))return failure("expected : after except");}
   handlers++;
  }else if(word(q,"else")){
   if(!handlers||elsePos>=0||finallyPos>=0||!colon(q))return failure("invalid try else clause");elsePos=pos;
  }else if(word(q,"finally")){
   if(finallyPos>=0||!colon(q))return failure("invalid finally clause");finallyPos=pos;
  }else break;
  if(next==pos+1||next>last)return failure("expected indented exception block");
  pos=next;if(finallyPos>=0)break;
 }
 if(!handlers&&finallyPos<0)return failure("try requires except or finally");
 i=pos;
 Result result=run(head+1,bodyEnd,lines[head+1].indent(),false);
 if(err&&errKind!=E_INTERRUPT){
  for(int j=bodyEnd;j<pos&&handlers;j=blockEnd(j+1,indent),handlers--){
   const char* q=lineText(j);word(q,"except");
   int kind=E_ANY;char alias[24]={};
   if(!symbol(q,":")){char name[24];identifier(q,name,sizeof name);kind=exceptionKind(name);if(word(q,"as"))identifier(q,alias,sizeof alias);}
   if(kind==E_ANY||kind==errKind){
    const char* message=err;err=nullptr;errLine=0;currentLine=j;
    if(*alias){
#ifdef UNOPYTHON_PACKED_ERRORS
     char buf[80];message=unoExplain(message,buf);
#endif
     Val v=str(message);if(err||!set(alias,v)){result=failure();break;}}
    int end=blockEnd(j+1,indent);result=run(j+1,end,lines[j+1].indent(),false);break;
   }
  }
 }else if(!err&&result.flow==NORMAL&&elsePos>=0){
  int end=blockEnd(elsePos+1,indent);result=run(elsePos+1,end,lines[elsePos+1].indent(),false);
 }
 // Do not swallow Ctrl+C, including bare except/finally. Other errors and
 // return/break/continue run finally, preserving their flow unless overridden.
 if(finallyPos>=0&&(!err||errKind!=E_INTERRUPT)){
  const char* prior=err;int line=errLine;ErrKind kind=errKind;err=nullptr;errLine=0;
  int end=blockEnd(finallyPos+1,indent);Result cleanup=run(finallyPos+1,end,lines[finallyPos+1].indent(),false);
  if(err||cleanup.flow!=NORMAL)return cleanup;
  err=prior;errLine=line;errKind=kind;
 }
 return err?failure():result;
}
