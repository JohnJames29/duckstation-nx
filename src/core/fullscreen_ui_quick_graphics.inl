// SPDX-License-Identifier: GPL-3.0-or-later
namespace FullscreenUI {
struct NXGraphicsPreset {
  const char* name;
  unsigned scale;
  GPUTextureFilter filter;
  bool pgxp, wide, crt, true_color;
};
static constexpr NXGraphicsPreset s_nx_presets[]={
  {"Original PS1",1,GPUTextureFilter::Nearest,false,false,false,false},
  {"Enhanced HD",2,GPUTextureFilter::Bilinear,true,false,false,true},
  {"Modern Widescreen",2,GPUTextureFilter::Bilinear,true,true,false,true},
  {"Classic CRT",1,GPUTextureFilter::Nearest,false,false,true,false},
  {"Battery Saver",1,GPUTextureFilter::Nearest,false,false,false,true},
  {"Maximum Quality",3,GPUTextureFilter::Bilinear,true,false,false,true}
};

static void DrawNXGraphicsPresets(SettingsInterface* bsi)
{
  if(!MenuButton("Graphics preset",IsEditingGameSettings(bsi) ? "Preview changes for this game." : "Preview changes to global graphics settings."))return;
  ImGuiFullscreen::ChoiceDialogOptions options;
  for(const auto& p:s_nx_presets)options.emplace_back(p.name,false);
  options.emplace_back("Custom (keep current settings)",false);
  OpenChoiceDialog("Graphics presets",false,std::move(options),[per_game=IsEditingGameSettings(bsi)](s32 i,const std::string&,bool) {
    CloseChoiceDialog();
    if(i<0 || static_cast<size_t>(i)>=std::size(s_nx_presets))return;
    const auto p=s_nx_presets[i];
    auto description=fmt::format("{} settings\n{}× internal resolution, {} filtering, {} aspect ratio.\nPGXP {}, widescreen hack {}, true color {} and post-processing {}.{}",
      per_game?"Per-game":"Global",p.scale,Settings::GetTextureFilterDisplayName(p.filter),p.wide?"16:9":"4:3",
      p.pgxp?"on":"off",p.wide?"on":"off",p.true_color?"on":"off",p.crt?"on":"off",
      p.crt?" Adds CRT-Lottes to this scope's shader chain if needed.":"");
    if(p.wide)description+=" Game database compatibility overrides still apply.";
    ImGuiFullscreen::OpenConfirmMessageDialog(p.name,std::move(description),[per_game,p](bool apply) {
      if(!apply || (per_game && !s_game_settings_interface))return;
      SettingsInterface* dest=GetEditingSettingsInterface(per_game);
      if(p.crt) {
        bool found=false;
        for(u32 j=0;j<PostProcessing::Config::GetStageCount(*dest);++j)
          found|=PostProcessing::Config::GetStageShaderName(*dest,j)=="crt-lottes";
        if(!found) {
          Error error;
          if(!PostProcessing::Config::AddStage(*dest,"crt-lottes",&error)) {
            ImGuiFullscreen::OpenInfoMessageDialog("Classic CRT",error.GetDescription());return;
          }
        }
        PopulatePostProcessingChain(dest);
      }
      dest->SetUIntValue("GPU","ResolutionScale",p.scale);
      dest->SetStringValue("GPU","TextureFilter",Settings::GetTextureFilterName(p.filter));
      dest->SetBoolValue("GPU","PGXPEnable",p.pgxp);
      dest->SetBoolValue("GPU","TrueColor",p.true_color);
      dest->SetBoolValue("GPU","WidescreenHack",p.wide);
      dest->SetStringValue("Display","AspectRatio",Settings::GetDisplayAspectRatioName(p.wide?DisplayAspectRatio::R16_9:DisplayAspectRatio::R4_3));
      dest->SetBoolValue("Display","PostProcessing",p.crt);
      SetSettingsChanged(dest);
    });
  });
}
static void DrawNXQuickGraphics(SettingsInterface* bsi)
{
  DrawIntRangeSetting(bsi,"Internal resolution","Internal VRAM multiplier.","GPU","ResolutionScale",1,1,GPU::MAX_RESOLUTION_SCALE,"%dx");
  DrawEnumSetting(bsi,"Aspect ratio","Display aspect ratio.","Display","AspectRatio",Settings::DEFAULT_DISPLAY_ASPECT_RATIO,
    &Settings::ParseDisplayAspectRatio,&Settings::GetDisplayAspectRatioName,&Settings::GetDisplayAspectRatioDisplayName,DisplayAspectRatio::Count);
  DrawEnumSetting(bsi,"Scaling","Includes nearest integer scaling.","Display","Scaling",Settings::DEFAULT_DISPLAY_SCALING,
    &Settings::ParseDisplayScaling,&Settings::GetDisplayScalingName,&Settings::GetDisplayScalingDisplayName,DisplayScalingMode::Count);
  DrawToggleSetting(bsi,"Widescreen hack","Expand 3D geometry in compatible games.","GPU","WidescreenHack",false);
  DrawToggleSetting(bsi,"PGXP geometry correction","Improve polygon stability.","GPU","PGXPEnable",false);
  DrawEnumSetting(bsi,"Texture filtering","Filtering for magnified 3D textures.","GPU","TextureFilter",Settings::DEFAULT_GPU_TEXTURE_FILTER,
    &Settings::ParseTextureFilterName,&Settings::GetTextureFilterName,&Settings::GetTextureFilterDisplayName,GPUTextureFilter::Count);
  DrawToggleSetting(bsi,"Post-processing","Enable the configured shader chain.","Display","PostProcessing",false);
  if(MenuButton("Shader settings","Edit the post-processing chain.")) {s_settings_page=SettingsPage::PostProcessing;QueueResetFocus();}
  if(MenuButton("All graphics settings","Open the complete graphics and display settings.")) {s_nx_quick_graphics=false;QueueResetFocus();}
}
}
