#include "platform_misc.h"
#include "switch_ui_audio.h"
#include <cstring>

namespace PlatformMisc {

// we can technically suspend the screen saver on Switch
// but I think it works perfectly fine for games
void SuspendScreensaver()
{}

void ResumeScreensaver()
{}

bool PlaySoundAsync(const char* path)
{
  if (!path || !path[0])
    return false;
  if (std::strstr(path, "unlock"))
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Trophy);
  else if (std::strstr(path, "lbsubmit"))
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
  else
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
  return true;
}

} // namespace PlatformMisc
