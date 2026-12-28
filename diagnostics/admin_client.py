"""Private credential loading and single-attempt, identity-bound admin requests."""
import base64
import http.client
import json
import os
import re
import secrets
import ssl
import stat
import sys
import urllib.parse
from pathlib import Path
if __package__ in (None,''):
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from diagnostics.check_adapter_probe import validate,unique_object,MAC
PROFILES=('UsbTestboard','Esp12FAdapter')
class AdminClientError(Exception):
    pass

class AdminTransportError(AdminClientError):
    """An interrupted exchange whose result may be unknown."""


class _AdminResponse(http.client.HTTPResponse):
    def _read_next_chunk_size(self):
        # The standard parser tries to parse an empty line at EOF as hex.
        # Distinguish that case without consuming or interpreting the line.
        if not self.fp.peek(1):
            raise http.client.RemoteDisconnected("Connection closed between response chunks")
        return super()._read_next_chunk_size()

def load_credentials(path,profile):
    path=Path(path)
    try:
        mode=path.stat();parent=path.parent.stat()
        if path.is_symlink() or not stat.S_ISREG(mode.st_mode) or mode.st_mode&0o077 or parent.st_mode&0o077 or mode.st_size>16384:
            raise ValueError('Invalid private credential file permissions')
        data=json.loads(path.read_text(),object_pairs_hook=unique_object)
        if type(data) is not dict or set(data)!={'schema','devices'} or type(data['schema']) is not int or data['schema']!=1 or type(data['devices']) is not dict or set(data['devices'])!=set(PROFILES) or profile not in PROFILES:
            raise ValueError('Invalid credential schema')
        values=[]
        for entry in data['devices'].values():
            if type(entry) is not dict or set(entry)!={'username','password','ap_password'} or type(entry['username']) is not str or not re.fullmatch(r'[A-Za-z0-9._-]{1,32}',entry['username']):
                raise ValueError('Invalid credential entry')
            for key in ('password','ap_password'):
                value=entry[key]
                if type(value) is not str or not re.fullmatch(r'[A-Za-z0-9_-]{32,63}',value):
                    raise ValueError('Invalid credential strength or format')
                values.append(value)
        if len(set(values))!=4:raise ValueError('Device secrets must be distinct')
        return dict(data['devices'][profile])
    except (OSError,ValueError,TypeError,KeyError):
        raise ValueError('Invalid private credentials') from None

