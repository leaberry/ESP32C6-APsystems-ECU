"""Check daily rollover, restore interruption and short journal writes."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "ENERGY_HISTORY.ino").read_text(encoding="utf8")
code = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <iostream>
#include <map>
#include <string>
using namespace std;
using String = string;
string to_string(const char* s){return s;}
string to_string() {return "";}
#define String(x) to_string(x)
#define YC600_MAX_NUMBER_OF_INVERTERS 9
#define F(s) s
#define FILE_APPEND "a"
uint32_t ticks=1; uint32_t millis(){return ticks;}
struct Device {char invSerial[13];} Inv_Prop[9]={{"111111111111"},{"222222222222"}};
bool timeRetrieved = true;
int inverterCount = 2, day = 10;
time_t ecuNow() {return 0;}
int ecuDay(time_t) {return day;}
int ecuMonth(time_t) {return 12;}
int ecuYear(time_t) {return 2026;}
int ecuHour(time_t) {return 12;}
void haEnergyCredit(int,float) {}
void consoleOut(const string&) {}
map<string,string> disk;
size_t maxWrite = SIZE_MAX;
bool failRemove = false, failRead = false;
struct File {
    string path;
    size_t pos=0;
    operator bool() const {return !path.empty();}
    size_t size() {return disk.at(path).size();}
    size_t read(uint8_t* data, size_t len) {
        if(failRead) return 0;
        size_t n=min(len,size()-pos);
        memcpy(data,disk.at(path).data()+pos,n);
        pos+=n;
        return n;
    }
    size_t write(const uint8_t* data,size_t len) {
        size_t n=min(len,maxWrite);
        disk[path].append((const char*)data,n);
        return n;
    }
    void flush() {}
    void close() {path.clear();}
};
struct {
    size_t totalBytes() {return 500000;}
    bool exists(string p) {return disk.count(p);}
    File open(string p, const char* mode) {
        if (*mode=='r' && !exists(p)) return {};
        if (*mode=='w') disk[p].clear();
        return File{p};
    }
    bool remove(string p) {return !failRemove && disk.erase(p);}
    bool rename(string a,string b) {
        if(!exists(a) || exists(b)) return false;
        disk[b]=disk.at(a);
        disk.erase(a);
        return true;
    }
 } SPIFFS;
static const char ENERGY_HISTORY_RESTORE_FILE[] = "/energy-restore.tmp";
bool recoverFile(string){return true;}
bool activateFile(string path,string temp){disk[path]=disk[temp];disk.erase(temp);return true;}
'''
code += source[:source.index("void energyRecordTelemetry")]
code += source[source.index("uint64_t energyLifetimeWhFor"):source.index("void energySendHourlyJson")]
code += source[source.index("static bool energyValidateRestoreFile"):]
code += r'''
int main() {
    string message;
    energyHistoryBegin();
    energyRecordDelta(0,100);
    energyRecordDelta(1,250);
    day++; energyHistoryLoop();
    auto original=disk;
    auto good=disk.at(ENERGY_HISTORY_FILE);
    assert(good.size()==sizeof(EnergyDayRecord));
    SPIFFS.rename(ENERGY_HISTORY_FILE,ENERGY_HISTORY_PREVIOUS_FILE);
    disk[ENERGY_HISTORY_RESTORE_FILE]=good;
    energyHistoryBegin();
    assert(energyLifetimeWhFor(0)==100 && !SPIFFS.exists(ENERGY_HISTORY_PREVIOUS_FILE));
    energyHistoryBegin();
    assert(energyLifetimeWhFor(1)==250);
    disk=original; energyHistoryBegin();
    energyRecordDelta(0,40); day++; maxWrite=7; energyHistoryLoop();
    energyRecordDelta(0,6);
    assert(energyTodayWhFor(0)==6 && energyLifetimeWhFor(0)==146);
    maxWrite=SIZE_MAX; energyHistoryLoop();
    assert(energyPendingCount==1);
    ticks+=60001; energyHistoryLoop();
    assert(energyPendingCount==0 && energyLifetimeWhFor(0)==146);
    energyHistoryBegin();
    assert(energyLifetimeWhFor(0)==140);
    assert(disk.at(ENERGY_HISTORY_FILE).size()==2*good.size());
    disk[ENERGY_HISTORY_RESTORE_FILE]=good;
    failRead=true; assert(!energyValidateRestoreFile(message)); failRead=false;
    disk[ENERGY_HISTORY_RESTORE_FILE]=good+good;
    assert(!energyValidateRestoreFile(message));
    EnergyDayRecord invalid{};
    memcpy(&invalid,good.data(),sizeof(invalid));
    invalid.dateKey=20260229;
    invalid.crc=energyCrc32((uint8_t*)&invalid,offsetof(EnergyDayRecord,crc));
    assert(!energyValidRecord(invalid));
    disk=original; day=11; energyHistoryBegin();
    energyRetireSlot(0);
    energyMoveInverterState(0,1);
    swap(Inv_Prop[0],Inv_Prop[1]); inverterCount=1;
    assert(energyLifetimeWhFor(0)==250 && energyRetiredWh()==100);
    energyHistoryBegin();
    assert(energyLifetimeWhFor(0)==250 && energyRetiredWh()==100);
    inverterCount=2; swap(Inv_Prop[0],Inv_Prop[1]);
    LegacyEnergyDay old={0x41505345UL,20261210,{100,250},0};
    old.crc=energyCrc32((uint8_t*)&old,offsetof(LegacyEnergyDay,crc));
    disk[ENERGY_HISTORY_FILE]=string((char*)&old,sizeof(old));
    energyHistoryBegin();
    assert(energyBindHistory() && disk.at(ENERGY_HISTORY_FILE)==good);
    disk=original; day=11; energyHistoryBegin();
    day=10; energyHistoryLoop(); energyRecordDelta(0,20);
    day=11; energyHistoryLoop(); day=12; energyHistoryLoop();
    assert(energyDateKey==20261212 && energyLifetimeWhFor(0)==120);
    day=11; energyHistoryBegin(); energyRecordDelta(0,5);
    assert(!energyDateKey && energyLifetimeWhFor(0)==125);
    day=12; energyHistoryLoop(); assert(energyDateKey==20261212 && energyTodayWhFor(0)==5);
    disk.clear(); energyHistoryBegin();
    energyRecordDelta(0,55); assert(energySaveTodayCheckpoint(message));
    failRemove=true; assert(!energyWipeHistory(message));
    assert(energyTodayWhFor(0)==55);
    failRemove=false;
    disk[ENERGY_HISTORY_RESTORE_FILE]={};
    assert(energyRestoreUploadFinish(message));
    energyHistoryBegin(); assert(energyTodayWhFor(0)==0 && energyLifetimeWhFor(0)==0);
}
'''
with tempfile.TemporaryDirectory() as temp:
    cpp = Path(temp) / "check.cpp"
    cpp.write_text(code, encoding="utf8")
    binary = Path(temp) / "check"
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
