// Modified 2026-12-05 for Growatt access hardening; provenance: lib/README.md.
/*
  Parsing.cpp - HTTP request parsing.

  Copyright (c) 2015 Ivan Grokhotkov. All rights reserved.

  This library is free software; you can redistribute it and/or
  modify it under the terms of the GNU Lesser General Public
  License as published by the Free Software Foundation; either
  version 2.1 of the License, or (at your option) any later version.

  This library is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
  Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public
  License along with this library; if not, write to the Free Software
  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
  Modified 8 May 2015 by Hristo Gochkov (proper post and file upload handling)
*/

#include <Arduino.h>
#include <esp32-hal-log.h>
#include <new>
#include "NetworkServer.h"
#include "NetworkClient.h"
#include "WebServer.h"
#include "detail/mimetable.h"

#ifndef WEBSERVER_MAX_POST_ARGS
#define WEBSERVER_MAX_POST_ARGS 32
#endif

#include <ArduinoHttpIO.h>
bool WebServer::_parseRequest(NetworkClient& client) {
 ArduinoHttpIO<decltype(client)> io{client};growatt_http::Reader<decltype(io)> reader(io);growatt_http::Request q;
 auto reject=[&](int code){client.printf("HTTP/1.1 %d Rejected\r\nCache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",code);return false;};
 if(_collectAllHeaders)collectAllHeaders();else for(RequestArgument* h=_currentHeaders;h;h=h->next)h->value=String();
 _currentRaw.reset();
 _hostHeader=String();_currentUpload.reset();
 if(_postArgs){delete[] _postArgs;_postArgs=nullptr;}_postArgsLen=0;
 const int headerResult=growatt_http::readHeaders(reader,q);if(headerResult)return reject(headerResult);
 _currentUri=q.uri.c_str();_currentVersion=q.http11?1:0;_currentMethod=q.method=="POST"?HTTP_POST:HTTP_GET;_chunked=false;
 _hostHeader=q.header("host").c_str();_clientContentLength=q.length;
 for(const auto& h:q.headers)_collectHeader(h.first.c_str(),h.second.c_str());
 RequestHandler* handler;for(handler=_firstHandler;handler;handler=handler->next())if(handler->canHandle(*this,_currentMethod,_currentUri))break;_currentHandler=handler;
 if(!q.boundary.empty()&&(!_currentHandler||!_currentHandler->canUpload(*this,_currentUri)))return false;
 const int bodyResult=growatt_http::readBody(reader,q,
  [&](size_t){_currentUpload.reset(new HTTPUpload());_currentUpload->name="firmware";_currentUpload->filename="firmware.bin";_currentUpload->type="application/octet-stream";_currentUpload->status=UPLOAD_FILE_START;_currentUpload->totalSize=0;_currentUpload->currentSize=0; _currentHandler->upload(*this,_currentUri,*_currentUpload);},
  [&](const uint8_t* bytes,size_t size){_currentUpload->status=UPLOAD_FILE_WRITE;_currentUpload->currentSize=size;memcpy(_currentUpload->buf,bytes,size);_currentHandler->upload(*this,_currentUri,*_currentUpload);_currentUpload->totalSize+=size;_currentUpload->currentSize=0;},
  [&](){_currentUpload->status=UPLOAD_FILE_END;_currentHandler->upload(*this,_currentUri,*_currentUpload);});
 if(bodyResult){if(_currentUpload){_currentUpload->status=UPLOAD_FILE_ABORTED;_currentHandler->upload(*this,_currentUri,*_currentUpload);}return reject(bodyResult);}
 std::string search=q.query;
 if(q.type=="application/x-www-form-urlencoded"&&!q.body.empty()){if(!search.empty())search+='&';search+=q.body;}
 if(!growatt_http::argumentsBounded(search))return reject(413);
 _parseArguments(httpString(search));
 if(q.boundary.empty()&&q.type!="application/x-www-form-urlencoded"&&!q.body.empty()){
  if(!_currentArgs)return reject(503);
  RequestArgument& arg=_currentArgs[_currentArgCount];arg.key="plain";arg.value=httpString(q.body);++_currentArgCount;
 }
 return true;
}

