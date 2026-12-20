"""Run the command handoff with competing producers and a distinct consumer."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "OPERATION.h").read_text()
jobs = set(re.findall(r"\w+", source.split("enum class Job {")[1].split("}")[0]))
assert jobs == set(re.findall(r"case Job::(\w+)", (root / "HELPERS.ino").read_text()))
console = (root / "AA_CONSOLE.ino").read_text()
assert 'submit(Job::RebootInverter, consoleSlot(cmd + 16))' in console
serial = (root / "SERIAL.ino").read_text()
assert 'used + 1 < sizeof(InputBuffer_Serial)' in serial and 'if (truncated)' in serial
assert 'operations.submit(Job::RebootInverter,consoleSlot(InputBuffer_Serial+19))' in serial
page = (root / "AAA_INVERTERS_UI.h").read_text()
assert page.count('/inverter/pair?') == 1 and "probe=1" not in page
assert "iKeuze" not in (root / "AAA_INVERTERS.ino").read_text()
code = r"""
#include <cassert>
#include <thread>
int inverterCount=2, pendingPairInverter=-1, lastPairInverter=-1;
bool lastPairSucceeded=true;
struct {char invSerial[13];} Inv_Prop[2]={{"111111111111"},{"222222222222"}};
#include "OPERATION.h"
int main(){
  Operation op;
  assert(consoleSlot("")==-1 && consoleSlot("abc")==-1 && consoleSlot("11;")==-1);
  assert(!operations.submit(Job::RebootInverter,-1) && !operations.busy());
  assert(operations.submit(Job::RebootInverter, consoleSlot("1;")));
  assert(!operations.submit(Job::Poll,0));
  assert(operations.claim(op) && op.slot==1 && op.job==Job::RebootInverter);
  assert(!operations.claim(op) && !RosterEdit{}.acquired);
  assert(Operations::current(op));
  Inv_Prop[1].invSerial[0]='9';
  assert(!Operations::current(op));
  operations.finish();
  assert(operations.submit(Job::Pair,0) && pendingPairInverter==0);
  assert(!operations.submit(Job::GridApply,1));
  assert(operations.claim(op) && op.job==Job::Pair && op.slot==0);
  operations.finish();
  char frame[]="10;ZBT=test";
  assert(operations.submit(Job::TestFrame,-1,0,frame));
  frame[0]='0';
  assert(operations.claim(op) && op.frame[0]=='1');
  operations.finish();
  for(int i=0;i<100;i++){
    bool a,b;
    std::thread first([&]{a=operations.submit(Job::Limit,0,220);});
    std::thread second([&]{b=operations.submit(Job::Limit,1,330);});
    first.join();second.join();
    assert(a!=b && operations.claim(op));
    assert(op.slot==(a?0:1) && op.watts==(a?220:330));
    operations.finish();
  }
  {
    StateLock lock(stateMutex);
    {
      PollWait wait(lock);
      std::thread other([]{
        StateLock snapshot(stateMutex,std::try_to_lock);
        assert(snapshot && pollWaiting && !RosterEdit{}.acquired);
      });
      other.join();
    }
    assert(lock.owns_lock() && !pollWaiting);
  }
  RosterEdit edit;
  assert(edit.acquired && !operations.submit(Job::GridRestore,1));
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "operations"
    subprocess.run(["g++", "-std=c++17", "-pthread", "-I", str(root), "-x", "c++", "-", "-o", exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
