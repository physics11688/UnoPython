#include "UnoVM.h"
#include <string.h>

// Shared bounded cell arena. External Val references (including parser temporaries)
// are roots; subtract internal edges to find unreachable cycles without recursion.
void UnoVM::clearCollections(){
#if !UNOPYTHON_DEMAND
 for(auto& c:cells){c=val();c.nextCell=CELL_FREE;}
#endif
 for(auto& c:collections)c=Collection();freeHint=0;cellCount=cellPeak=0;}
void UnoVM::collect(){
#if UNOPYTHON_DEMAND
 if(!cells)return;
#endif
 uint16_t incoming[COL_SLOTS]={};bool live[COL_SLOTS]={};
 for(int i=0;i<CELL_SLOTS;i++)if(cells[i].nextCell!=CELL_FREE){Val& v=cells[i];if(collectionRef(v.t))++incoming[v.col()-collections];}
 for(int i=0;i<COL_SLOTS;i++)live[i]=collections[i].type&&collections[i].refs>incoming[i];
 bool changed;do{changed=false;for(int i=0;i<COL_SLOTS;i++)if(live[i])for(int j=collections[i].head;j!=CELL_END;j=cells[j].nextCell){Val& v=cells[j];if(collectionRef(v.t)){int k=v.col()-collections;if(!live[k]){live[k]=true;changed=true;}}}}while(changed);
 for(int i=0;i<COL_SLOTS;i++)if(collections[i].type&&!live[i]){for(int j=collections[i].head;j!=CELL_END;){int next=cells[j].nextCell;freeCell(j);j=next;}}
 for(int i=0;i<COL_SLOTS;i++)if(!live[i])collections[i]=Collection();
}
UnoVM::Val UnoVM::newCollection(Type t){
#if UNOPYTHON_DEMAND
 if(!cells){
  if(!ensureTable(cells,CELL_SLOTS))return val();
  for(int i=0;i<CELL_SLOTS;i++)cells[i].nextCell=CELL_FREE;
 }
#endif
 for(int attempt=0;attempt<2;attempt++){for(auto& c:collections)if(!c.type){c.type=t;c.refs=1;Val v;v.t=t;v.setCol(&c);return v;}if(!attempt)collect();}return failed("collection pool full (12 live containers)");}
