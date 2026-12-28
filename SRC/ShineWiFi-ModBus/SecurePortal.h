#pragma once
#include "AdminAccess.h"
#include <WiFiManager.h>
#include <functional>
class SecurePortal {
 WiFiManager* manager_=nullptr;AdminAccess* access_=nullptr;
 std::function<void()> saveParams_;
 std::function<void(AdminServer&)> created_,bench_;
 void page(AdminServer& server,const String& body);
 bool body(AdminServer& server,String& value);
 void saveWifi(AdminServer& server);
 void saveParams(AdminServer& server);
public:
 void install(WiFiManager& manager,AdminAccess& access,std::function<void()> saveParams={});
 void onServerCreated(std::function<void(AdminServer&)> observer){created_=observer;}
 void onBench(std::function<void(AdminServer&)> observer){bench_=observer;}
 void handle(AdminServer& server);
};
