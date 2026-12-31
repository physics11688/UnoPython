// Run complete documentation snippets on the same mock hardware as VM tests.
#include "mock_io.h"
#include <iterator>
int main(int argc,char** argv){
  Mock io;
  bool web=argc==2&&std::string(argv[1])=="web";
  io.incoming=web?"GET / HTTP/1.1\r\nHost: uno\r\n\r\n":"HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello";
  std::string source((std::istreambuf_iterator<char>(std::cin)),std::istreambuf_iterator<char>());
  if(source.size()>=UnoVM::SOURCE){std::cerr<<"Documentation source too large\n";return 1;}
  char buf[UnoVM::SOURCE];memcpy(buf,source.c_str(),source.size()+1);
  UnoVM vm(io);
  if(!vm.execute(buf)){
    std::cerr<<"Error at line "<<vm.errorLine()<<": "<<vm.error()<<"\n";return 1;
  }
  if(web&&(io.sent.find("HTTP/1.0 200 OK")==std::string::npos||io.sent.find("<h1>Hello!</h1>")==std::string::npos)){
    std::cerr<<"Unexpected mock HTTP response\n";return 1;
  }
  std::cout<<io.out;
}
