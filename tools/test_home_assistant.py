"""Compile the real HA MQTT modules with an in-memory retained broker (no flash API)."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
include=os.environ.get('ARDUINOJSON_INCLUDE',str(Path.home()/'Arduino/libraries/ArduinoJson/src'))
harness=r'''
#include <ArduinoJson.h>
#include <cassert>
#include <atomic>
#include <mutex>
std::mutex stateMutex;
using StateLock=std::unique_lock<std::mutex>;
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <algorithm>
#include <iostream>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <utility>
#include "HA_MODEL.h"
using std::max;
struct String:std::string {
 using std::string::string;
 String(const std::string &s):std::string(s){}
 String(int n):std::string(std::to_string(n)){}
 int indexOf(const String &s)const{auto n=find(s);return n==npos?-1:(int)n;}
 String substring(size_t a,size_t b=std::string::npos)const{return substr(a,b==npos?npos:b-a);}
 bool endsWith(const char *s)const{size_t n=strlen(s);return size()>=n&&compare(size()-n,n,s)==0;}
};
namespace ArduinoJson {
 template<> struct Converter<String> {
  static void toJson(const String &s,JsonVariant v){v.set(std::string(s));}
  static String fromJson(JsonVariantConst v){return v.as<std::string>();}
  static bool checkJson(JsonVariantConst v){return v.is<const char*>();}
 };
}
uint32_t tick=1000,randomValue=0;
uint32_t millis(){return tick;}
uint32_t esp_random(){return ++randomValue;}
size_t strlcpy(char *d,const char *s,size_t n){snprintf(d,n,"%s",s);return strlen(s);}
void delay(int ms){tick+=ms;}
struct WiFiClient{
 virtual int available(){return 0;}
 virtual int read(){return 42;}
 virtual int read(uint8_t *p,size_t){*p=42;return 1;}
 void setConnectionTimeout(int ms){assert(ms==3000);}
 bool stopped=false;void stop(){stopped=true;}};
#include "MQTT_NETWORK.h"
struct IPAddress{String toString(){return "192.0.2.1";}};
const int WL_CONNECTED=3;
struct {int link=WL_CONNECTED;int status(){return link;} int RSSI(){return -50;} IPAddress localIP(){return {};}}WiFi;
struct Message{std::string topic,payload;bool retained;};
struct PubSubClient {
 bool up=false,dropEcho=false,failPublish=false;std::string current,data;bool retain;
 std::map<std::string,std::string> retained;
 std::vector<Message> published;std::deque<Message> incoming;
 std::vector<std::string> subscriptions;
 void (*callback)(char*,uint8_t*,unsigned int)=nullptr;
 WiFiClient &network;int writeLimit=-1;bool failSubscribe=false;
 PubSubClient(WiFiClient&n):network(n){}
 bool connected(){return up&&!network.stopped;}
 void disconnect(){up=false;incoming.clear();subscriptions.clear();}
 void setCallback(decltype(callback) f){callback=f;}
 void setKeepAlive(int){} int timeout=0,code=0;
 void setSocketTimeout(int seconds){timeout=seconds;}
 int state(){return code;}
 bool canAllocate=true;int allocations=0,connects=0;
 bool setBufferSize(int size){assert(size==8448);++allocations;return canAllocate;}
 void setServer(const char*,int){}
 bool connect(const char*,const char*,const char*,const char*,int,bool,const char*){
  ++connects;
  if(timeout==5){
   assert(stateMutex.try_lock());stateMutex.unlock();
   if(code!=0){up=false;return false;}
  }
  up=true;network.stopped=false;return true;
 }
 bool subscribe(const char *t){if(failSubscribe)return false;subscriptions.push_back(t);if(retained.count(t))incoming.push_back({t,retained[t],true});return true;}
 bool publish(const char *t,const char *p,bool r=false){
  if(!connected()||failPublish)return false;
  published.push_back({t,p,r});if(r){if(*p)retained[t]=p;else retained.erase(t);}
  if(!dropEcho&&std::find(subscriptions.begin(),subscriptions.end(),t)!=subscriptions.end())incoming.push_back({t,p,r});
  return true;
 }
 bool beginPublish(const char *t,size_t,bool r){current=t;data.clear();retain=r;return connected()&&!failPublish;}
 size_t write(const uint8_t *p,size_t n){if(!connected())return 0;if(writeLimit>=0)n=std::min(n,(size_t)writeLimit);data.append((const char*)p,n);if(writeLimit>=0)writeLimit-=n;return n;}
 bool endPublish(){return publish(current.c_str(),data.c_str(),retain);}
 size_t dropped=0;bool loop(){for(size_t i=0;i<dropped;++i)network.read();dropped=0;if(!incoming.empty()){auto m=incoming.front();incoming.pop_front();callback(m.topic.data(),(uint8_t*)m.payload.data(),m.payload.size());}return connected();}
};
bool haEnabled=true,haConfigured=true,timeRetrieved=true;
char ECU_ID[13]="123456789ABC",haDiscoveryPrefix[49]="homeassistant",fleetName[33]="Solar";
char Mqtt_Broker[65]="broker",Mqtt_Port[8]="1883",Mqtt_Username[33]="",Mqtt_Password[33]="";
const char *VERSION="test";
int inverterCount=2,actionFlag=0,desiredThrottle[9];unsigned long pollIntervalSeconds=30;
enum class Job {Limit, Poll, PollAll};
struct {bool busy(){return actionFlag!=0;}
 bool submit(Job job,int slot=-1,int watts=0){
   if(job==Job::Limit){actionFlag=240+slot;desiredThrottle[slot]=watts;}return true;
 }}operations;
struct {char invSerial[13];char invLocation[33];int invType;bool conPanels[4];}Inv_Prop[9];
struct {float pw_total,heath,acv,acvL2,acvL3,freq,power[4],dcv[4],dcc[4];bool radioMetricsValid;int radioRssi,radioLqi;}Inv_Data[9];
bool polled[9],night=false,applySuccess=true;int commands=0,lastCommandInverter=-1;
bool pollingNightModeActive(){return night;}
uint32_t retiredToday=0;
uint64_t energyTodayWhFor(int){return 42;}
float round1(float v){return roundf(v*10)/10;}
bool setMaxPower(int which){++commands;lastCommandInverter=which;return applySuccess;}
void haRegistryReceive(uint8_t*,size_t);
'''
harness+=r'''
using byte=uint8_t;
bool Polling=false;
struct {size_t write(uint8_t){return 1;}size_t write(const uint8_t*,size_t n){return n;}void println(){}}Serial;
void consoleOut(String){}
'''
# Use the production model guards with the fake transport.
def function(file, signature):
    source=(root/file).read_text(encoding='utf-8')
    start=source.index(signature);end=source.index('{',start)+1;depth=1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}');end+=1
    return source[start:end]
harness+='constexpr int YC600_MAX_NUMBER_OF_INVERTERS=9;\n'
harness+=function('SETPOWER.ino','bool inverterSupportsThrottle(')
harness+=function('handledata.ino','static uint8_t inverterPhysicalPanelCount(')
harness+='void MQTT_Receive_Callback' +(root/'MQTT.ino').read_text(encoding='utf-8').split('void MQTT_Receive_Callback',1)[1]
harness+=(root/'HA_ENERGY.ino').read_text(encoding='utf-8')
harness+=(root/'HOME_ASSISTANT.ino').read_text(encoding='utf-8')
harness+=r'''
void drain(){while(!haClient.incoming.empty())haClient.loop();}
void probe(){JsonDocument d;d["probe"]=haSession;haPublishJson(haBase+"/energy",d,false);drain();}
void energyReconnect(){haClient.connect("test","","","",0,false,"");haEnergyReconnect();haClient.incoming.clear();haClient.subscriptions.clear();haSession=String(++randomValue);haClient.subscribe((haBase+"/energy").c_str());probe();}
void ack(){haEnergyCommit();drain();}
void command(const std::string &body){String t=haBase+"/inverter/"+Inv_Prop[0].invSerial+"/limit/set";haReceive(t.data(),(uint8_t*)body.data(),body.size());}
// Start near millis() rollover and fail twice. The broker already holds 4 Wh.
void testBufferRetry() {
 haEnabled=haConfigured=false;
 haBegin();haLoop();
 assert(!haClient.allocations&&!haClient.connects&&!haWaitingForBuffer());
 haEnabled=haConfigured=true;
 tick=UINT32_MAX-15000;
 haClient.canAllocate=false;
 haBegin();
 const String energy=haBase+"/energy";
 const std::string saved=R"({"version":1,"ecu":"123456789ABC","producer":"0000000000000000","sequence":2,"session":"old","total_mwh":4000,"meters":[{"serial":"408000000001","mwh":4000}]})";
 haClient.retained[energy]=saved;
 haLoop();
 assert(!haClient.connected()&&!haBufferReady&&haClient.allocations==1);
 assert(haEnergyDiagnostics().find("mqtt_buffer_unavailable")!=String::npos);
 haEnergyCredit(0,0.5);
 tick+=29999;haLoop();assert(haClient.allocations==1);
 ++tick;WiFi.link=0;haLoop();assert(haClient.allocations==1);
 WiFi.link=WL_CONNECTED;haLoop();assert(haClient.allocations==2);
 haClient.canAllocate=true;
 haEnergyCredit(0,0.75);
 tick+=29999;haLoop();
 assert(haClient.allocations==2&&haClient.connects==0&&haClient.published.empty());
 assert(haClient.retained[energy]==saved&&!haEnergyCorrupt);
 assert(haEnergyDiagnostics().find("retry every 30 seconds")!=std::string::npos);
 assert(haEnergyDiagnostics().find("Reset a corrupt")==String::npos);
 ++tick;haLoop();
 assert(haBufferReady&&haClient.connected()&&haClient.connects==1&&haClient.allocations==3);
 assert(haEnergyDiagnostics().find("mqtt_buffer_unavailable")==String::npos);
 assert(haClient.retained[energy]==saved&&!haMeterReady);
 drain();
 assert(haMeterReady&&haMeter.aggregate==4000);
 ack();assert(haMeter.aggregate==5250);
 haClient.disconnect();tick+=30000;haLoop();drain();ack();
 assert(haClient.connected()&&haClient.allocations==3&&haMeter.aggregate==5250);
 std::cout<<"HA buffer retry, retained baseline and pending energy passed\n";
}
void testHandshake(){
 haBegin();haClient.code=-4;
 auto start=tick;haLoop();
 assert(haAttempts==1&&haConnections==0&&!haLinkOnline());
 assert(haClient.timeout==2&&!haNetwork.handshaking&&haClient.published.empty());
 assert(haEnergyDiagnostics().find("waiting for CONNACK")!=String::npos);
 assert(haLastCode==-4);
 tick=start+29999;haLoop();assert(haAttempts==1);
 ++tick;haClient.code=5;haLoop();
 assert(haEnergyDiagnostics().find("broker refused")!=String::npos);
 tick+=30000;haClient.code=0;haClient.failSubscribe=true;haLoop();
 assert(!haLinkOnline()&&haEnergyDiagnostics().find("subscribe inventory")!=String::npos);
 tick+=30000;haClient.failSubscribe=false;haLoop();drain();
 assert(haLinkOnline()&&haAttempts==4&&haConnections==2&&haClient.timeout==2);
 haClient.failPublish=true;assert(!haPublishText("status","online",true));
 assert(!haLinkOnline()&&haEnergyDiagnostics().find("publish text")!=String::npos);
 std::cout<<"HA handshake, retry, diagnostics and lock release passed\n";
}
int main(int argc,char**){
 strcpy(Inv_Prop[0].invSerial,"408000000001");strcpy(Inv_Prop[1].invSerial,"408000000002");
 for(int i=0;i<2;++i){strcpy(Inv_Prop[i].invLocation,"Roof");Inv_Prop[i].conPanels[0]=true;polled[i]=true;desiredThrottle[i]=-1;}
 if(argc>2){testHandshake();return 0;}
 if(argc>1){testBufferRetry();return 0;}
 haBegin();assert(haBufferReady&&haClient.allocations==1);haClient.up=true;haSession="first";energyReconnect();assert(!haMeterReady);ack();assert(haMeterReady&&haMeter.aggregate==0);
 haEnergyCredit(0,1.25);haEnergyCredit(1,2.5);assert(haMeter.aggregate==0);ack();assert(haMeter.aggregate==3750);
 // Broker accepted a checkpoint but its echo was lost. Same RAM must not double count.
 haEnergyCredit(0,1);haClient.dropEcho=true;haEnergyCommit();assert(haMeter.aggregate==3750);
 haClient.dropEcho=false;energyReconnect();assert(haMeterReady&&haMeter.aggregate==4750);assert(haMeter.entries[0].pending==2250);ack();assert(haMeter.aggregate==4750);
 // Fresh boot also measured an interval before retained recovery.
 haEnergyBegin();haEnergyCredit(0,0.5);energyReconnect();assert(haMeter.aggregate==4750);assert(haMeter.entries[0].pending==2750);ack();assert(haMeter.aggregate==5250);
 // Reconnect while broker did not accept the new interval.
 haEnergyCredit(0,1);haClient.failPublish=true;haEnergyCommit();haClient.failPublish=false;energyReconnect();ack();assert(haMeter.aggregate==6250);
 // Removed inverters remain in aggregate; midnight/raw resets never decrement it.
 inverterCount=1;haEnergyCredit(0,-100);haEnergyCredit(0,NAN);ack();assert(haMeter.aggregate==6250);
 JsonDocument state;haStateDocument(state,-1);assert(state["energy_kwh"].as<double>()==0.00625);
 haEnergyReconnect();haStateDocument(state,-1);assert(state["energy_kwh"]=="None"&&!state["energy_valid"].as<bool>());
 // Malformed retained data fails closed, without zeroing or overwriting the broker.
 std::string bad="{}";haEnergyReceive((uint8_t*)bad.data(),bad.size());probe();auto n=haClient.published.size();ack();assert(!haMeterReady&&haClient.published.size()==n);
 energyReconnect();assert(haMeterReady);
 JsonDocument discovery;haDiscoveryDocument(discovery,0);
 auto c=discovery["cmps"];
 assert(c["energy_kwh"]["dev_cla"]=="energy"&&c["energy_kwh"]["stat_cla"]=="total_increasing"&&c["energy_kwh"]["unit_of_meas"]=="kWh");
 assert(c["today_kwh"]["stat_cla"].isNull());
 assert(c["power_limit"]["opt"]==false&&c["power_limit"]["retain"]==false);
 assert(c["panel4_power_w"].size()==1&&c["panel4_power_w"]["p"]=="sensor");
 assert(measureJson(discovery)<16384);auto id=c["energy_kwh"]["uniq_id"].as<std::string>();
 std::swap(Inv_Prop[0],Inv_Prop[1]);haDiscoveryDocument(discovery,1);assert(discovery["cmps"]["energy_kwh"]["uniq_id"]==id);std::swap(Inv_Prop[0],Inv_Prop[1]);
 sampleReceived(0);command("{\"value\":100,\"session\":\"old\"}");assert(haControl<0);
 auto valid=std::string("{\"value\":100,\"session\":\"")+haSession+"\"}";
 command(valid);assert(haControl==0);haConnectedBroker=haBrokerKey();haLoop();assert(commands==1&&desiredThrottle[0]==100&&haControlStatus[0]=="applied");
 applySuccess=false;command(valid);haLoop();assert(commands==2&&desiredThrottle[0]==-1);
 haStateDocument(state,0);assert(state["limit_w"]=="None");
 tick+=100000;command(valid);assert(haControl<0&&commands==2);

 // QT2 has four inputs, unverified AC readings, and no writable limit entity.
 Inv_Prop[0].invType=3;for(bool &panel:Inv_Prop[0].conPanels)panel=true;
 haDiscoveryDocument(discovery,0);
 assert(discovery["dev"]["mdl"]=="QT2");
 assert(discovery["cmps"]["panel4_power_w"]["dev_cla"]=="power");
 assert(discovery["cmps"]["power_limit"].size()==1);
 assert(discovery["cmps"]["ac_voltage_v"]["name"]=="AC reading 1 (unverified)");
 assert(discovery["cmps"]["qt2_ac_reading_3_v"]["unit_of_meas"]=="V");
 sampleReceived(0);haStateDocument(state,0);
 assert(state["ac_voltage_reference"]=="unverified"&&!state["control_available"].as<bool>());
 command(valid);assert(haControl<0&&commands==2);
 Inv_Prop[0].invType=0;haDiscoveryDocument(discovery,0);
 assert(discovery["cmps"]["qt2_ac_reading_3_v"].size()==1);
 // Reject a queued command if the model changes before it can run.
 command(valid);assert(haControl==0);Inv_Prop[0].invType=3;haLoop();
 assert(haControl<0&&commands==2);Inv_Prop[0].invType=0;

 // Validate HA command boundaries, JSON types, busy/unavailable rejection and routing.
 sampleReceived(0);applySuccess=true;
 auto body=[&](const std::string &value){return std::string("{\"value\":")+value+",\"session\":\""+haSession+"\"}";};
 for(const char *value:{"19","501","100.5","\"100\"","null","true"}){command(body(value));assert(haControl<0);}
 actionFlag=24;command(body("100"));assert(haControl<0&&actionFlag==24);actionFlag=0;
 night=true;command(body("100"));assert(haControl<0);night=false;
 polled[0]=false;command(body("100"));assert(haControl<0);polled[0]=true;
 for(int watts:{20,237,500}){command(body(std::to_string(watts)));assert(haControl==0);haLoop();assert(desiredThrottle[0]==watts&&haControlStatus[0]=="applied");haStateDocument(state,0);assert(state["limit_w"].as<int>()==watts);}

 // Serial-addressed HA commands must reach the matching inverter only.
 inverterCount=2;sampleReceived(1);desiredThrottle[0]=500;
 String secondTopic=haBase+"/inverter/"+Inv_Prop[1].invSerial+"/limit/set";
 auto secondBody=body("237");haReceive(secondTopic.data(),(uint8_t*)secondBody.data(),secondBody.size());
 assert(haControl==1);haLoop();assert(lastCommandInverter==1&&desiredThrottle[1]==237&&desiredThrottle[0]==500);
 String unknownTopic=haBase+"/inverter/000000000000/limit/set";
 haReceive(unknownTopic.data(),(uint8_t*)secondBody.data(),secondBody.size());assert(haControl<0);
 inverterCount=1;
 int appliedCommands=commands;
 // A queued command may wait behind another action: never run it in a new session.
 command(body("100"));assert(haControl==0);haClient.disconnect();haNextConnect=0;haLoop();
 assert(haControl<0&&commands==appliedCommands&&haControlStatus[0]=="failed: MQTT session changed");
 drain();sampleReceived(0);
 command(body("100"));assert(haControl==0);night=true;haLoop();night=false;
 assert(haControl<0&&commands==appliedCommands);
 command(body("100"));assert(haControl==0);Inv_Prop[0].invSerial[11]='9';haLoop();Inv_Prop[0].invSerial[11]='1';
 assert(haControl<0&&commands==appliedCommands);
 // Legacy/Domoticz keeps its existing JSON command and 20..700 W range.
 auto legacy=[](std::string body,unsigned int length){std::vector<byte> bytes(body.begin(),body.end());MQTT_Receive_Callback((char*)"ecu/in",bytes.data(),length);};
 for(int slot:{0,1,8})for(int watts:{20,100,500,700}){
  inverterCount=9;actionFlag=0;std::string b="{\"throttle\":"+std::to_string(slot)+",\"val\":"+std::to_string(watts)+"}";
  legacy(b,b.size());assert(actionFlag==240+slot&&desiredThrottle[slot]==watts);
 }
 inverterCount=1;
 for(const char *b:{"{\"throttle\":1,\"val\":100}","{\"throttle\":-1,\"val\":100}",
   "{\"throttle\":0,\"val\":19}","{\"throttle\":0,\"val\":701}","{\"throttle\":0}",
   "{\"throttle\":\"bad\",\"val\":100}","{\"throttle\":0,\"val\":100.5}","not json"}){
  actionFlag=0;desiredThrottle[0]=123;legacy(b,strlen(b));assert(actionFlag==0&&desiredThrottle[0]==123);
 }
 // The payload may be followed by unrelated bytes, and must not be read past length.
 std::string packet="{\"throttle\":0,\"val\":100}";
 actionFlag=0;legacy(packet,packet.size()-1);assert(actionFlag==0);
 legacy(packet+"garbage",packet.size());assert(actionFlag==240&&desiredThrottle[0]==100);
 actionFlag=0;
 assert(haOwnDiscoveryTopic(haDiscoveryTopic(-1))&&!haOwnDiscoveryTopic("homeassistant/device/some_other_ecu/config"));
 // Inventory checkpoint must be acknowledged before emitting a new discovery topic.
 haInventoryBootstrap=true;haInventoryCorrupt=false;haInventoryAwaited=0;haDiscoveryCursor=-1;haRegistry.clear();haRegistry["topics"].to<JsonArray>();
 haClient.subscribe((haBase+"/inventory").c_str());assert(!haDiscoverOne());assert(haInventoryAwaited);drain();assert(!haInventoryAwaited);haDiscoverOne();assert(haClient.retained.count(haDiscoveryTopic(-1)));
 // Disable removes only our registered discovery and never the retained energy.
 haEnabled=false;while(!haDiscoverOne())drain();assert(!haClient.retained.count(haDiscoveryTopic(-1)));assert(haClient.retained.count(haBase+"/energy"));
 assert(haPrefixValid("homeassistant")&&haPrefixValid("test/ha")&&!haPrefixValid("bad/+")&&!haPrefixValid("bad//ha"));
 // An interrupted checkpoint must leave the last retained counter intact.
 haEnabled=true;haEnergyBegin();haClient.retained.clear();energyReconnect();ack();
 haEnergyCredit(0,10);ack();assert(haMeterReady&&haMeter.aggregate==10000);
 const auto checkpoint=haClient.retained[haBase+"/energy"];
 haClient.dropped=HA_PACKET_BYTES+1;haLoop();
 assert(haInventoryCorrupt && haEnergyCorrupt);
 probe();ack();assert(!haMeterReady && haClient.retained[haBase+"/energy"]==checkpoint);
 haInventoryCorrupt=false;energyReconnect();ack();
 haEnergyCredit(0,1);haClient.writeLimit=1;haEnergyCommit();
 assert(haNetwork.stopped&&!haClient.connected());
 assert(haClient.retained[haBase+"/energy"]==checkpoint&&haMeter.aggregate==10000);
 haClient.writeLimit=-1;energyReconnect();ack();
 assert(haMeterReady&&haMeter.aggregate==11000);ack();assert(haMeter.aggregate==11000);
 // Failed initialization packets must stop the session before online/state
 // publishing, then permit a later connection to restart recovery.
 for(bool failSubscription:{true,false}) {
  haClient.disconnect();haNextConnect=0;
  haClient.failSubscribe=failSubscription;haClient.failPublish=!failSubscription;
  const auto publishedBefore=haClient.published.size();haLoop();
  assert(haNetwork.stopped&&!haClient.connected()&&haClient.published.size()==publishedBefore);
  haClient.failSubscribe=false;haClient.failPublish=false;
 }
 haNextConnect=0;haLoop();assert(haClient.connected());drain();ack();assert(haMeter.aggregate==11000);
 // An old sender could replace the final brace at byte 256 with the next
 // retained PUBLISH header (0x31). Use synthetic identities and counters.
 const std::string good=R"({"producer":"0000000000000001","version":1,"ecu":"123456789ABC","session":"0000000000000002","sequence":6,"meters":[{"serial":"408000000001","mwh":1000000},{"serial":"408000000002","mwh":2000000},{"serial":"408000000003","mwh":3000000}],"total_mwh":6000000})";
 assert(good.size()==257);std::string damaged=good;damaged[256]=0x31;
 const std::string energyTopic=haBase+"/energy";
 for(const auto &failure:std::vector<std::pair<std::string,std::string>>{
     {damaged,"invalid_json"},{"{}","invalid_checkpoint"},{std::string(8193,'x'),"checkpoint_too_large"}}) {
  haEnergyBegin();haClient.retained[energyTopic]=failure.first;energyReconnect();
  assert(haEnergyCorrupt&&!haMeterReady&&!haEnergyBootstrap);
  assert(haEnergyError==failure.second&&haEnergyReceivedBytes==failure.first.size());
  haStateDocument(state,-1);
  assert(state["energy_status"]=="blocked"&&state["energy_error"]==failure.second);
  assert(!state["energy_valid"].as<bool>()&&state["energy_kwh"]=="None");
  const auto diagnostic=haEnergyDiagnostics();
  assert(diagnostic.find("Energy updates are blocked")!=std::string::npos);
  assert(diagnostic.find(energyTopic)!=std::string::npos&&diagnostic.find(failure.second)!=std::string::npos);
  assert(diagnostic.find("Last energy payload bytes: "+std::to_string(failure.first.size()))!=std::string::npos);
  const auto before=haClient.published.size();haEnergyCredit(0,10);ack();
  assert(haClient.published.size()==before&&haMeter.aggregate==0);
  assert(haClient.retained[energyTopic]==failure.first);
  energyReconnect();assert(haEnergyCorrupt&&haEnergyError==failure.second);
 }
 // Restoring a valid retained checkpoint and reconnecting preserves totals.
 haClient.retained[energyTopic]=good;energyReconnect();ack();
 assert(haMeterReady&&!haEnergyCorrupt&&haMeter.aggregate==6000000);
 haEnergyCredit(0,1);ack();assert(haMeter.aggregate==6001000);
 energyReconnect();ack();assert(haMeter.aggregate==6001000);
 assert(std::string(haEnergyStatus())=="ready"&&!haEnergyError[0]);
 // Explicit reset: delete only the energy topic, then reboot the ECU.
 // Reconnecting alone retains RAM counters; deleting alone retains the fault.
 haClient.retained[energyTopic]=damaged;energyReconnect();
 haClient.retained[haBase+"/inventory"]="inventory sentinel";
 haClient.retained["other/device/energy"]="other ECU sentinel";
 assert(haClient.publish(energyTopic.c_str(),"",true));drain();
 assert(!haClient.retained.count(energyTopic)&&haEnergyCorrupt&&!haMeterReady);
 energyReconnect();ack();assert(haMeterReady&&haMeter.aggregate==6001000);
 haClient.retained[energyTopic]=damaged;energyReconnect();
 assert(haClient.publish(energyTopic.c_str(),"",true));drain();
 assert(haEnergyCorrupt&&!haClient.retained.count(energyTopic));
 haEnergyBegin();energyReconnect();
 assert(!haEnergyCorrupt&&!haMeterReady&&std::string(haEnergyStatus())=="awaiting_checkpoint");
 haEnergyCommit();assert(std::string(haEnergyStatus())=="awaiting_echo");drain();
 assert(haMeterReady&&haMeter.aggregate==0);
 assert(haClient.retained[haBase+"/inventory"]=="inventory sentinel");
 assert(haClient.retained["other/device/energy"]=="other ECU sentinel");
 haEnergyCredit(0,2.5);ack();assert(haMeter.aggregate==2500);
 energyReconnect();ack();assert(haMeterReady&&haMeter.aggregate==2500);
 haStateDocument(state,-1);
 assert(state["energy_valid"].as<bool>()&&state["energy_status"]=="ready"&&state["energy_error"]=="");
 haEnabled=false;assert(std::string(haEnergyStatus())=="disabled");haEnabled=true;
 haClient.disconnect();assert(std::string(haEnergyStatus())=="disconnected");
 haClient.connect("test","","","",0,false,"");haEnergyReconnect();
 assert(std::string(haEnergyStatus())=="recovering");
 std::cout<<"HA retained recovery, lost echo, reboot, partial checkpoint, failures, discovery, cleanup and control tests passed\n";
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'test.cpp').write_text(harness,encoding='utf-8')
 subprocess.run(['g++','-std=c++17','-I'+str(root),'-I'+include,str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
 subprocess.run([str(p/'test'),'retry'],check=True)
 subprocess.run([str(p/'test'),'handshake','failures'],check=True)
