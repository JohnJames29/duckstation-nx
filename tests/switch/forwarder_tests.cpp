// SPDX-License-Identifier: GPL-3.0-or-later
// Actual package builder and install transaction; in-memory NCM/NS, real host files.
#include "../../dep/switch-forwarder/forwarder.cpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <iostream>
#include <dlfcn.h>
static unsigned checks;
#define CHECK(x) do { ++checks; if(!(x)) throw std::runtime_error(#x); } while(0)
using Bytes=std::vector<u8>;
static std::map<std::string,Bytes> contents, placeholders;
static std::map<u64,Bytes> metadata;
static std::map<u64,FwdContentStorageRecord> records;
static int fail_push, fail_commit, fail_write, deletes;
static u64 placeholder_counter;
static std::string id(const void* p) { return std::string(static_cast<const char*>(p),16); }
void sha256CalculateHash(void* dst,const void* src,size_t n) {
  using Fn=unsigned char*(*)(const unsigned char*,size_t,unsigned char*);
  static auto fn=reinterpret_cast<Fn>(dlsym(dlopen("msys-crypto-3.dll",RTLD_NOW),"SHA256"));
  CHECK(fn); fn(static_cast<const u8*>(src),n,static_cast<u8*>(dst));
}
// Header encryption is intentionally transparent: structural tests inspect the
// plaintext header. libnx AES/Horizon crypto are outside this host test's scope.
void aes128XtsContextCreate(Aes128XtsContext*,const void*,const void*,bool) {}
void aes128XtsContextResetSector(Aes128XtsContext*,u64,bool) {}
size_t aes128XtsEncrypt(Aes128XtsContext*,void* dst,const void* src,size_t n) { memmove(dst,src,n);return n; }
Result splInitialize(){return 0;} void splExit(){}
Result splGetConfig(SplConfigItem,u64* v){*v=u64(MAKEHOSVERSION(1,8,0))<<40;return 0;}
Result splCryptoInitialize(){return 0;}void splCryptoExit(){}
Result splCryptoGenerateAesKek(const void*,u32,u32,void* dst){memset(dst,0,16);return 0;}
Result splCryptoGenerateAesKey(const void*,const void*,void* dst){memset(dst,0,16);return 0;}
Result nsInitialize(){return 0;}void nsExit(){}void serviceClose(Service*){}
Result nsGetApplicationManagerInterface(Service*){return 0;}
Service* nsGetServiceSession_ApplicationManagerInterface(){static Service s;return &s;}
bool hosversionAtLeast(int,int,int){return true;}
int fsdevCommitDevice(const char*){return 0;}
Result ncmInitialize(){return 0;}void ncmExit(){}
Result ncmOpenContentStorage(NcmContentStorage*,NcmStorageId){return 0;}
Result ncmOpenContentMetaDatabase(NcmContentMetaDatabase*,NcmStorageId){return 0;}
void ncmContentStorageClose(NcmContentStorage*){}void ncmContentMetaDatabaseClose(NcmContentMetaDatabase*){}
Result ncmContentStorageHas(NcmContentStorage*,bool* out,const NcmContentId* k){*out=contents.contains(id(k));return 0;}
Result ncmContentStorageGetSizeFromContentId(NcmContentStorage*,s64* out,const NcmContentId* k){if(!contents.contains(id(k)))return 1;*out=contents.at(id(k)).size();return 0;}
Result ncmContentStorageGeneratePlaceHolderId(NcmContentStorage*,NcmPlaceHolderId* k){memset(k,0,16);memcpy(k,&++placeholder_counter,8);return 0;}
Result ncmContentStorageCreatePlaceHolder(NcmContentStorage*,const NcmContentId*,const NcmPlaceHolderId* k,s64 size){placeholders[id(k)].resize(size);return 0;}
Result ncmContentStorageDeletePlaceHolder(NcmContentStorage*,const NcmPlaceHolderId* k){placeholders.erase(id(k));return 0;}
Result ncmContentStorageWritePlaceHolder(NcmContentStorage*,const NcmPlaceHolderId* k,u64 off,const void* data,size_t n){if(fail_write){--fail_write;return 1;}auto& b=placeholders.at(id(k));CHECK(off+n<=b.size());memcpy(b.data()+off,data,n);return 0;}
Result ncmContentStorageFlushPlaceHolder(NcmContentStorage*){return 0;}
Result ncmContentStorageRegister(NcmContentStorage*,const NcmContentId* c,const NcmPlaceHolderId* p){contents[id(c)]=placeholders.at(id(p));placeholders.erase(id(p));return 0;}
Result ncmContentStorageDelete(NcmContentStorage*,const NcmContentId* k){contents.erase(id(k));return 0;}
Result ncmContentMetaDatabaseHas(NcmContentMetaDatabase*,bool* out,const NcmContentMetaKey* k){*out=metadata.contains(k->id);return 0;}
Result ncmContentMetaDatabaseGetSize(NcmContentMetaDatabase*,u64* out,const NcmContentMetaKey* k){if(!metadata.contains(k->id))return 1;*out=metadata.at(k->id).size();return 0;}
Result ncmContentMetaDatabaseGet(NcmContentMetaDatabase*,const NcmContentMetaKey* k,u64* out,void* dst,u64 size){if(!metadata.contains(k->id))return 1;auto& b=metadata.at(k->id);CHECK(size>=b.size());*out=b.size();memcpy(dst,b.data(),b.size());return 0;}
Result ncmContentMetaDatabaseSet(NcmContentMetaDatabase*,const NcmContentMetaKey* k,const void* src,u64 n){metadata[k->id]=Bytes(static_cast<const u8*>(src),static_cast<const u8*>(src)+n);return 0;}
Result ncmContentMetaDatabaseRemove(NcmContentMetaDatabase*,const NcmContentMetaKey* k){metadata.erase(k->id);return 0;}
Result ncmContentMetaDatabaseCommit(NcmContentMetaDatabase*){if(fail_commit){--fail_commit;return 1;}return 0;}
static std::vector<NcmContentInfo> infos(const Bytes& b){NcmContentMetaHeader h;memcpy(&h,b.data(),sizeof(h));CHECK(h.content_meta_count==0);const size_t off=sizeof(h)+h.extended_header_size;CHECK(off+h.content_count*sizeof(NcmContentInfo)==b.size());std::vector<NcmContentInfo> v(h.content_count);memcpy(v.data(),b.data()+off,v.size()*sizeof(v[0]));return v;}
Result ncmContentMetaDatabaseListContentInfo(NcmContentMetaDatabase*,s32* out,NcmContentInfo* dst,s32 count,const NcmContentMetaKey* k,s32 off){auto v=infos(metadata.at(k->id));*out=std::min<s32>(count,v.size()-off);memcpy(dst,v.data()+off,*out*sizeof(*dst));return 0;}
Result ncmContentMetaDatabaseLookupOrphanContent(NcmContentMetaDatabase*,bool* out,const NcmContentId* ids,s32 count){for(int i=0;i<count;i++){out[i]=true;for(auto& [k,b]:metadata)for(auto& c:infos(b))if(id(&c.content_id)==id(ids+i))out[i]=false;}return 0;}
Result nsDeleteApplicationEntity(u64 tid){++deletes;if(records.contains(tid)&&metadata.contains(tid)){for(auto& c:infos(metadata.at(tid)))contents.erase(id(&c.content_id));metadata.erase(tid);}return 0;}
Result nsDeleteApplicationCompletely(u64 tid){nsDeleteApplicationEntity(tid);records.erase(tid);return 0;}
Result mockDispatch(int cmd,const void* in,size_t n,MockDispatchParams p){if(cmd==404)return 0;CHECK(cmd==16&&n==16);if(fail_push){--fail_push;return 1;}u64 tid;memcpy(&tid,static_cast<const u8*>(in)+8,8);CHECK(p.buffers[0].size==sizeof(FwdContentStorageRecord));memcpy(&records[tid],p.buffers[0].data,sizeof(FwdContentStorageRecord));return 0;}
static Bytes read(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);CHECK(f.good());return Bytes(std::istreambuf_iterator<char>(f),{});}
int main(int argc,char** argv){
  CHECK(argc==4);auto resources=std::filesystem::absolute(argv[1]);auto fwd=std::filesystem::absolute(argv[2]);auto run=std::filesystem::absolute(argv[3]);
  std::filesystem::current_path(run);std::filesystem::create_directories("sdmc:/switch/duckstation-nx");std::ofstream("sdmc:/switch/duckstation-nx/duckstation.nro")<<"fixture";
  auto nso=read(fwd/"hbl.nso"),npdm=read(fwd/"hbl.npdm"),raw=read(fwd/"default.nacp"),icon=read(resources/"duckstation-home-icon.jpg");
  NacpStruct nacp{};CHECK(raw.size()==sizeof(nacp));memcpy(&nacp,raw.data(),sizeof(nacp));
  ForwarderStage stage;std::string key(64,'a');
  auto install=[&](std::string title){return install_forwarder(key,title,"Test author",false,nso,npdm,nacp,icon,stage);};
  CHECK(install("Original Title")==0);CHECK(metadata.size()==1&&records.size()==1&&contents.size()==3);
  u64 tid=metadata.begin()->first;auto old=metadata.at(tid);auto original_program=infos(old)[1].content_id;
  CHECK(install("Pink Panther — édition personnalisée")==0);
  CHECK(metadata.size()==1&&records.size()==1&&contents.size()==3&&deletes==0);
  CHECK(id(&infos(metadata.at(tid))[1].content_id)==id(&original_program));
  CHECK(metadata.at(tid)!=old);
  for(const auto& c:infos(metadata.at(tid)))CHECK(contents.contains(id(&c.content_id)));
  auto stable_metadata=metadata; auto stable_contents=contents;
  for(int* fault:{&fail_push,&fail_commit,&fail_write}){*fault=1;CHECK(install("Failed rename")!=0);CHECK(metadata==stable_metadata&&contents==stable_contents);CHECK(placeholders.empty());}
  CHECK(install("Pink Panther — édition personnalisée")==0);CHECK(metadata==stable_metadata&&contents==stable_contents);
  // Export real generated structures for independent NCA/PFS0/RomFS/CNMT inspection.
  std::ofstream db("metadata.bin",std::ios::binary);db.write(reinterpret_cast<const char*>(metadata.at(tid).data()),metadata.at(tid).size());db.close();
  for(const auto& c:infos(metadata.at(tid))){auto& b=contents.at(id(&c.content_id));std::ofstream f(std::to_string(c.content_type)+".nca",std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());}
  std::cout<<"PASS forwarder transaction "<<checks<<" checks; outputs="<<run<<"\n";
}