bool WebServer::_collectHeader(const char *headerName, const char *headerValue) {
  RequestArgument *last = nullptr;
  for (RequestArgument *header = _currentHeaders; header; header = header->next) {
    if (header->next == nullptr) {
      last = header;
    }
    if (header->key.equalsIgnoreCase(headerName)) {
      header->value = headerValue;
      log_v("header collected: %s: %s", headerName, headerValue);
      return true;
    }
  }
  assert(last);
  if (_collectAllHeaders) {
    last->next = new RequestArgument();
    last->next->key = headerName;
    last->next->value = headerValue;
    _headerKeysCount++;
    log_v("header collected: %s: %s", headerName, headerValue);
    return true;
  }

  log_v("header skipped: %s: %s", headerName, headerValue);

  return false;
}

void WebServer::_parseArguments(const String &data) {
  log_v("args: %s", data.c_str());
  if (_currentArgs) {
    delete[] _currentArgs;
  }
  _currentArgs = 0;
  _currentArgCount = 0;
  if (data.length() == 0) {
    _currentArgs = new (std::nothrow) RequestArgument[1];
    return;
  }

  // Size the allocation from the number of arguments the parse loop below will
  // actually accept, not from the number of separators. Counting separators
  // lets a body of bare '&'s request an arbitrarily large allocation while
  // yielding no arguments at all.
  for (int pos = 0; pos <= (int)data.length();) {
    int next_arg_index = data.indexOf('&', pos);
    int equal_sign_index = data.indexOf('=', pos);
    if (equal_sign_index != -1 && (next_arg_index == -1 || equal_sign_index < next_arg_index)) {
      ++_currentArgCount;
      if (_currentArgCount >= WEBSERVER_MAX_QUERY_ARGS) {
        log_w("Argument count capped at %u, ignoring the rest", (unsigned)WEBSERVER_MAX_QUERY_ARGS);
        break;
      }
    }
    if (next_arg_index == -1) {
      break;
    }
    pos = next_arg_index + 1;
  }
  log_v("args count: %d", _currentArgCount);

  _currentArgs = new (std::nothrow) RequestArgument[_currentArgCount + 1];
  if (!_currentArgs) {
    log_e("Failed to allocate %d request arguments", _currentArgCount);
    _currentArgCount = 0;
    _currentArgs = new (std::nothrow) RequestArgument[1];
    return;
  }
  int pos = 0;
  int iarg;
  for (iarg = 0; iarg < _currentArgCount;) {
    int equal_sign_index = data.indexOf('=', pos);
    int next_arg_index = data.indexOf('&', pos);
    log_v("pos %d =@%d &@%d", pos, equal_sign_index, next_arg_index);
    if ((equal_sign_index == -1) || ((equal_sign_index > next_arg_index) && (next_arg_index != -1))) {
      log_e("arg missing value: %d", iarg);
      if (next_arg_index == -1) {
        break;
      }
      pos = next_arg_index + 1;
      continue;
    }
    RequestArgument &arg = _currentArgs[iarg];
    arg.key = urlDecode(data.substring(pos, equal_sign_index));
    arg.value = urlDecode(data.substring(equal_sign_index + 1, next_arg_index));
    log_v("arg %d key: %s value: %s", iarg, arg.key.c_str(), arg.value.c_str());
    ++iarg;
    if (next_arg_index == -1) {
      break;
    }
    pos = next_arg_index + 1;
  }
  _currentArgCount = iarg;
  log_v("args count: %d", _currentArgCount);
}

String WebServer::urlDecode(const String &text) {
  String decoded = "";
  char temp[] = "0x00";
  unsigned int len = text.length();
  unsigned int i = 0;
  while (i < len) {
    char decodedChar;
    char encodedChar = text.charAt(i++);
    if ((encodedChar == '%') && (i + 1 < len)) {
      temp[2] = text.charAt(i++);
      temp[3] = text.charAt(i++);

      decodedChar = strtol(temp, NULL, 16);
    } else {
      if (encodedChar == '+') {
        decodedChar = ' ';
      } else {
        decodedChar = encodedChar;  // normal ascii char
      }
    }
    decoded += decodedChar;
  }
  return decoded;
}