class AdminClient:
    def __init__(self,base_url,credentials):
        url=urllib.parse.urlsplit(base_url)
        if url.scheme not in ('http','https') or not url.hostname or url.username or url.password or url.path not in ('','/') or url.query or url.fragment:
            raise AdminClientError('Invalid device URL')
        self.url=url;self.credentials=credentials;self.connection=None;self.verified=False
    def __enter__(self):return self
    def __exit__(self,*args):self.close()
    def close(self):
        if self.connection:self.connection.close()
        self.connection=None;self.verified=False
    def _connection_timeout(self):
        return 8

    def _before_send(self, method, path):
        pass

    def _request(self,method,path,body=None,content_type=None,extra_headers=None,authenticated=True):
        if not path.startswith('/') or '?' in path or '\r' in path or '\n' in path or '://' in path:
            raise AdminClientError('Invalid request path')
        headers={'Connection':'keep-alive'}
        if authenticated:
            auth=(self.credentials['username']+':'+self.credentials['password']).encode()
            headers['Authorization']='Basic '+base64.b64encode(auth).decode()
        if content_type:headers['Content-Type']=content_type
        if extra_headers:headers.update(extra_headers)
        status = None
        try:
            if self.connection is None:
                kind=http.client.HTTPSConnection if self.url.scheme=='https' else http.client.HTTPConnection
                self.connection=kind(self.url.hostname,self.url.port,timeout=self._connection_timeout())
                self.connection.response_class = _AdminResponse
                self.connection.connect();self.connection.auto_open=0
            if self.connection.sock is None:
                raise AdminTransportError('Verified connection closed')
            self._before_send(method, path)
            self.connection.request(method,path,body,headers)
            with self.connection.getresponse() as response:
                status = response.status
                if 300 <= status < 400:
                    raise AdminClientError('Redirect refused')
                self.content_type = response.getheader('Content-Type', '').split(';')[0].strip().lower()
                data = response.read(16385)
                if len(data) > 16384:
                    raise AdminClientError('Response too large')
                if response.length:
                    raise http.client.IncompleteRead(data, response.length)
            if status == 401:
                self.verified = False
            return status, data
        except (OSError, http.client.RemoteDisconnected, http.client.IncompleteRead, AdminTransportError) as error:
            self.close()
            framing_error = error
            while isinstance(framing_error, http.client.IncompleteRead):
                framing_error = framing_error.__cause__ or framing_error.__context__
            # http.client wraps invalid chunk sizes in IncompleteRead.
            if (isinstance(framing_error, ValueError) or isinstance(error, ssl.SSLError)
                    or (status is not None and status >= 400)):
                raise AdminClientError('Request failed; outcome may be unknown') from None
            raise AdminTransportError('Request failed; outcome may be unknown') from None
        except (http.client.HTTPException, ValueError, AdminClientError):
            self.close()
            raise AdminClientError('Request failed; outcome may be unknown') from None
    def get_diagnostic(self):
        status,raw=self._request('GET','/__adapter_diag')
        if status!=200 or self.content_type!='application/json':
            self.close();raise AdminClientError(f'Unexpected diagnostic HTTP response (status {status})')
        try:
            data=json.loads(raw,object_pairs_hook=unique_object)
            if status!=200 or self.content_type!='application/json' or type(data) is not dict or not validate(data,data.get('mac',''),data.get('build_id','')):
                raise ValueError()
            return data
        except (ValueError,TypeError,KeyError):
            self.verified=False;raise AdminClientError('Invalid diagnostic identity or schema') from None
    def verify_identity(self,mac,build_id):
        self.verified=False
        if type(mac) is not str or not MAC.fullmatch(mac):raise AdminClientError('Invalid expected device identity')
        status,raw=self._request('GET','/status',authenticated=False)
        if status!=200 or self.content_type!='application/json':
            self.close();raise AdminClientError(f'Unexpected public HTTP response (status {status})')
        try:
            public=json.loads(raw,object_pairs_hook=unique_object)
            if status!=200 or self.content_type!='application/json' or type(public) is not dict or type(public.get('Mac')) is not str or not MAC.fullmatch(public['Mac']) or public['Mac'].lower()!=mac.lower() or type(public.get('Cnt')) is not int or not 0<=public['Cnt']<=0xffffffff:
                raise ValueError()
        except (ValueError,TypeError,KeyError):
            self.close();raise AdminClientError('Unexpected public device identity') from None
        # _request refuses reconnecting a closed socket; credentials therefore
        # follow the public MAC check only on this same established connection.
        data=self.get_diagnostic()
        if not validate(data,mac,build_id):raise AdminClientError('Unexpected device identity')
        self.verified=True;return data
    def get_token(self):
        status,raw=self._request('GET','/admin/token')
        if status!=200 or self.content_type!='application/json':
            self.close();raise AdminClientError(f'Unexpected token HTTP response (status {status})')
        try:
            data=json.loads(raw,object_pairs_hook=unique_object)
            if status!=200 or self.content_type!='application/json' or type(data) is not dict or set(data)!={'token'} or type(data['token']) is not str or not re.fullmatch(r'[0-9a-f]{32}',data['token']):raise ValueError()
            return data['token']
        except (ValueError,TypeError,KeyError):raise AdminClientError('Invalid token response') from None
    def post_action(self,path,body,content_type):
        if not self.verified:raise AdminClientError('Verify the exact device before an action')
        token=self.get_token()
        return self._request('POST',path,body,content_type,{'X-Growatt-CSRF':token})
    def upload_firmware(self,path):
        if not self.verified:raise AdminClientError('Verify the exact device before an upload')
        data=Path(path).read_bytes()
        if not data or len(data)>2*1024*1024:raise AdminClientError('Invalid firmware size')
        boundary='growatt'+secrets.token_hex(12)
        body=('--'+boundary+'\r\nContent-Disposition: form-data; name="firmware"; filename="firmware.bin"\r\nContent-Type: application/octet-stream\r\n\r\n').encode()+data+('\r\n--'+boundary+'--\r\n').encode()
        token=self.get_token()
        # Preserve the existing upload script's 60s budget; ordinary reads stay at8s.
        self.connection.sock.settimeout(60)
        try:
            return self._request('POST','/firmware',body,'multipart/form-data; boundary='+boundary,{'X-Growatt-CSRF':token})
        finally:
            if self.connection and self.connection.sock:self.connection.sock.settimeout(8)
