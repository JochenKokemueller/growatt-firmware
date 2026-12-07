#pragma once
template<class Server,class Connect,class Restart>
bool reconnectWithPortal(Server& server,Connect connect,Restart restart){
 server.stop();
 if(!connect()){restart();return false;}
 server.begin();return true;
}
