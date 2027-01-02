#include "UnoVM.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>

// Deliberately small HTTP/1.x server: one client, bounded headers, no request body.
static bool routePath(const char* p){if(*p!='/'||strlen(p)>95)return false;for(;*p;p++)if((unsigned char)*p<=32||(unsigned char)*p>=127||*p=='?'||*p=='#')return false;return true;}
static bool ci(const char* a,const char* b){while(*a&&*b){if(tolower((unsigned char)*a++)!=tolower((unsigned char)*b++))return false;}return !*a&&!*b;}
UnoVM::Val UnoVM::webCall(int id,const Val& f,Val* a,int n){
 if(frameCount||webRunning)return failed("webserver setup/run must be at top level");
 if(id==WEB_C){if(n>1||(n==1&&(!whole(a[0])||a[0].number()<1||a[0].number()>65535)))return failed("Server(port) requires port 1..65535");if(webId)return failed("only one webserver per program");if(++nextHandle==0)++nextHandle;webId=nextHandle;webPort=n?(uint16_t)a[0].number():80;routeCount=0;Val r=val(WEB);r.setTag(webId);return r;}
 if(!webId||f.tag()!=webId)return failed("webserver must be created in this program run");
 if(id==WEB_ROUTE){if((n!=2&&n!=3)||a[0].t!=STR||!routePath(cstr(a[0]))||a[1].t!=NATIVE||a[1].number()<FUNC_ID||a[1].number()>=FUNC_ID+funcCount||a[1].tag()!=runGeneration||funcs[(int)a[1].number()-FUNC_ID].argc!=0||(n==3&&(a[2].t!=STR||(strcmp(cstr(a[2]),"GET")&&strcmp(cstr(a[2]),"POST")))))return failed("route('/path', zero_argument_function, 'GET' or 'POST') expected");
  bool post=n==3&&!strcmp(cstr(a[2]),"POST");for(int i=0;i<routeCount;i++)if(routes[i].post==post&&!strcmp(strings+routes[i].path,cstr(a[0])))return failed("duplicate web route");if(routeCount==6)return failed("maximum 6 web routes");routes[routeCount++]={a[0].s[0],(uint8_t)(a[1].number()-FUNC_ID),post};return val();}
 if((id==WEB_RUN||id==WEB_ONCE)&&n==0){webServe(webPort,id==WEB_ONCE);return val();}return failed("invalid webserver arguments");
}
bool UnoVM::webServe(int port,bool once){
 if(!io.wifiReady())return fail("connect Wi-Fi or start AP first");if(!routeCount)return fail("register a route before run()");
 int l=allocNet(TCP_LISTEN);if(l<0)return false;if(!io.netListen(l,port)){closeNet(l);return fail("webserver listen failed");}webRunning=true;
 while(!err){if(io.interrupted()){fail("KeyboardInterrupt");break;}dispatchIRQ();if(err)break;int c=allocNet(TCP_STREAM);if(c<0)break;uint8_t ip[4]={};uint16_t peer=0;
  int r=-2;do{if(io.interrupted()){fail("KeyboardInterrupt");break;}dispatchIRQ();if(err)break;r=io.netAccept(l,c,ip,peer);if(r==-2)io.pause(10);}while(r==-2);if(err){closeNet(c);break;}if(r==1){webClient(c);closeNet(c);if(once)break;}else{closeNet(c);fail("webserver accept failed");break;}
 }
 webRunning=false;closeNet(l);return !err;
}
bool UnoVM::webReply(int k,int code,const char* type,const uint8_t* data,size_t n){
 const char* status=code==200?"OK":code==400?"Bad Request":code==404?"Not Found":code==405?"Method Not Allowed":code==408?"Request Timeout":code==413?"Content Too Large":code==431?"Request Header Fields Too Large":"Internal Server Error";
 char h[256];int len=snprintf(h,sizeof h,"HTTP/1.0 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n%s\r\n",code,status,type,(unsigned long)n,code==405?"Allow: GET, POST\r\n":"");if(len<0||(size_t)len>=sizeof h)return false;
 // A broken browser connection must not terminate the listener.
 auto send=[&](const uint8_t* p,size_t remaining){uint32_t start=io.ticks();while(remaining){if(io.interrupted()){fail("KeyboardInterrupt");return false;}if((uint32_t)(io.ticks()-start)>=5000)return false;int r=io.netSend(k,p,remaining);if(r>0&&(size_t)r<=remaining){p+=r;remaining-=r;}else if(r==0||r==-2)io.pause(1);else return false;}return true;};
 return send((const uint8_t*)h,len)&&send(data,n);
}
void UnoVM::webClient(int k){
 auto reject=[&](int code,const char* s){webReply(k,code,"text/plain; charset=utf-8",(const uint8_t*)s,strlen(s));};
 uint32_t start=io.ticks();size_t budget=4096,pos=0,available=0;uint8_t buffer[128];char line[256],path[96];
 // Read in small chunks so a split TCP packet never changes the parse result.
 auto next=[&]()->int{while(pos==available){if(io.interrupted()){fail("KeyboardInterrupt");return -1;}if((uint32_t)(io.ticks()-start)>=5000)return -2;int r=io.netRead(k,buffer,sizeof buffer);if(r>0&&r<=(int)sizeof buffer){pos=0;available=r;break;}if(r!=-2)return -1;io.pause(1);}if(!budget)return -3;--budget;return buffer[pos++];};
 auto readLine=[&]()->int{size_t n=0;while(true){int c=next();if(c<0)return c;if(c=='\r'){int lf=next();if(lf!='\n')return lf<0?lf:-1;line[n]=0;return 0;}if(c<32&&c!='\t')return -1;if(c==127||n+1>=sizeof line)return -3;line[n++]=(char)c;}};
 auto badLine=[&](int r){if(!err)reject(r==-2?408:r==-3?431:400,"Invalid or incomplete HTTP headers");};
 int r=readLine();if(r){badLine(r);return;}char* target=strchr(line,' ');if(!target){reject(400,"Bad request line");return;}*target++=0;char* version=strchr(target,' ');if(!version){reject(400,"Bad request line");return;}*version++=0;bool http11=!strcmp(version,"HTTP/1.1");if(!http11&&strcmp(version,"HTTP/1.0")){reject(400,"Unsupported HTTP version");return;}bool post=!strcmp(line,"POST"),get=!strcmp(line,"GET");if(!post&&!get){reject(405,"Only GET and POST supported");return;}
 for(const char* q=target;*q;q++)if((unsigned char)*q<=32||(unsigned char)*q>=127||*q=='#'){reject(400,"Invalid request target");return;}char* query=strchr(target,'?');if(query)*query=0;if(!routePath(target)){reject(400,"Invalid path");return;}strcpy(path,target);
 bool host=false,hasLength=false;while(true){r=readLine();if(r){badLine(r);return;}if(!*line)break;char* colon=strchr(line,':');if(!colon||colon==line){reject(400,"Malformed header");return;}*colon++=0;for(char* q=line;*q;q++)if(!isalnum((unsigned char)*q)&&!strchr("!#$%&'*+-.^_`|~",*q)){reject(400,"Malformed header name");return;}while(*colon==' '||*colon=='\t')++colon;char* end=colon+strlen(colon);while(end>colon&&(end[-1]==' '||end[-1]=='\t'))*--end=0;
  if(ci(line,"Host")){if(host||!*colon){reject(400,"Invalid Host");return;}host=true;}
  if(ci(line,"Transfer-Encoding")||ci(line,"Expect")){reject(400,"Request encoding unsupported");return;}
  if(ci(line,"Content-Length")){if(hasLength||!*colon){reject(400,"Invalid Content-Length");return;}hasLength=true;for(char* q=colon;*q;q++){if(*q<'0'||*q>'9'){reject(400,"Invalid Content-Length");return;}if(*q!='0'){reject(413,"Request body not supported");return;}}}
 }
 if(http11&&!host){reject(400,"Host required");return;}
 int fn=-1;bool other=false;for(int i=0;i<routeCount;i++)if(!strcmp(strings+routes[i].path,path)){if(routes[i].post==post)fn=routes[i].function;else other=true;}if(fn<0){reject(other?405:404,other?"Method not allowed":"Page not found");return;}
 // Handler may call other user functions. Return body as HTML, raw bytes or an integer.
 // No request strings are interned, so repeated browser visits do not fill the pool.
 Val body=functionCall(fn,nullptr,0);if(err){if(strcmp(err,"KeyboardInterrupt"))reject(500,"Python handler error; see serial console");return;}
 const uint8_t* data=nullptr;size_t n=0;char number[32];const char* type="text/html; charset=utf-8";
 if(body.t==STR||body.t==BYTES){payload(body,data,n);if(body.t==BYTES)type="application/octet-stream";}else if(body.t==INT||body.t==BOOL){snprintf(number,sizeof number,"%ld",(long)body.number());data=(const uint8_t*)number;n=strlen(number);type="text/plain; charset=utf-8";}else if(body.t==NONE){data=(const uint8_t*)"";}else{fail("web handler must return str, bytes, int, bool or None");reject(500,"Unsupported handler result");return;}
 webReply(k,200,type,data,n);
}
