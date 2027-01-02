#include "UnoVM.h"

#if UNOPYTHON_WHILE_BYTECODE
// Emit only after the ordinary parser has validated and evaluated the first
// iteration. A miss has no side effects. Slots in the current scope are stable
// for the loop's lifetime; a global seen from a function could be shadowed.
__attribute__((noinline)) void UnoVM::compileWhile(const char* p, WhileCode& code){
  char name[24];
  if(!identifier(p,name,sizeof(name)))return;
  WhileCode::Op op;
  if(symbol(p,"<="))op=WhileCode::Le;
  else if(symbol(p,">="))op=WhileCode::Ge;
  else if(symbol(p,"=="))op=WhileCode::Eq;
  else if(symbol(p,"!="))op=WhileCode::Ne;
  else if(symbol(p,"<"))op=WhileCode::Lt;
  else if(symbol(p,">"))op=WhileCode::Gt;
  else return;
  ws(p);
  if(*p<'0'||*p>'9')return;
  uint32_t limit=0;
  do{
    unsigned digit=*p++-'0';
    if(limit>(2147483647u-digit)/10u)return;
    limit=limit*10+digit;
  }while(*p>='0'&&*p<='9');
  if(!colon(p))return;

  int index=localSlot(name);
  if(index<0)return;
  const Val* slots=frameCount?frames[frameCount-1].vars:globals;
  if(!whole(slots[index]))return;
  code.slot=uint8_t(index);
  code.limit=int32_t(limit);
  code.op=op;
}

// One fused instruction: load a slot, compare with a signed immediate and
// branch. On a type change the caller retries this iteration with the parser.
bool UnoVM::evalWhile(WhileCode& code,bool& take){
  const Val& v=(frameCount?frames[frameCount-1].vars:globals)[code.slot];
  if(!whole(v)){code.op=WhileCode::Parse;return false;}
  if(!enterExpr()){take=false;return true;}
  const int32_t n=v.integer();
  switch(code.op){
    case WhileCode::Lt:take=n<code.limit;break;
    case WhileCode::Le:take=n<=code.limit;break;
    case WhileCode::Gt:take=n>code.limit;break;
    case WhileCode::Ge:take=n>=code.limit;break;
    case WhileCode::Eq:take=n==code.limit;break;
    case WhileCode::Ne:take=n!=code.limit;break;
    case WhileCode::Parse:take=false;break;
  }
  --exprDepth;
  return true;
}

int UnoVM::localSlot(const char* name) const {
  if(!strcmp(name,"True")||!strcmp(name,"False")||!strcmp(name,"None")||!strcmp(name,"not"))return -1;
  const Val* slots=frameCount?frames[frameCount-1].vars:globals;
  int count=frameCount?frames[frameCount-1].count:globalCount;
  for(int i=count-1;i>=0;--i)
    if(!strcmp(name,strings+slots[i].slotName))return i;
  return -1;
}

uint8_t UnoVM::operand(const char*& p){
  ws(p);
  if(*p>='0'&&*p<='9'){
    int n=0;
    do{
      n=n*10+(*p++-'0');
      if(n>=BodyOp::Missing-GLOBALS)return BodyOp::Missing;
    }while(*p>='0'&&*p<='9');
    return uint8_t(GLOBALS+n);
  }
  char name[24];
  if(!identifier(p,name,sizeof(name)))return BodyOp::Missing;
  return uint8_t(localSlot(name));
}

// The first pass already executed these lines using the parser. Never
// speculate beyond an early continue, or across a nested suite.
__attribute__((noinline)) void UnoVM::compileBody(int first,int last,LoopBody& body){
  for(int i=first;i<last;i++){
    const char* p=lineText(i);
    BodyOp& op=body.ops[i-first];
    if(word(p,"continue")){op.kind=BodyOp::JumpHead;return;}
    char name[24];
    if(!identifier(p,name,sizeof(name))||!strcmp(name,"not"))continue;
    if(symbol(p,"(")){
      Val target;
      if(!get(name,target)||target.t!=NATIVE)continue;
      int index=int(target.number())-FUNC_ID;
      if(index<0||index>=funcCount||strcmp(name,strings+funcs[index].name))continue;
      if(!symbol(p,")")){
        op.left=operand(p);
        if(op.left==BodyOp::Missing||!symbol(p,")"))continue;
      }
      if(!end(p))continue;
      op.dst=uint8_t(index);
      op.kind=BodyOp::Call;
      continue;
    }
    int dst=localSlot(name);
    if(dst<0)continue;
    op.dst=uint8_t(dst);
    BodyOp::Kind kind;
    if(symbol(p,"+=")){kind=BodyOp::Add;op.left=op.dst;}
    else if(symbol(p,"-=")){kind=BodyOp::Sub;op.left=op.dst;}
    else if(symbol(p,"=")){
      op.left=operand(p);
      if(op.left==BodyOp::Missing)continue;
      if(symbol(p,"+"))kind=BodyOp::Add;
      else if(symbol(p,"-"))kind=BodyOp::Sub;
      else kind=BodyOp::Move;
    }else continue;
    if(kind!=BodyOp::Move){
      op.right=operand(p);
      if(op.right==BodyOp::Missing)continue;
    }
    if(end(p))op.kind=kind;
  }
}

// Return false only before evaluation. After a call or a store, replaying
// the source line could duplicate a side effect.
bool UnoVM::executeOp(const BodyOp& op,Result& result){
  if(op.kind==BodyOp::JumpHead){result.flow=CONTINUE;return true;}
  Val* slots=frameCount?frames[frameCount-1].vars:globals;
  auto load=[&](uint8_t id)->Val{
    return id<GLOBALS?slots[id]:intVal(id-GLOBALS);
  };
  if(op.kind==BodyOp::Call){
    Val target;
    if(!get(strings+funcs[op.dst].name,target)||target.t!=NATIVE||
       target.number()!=FUNC_ID+op.dst)return false;
    if(!enterExpr())return true;
    Val arg;
    const int argc=op.left!=BodyOp::Missing;
    if(argc){
      if(!enterExpr()){--exprDepth;return true;}
      arg=load(op.left);
      --exprDepth;
    }
    call(target,&arg,argc);
    --exprDepth;
    return true;
  }
  Val a=load(op.left);
  if(!whole(a))return false;
  Val b;
  if(op.kind!=BodyOp::Move){
    b=load(op.right);
    if(!whole(b))return false;
  }
  if(!enterExpr())return true;
  if(op.kind==BodyOp::Move)slots[op.dst]=a;
  else {
    int64_t n=a.integer();
    n=op.kind==BodyOp::Add?n+b.integer():n-b.integer();
    if(n<INT32_MIN||n>INT32_MAX)fail("numeric result out of range");
    else slots[op.dst]=intVal(int32_t(n));
  }
  --exprDepth;
  return true;
}

#endif
