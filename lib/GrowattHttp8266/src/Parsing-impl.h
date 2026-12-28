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
#include "WiFiServer.h"
#include "WiFiClient.h"
#include "ESP8266WebServer.h"
#include "detail/mimetable.h"

#ifndef WEBSERVER_MAX_POST_ARGS
#define WEBSERVER_MAX_POST_ARGS 32
#endif


#include <ArduinoHttpIO.h>
namespace esp8266webserver {
template <typename ServerType>
typename ESP8266WebServerTemplate<ServerType>::ClientFuture ESP8266WebServerTemplate<ServerType>::_parseRequest(ClientType& client) {
 ArduinoHttpIO<decltype(client)> io{client};growatt_http::Reader<decltype(io)> reader(io);growatt_http::Request q;
 auto reject=[&](int code){client.printf("HTTP/1.1 %d Rejected\r\nCache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",code);return CLIENT_MUST_STOP;};
 for(int i=0;i<_headerKeysCount;++i)_currentHeaders[i].value.clear();
 _currentArgsHavePlain=0;
 _hostHeader=String();_currentUpload.reset();
 if(_postArgs){delete[] _postArgs;_postArgs=nullptr;}_postArgsLen=0;
 const int headerResult=growatt_http::readHeaders(reader,q);if(headerResult)return reject(headerResult);
 _currentUri=q.uri.c_str();_currentVersion=q.http11?1:0;_currentMethod=q.method=="POST"?HTTP_POST:HTTP_GET;_chunked=false;
 _hostHeader=q.header("host").c_str();_keepAlive=q.http11&&growatt_http::lower(q.header("connection"))!="close";
 for(const auto& h:q.headers)_collectHeader(h.first.c_str(),h.second.c_str());
 RequestHandlerType* handler;for(handler=_firstHandler;handler;handler=handler->next())if(handler->canHandle(_currentMethod,_currentUri))break;_currentHandler=handler;
 if(!q.boundary.empty()&&(!_currentHandler||!_currentHandler->canUpload(_currentUri)))return CLIENT_MUST_STOP;
 const int bodyResult=growatt_http::readBody(reader,q,
  [&](size_t){_currentUpload.reset(new HTTPUpload());_currentUpload->name="firmware";_currentUpload->filename="firmware.bin";_currentUpload->type="application/octet-stream";_currentUpload->status=UPLOAD_FILE_START;_currentUpload->totalSize=0;_currentUpload->currentSize=0;_currentUpload->contentLength=q.length; _currentHandler->upload(*this,_currentUri,*_currentUpload);},
  [&](const uint8_t* bytes,size_t size){_currentUpload->status=UPLOAD_FILE_WRITE;_currentUpload->currentSize=size;memcpy(_currentUpload->buf,bytes,size);_currentHandler->upload(*this,_currentUri,*_currentUpload);_currentUpload->totalSize+=size;_currentUpload->currentSize=0;},
  [&](){_currentUpload->status=UPLOAD_FILE_END;_currentHandler->upload(*this,_currentUri,*_currentUpload);});
 if(bodyResult){if(_currentUpload){_currentUpload->status=UPLOAD_FILE_ABORTED;_currentHandler->upload(*this,_currentUri,*_currentUpload);}return reject(bodyResult);}
 std::string search=q.query;
 if(q.type=="application/x-www-form-urlencoded"&&!q.body.empty()){if(!search.empty())search+='&';search+=q.body;}
 if(!growatt_http::argumentsBounded(search))return reject(413);
 _parseArguments(httpString(search));
 if(q.boundary.empty()&&q.type!="application/x-www-form-urlencoded"&&!q.body.empty()){
  if(!_currentArgs)return reject(503);
  RequestArgument& arg=_currentArgs[_currentArgCount];arg.key="plain";arg.value=httpString(q.body);_currentArgsHavePlain=1;
 }
 return CLIENT_REQUEST_CAN_CONTINUE;
}

template <typename ServerType>
bool ESP8266WebServerTemplate<ServerType>::_collectHeader(const char* headerName, const char* headerValue) {
  for (int i = 0; i < _headerKeysCount; i++) {
    if (_currentHeaders[i].key.equalsIgnoreCase(headerName)) {
            _currentHeaders[i].value=headerValue;
            return true;
        }
  }
  return false;
}

template <typename ServerType>
struct storeArgHandler
{
  void operator() (String& key, String& value, const String& data, int equal_index, int pos, int key_end_pos, int next_index)
  {
    key = ESP8266WebServerTemplate<ServerType>::urlDecode(data.substring(pos, key_end_pos));
    if ((equal_index != -1) && ((equal_index < next_index - 1) || (next_index == -1)))
      value = ESP8266WebServerTemplate<ServerType>::urlDecode(data.substring(equal_index + 1, next_index));
  }
};

struct nullArgHandler
{
  void operator() (String& key, String& value, const String& data, int equal_index, int pos, int key_end_pos, int next_index) {
    (void)key; (void)value; (void)data; (void)equal_index; (void)pos; (void)key_end_pos; (void)next_index;
    // do nothing
  }
};

template <typename ServerType>
void ESP8266WebServerTemplate<ServerType>::_parseArguments(const String& data) {
  if (_currentArgs)
    delete[] _currentArgs;

  _currentArgCount = _parseArgumentsPrivate(data, nullArgHandler());

  // allocate one more, this is needed because {"plain": plainBuf} is always added
  _currentArgs = new RequestArgument[_currentArgCount + 1];

  (void)_parseArgumentsPrivate(data, storeArgHandler<ServerType>());
}

template <typename ServerType>
int ESP8266WebServerTemplate<ServerType>::_parseArgumentsPrivate(const String& data, std::function<void(String&,String&,const String&,int,int,int,int)> handler) {

  DBGWS("args: %s\n", data.c_str());

  size_t pos = 0;
  int arg_total = 0;

  while (true) {

    // skip empty expression
    while (data[pos] == '&' || data[pos] == ';')
      if (++pos >= data.length())
        break;

    // locate separators
    int equal_index = data.indexOf('=', pos);
    int key_end_pos = equal_index;
    int next_index = data.indexOf('&', pos);
    int next_index2 = data.indexOf(';', pos);
    if ((next_index == -1) || (next_index2 != -1 && next_index2 < next_index))
      next_index = next_index2;
    if ((key_end_pos == -1) || ((key_end_pos > next_index) && (next_index != -1)))
      key_end_pos = next_index;
    if (key_end_pos == -1)
      key_end_pos = data.length();

    // handle key/value
    if ((int)pos < key_end_pos) {

      RequestArgument& arg = _currentArgs[arg_total];
      handler(arg.key, arg.value, data, equal_index, pos, key_end_pos, next_index);

      ++arg_total;
      pos = next_index + 1;
    }

    if (next_index == -1)
      break;
  }

  DBGWS("args count: %d\n", (int)arg_total);
  return arg_total;
}

template <typename ServerType>
String ESP8266WebServerTemplate<ServerType>::urlDecode(const String& text)
{
  String decoded;
  char temp[] = "0x00";
  unsigned int len = text.length();
  unsigned int i = 0;
  while (i < len)
  {
    char decodedChar;
    char encodedChar = text.charAt(i++);
    if ((encodedChar == '%') && (i + 1 < len))
    {
      temp[2] = text.charAt(i++);
      temp[3] = text.charAt(i++);

      decodedChar = strtol(temp, NULL, 16);
    }
    else {
      if (encodedChar == '+')
      {
        decodedChar = ' ';
      }
      else {
        decodedChar = encodedChar;  // normal ascii char
      }
    }
    decoded += decodedChar;
  }
  return decoded;
}

} // namespace