int UnoVM::itemCell(const Val& v,int i){int n=v.col()->len;if(i<0)i+=n;if(i<0||i>=n)return -1;if(v.t==LIST&&i==n-1)return v.col()->tail;int j=v.col()->head;while(i--){j=cells[j].nextCell;if(v.t==DICT)j=cells[j].nextCell;}return j;}
bool UnoVM::keyOK(const Val& v){return numeric(v)||v.t==STR||v.t==NONE||v.t==BYTES;}
// All strings are interned by str(). Compaction remaps live references
// together, so equal text always has the same offset in this VM.
bool UnoVM::equal(const Val& a,const Val& b,int depth){if(whole(a)&&whole(b))return a.integer()==b.integer();if(numeric(a)&&numeric(b))return a.number()==b.number();if(a.t!=b.t)return false;switch(a.t){case NONE:return true;case INSTANCE:return a.col()==b.col();case STR:return a.s[0]==b.s[0];case BYTES:return a.bytes()->len==b.bytes()->len&&!memcmp(byteData(*a.bytes()),byteData(*b.bytes()),a.bytes()->len);case LIST:case DICT:{if(a.col()==b.col())return true;if(a.col()->len!=b.col()->len)return false;if(depth>=8){fail("collection comparison nesting limit");return false;}for(int i=a.col()->head,j=b.col()->head;i!=CELL_END;){if(a.t==DICT){j=dictCell(b,cells[i]);if(j<0)return false;i=cells[i].nextCell;j=cells[j].nextCell;}if(!equal(cells[i],cells[j],depth+1))return false;i=cells[i].nextCell;j=cells[j].nextCell;}return true;}default:return false;}}
int UnoVM::dictCell(const Val& v,const Val& key){for(int i=v.col()->head;i!=CELL_END;i=cells[cells[i].nextCell].nextCell)if(equal(cells[i],key))return i;return -1;}
bool UnoVM::addItem(const Val& v,const Val& a,const Val& b){
 bool dict=v.t==DICT||v.t==INSTANCE;int first=-1,second=-1;
 for(int attempt=0;attempt<2;attempt++){
  first=second=-1;
  for(int i=freeHint;i<CELL_SLOTS;i++)if(cells[i].nextCell==CELL_FREE){if(first<0){first=i;if(!dict)break;}else{second=i;break;}}
  if(first>=0&&(!dict||second>=0))break;
  if(!attempt)collect();
 }
 if(first<0||(dict&&second<0))return fail("collection item pool full (64 cells)");
 freeHint=uint8_t((dict?second:first)+1);
 cells[first]=a;cells[first].nextCell=CELL_END;
 if(dict){cells[second]=b;cells[first].nextCell=second;cells[second].nextCell=CELL_END;}
 // Tail fits in the existing alignment padding of Collection.
 if(v.col()->head==CELL_END)v.col()->head=first;else cells[v.col()->tail].nextCell=first;
 v.col()->tail=dict?second:first;++v.col()->len;cellCount+=dict?2:1;if(cellCount>cellPeak)cellPeak=cellCount;return true;
}
UnoVM::Val UnoVM::subscript(Val v,Val key){if(v.t==DICT){if(!keyOK(key))return failed("unhashable dictionary key");int i=dictCell(v,key);if(i<0)return failed("dictionary key not found");return cells[cells[i].nextCell];}if(!whole(key))return failed("index must be integer");if(v.t==LIST){int i=itemCell(v,(int)key.integer());if(i<0)return failed("list index out of range");return cells[i];}if(v.t==STRIP){if((uint32_t)key.integer()>=v.bytes()->len/3U)return failed("list index out of range");int i=key.integer()*3;Val out=newCollection(LIST);for(int k=0;k<3;k++)if(!err)addItem(out,val(INT,byteData(*v.bytes())[i+(k==2?2:1-k)]),val());return out;}return index(v,(int)key.integer());}
bool UnoVM::putItem(Val v,Val key,Val item){if(v.t==DICT){if(!keyOK(key))return fail("unhashable dictionary key");int i=dictCell(v,key);if(i<0)return addItem(v,key,item);cells[cells[i].nextCell]=item;return true;}if(v.t==LIST){if(!whole(key))return fail("index must be integer");int i=itemCell(v,(int)key.integer());if(i<0)return fail("list index out of range");cells[i]=item;return true;}if(v.t==STRIP){uint8_t c[3];if(!whole(key))return fail("index must be integer");if((uint32_t)key.integer()>=v.bytes()->len/3U)return fail("list index out of range");if(!color(&item,1,c))return fail("colour needs (red, green, blue), each 0..255");memcpy(byteData(*v.bytes())+(int)key.integer()*3,c,3);return true;}return fail("object does not support item assignment");}
UnoVM::Val UnoVM::iterationItem(const Val& v,int i){int j=itemCell(v,i);return j<0?val():cells[j];}
bool UnoVM::contains(const Val& v,const Val& a){if(v.t==DICT){if(!keyOK(a))return fail("unhashable dictionary key");return dictCell(v,a)>=0;}if(v.t==LIST){for(int i=v.col()->head;i!=CELL_END&&!err;i=cells[i].nextCell)if(equal(cells[i],a))return true;return false;}if(v.t==STR&&a.t==STR)return strstr(cstr(v),cstr(a))!=nullptr;if(v.t==BYTES){if(whole(a)&&a.number()>=0&&a.number()<=255)return memchr(byteData(*v.bytes()),(int)a.number(),v.bytes()->len)!=nullptr;if(a.t==BYTES){size_t n=a.bytes()->len;if(n>v.bytes()->len)return false;for(size_t i=0;i<=v.bytes()->len-n;i++)if(!memcmp(byteData(*v.bytes())+i,byteData(*a.bytes()),n))return true;return false;}return fail("bytes membership expects byte 0..255 or bytes");}return fail("membership requires list, dictionary, string or bytes");}
void UnoVM::showCollection(const Val& v,int depth){bool d=v.t==DICT;int bit=1<<(v.col()-collections);if(depth&bit){io.text(d?"{...}":"[...]");return;}depth|=bit;io.text(d?"{":"[");bool first=true;for(int i=v.col()->head;i!=CELL_END;i=cells[i].nextCell){if(!first)io.text(", ");first=false;show(cells[i],true,depth);if(d){i=cells[i].nextCell;io.text(": ");show(cells[i],true,depth);}}io.text(d?"}":"]");}
namespace {enum {APPEND=1,POP,CLEAR,GET,KEYS,VALUES};}
UnoVM::Val UnoVM::collectionMember(Val v,const char* name){static const uint8_t ids[]={CLEAR,POP,APPEND,CLEAR,POP,GET,KEYS,VALUES};int at=position(name,v.t==LIST?"clear pop append":"clear pop get keys values");if(!at)return failed("unknown collection attribute");int id=ids[at-1+(v.t==LIST?0:3)];v.t=COLMETHOD;v.aux=id;return v;}
UnoVM::Val UnoVM::collectionCall(Val f,Val* a,int n){int id=f.aux;f.t=f.col()->type;f.aux=0;bool d=f.t==DICT;if(id==APPEND&&n==1&&!d){addItem(f,a[0],val());return val();}if(id==GET&&d&&(n==1||n==2)){if(!keyOK(a[0]))return failed("unhashable dictionary key");int i=dictCell(f,a[0]);return i<0?(n==2?a[1]:val()):cells[cells[i].nextCell];}if((id==KEYS||id==VALUES)&&d&&!n){Val out=newCollection(LIST);if(err)return val();for(int i=f.col()->head;i!=CELL_END;i=cells[cells[i].nextCell].nextCell)if(!addItem(out,cells[id==KEYS?i:cells[i].nextCell],val()))return val();return out;}if(id==CLEAR&&!n){for(int i=f.col()->head;i!=CELL_END;){int next=cells[i].nextCell;freeCell(i);i=next;}f.col()->head=f.col()->tail=CELL_END;f.col()->len=0;return val();}if(id==POP){int i=-1;if(d&&(n==1||n==2)){if(!keyOK(a[0]))return failed("unhashable dictionary key");i=dictCell(f,a[0]);if(i<0&&n==2)return a[1];}else if(!d&&(n==0||(n==1&&whole(a[0]))))i=itemCell(f,n?(int)a[0].number():-1);else{return failed("invalid pop arguments");}if(i<0){return failed(d?"dictionary key not found":"list index out of range");}int value=d?cells[i].nextCell:i;Val out=cells[value];int next=cells[value].nextCell;if(f.col()->head==i){f.col()->head=next;if(next==CELL_END)f.col()->tail=CELL_END;}else{int prev=f.col()->head;while(cells[prev].nextCell!=i)prev=cells[prev].nextCell;cells[prev].nextCell=next;if(next==CELL_END)f.col()->tail=prev;}freeCell(i);if(d){freeCell(value);}--f.col()->len;return out;}return failed("invalid collection method arguments");}
