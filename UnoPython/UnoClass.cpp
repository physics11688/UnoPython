#include "UnoVM.h"
#include <string.h>

bool UnoVM::defineFunction(int head,int last,int indent,const char* p,uint8_t owner,int& next){
 Func f={};f.owner=owner;char name[24];
 if(!identifier(p,name,sizeof name)||!symbol(p,"("))return fail("invalid function declaration");
 f.name=str(name).s[0];if(err)return false;
 if(!symbol(p,")")){
  do{char arg[24];if(f.argc==4||!identifier(p,arg,sizeof arg))return fail("expected up to 4 parameter names");
   for(int j=0;j<f.argc;j++)if(!strcmp(strings+f.args[j],arg))return fail("duplicate parameter");
   f.args[f.argc++]=str(arg).s[0];if(err)return false;
   if(symbol(p,")"))goto done;
  }while(symbol(p,","));
  return fail("expected )");
 }
 done:
 if(owner&&!f.argc)return fail("method requires self parameter");
 if(!colon(p))return fail("expected :");
 int stop=blockEnd(head+1,indent);
 if(stop==head+1||stop>last)return fail("expected indented block");
 f.first=head+1;f.end=stop;next=stop;
 for(int j=0;j<funcCount;j++)if(funcs[j].name==f.name&&funcs[j].owner==owner){funcs[j]=f;return true;}
 if(funcCount==6)return fail("function table full");
 funcs[funcCount++]=f;return true;
}
UnoVM::Result UnoVM::classStatement(int& i,int last,int indent,const char* p){
 Result bad={FAILED,val()},ok={NORMAL,val()};
 if(indent||frameCount){fail("only top-level class supported");return bad;}
 if(classCount==3){fail("maximum 3 classes");return bad;}
 char name[24];if(!identifier(p,name,sizeof name)){fail("expected class name");return bad;}
 for(int j=0;j<classCount;j++)if(!strcmp(strings+classes[j].name,name)){fail("duplicate class declaration");return bad;}
 uint8_t base=255;
 if(symbol(p,"(")){
  char b[24];if(!identifier(p,b,sizeof b)||!symbol(p,")")){fail("single base class required");return bad;}
  if(strcmp(b,"object")){
   Val v;if(!get(b,v)||v.t!=CLASS||v.tag!=runGeneration){fail("unknown base class");return bad;}
   base=(uint8_t)v.n;
  }
 }
 if(!colon(p)){fail("expected : after class");return bad;}
 int stop=blockEnd(i,indent);if(stop==i||stop>last){fail("expected indented class body");return bad;}
 Val cname=str(name);if(err)return bad;
 int id=classCount++;classes[id]={cname.s[0],base};
 int bodyIndent=lines[i].indent;
 for(int j=i;j<stop;){
  currentLine=lines[j].num;
  if(lines[j].indent!=bodyIndent){fail("unexpected class indentation");return bad;}
  const char* q=sourceBase+lines[j].offset;
  if(word(q,"def")){int next;if(!defineFunction(j,stop,bodyIndent,q,(uint8_t)(id+1),next))return bad;j=next;}
  else if(word(q,"pass")&&end(q))j++;
  else{fail("class body supports methods and pass only");return bad;}
 }
 i=stop;return ok;
}
int UnoVM::findMethod(int id,const char* name)const{
 for(;id>=0&&id<classCount;id=classes[id].base){
  for(int j=0;j<funcCount;j++)if(funcs[j].owner==id+1&&!strcmp(strings+funcs[j].name,name))return j;
 }
 return -1;
}
bool UnoVM::instanceOf(const Val& v,int id)const{
 if(v.t!=INSTANCE||v.tag!=runGeneration)return false;
 for(int c=v.col->owner;c<classCount;c=classes[c].base)if(c==id)return true;
 return false;
}
UnoVM::Val UnoVM::objectMember(Val v,const char* name){
 if((v.t!=INSTANCE&&v.t!=CLASS)||v.tag!=runGeneration){fail("class/instance is only valid in its source run");return val();}
 int c=v.t==INSTANCE?v.col->owner:(int)v.n;
 if(v.t==INSTANCE){
  // Attribute lookup without interning new names on failed reads.
  for(int j=v.col->head;j!=CELL_END;j=links[links[j]])if(!strcmp(cstr(cells[j]),name))return cells[links[j]];
 }
 int fn=findMethod(c,name);
 if(fn<0){fail("unknown object attribute");return val();}
 if(v.t==CLASS){Val method=val(NATIVE,100+fn);method.tag=runGeneration;return method;}
 v.t=BOUND_METHOD;v.aux=(uint8_t)fn;return v;
}
bool UnoVM::putAttribute(Val v,const char* name,Val item){
 if(v.t!=INSTANCE||v.tag!=runGeneration)return fail("attribute assignment requires current instance");
 Val key=str(name);if(err)return false;
 int i=dictCell(v,key);if(i<0)return addItem(v,key,item);
 cells[links[i]]=item;return true;
}
UnoVM::Val UnoVM::objectCall(Val f,Val* a,int n){
 if(f.tag!=runGeneration){fail("class/instance is only valid in its source run");return val();}
 if(n>3){fail("method accepts at most 3 explicit arguments");return val();}
 int fn=-1;Val self;
 if(f.t==CLASS){self=newCollection(INSTANCE);if(err)return val();self.col->owner=(uint8_t)f.n;self.tag=runGeneration;fn=findMethod((int)f.n,"__init__");if(fn<0){if(n){fail("class takes no arguments");return val();}return self;}}
 else{fn=f.aux;self=f;self.t=INSTANCE;self.aux=0;}
 Val args[4];args[0]=self;for(int i=0;i<n;i++)args[i+1]=a[i];
 Val result=functionCall(fn,args,n+1);if(err)return val();
 if(f.t==CLASS){if(result.t!=NONE){fail("__init__ must return None");return val();}return self;}
 return result;
}
