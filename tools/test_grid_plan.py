"""Run the grid operation with a fake inverter and backup store."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / "GRID_PROFILE.ino").read_text(encoding="utf8")
code = r"""
#include <cassert>
#include <cmath>
using std::isfinite;
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstddef>
size_t strlcpy(char *p,const char *s,size_t n){return snprintf(p,n,"%s",s);}
""" + src[src.index("struct GridProtectionValue"):src.index("static void gridSetStatus")]
code += src[src.index("static void gridAdd"):src.index("static uint32_t gridReadBE")]
code += r"""
int writes=0, backups=0;
bool backupOK=true, readOK=true;
GridProtectionSnapshot live;
void gridSetStatus(const char*) {}
void delay(int) {}
bool gridEncode(int,const char*,float,uint8_t*,size_t&){return true;}
float gridTolerance(const char*){return 0.01f;}
bool gridSafeValue(const char*,float v){return v>0;}
bool gridSaveBackup(int,const GridProtectionSnapshot&,bool){++backups;return backupOK;}
bool gridApplyValue(int,const char *s,float v){++writes;gridAdd(live,s,v);return true;}
bool gridReadProtection(int,GridProtectionSnapshot &out){out=live;return readOK;}
""" + src[src.index("static bool gridExecute"):src.index("static bool gridApplyUploadedProfile")]
code += r"""
int main(){
 GridProtectionSnapshot plan;
 assert(gridPlanPoint(plan,"AA",2));
 assert(!gridPlanPoint(plan,"AA",3));
 assert(!gridExecute(0,live,plan,false) && !writes && !backups);
 gridAdd(live,"AA",1);
 backupOK=false;
 assert(!gridExecute(0,live,plan,false) && !writes);
 backupOK=true;
 assert(gridExecute(0,live,plan,false) && writes==1);
 assert(gridExecute(0,live,plan,false) && writes==1 && backups==2);
 readOK=false;
 plan.values[0].value=3;
 assert(!gridExecute(0,live,plan,true));
 plan.count=36;
 assert(!gridPlanPoint(plan,"BB",1));
}
"""
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "grid"
    subprocess.run(["g++","-std=c++17","-x","c++","-","-o",str(binary)],input=code,text=True,check=True)
    subprocess.run([str(binary)],check=True)
