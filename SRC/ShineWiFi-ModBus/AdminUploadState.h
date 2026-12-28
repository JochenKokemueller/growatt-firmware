#pragma once
#include <cstddef>
#include <cstring>
class AdminUploadState {
 enum class Phase {Idle,Receiving,FileComplete,Rejected,Committed};
 Phase phase_=Phase::Idle;size_t bytes_=0,capacity_=0;
public:
 void reset(){phase_=Phase::Idle;bytes_=capacity_=0;}
 void fail(){phase_=Phase::Rejected;}
 bool start(bool granted,const char* field,size_t capacity){
  if(phase_!=Phase::Idle||!granted||!field||std::strcmp(field,"firmware")||capacity<=1){fail();return false;}
  phase_=Phase::Receiving;capacity_=capacity;return true;
 }
 bool accept(size_t bytes){
  if(phase_!=Phase::Receiving||bytes>capacity_-1-bytes_){fail();return false;}
  bytes_+=bytes;return true;
 }
 bool fileEnd(size_t total){
  if(phase_!=Phase::Receiving||!bytes_||total!=bytes_){fail();return false;}
  phase_=Phase::FileComplete;return true;
 }
 bool canCommit()const{return phase_==Phase::FileComplete;}
 void committed(bool ok){phase_=ok?Phase::Committed:Phase::Rejected;}
};
template<class Sink>
bool finishAdminUpload(AdminUploadState& state,Sink& sink,bool requestValid){
 if(!requestValid||!state.canCommit()){state.fail();return false;}
 const bool ok=sink.end(true);state.committed(ok);return ok;
}
