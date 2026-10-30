// Host service boundary for the real forwarder builder/transaction. No console IPC.
#pragma once
#include <switch/types.h>
#include <switch/result.h>
#include <switch/nacp.h>
#include <switch/services/ncm_types.h>
#include <switch/crypto/aes_xts.h>
#include "romfs-types.h"
struct Service {};
struct NcmContentStorage { Service s; };
struct NcmContentMetaDatabase { Service s; };
struct FsRightsId { u8 data[16]; };
#include "ncm-prototypes.h"
#define FS_MAX_PATH 0x301
#define MAKEHOSVERSION(a,b,c) (((a)<<16)|((b)<<8)|(c))
enum SplConfigItem { TestConfig = 65000 };
Result splInitialize(); void splExit(); Result splGetConfig(SplConfigItem,u64*);
Result splCryptoInitialize(); void splCryptoExit();
Result splCryptoGenerateAesKek(const void*,u32,u32,void*);
Result splCryptoGenerateAesKey(const void*,const void*,void*);
Result nsInitialize(); void nsExit();
Result nsGetApplicationManagerInterface(Service*);
Service* nsGetServiceSession_ApplicationManagerInterface();
Result nsDeleteApplicationEntity(u64); Result nsDeleteApplicationCompletely(u64);
void serviceClose(Service*); bool hosversionAtLeast(int,int,int);
int fsdevCommitDevice(const char*);
constexpr int SfBufferAttr_HipcMapAlias=1, SfBufferAttr_In=2;
struct MockDispatchParams { int buffer_attrs[1]{}; struct { const void* data; size_t size; } buffers[1]{}; };
Result mockDispatch(int,const void*,size_t,MockDispatchParams);
#define serviceDispatchIn(s,cmd,in,...) mockDispatch(cmd,&in,sizeof(in),MockDispatchParams{__VA_ARGS__})
