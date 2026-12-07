#include "AdminAccess.h"
#include <cstdio>
int main(){
 AdminAccess access;AdminServer server;access.begin();access.attach(server);
 server.nextRequest("192.0.2.10");
 if(!access.require(server,AdminUse::View)){puts("FAIL: first valid request rejected");return 1;}
 server.nextRequest(nullptr);
 if(access.require(server,AdminUse::View)||server.response!=403){puts("FAIL: missing Host inherits previous request authorization");return 1;}
 server.nextRequest("foreign.invalid");
 if(access.require(server,AdminUse::View)||server.response!=403){puts("FAIL: foreign Host accepted");return 1;}
 server.nextRequest("192.0.2.10");
 if(!access.require(server,AdminUse::View)){puts("FAIL: next valid request rejected");return 1;}
 puts("PASS: production adapter uses fresh collected Host on each request");
}
