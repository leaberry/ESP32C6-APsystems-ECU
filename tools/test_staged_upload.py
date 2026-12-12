"""Exercise the HTTP file owner with in-memory requests and short writes."""
from pathlib import Path
import tempfile
import subprocess

root = Path(__file__).resolve().parents[1]
code = r"""
#include <cassert>
#include <cstdlib>
#include <cstdint>
#include <functional>
#include <string>
#include <map>
using namespace std;
struct AsyncWebServerRequest {
  void *_tempObject=nullptr;
  function<void()> cleanup;
  void onDisconnect(function<void()> cb){cleanup=cb;}
  ~AsyncWebServerRequest(){if(cleanup)cleanup();free(_tempObject);}
};
map<string,string> files;
bool shortWrite=false;
struct File {
  string path;
  operator bool(){return files.count(path);}
  void close(){}
  size_t size(){return files[path].size();}
  size_t write(uint8_t *data,size_t len){
    if(shortWrite)--len;
    files[path].append((char*)data,len);
    return len;
  }
};
struct {
  bool exists(string path){return files.count(path);}
  bool remove(string path){return files.erase(path);}
  File open(string path,string mode){if(mode=="w")files[path]="";return {path};}
} SPIFFS;
#include "STAGED_UPLOAD.h"
int main(){
  StagedUpload u;
  uint8_t data[]={65,66};
  auto part=[&](auto &r,int i,bool last,int n=2){u.chunk(&r,"temp",4,true,i,data,n,last);};
  {
    AsyncWebServerRequest a,b;
    part(a,0,false);assert(u.status(&a)==400);
    part(b,0,true);assert(u.status(&b)==409);
    u.discard(&b);assert(u.busy());
    part(a,2,true);assert(u.status(&a)==200 && files["temp"]=="ABAB");
    part(a,0,true);assert(u.status(&a)==400);
  }
  assert(!u.busy() && files.empty());
  {AsyncWebServerRequest a;part(a,0,false);}
  assert(files.empty() && !u.busy());
  {AsyncWebServerRequest a;part(a,0,false);part(a,1,true);assert(u.status(&a)==400);}
  {AsyncWebServerRequest a;part(a,0,false);part(a,2,false);part(a,4,true);assert(u.status(&a)==413);}
  {AsyncWebServerRequest a;shortWrite=true;part(a,0,true);assert(u.status(&a)==500);}
  {AsyncWebServerRequest a;part(a,0,true,0);assert(u.status(&a)==200);}
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'receive'
    subprocess.run(['g++','-std=c++17','-I',root,'-x','c++','-','-o',exe], input=code, text=True, check=True)
    subprocess.run([exe],check=True)
