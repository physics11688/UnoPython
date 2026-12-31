#include "UnoVM.h"
#include <string.h>

// Shared bounded cell arena. External Val references (including parser temporaries)
// are roots; subtract internal edges to find unreachable cycles without recursion.
void UnoVM::clearCollections(){for(auto& c:cells)c=val();for(auto& c:collections)c=Collection();memset(links,CELL_FREE,sizeof links);}
void UnoVM::collect(){
 uint16_t incoming[COL_SLOTS]={};bool live[COL_SLOTS]={};
 for(int i=0;i<CELL_SLOTS;i++)if(links[i]!=CELL_FREE){Val& v=cells[i];if(collectionRef(v.t))++incoming[v.col-collections];}
 for(int i=0;i<COL_SLOTS;i++)live[i]=collections[i].type&&collections[i].refs>incoming[i];
 bool changed;do{changed=false;for(int i=0;i<COL_SLOTS;i++)if(live[i])for(int j=collections[i].head;j!=CELL_END;j=links[j]){Val& v=cells[j];if(collectionRef(v.t)){int k=v.col-collections;if(!live[k]){live[k]=true;changed=true;}}}}while(changed);
 for(int i=0;i<COL_SLOTS;i++)if(collections[i].type&&!live[i]){for(int j=collections[i].head;j!=CELL_END;){int next=links[j];cells[j]=val();links[j]=CELL_FREE;j=next;}}
 for(int i=0;i<COL_SLOTS;i++)if(!live[i])collections[i]=Collection();
}
UnoVM::Val UnoVM::newCollection(Type t){for(int attempt=0;attempt<2;attempt++){for(auto& c:collections)if(!c.type){c.type=t;c.refs=1;Val v;v.t=t;v.col=&c;return v;}if(!attempt)collect();}fail("collection pool full (12 live containers)");return val();}
int UnoVM::itemCell(const Val& v,int i){int n=v.col->len;if(i<0)i+=n;if(i<0||i>=n)return -1;int j=v.col->head;while(i--){j=links[j];if(v.t==DICT)j=links[j];}return j;}
bool UnoVM::keyOK(const Val& v){return numeric(v)||v.t==STR||v.t==NONE||v.t==BYTES;}
bool UnoVM::equal(const Val& a,const Val& b,int depth){if(numeric(a)&&numeric(b))return a.n==b.n;if(a.t!=b.t)return false;switch(a.t){case NONE:return true;case INSTANCE:return a.col==b.col;case STR:return !strcmp(cstr(a),cstr(b));case BYTES:return a.bytes->len==b.bytes->len&&!memcmp(a.bytes->data,b.bytes->data,a.bytes->len);case LIST:case DICT:{if(a.col==b.col)return true;if(a.col->len!=b.col->len)return false;if(depth>=8){fail("collection comparison nesting limit");return false;}for(int i=a.col->head,j=b.col->head;i!=CELL_END;){if(a.t==DICT){j=dictCell(b,cells[i]);if(j<0)return false;i=links[i];j=links[j];}if(!equal(cells[i],cells[j],depth+1))return false;i=links[i];j=links[j];}return true;}default:return false;}}
int UnoVM::dictCell(const Val& v,const Val& key){for(int i=v.col->head;i!=CELL_END;i=links[links[i]])if(equal(cells[i],key))return i;return -1;}
bool UnoVM::addItem(const Val& v,const Val& a,const Val& b){
 bool dict=v.t==DICT||v.t==INSTANCE;int first=-1,second=-1;
 for(int attempt=0;attempt<2;attempt++){
  first=second=-1;
  for(int i=0;i<CELL_SLOTS;i++)if(links[i]==CELL_FREE){if(first<0){first=i;if(!dict)break;}else{second=i;break;}}
  if(first>=0&&(!dict||second>=0))break;
  if(!attempt)collect();
 }
 if(first<0||(dict&&second<0))return fail("collection item pool full (64 cells)");
 cells[first]=a;links[first]=CELL_END;
 if(dict){cells[second]=b;links[first]=second;links[second]=CELL_END;}
 // Tail fits in the existing alignment padding of Collection.
 if(v.col->head==CELL_END)v.col->head=first;else links[v.col->tail]=first;
 v.col->tail=dict?second:first;++v.col->len;return true;
}
UnoVM::Val UnoVM::subscript(Val v,Val key){if(v.t==DICT){if(!keyOK(key)){fail("unhashable dictionary key");return val();}int i=dictCell(v,key);if(i<0){fail("dictionary key not found");return val();}return cells[links[i]];}if(!whole(key)){fail("index must be integer");return val();}if(v.t==LIST){int i=itemCell(v,(int)key.n);if(i<0){fail("list index out of range");return val();}return cells[i];}return index(v,(int)key.n);}
bool UnoVM::putItem(Val v,Val key,Val item){if(v.t==DICT){if(!keyOK(key))return fail("unhashable dictionary key");int i=dictCell(v,key);if(i<0)return addItem(v,key,item);cells[links[i]]=item;return true;}if(v.t==LIST){if(!whole(key))return fail("index must be integer");int i=itemCell(v,(int)key.n);if(i<0)return fail("list index out of range");cells[i]=item;return true;}return fail("object does not support item assignment");}
UnoVM::Val UnoVM::iterationItem(const Val& v,int i){int j=itemCell(v,i);return j<0?val():cells[j];}
bool UnoVM::contains(const Val& v,const Val& a){if(v.t==DICT){if(!keyOK(a))return fail("unhashable dictionary key");return dictCell(v,a)>=0;}if(v.t==LIST){for(int i=v.col->head;i!=CELL_END&&!err;i=links[i])if(equal(cells[i],a))return true;return false;}if(v.t==STR&&a.t==STR)return strstr(cstr(v),cstr(a))!=nullptr;if(v.t==BYTES){if(whole(a)&&a.n>=0&&a.n<=255)return memchr(v.bytes->data,(int)a.n,v.bytes->len)!=nullptr;if(a.t==BYTES){size_t n=a.bytes->len;if(n>v.bytes->len)return false;for(size_t i=0;i<=v.bytes->len-n;i++)if(!memcmp(v.bytes->data+i,a.bytes->data,n))return true;return false;}return fail("bytes membership expects byte 0..255 or bytes");}return fail("membership requires list, dictionary, string or bytes");}
void UnoVM::showCollection(Val v,int depth){bool d=v.t==DICT;int bit=1<<(v.col-collections);if(depth&bit){io.text(d?"{...}":"[...]");return;}depth|=bit;io.text(d?"{":"[");bool first=true;for(int i=v.col->head;i!=CELL_END;i=links[i]){if(!first)io.text(", ");first=false;show(cells[i],true,depth);if(d){i=links[i];io.text(": ");show(cells[i],true,depth);}}io.text(d?"}":"]");}
namespace {enum {APPEND=1,POP,CLEAR,GET,KEYS,VALUES};}
UnoVM::Val UnoVM::collectionMember(Val v,const char* name){int id=0;if(!strcmp(name,"clear"))id=CLEAR;else if(!strcmp(name,"pop"))id=POP;else if(v.t==LIST&&!strcmp(name,"append"))id=APPEND;else if(v.t==DICT){if(!strcmp(name,"get"))id=GET;if(!strcmp(name,"keys"))id=KEYS;if(!strcmp(name,"values"))id=VALUES;}if(!id){fail("unknown collection attribute");return val();}v.t=COLMETHOD;v.aux=id;return v;}
UnoVM::Val UnoVM::collectionCall(Val f,Val* a,int n){int id=f.aux;f.t=f.col->type;f.aux=0;bool d=f.t==DICT;if(id==APPEND&&n==1&&!d){addItem(f,a[0],val());return val();}if(id==GET&&d&&(n==1||n==2)){if(!keyOK(a[0])){fail("unhashable dictionary key");return val();}int i=dictCell(f,a[0]);return i<0?(n==2?a[1]:val()):cells[links[i]];}if((id==KEYS||id==VALUES)&&d&&!n){Val out=newCollection(LIST);if(err)return val();for(int i=f.col->head;i!=CELL_END;i=links[links[i]])if(!addItem(out,cells[id==KEYS?i:links[i]],val()))return val();return out;}if(id==CLEAR&&!n){for(int i=f.col->head;i!=CELL_END;){int next=links[i];cells[i]=val();links[i]=CELL_FREE;i=next;}f.col->head=f.col->tail=CELL_END;f.col->len=0;return val();}if(id==POP){int i=-1;if(d&&(n==1||n==2)){if(!keyOK(a[0])){fail("unhashable dictionary key");return val();}i=dictCell(f,a[0]);if(i<0&&n==2)return a[1];}else if(!d&&(n==0||(n==1&&whole(a[0]))))i=itemCell(f,n?(int)a[0].n:-1);else{fail("invalid pop arguments");return val();}if(i<0){fail(d?"dictionary key not found":"list index out of range");return val();}int value=d?links[i]:i;Val out=cells[value];int next=links[value];if(f.col->head==i){f.col->head=next;if(next==CELL_END)f.col->tail=CELL_END;}else{int prev=f.col->head;while(links[prev]!=i)prev=links[prev];links[prev]=next;if(next==CELL_END)f.col->tail=prev;}cells[i]=val();links[i]=CELL_FREE;if(d){cells[value]=val();links[value]=CELL_FREE;}--f.col->len;return out;}fail("invalid collection method arguments");return val();}
