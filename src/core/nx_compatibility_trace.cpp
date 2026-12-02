// SPDX-License-Identifier: GPL-3.0-or-later
#include "nx_compatibility.h"
#include "fmt/format.h"
#include "rc_runtime_types.h"
#include "rapidjson/document.h"
#include <algorithm>
#include <charconv>
#include <vector>

namespace NXCompatibility {
namespace {
// Each column contains the values of one captured RAM byte over an ordered sequence of frames.
using Columns = std::map<u32,std::vector<u8>>;
struct Scene { Columns reference, target; size_t frames=0; int expected=-1; };

bool ReadColumns(const rapidjson::Value& value, Columns& columns, size_t& frames)
{
  if (!value.IsObject() || value.MemberCount()==0 || value.MemberCount()>4096) return false;
  for (auto it=value.MemberBegin();it!=value.MemberEnd();++it) {
    u32 address;
    const char* end=it->name.GetString()+it->name.GetStringLength();
    const auto parsed=std::from_chars(it->name.GetString(),end,address,16);
    if (parsed.ec!=std::errc{} || parsed.ptr!=end || address>=0x200000 || !it->value.IsArray()) return false;
    if (!frames) frames=it->value.Size();
    if (frames<2 || frames>8192 || it->value.Size()!=frames || columns.contains(address)) return false;
    auto& bytes=columns[address];
    for(const auto& v:it->value.GetArray()) {
      if(!v.IsUint() || v.GetUint()>255) return false;
      bytes.push_back(static_cast<u8>(v.GetUint()));
    }
  }
  return true;
}

struct Frame { const Columns& columns; size_t index; bool valid=true; };
uint32_t RC_CCONV Peek(uint32_t address,uint32_t bytes,void* userdata)
{
  auto& f=*static_cast<Frame*>(userdata);
  const auto it=f.columns.find(address);
  if(bytes!=1 || it==f.columns.end()) {f.valid=false;return 0;}
  return it->second[f.index];
}

bool Replay(const std::string& condition,const Columns& columns,const Scene& scene)
{
  const int size=rc_trigger_size(condition.c_str());
  if(size<=0 || size>1024*1024)return false;
  std::vector<u64> buffer((size+7)/8);
  auto* trigger=rc_parse_trigger(buffer.data(),condition.c_str(),nullptr,0);
  if(!trigger)return false;
  for(size_t i=0;i<scene.frames;++i) {
    Frame frame{columns,i};
    const bool fired=rc_evaluate_trigger(trigger,Peek,&frame,nullptr)==RC_TRIGGER_STATE_TRIGGERED;
    if(!frame.valid || fired!=(scene.expected==static_cast<int>(i)))return false;
    if(fired)return true;
  }
  return scene.expected<0;
}
}

// Proposes replacements for direct byte operands with unique observed trajectories.
// An independently labelled positive and negative scene must both replay in rcheevos.
std::optional<std::string> SuggestCondition(std::string_view condition,std::string_view trace)
{
  rapidjson::Document doc;
  if(trace.empty() || trace.size()>8*1024*1024 || condition.empty() || condition.size()>4096 ||
     doc.Parse(trace.data(),trace.size()).HasParseError() || !doc.IsArray() || doc.Size()<2 || doc.Size()>32)return {};
  std::vector<Scene> scenes;
  bool positive=false, negative=false;
  for(const auto& item:doc.GetArray()) {
    if(!item.IsObject() || !item.HasMember("reference") || !item.HasMember("target") ||
       !item.HasMember("unlock_frame") || !item["unlock_frame"].IsInt())return {};
    Scene scene;scene.expected=item["unlock_frame"].GetInt();
    if(!ReadColumns(item["reference"],scene.reference,scene.frames) || !ReadColumns(item["target"],scene.target,scene.frames) ||
       scene.expected < -1 || scene.expected>=static_cast<int>(scene.frames))return {};
    positive|=scene.expected>=0;negative|=scene.expected==-1;
    scenes.push_back(std::move(scene));
  }
  if(!positive || !negative)return {};
  const std::string original(condition);
  std::string proposal;
  for(size_t cursor=0;;) {
    const auto pos=condition.find("0x",cursor);
    const auto literal=condition.substr(cursor,pos==condition.npos?condition.npos:pos-cursor);
    // Only direct byte comparisons, boolean groups and constant integer operands.
    if(literal.find_first_not_of("0123456789_=<>!S")!=literal.npos)return {};
    proposal.append(literal);
    if(pos==condition.npos)break;
    if(!condition.substr(pos).starts_with("0xH"))return {};
    u32 address;
    const char* begin=condition.data()+pos+3;
    const auto n=std::from_chars(begin,condition.data()+condition.size(),address,16);
    if(n.ec!=std::errc{} || n.ptr==begin)return {};
    cursor=n.ptr-condition.data();
    std::optional<u32> mapped;
    for(const auto& [candidate,values]:scenes.front().target) {
      bool match=true, varied=false;
      for(const auto& scene:scenes) {
        auto src=scene.reference.find(address),dst=scene.target.find(candidate);
        if(src==scene.reference.end() || dst==scene.target.end() || src->second!=dst->second) {match=false;break;}
        varied |= std::adjacent_find(src->second.begin(),src->second.end(),std::not_equal_to<>())!=src->second.end();
      }
      if(match && varied) {
        if(mapped)return {};
        mapped=candidate;
      }
    }
    if(!mapped)return {};
    proposal+=fmt::format("0xH{:06X}",*mapped);
  }
  for(const auto& scene:scenes)
    if(!Replay(original,scene.reference,scene) || !Replay(proposal,scene.target,scene))return {};
  return proposal;
}
}
