// SPDX-License-Identifier: GPL-3.0-or-later
#include "switch_startup.h"
#include "switch_runtime.h"
#include "log.h"
#include "scmversion/scmversion.h"
#include <switch.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace SwitchStartup {
namespace {
FsFile s_log{}, s_fault{};
bool s_log_open, s_fault_open, s_sink, s_first_frame, s_frontend_test;
Mutex s_lock;
uint64_t s_offset, s_started;
char s_path[272], s_stage[96]="libnx-services", s_build_id[65];
constexpr uint64_t MAX_LOG_SIZE=256*1024;
void Write(const char* text, size_t size)
{
  mutexLock(&s_lock);
  if(s_log_open && size<=MAX_LOG_SIZE && s_offset<=MAX_LOG_SIZE-size) {
    if(R_SUCCEEDED(fsFileWrite(&s_log,s_offset,text,size,FsWriteOption_Flush))) s_offset+=size;
  }
  mutexUnlock(&s_lock);
}
void LogCallback(void*,const char* channel,const char*,LOGLEVEL level,std::string_view message)
{
  // Persist errors/warnings only; no per-frame SD logging.
  if(level<=LOGLEVEL_WARNING)
    Detail("%s: %.*s",channel,static_cast<int>(std::min<size_t>(message.size(),700)),message.data());
}
bool ReadableFrame(uint64_t fp)
{
  if(!fp || (fp&15)) return false;
  MemoryInfo info{}; uint32_t page=0;
  return R_SUCCEEDED(svcQueryMemory(&info,&page,fp)) && (info.perm&Perm_R) &&
    fp>=info.addr && info.size>=16 && fp-info.addr<=info.size-16;
}
}
void Begin()
{
  s_started=armGetSystemTick();
  const auto* image=reinterpret_cast<const unsigned char*>(SwitchRuntime::GetImageBase());
  if(std::memcmp(image+0x10,"NRO0",4)==0) {
    constexpr char digits[]="0123456789abcdef";
    for(unsigned i=0;i<32;i++) {
      s_build_id[i*2]=digits[image[0x40+i]>>4];
      s_build_id[i*2+1]=digits[image[0x40+i]&15];
    }
  }
  FsFileSystem* fs=fsdevGetDeviceFileSystem("sdmc");
  if(!fs) return; // FS is not available before libnx's default service init.
  // Raw libnx filesystem IPC transfers FS_MAX_PATH bytes, not strlen(path).
  // Keep every path buffer fully mapped and zero initialized.
  char path[FS_MAX_PATH] = {};
  for(const char* directory : {"/switch", "/switch/duckstation-nx", "/switch/duckstation-nx/diagnostics"}) {
    std::snprintf(path,sizeof(path),"%s",directory);
    fsFsCreateDirectory(fs,path);
  }
  std::snprintf(path,sizeof(path),"/switch/duckstation-nx/diagnostics/startup-%016llx.log",
                static_cast<unsigned long long>(s_started));
  if(R_SUCCEEDED(fsFsCreateFile(fs,path,0,0)))
    s_log_open=R_SUCCEEDED(fsFsOpenFile(fs,path,FsOpenMode_Write|FsOpenMode_Append,&s_log));
  std::snprintf(s_path,sizeof(s_path),"sdmc:%s",path);
  std::snprintf(path,sizeof(path),"/switch/duckstation-nx/diagnostics/fault-%016llx.log",
                static_cast<unsigned long long>(s_started));
  if(R_SUCCEEDED(fsFsCreateFile(fs,path,0,0)))
    s_fault_open=R_SUCCEEDED(fsFsOpenFile(fs,path,FsOpenMode_Write|FsOpenMode_Append,&s_fault));
  Detail("DuckStation Switch modernization preview 1 revision=%s base=%p",g_scm_hash_str,static_cast<const void*>(image));
  Detail("build_id=%s",s_build_id);
  Detail("default libnx services completed; applet_type=%u operation_mode=%u hos=0x%08x own_process=0x%x heap_override=%llu",
    static_cast<unsigned>(appletGetAppletType()),static_cast<unsigned>(appletGetOperationMode()),
    hosversionGet(),envGetOwnProcessHandle(),static_cast<unsigned long long>(envGetHeapOverrideSize()));
  uint64_t total=0,used=0;
  const Result a=svcGetInfo(&total,InfoType_TotalMemorySize,CUR_PROCESS_HANDLE,0);
  const Result b=svcGetInfo(&used,InfoType_UsedMemorySize,CUR_PROCESS_HANDLE,0);
  Detail("process_memory total=%llu used=%llu results=0x%x,0x%x",
    static_cast<unsigned long long>(total),static_cast<unsigned long long>(used),a,b);
}
void Detail(const char* format,...)
{
  char buffer[1024];
  const int prefix=std::snprintf(buffer,sizeof(buffer),"[%llu ms] ",
    static_cast<unsigned long long>((armGetSystemTick()-s_started)/19200));
  va_list args; va_start(args,format);
  std::vsnprintf(buffer+prefix,sizeof(buffer)-prefix-2,format,args); va_end(args);
  const size_t len=std::strlen(buffer);buffer[len]='\n';buffer[len+1]=0;
  Write(buffer,len+1);
}
void Stage(const char* stage)
{
  // Stage is only changed by startup on main, then by CPU thread after start.
  std::snprintf(s_stage,sizeof(s_stage),"%s",stage);
  Detail("stage=%s",stage);
}
const char* LogPath() { return s_log_open?s_path:"SD startup log unavailable"; }
void SetFrontendTest(bool enabled) { s_frontend_test=enabled; }
bool IsFrontendTest() { return s_frontend_test; }
void InstallLogSink() { if(!s_sink) {Log::RegisterCallback(LogCallback,nullptr);s_sink=true;} }
void FirstFrame() { if(!s_first_frame) {s_first_frame=true;Stage("first-frame-presented");} }
void ReportClockRates()
{
  const Result result = clkrstInitialize();
  if (R_FAILED(result))
  {
    Detail("clock query unavailable rc=0x%x", result);
    return;
  }
  for (const auto module : {PcvModuleId_CpuBus, PcvModuleId_GPU, PcvModuleId_EMC})
  {
    ClkrstSession session{};
    u32 rate = 0;
    Result rc = clkrstOpenSession(&session, module, 3);
    if (R_SUCCEEDED(rc))
    {
      rc = clkrstGetClockRate(&session, &rate);
      clkrstCloseSession(&session);
    }
    Detail("clock module=0x%x hz=%u rc=0x%x", static_cast<u32>(module), rate, rc);
  }
  clkrstExit();
}
bool HasPresentedFirstFrame() { return s_first_frame; }
void End()
{
  if(!s_log_open && !s_fault_open && !s_sink) return;
  if(s_sink) {Log::UnregisterCallback(LogCallback,nullptr);s_sink=false;}
  Detail("exit; first_frame_presented=%u",s_first_frame?1:0);
  if(s_log_open) {fsFileClose(&s_log);s_log_open=false;}
  if(s_fault_open) {fsFileClose(&s_fault);s_fault_open=false;}
}
void RecordFault(uint32_t reason,uint64_t pc,uint64_t lr,uint64_t sp,uint64_t fp,uint64_t far,uint32_t esr)
{
  // Separate pre-opened handle: no normal logger mutex, heap allocation, or
  // unchecked stack dereferences while preserving the ORIGINAL exception PC.
  char buffer[4096];
  const uint64_t base=SwitchRuntime::GetImageBase();
  size_t len=std::snprintf(buffer,sizeof(buffer),
    "revision=%s\nbuild_id=%s\nstage=%s\nbase=%016llx\nreason=0x%x\nPC=%016llx offset=%016llx\nLR=%016llx offset=%016llx\nSP=%016llx FP=%016llx FAR=%016llx ESR=%08x\n",
    g_scm_hash_str,s_build_id,s_stage,static_cast<unsigned long long>(base),reason,
    static_cast<unsigned long long>(pc),static_cast<unsigned long long>(pc-base),
    static_cast<unsigned long long>(lr),static_cast<unsigned long long>(lr-base),
    static_cast<unsigned long long>(sp),static_cast<unsigned long long>(fp),static_cast<unsigned long long>(far),esr);
  for(unsigned i=0;i<24 && ReadableFrame(fp) && len<sizeof(buffer)-100;i++) {
    const auto* frame=reinterpret_cast<const uint64_t*>(fp);
    const uint64_t next=frame[0],ret=frame[1];
    len+=std::snprintf(buffer+len,sizeof(buffer)-len,"return[%u]=%016llx offset=%016llx\n",i,
       static_cast<unsigned long long>(ret),static_cast<unsigned long long>(ret-base));
    if(next<=fp) break;
    fp=next;
  }
  if(s_fault_open) fsFileWrite(&s_fault,0,buffer,len,FsWriteOption_Flush);
  svcOutputDebugString(buffer,len);
}
}
