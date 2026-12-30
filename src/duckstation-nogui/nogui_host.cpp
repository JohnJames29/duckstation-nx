// SPDX-FileCopyrightText: 2019-2024 Connor McLaughlin <stenzek@gmail.com>
// SPDX-License-Identifier: (GPL-3.0 OR CC-BY-NC-ND-4.0)

#include "nogui_host.h"
#include "nogui_platform.h"

#include "scmversion/scmversion.h"

#include "core/achievements.h"
#include "core/achievement_support.h"
#include "core/controller.h"
#include "core/fullscreen_ui.h"
#include "core/game_list.h"
#include "core/gpu.h"
#include "core/host.h"
#include "core/imgui_overlays.h"
#include "core/settings.h"
#include "core/system.h"

#include "util/gpu_device.h"
#include "util/imgui_fullscreen.h"
#include "util/imgui_manager.h"
#include "util/ini_settings_interface.h"
#include "util/input_manager.h"
#include "util/platform_misc.h"

#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"

#include "common/assert.h"
#include "common/byte_stream.h"
#include "common/crash_handler.h"
#include "common/error.h"
#include "common/file_system.h"
#include "common/log.h"
#include "common/path.h"
#include "common/string_util.h"
#include "common/threading.h"

#include <cinttypes>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <thread>

#ifdef __SWITCH__
#include <switch.h>
#include "util/switch_shortcuts.h"
#include "common/switch_startup.h"
#include "util/switch_input_source.h"
#endif

Log_SetChannel(NoGUIHost);

static constexpr u32 SETTINGS_VERSION = 3;
static constexpr auto CPU_THREAD_POLL_INTERVAL =
  std::chrono::milliseconds(8); // how often we'll poll controllers when paused

std::unique_ptr<NoGUIPlatform> g_nogui_window;

//////////////////////////////////////////////////////////////////////////
// Local function declarations
//////////////////////////////////////////////////////////////////////////
namespace NoGUIHost {

namespace {
class AsyncOpProgressCallback final : public BaseProgressCallback
{
public:
  AsyncOpProgressCallback(std::string name);
  ~AsyncOpProgressCallback() override;

  ALWAYS_INLINE const std::string& GetName() const { return m_name; }

  void PushState() override;
  void PopState() override;

  void SetCancellable(bool cancellable) override;
  void SetTitle(const char* title) override;
  void SetStatusText(const char* text) override;
  void SetProgressRange(u32 range) override;
  void SetProgressValue(u32 value) override;

  void DisplayError(const char* message) override;
  void DisplayWarning(const char* message) override;
  void DisplayInformation(const char* message) override;
  void DisplayDebugMessage(const char* message) override;

  void ModalError(const char* message) override;
  bool ModalConfirmation(const char* message) override;
  void ModalInformation(const char* message) override;

  void SetCancelled();
  bool IsCancelled() const override { return m_cancel_requested.load(std::memory_order_relaxed); }

private:
  void Redraw(bool force);

  std::string m_name;
  int m_last_progress_percent = -1;
  std::atomic_bool m_cancel_requested{false};
};
} // namespace

/// Starts the virtual machine.
static void StartSystem(SystemBootParameters params);

static bool ParseCommandLineParametersAndInitializeConfig(int argc, char* argv[],
                                                          std::optional<SystemBootParameters>& autoboot);
static void PrintCommandLineVersion();
static void PrintCommandLineHelp(const char* progname);
static bool InitializeConfig(std::string settings_filename);
static void InitializeEarlyConsole();
static void HookSignals();
static bool ShouldUsePortableMode();
static void SetAppRoot();
static void SetResourcesDirectory();
static void SetDataDirectory();
static bool SetCriticalFolders();
static void SetDefaultSettings(SettingsInterface& si, bool system, bool controller);
static std::string GetResourcePath(std::string_view name, bool allow_override);
static bool StartCPUThread();
static void StopCPUThread();
static void ProcessCPUThreadEvents(bool block);
static void CPUThreadEntryPoint();
static void CPUThreadMainLoop();
static std::unique_ptr<NoGUIPlatform> CreatePlatform();
static std::string GetWindowTitle(const std::string& game_title);
static void UpdateWindowTitle(const std::string& game_title);
static void CancelAsyncOp();
static void StartAsyncOp(std::function<void(ProgressCallback*)> callback);
static void AsyncOpThreadEntryPoint(std::function<void(ProgressCallback*)> callback);

//////////////////////////////////////////////////////////////////////////
// Local variable declarations
//////////////////////////////////////////////////////////////////////////
static std::unique_ptr<INISettingsInterface> s_base_settings_interface;
static bool s_batch_mode = false;
static bool s_is_fullscreen = false;
static bool s_was_paused_by_focus_loss = false;

static Threading::Thread s_cpu_thread;
static Threading::KernelSemaphore s_platform_window_updated;
static std::atomic_bool s_running{false};
static std::mutex s_cpu_thread_events_mutex;
static std::condition_variable s_cpu_thread_event_done;
static std::condition_variable s_cpu_thread_event_posted;
static std::deque<std::pair<std::function<void()>, bool>> s_cpu_thread_events;
static u32 s_blocking_cpu_events_pending = 0; // TODO: Token system would work better here.

static std::mutex s_async_op_mutex;
static std::thread s_async_op_thread;
static AsyncOpProgressCallback* s_async_op_progress = nullptr;
static std::atomic_bool s_cover_download_running{false};
static std::atomic_bool s_support_scan_running{false};
} // namespace NoGUIHost

#ifdef __SWITCH__
std::string switch_program_path;
#endif

//////////////////////////////////////////////////////////////////////////
// Initialization/Shutdown
//////////////////////////////////////////////////////////////////////////

bool NoGUIHost::SetCriticalFolders()
{
#ifdef __SWITCH__
  SwitchStartup::Stage("filesystem-paths");
#endif
  SetAppRoot();
  SetResourcesDirectory();
  SetDataDirectory();

  // logging of directories in case something goes wrong super early
  Log_DevPrintf("AppRoot Directory: %s", EmuFolders::AppRoot.c_str());
  Log_DevPrintf("DataRoot Directory: %s", EmuFolders::DataRoot.c_str());
  Log_DevPrintf("Resources Directory: %s", EmuFolders::Resources.c_str());
#ifdef __SWITCH__
  SwitchStartup::Detail("app=%s data=%s resources=%s",EmuFolders::AppRoot.c_str(),
                        EmuFolders::DataRoot.c_str(),EmuFolders::Resources.c_str());
#endif

  // Write crash dumps to the data directory, since that'll be accessible for certain.
  CrashHandler::SetWriteDirectory(EmuFolders::DataRoot);

  // the resources directory should exist, bail out if not
  if (!FileSystem::DirectoryExists(EmuFolders::Resources.c_str()))
  {
    g_nogui_window->ReportError("Error", "Resources directory is missing, your installation is incomplete.");
    return false;
  }

  return true;
}

bool NoGUIHost::ShouldUsePortableMode()
{
  // Check whether portable.ini exists in the program directory.
  return (FileSystem::FileExists(Path::Combine(EmuFolders::AppRoot, "portable.txt").c_str()) ||
          FileSystem::FileExists(Path::Combine(EmuFolders::AppRoot, "settings.ini").c_str()));
}

void NoGUIHost::SetAppRoot()
{
  const std::string program_path = FileSystem::GetProgramPath();
  Log_InfoPrintf("Program Path: %s", program_path.c_str());

  EmuFolders::AppRoot = Path::Canonicalize(Path::GetDirectory(program_path));
}

void NoGUIHost::SetResourcesDirectory()
{
#ifdef NDEBUG
  EmuFolders::Resources = "romfs:/resources";
#else
  EmuFolders::Resources = Path::Combine(EmuFolders::AppRoot, "resources");
#endif
}

void NoGUIHost::SetDataDirectory()
{
  // Already set, e.g. by -portable.
  if (!EmuFolders::DataRoot.empty())
    return;

  if (ShouldUsePortableMode())
  {
    EmuFolders::DataRoot = EmuFolders::AppRoot;
    return;
  }

  // make sure it exists
  if (!EmuFolders::DataRoot.empty() && !FileSystem::DirectoryExists(EmuFolders::DataRoot.c_str()))
  {
    // we're in trouble if we fail to create this directory... but try to hobble on with portable
    if (!FileSystem::EnsureDirectoryExists(EmuFolders::DataRoot.c_str(), false))
      EmuFolders::DataRoot.clear();
  }

  // couldn't determine the data directory? fallback to portable.
  if (EmuFolders::DataRoot.empty())
    EmuFolders::DataRoot = EmuFolders::AppRoot;
}

bool NoGUIHost::InitializeConfig(std::string settings_filename)
{
  if (!SetCriticalFolders())
    return false;

  if (settings_filename.empty())
    settings_filename = Path::Combine(EmuFolders::DataRoot, "settings.ini");

  Log_InfoPrintf("Loading config from %s.", settings_filename.c_str());
#ifdef __SWITCH__
  SwitchStartup::Stage("settings-read");
#endif
  s_base_settings_interface = std::make_unique<INISettingsInterface>(std::move(settings_filename));
  Host::Internal::SetBaseSettingsLayer(s_base_settings_interface.get());

  u32 settings_version = 0;
#ifdef __SWITCH__
  const bool existing_settings = FileSystem::FileExists(s_base_settings_interface->GetFileName().c_str());
#endif
  // Read once: a second SD read failure must not turn a validated existing file
  // into the new-install path that writes defaults over the user's settings.
  const bool valid_settings = s_base_settings_interface->Load() &&
    s_base_settings_interface->GetUIntValue("Main", "SettingsVersion", &settings_version) &&
    settings_version == SETTINGS_VERSION;
#ifdef __SWITCH__
  if (existing_settings && !valid_settings)
  {
    g_nogui_window->ReportError("Settings preserved", "The existing settings.ini could not be read or uses a different version. It has not been overwritten. Restore a backup or move it aside to create new settings.");
    return false;
  }
  if (existing_settings)
  {
    const std::string backup = s_base_settings_interface->GetFileName() + ".before-switch-candidate";
    if (!FileSystem::FileExists(backup.c_str()) &&
        !FileSystem::CopyFilePath(s_base_settings_interface->GetFileName().c_str(), backup.c_str(), false))
    {
      g_nogui_window->ReportError("Settings preserved", "Cannot back up settings.ini before the first candidate run. Check free space on the SD card.");
      return false;
    }
  }
#endif
  if (!valid_settings)
  {
    if (s_base_settings_interface->ContainsValue("Main", "SettingsVersion"))
    {
      // NOTE: No point translating this, because there's no config loaded, so no language loaded.
      Host::ReportErrorAsync("Error", fmt::format("Settings version {} does not match expected version {}, resetting.",
                                                  settings_version, SETTINGS_VERSION));
    }

    s_base_settings_interface->SetUIntValue("Main", "SettingsVersion", SETTINGS_VERSION);
    SetDefaultSettings(*s_base_settings_interface, true, true);
    s_base_settings_interface->Save();
  }

  EmuFolders::LoadConfig(*s_base_settings_interface.get());
  EmuFolders::EnsureFoldersExist();
#ifdef __SWITCH__
  SwitchStartup::Stage("settings-ready");
#endif

  // We need to create the console window early, otherwise it appears behind the main window.
  if (!Log::IsConsoleOutputEnabled() &&
      s_base_settings_interface->GetBoolValue("Logging", "LogToConsole", Settings::DEFAULT_LOG_TO_CONSOLE))
  {
    Log::SetConsoleOutputParams(true, s_base_settings_interface->GetBoolValue("Logging", "LogTimestamps", true));
  }

  return true;
}

void NoGUIHost::SetDefaultSettings(SettingsInterface& si, bool system, bool controller)
{
  if (system)
  {
    System::SetDefaultSettings(si);
    EmuFolders::SetDefaults();
    EmuFolders::Save(si);
  }

  if (controller)
  {
    InputManager::SetDefaultSourceConfig(si);
    Settings::SetDefaultControllerConfig(si);
    Settings::SetDefaultHotkeyConfig(si);
  }

  g_nogui_window->SetDefaultConfig(si);
}

void Host::ReportFatalError(const std::string_view& title, const std::string_view& message)
{
  Log_ErrorPrintf("ReportFatalError: %.*s", static_cast<int>(message.size()), message.data());
#ifdef __SWITCH__
  SwitchStartup::Detail("fatal error: %.*s",static_cast<int>(message.size()),message.data());
  if(g_nogui_window) g_nogui_window->ReportError(title,message);
#endif
  abort();
}

void Host::ReportErrorAsync(const std::string_view& title, const std::string_view& message)
{
  if (!title.empty() && !message.empty())
  {
    Log_ErrorPrintf("ReportErrorAsync: %.*s: %.*s", static_cast<int>(title.size()), title.data(),
                    static_cast<int>(message.size()), message.data());
  }
  else if (!message.empty())
  {
    Log_ErrorPrintf("ReportErrorAsync: %.*s", static_cast<int>(message.size()), message.data());
  }

  g_nogui_window->ReportError(title, message);
}

bool Host::ConfirmMessage(const std::string_view& title, const std::string_view& message)
{
  if (!title.empty() && !message.empty())
  {
    Log_ErrorPrintf("ConfirmMessage: %.*s: %.*s", static_cast<int>(title.size()), title.data(),
                    static_cast<int>(message.size()), message.data());
  }
  else if (!message.empty())
  {
    Log_ErrorPrintf("ConfirmMessage: %.*s", static_cast<int>(message.size()), message.data());
  }

  return g_nogui_window->ConfirmMessage(title, message);
}

void Host::ReportDebuggerMessage(const std::string_view& message)
{
  Log_ErrorPrintf("ReportDebuggerMessage: %.*s", static_cast<int>(message.size()), message.data());
}

std::span<const std::pair<const char*, const char*>> Host::GetAvailableLanguageList()
{
  return {};
}

bool Host::ChangeLanguage(const char* new_language)
{
  return false;
}

void Host::AddFixedInputBindings(SettingsInterface& si)
{
}

void Host::OnInputDeviceConnected(const std::string_view& identifier, const std::string_view& device_name)
{
  Host::AddKeyedOSDMessage(fmt::format("InputDeviceConnected-{}", identifier),
                           fmt::format("Input device {0} ({1}) connected.", device_name, identifier), 10.0f);
}

void Host::OnInputDeviceDisconnected(const std::string_view& identifier)
{
  Host::AddKeyedOSDMessage(fmt::format("InputDeviceConnected-{}", identifier),
                           fmt::format("Input device {} disconnected.", identifier), 10.0f);
}

s32 Host::Internal::GetTranslatedStringImpl(const std::string_view& context, const std::string_view& msg, char* tbuf,
                                            size_t tbuf_space)
{
  if (msg.size() > tbuf_space)
    return -1;
  else if (msg.empty())
    return 0;

  std::memcpy(tbuf, msg.data(), msg.size());
  return static_cast<s32>(msg.size());
}

ALWAYS_INLINE std::string NoGUIHost::GetResourcePath(std::string_view filename, bool allow_override)
{
  return allow_override ? EmuFolders::GetOverridableResourcePath(filename) :
                          Path::Combine(EmuFolders::Resources, filename);
}

bool Host::ResourceFileExists(std::string_view filename, bool allow_override)
{
  const std::string path = NoGUIHost::GetResourcePath(filename, allow_override);
  return FileSystem::FileExists(path.c_str());
}

std::optional<std::vector<u8>> Host::ReadResourceFile(std::string_view filename, bool allow_override)
{
  const std::string path = NoGUIHost::GetResourcePath(filename, allow_override);
  std::optional<std::vector<u8>> ret(FileSystem::ReadBinaryFile(path.c_str()));
  if (!ret.has_value())
    Log_ErrorFmt("Failed to read resource file '{}'", filename);
  return ret;
}

std::optional<std::string> Host::ReadResourceFileToString(std::string_view filename, bool allow_override)
{
  const std::string path = NoGUIHost::GetResourcePath(filename, allow_override);
  std::optional<std::string> ret(FileSystem::ReadFileToString(path.c_str()));
  if (!ret.has_value())
    Log_ErrorFmt("Failed to read resource file to string '{}'", filename);
  return ret;
}

std::optional<std::time_t> Host::GetResourceFileTimestamp(std::string_view filename, bool allow_override)
{
  const std::string path = NoGUIHost::GetResourcePath(filename, allow_override);
  FILESYSTEM_STAT_DATA sd;
  if (!FileSystem::StatFile(path.c_str(), &sd))
  {
    Log_ErrorFmt("Failed to stat resource file '{}'", filename);
    return std::nullopt;
  }

  return sd.ModificationTime;
}

void Host::LoadSettings(SettingsInterface& si, std::unique_lock<std::mutex>& lock)
{
}

void Host::CheckForSettingsChanges(const Settings& old_settings)
{
}

void Host::CommitBaseSettingChanges()
{
  NoGUIHost::SaveSettings();
}

void Host::RequestExitApplication(bool allow_confirm)
{
  NoGUIHost::StopRunning();
}

void Host::RequestExitBigPicture()
{
  NoGUIHost::StopRunning();
}

void NoGUIHost::SaveSettings()
{
  auto lock = Host::GetSettingsLock();
  if (!s_base_settings_interface->Save())
    Log_ErrorPrintf("Failed to save settings.");
}

bool NoGUIHost::InBatchMode()
{
  return s_batch_mode;
}

void NoGUIHost::SetBatchMode(bool enabled)
{
  s_batch_mode = enabled;
  if (enabled)
    GameList::Refresh(false, true);
}

void NoGUIHost::StartSystem(SystemBootParameters params)
{
  Host::RunOnCPUThread([params = std::move(params)]() {
    Error error;
    if (!System::BootSystem(std::move(params), &error))
    {
      Host::ReportErrorAsync(TRANSLATE_SV("System", "Error"),
                             fmt::format(TRANSLATE_FS("System", "Failed to boot system: {}"), error.GetDescription()));
    }
  });
}

void NoGUIHost::ProcessPlatformWindowResize(s32 width, s32 height, float scale)
{
  Host::RunOnCPUThread([width, height, scale]() {
    if (!g_gpu_device || !ImGui::GetCurrentContext())
      return;
    g_gpu_device->ResizeWindow(width, height, scale);
    ImGuiManager::WindowResized();
    System::HostDisplayResized();
  });
}

void NoGUIHost::ProcessPlatformMouseMoveEvent(float x, float y)
{
  InputManager::UpdatePointerAbsolutePosition(0, x, y);
  ImGuiManager::UpdateMousePosition(x, y);
}

void NoGUIHost::ProcessPlatformMouseButtonEvent(s32 button, bool pressed)
{
  Host::RunOnCPUThread([button, pressed]() {
    InputManager::InvokeEvents(InputManager::MakePointerButtonKey(0, button), pressed ? 1.0f : 0.0f,
                               GenericInputBinding::Unknown);
  });
}

void NoGUIHost::ProcessPlatformMouseWheelEvent(float x, float y)
{
  if (x != 0.0f)
    InputManager::UpdatePointerRelativeDelta(0, InputPointerAxis::WheelX, x);
  if (y != 0.0f)
    InputManager::UpdatePointerRelativeDelta(0, InputPointerAxis::WheelY, y);
}

void NoGUIHost::ProcessPlatformKeyEvent(s32 key, bool pressed)
{
  Host::RunOnCPUThread([key, pressed]() {
    InputManager::InvokeEvents(InputManager::MakeHostKeyboardKey(key), pressed ? 1.0f : 0.0f,
                               GenericInputBinding::Unknown);
  });
}

void NoGUIHost::ProcessPlatformTextEvent(const char* text)
{
  if (!ImGuiManager::WantsTextInput())
    return;

  Host::RunOnCPUThread([text = std::string(text)]() { ImGuiManager::AddTextInput(std::move(text)); });
}

void NoGUIHost::PlatformWindowFocusGained()
{
  Host::RunOnCPUThread([]() {
    if (!System::IsValid() || !s_was_paused_by_focus_loss)
      return;

    System::PauseSystem(false);
    s_was_paused_by_focus_loss = false;
  });
}

void NoGUIHost::PlatformWindowFocusLost()
{
  Host::RunOnCPUThread([]() {
    if (!System::IsRunning() || !g_settings.pause_on_focus_loss)
      return;

    s_was_paused_by_focus_loss = true;
    System::PauseSystem(true);
  });
}

void NoGUIHost::PlatformDevicesChanged()
{
  Host::RunOnCPUThread([]() { InputManager::ReloadDevices(); });
}

bool NoGUIHost::GetSavedPlatformWindowGeometry(s32* x, s32* y, s32* width, s32* height)
{
  auto lock = Host::GetSettingsLock();

  bool result = s_base_settings_interface->GetIntValue("NoGUI", "WindowX", x);
  result = result && s_base_settings_interface->GetIntValue("NoGUI", "WindowY", y);
  result = result && s_base_settings_interface->GetIntValue("NoGUI", "WindowWidth", width);
  result = result && s_base_settings_interface->GetIntValue("NoGUI", "WindowHeight", height);
  return result;
}

void NoGUIHost::SavePlatformWindowGeometry(s32 x, s32 y, s32 width, s32 height)
{
  if (s_is_fullscreen)
    return;

  auto lock = Host::GetSettingsLock();
  s_base_settings_interface->SetIntValue("NoGUI", "WindowX", x);
  s_base_settings_interface->SetIntValue("NoGUI", "WindowY", y);
  s_base_settings_interface->SetIntValue("NoGUI", "WindowWidth", width);
  s_base_settings_interface->SetIntValue("NoGUI", "WindowHeight", height);
  s_base_settings_interface->Save();
}

std::string NoGUIHost::GetAppNameAndVersion()
{
  return fmt::format("DuckStation {}", g_scm_tag_str);
}

std::string NoGUIHost::GetAppConfigSuffix()
{
#if defined(_DEBUGFAST)
  return " [DebugFast]";
#elif defined(_DEBUG)
  return " [Debug]";
#else
  return std::string();
#endif
}

bool NoGUIHost::StartCPUThread()
{
  s_running.store(true, std::memory_order_release);
  if (!s_cpu_thread.Start(CPUThreadEntryPoint)) {
    s_running.store(false, std::memory_order_release);
    g_nogui_window->ReportError("Startup failed", "The emulator thread could not be created. Close DuckStation and restart through title override with full application resources.");
    return false;
  }
  return true;
}

void NoGUIHost::StopCPUThread()
{
  if (!s_cpu_thread.Joinable())
    return;

  {
    std::unique_lock lock(s_cpu_thread_events_mutex);
    s_running.store(false, std::memory_order_release);
    s_cpu_thread_event_posted.notify_one();
  }
  s_cpu_thread.Join();
}

void NoGUIHost::ProcessCPUThreadEvents(bool block)
{
  std::unique_lock lock(s_cpu_thread_events_mutex);

  for (;;)
  {
    if (s_cpu_thread_events.empty())
    {
      if (!block || !s_running.load(std::memory_order_acquire))
        return;

      // we still need to keep polling the controllers when we're paused
      do
      {
        InputManager::PollSources();
      } while (!s_cpu_thread_event_posted.wait_for(lock, CPU_THREAD_POLL_INTERVAL,
                                                   []() { return !s_cpu_thread_events.empty(); }));
    }

    // return after processing all events if we had one
    block = false;

    auto event = std::move(s_cpu_thread_events.front());
    s_cpu_thread_events.pop_front();
    lock.unlock();
    event.first();
    lock.lock();

    if (event.second)
    {
      s_blocking_cpu_events_pending--;
      s_cpu_thread_event_done.notify_one();
    }
  }
}

void NoGUIHost::CPUThreadEntryPoint()
{
  Threading::SetNameOfCurrentThread("CPU Thread");
#ifdef __SWITCH__
  SwitchStartup::Stage("cpu-thread-entered");
  SwitchStartup::Detail("cpu_thread_stack=%zu",threadGetSelf()->stack_sz);
#endif

  // input source setup must happen on emu thread
  if (!System::Internal::ProcessStartup())
  {
    s_running.store(false,std::memory_order_release);
    g_nogui_window->ReportError("Startup failed", "Emulator runtime initialization failed. See the startup log for the failing stage.");
    g_nogui_window->QuitMessageLoop();
    return;
  }

  // start the fullscreen UI and get it going
#ifdef __SWITCH__
  SwitchStartup::Stage("graphics-and-ui-create");
#endif
  if (Host::CreateGPUDevice(Settings::GetRenderAPIForRenderer(g_settings.gpu_renderer)) && FullscreenUI::Initialize())
  {
#ifdef __SWITCH__
    SwitchStartup::Stage("ui-ready-before-first-frame");
    if(SwitchStartup::IsFrontendTest())
      ImGuiFullscreen::ShowToast("Frontend startup test", "No game or library scan will start. Check navigation and exit; remove frontend-test.flag for normal play.",30.0f);
#endif
    // kick a game list refresh if we're not in batch mode
    if (!InBatchMode()
#ifdef __SWITCH__
        && !SwitchStartup::IsFrontendTest()
#endif
       )
      Host::RefreshGameListAsync(false);

    CPUThreadMainLoop();

    Host::CancelGameListRefresh();
    // Only drain queued boot/shutdown events after a successfully created UI.
    ProcessCPUThreadEvents(false);
  }
  else
  {
    g_nogui_window->ReportError("Error", "Failed to open host display.");
  }

  if (System::IsValid())
    System::ShutdownSystem(false);
  Host::ReleaseGPUDevice();
  Host::ReleaseRenderWindow();

  System::Internal::ProcessShutdown();
  g_nogui_window->QuitMessageLoop();
}

void NoGUIHost::CPUThreadMainLoop()
{
  while (s_running.load(std::memory_order_acquire))
  {
    if (System::IsRunning())
    {
      System::Execute();
      continue;
    }

    Host::PumpMessagesOnCPUThread();
    System::Internal::IdlePollUpdate();
    const bool presented=System::PresentDisplay(false, false);
#ifdef __SWITCH__
    if(presented) SwitchStartup::FirstFrame();
#endif
    if (!g_gpu_device->IsVSyncEnabled())
      g_gpu_device->ThrottlePresentation();
  }
}

std::optional<WindowInfo> Host::AcquireRenderWindow(bool recreate_window)
{
  std::optional<WindowInfo> wi;

  g_nogui_window->ExecuteInMessageLoop([&wi, recreate_window]() {
    bool res = g_nogui_window->HasPlatformWindow();
    if (!res || recreate_window)
    {
      if (res)
        g_nogui_window->DestroyPlatformWindow();

      res = g_nogui_window->CreatePlatformWindow(NoGUIHost::GetWindowTitle(System::GetGameTitle()));
    }
    if (res)
      wi = g_nogui_window->GetPlatformWindowInfo();
    NoGUIHost::s_platform_window_updated.Post();
  });

  NoGUIHost::s_platform_window_updated.Wait();

  if (!wi.has_value())
  {
    g_nogui_window->ReportError("Error", "Failed to create render window.");
    return std::nullopt;
  }

  // reload input sources, since it might use the window handle
  {
    auto lock = Host::GetSettingsLock();
    InputManager::ReloadSources(*Host::GetSettingsInterface(), lock);
  }

  return wi;
}

void Host::ReleaseRenderWindow()
{
  // Need to block here, otherwise the recreation message associates with the old window.
  g_nogui_window->ExecuteInMessageLoop([]() {
    g_nogui_window->DestroyPlatformWindow();
    NoGUIHost::s_platform_window_updated.Post();
  });
  NoGUIHost::s_platform_window_updated.Wait();
}

void Host::OnSystemStarting()
{
  if (NoGUIHost::s_support_scan_running.load()) NoGUIHost::CancelAsyncOp();
  NoGUIHost::s_was_paused_by_focus_loss = false;
}

void Host::OnSystemStarted()
{
}

void Host::OnSystemPaused()
{
}

void Host::OnSystemResumed()
{
}

void Host::OnSystemDestroyed()
{
}

void Host::OnIdleStateChanged()
{
}

void Host::BeginPresentFrame()
{
}

void Host::RequestResizeHostDisplay(s32 width, s32 height)
{
  g_nogui_window->RequestRenderWindowSize(width, height);
}

void Host::OpenURL(const std::string_view& url)
{
  g_nogui_window->OpenURL(url);
}

bool Host::CopyTextToClipboard(const std::string_view& text)
{
  return g_nogui_window->CopyTextToClipboard(text);
}

void Host::OnPerformanceCountersUpdated()
{
  // noop
}

void Host::OnGameChanged(const std::string& disc_path, const std::string& game_serial, const std::string& game_name)
{
  Log_VerbosePrintf("Host::OnGameChanged(\"%s\", \"%s\", \"%s\")", disc_path.c_str(), game_serial.c_str(),
                    game_name.c_str());
  NoGUIHost::UpdateWindowTitle(game_name);
}

void Host::OnAchievementsLoginRequested(Achievements::LoginRequestReason reason)
{
#ifdef __SWITCH__
  Host::RunOnCPUThread([]() {
    auto prompt=[](const char* header, bool password, std::string* text) {
      SwkbdConfig keyboard{};
      if (R_FAILED(swkbdCreate(&keyboard,0))) return false;
      swkbdConfigMakePresetDefault(&keyboard);
      swkbdConfigSetHeaderText(&keyboard,header);
      swkbdConfigSetStringLenMin(&keyboard,1);
      swkbdConfigSetStringLenMax(&keyboard,127);
      swkbdConfigSetReturnButtonFlag(&keyboard,0);
      if (password) swkbdConfigSetPasswordFlag(&keyboard,true);
      char result[512]{};
      SwitchInputSource::RequestInputReset();
      const Result rc=swkbdShow(&keyboard,result,sizeof(result));
      swkbdClose(&keyboard);
      SwitchInputSource::RequestInputReset();
      if (R_FAILED(rc)) return false;
      *text=result; return true;
    };
    std::string username,password;
    if (!prompt("RetroAchievements username",false,&username) ||
        !prompt("RetroAchievements password",true,&password)) return;
    Host::DisplayLoadingScreen("Signing in to RetroAchievements...");
    Error error;
    const bool ok=Achievements::Login(username.c_str(),password.c_str(),&error);
    std::fill(password.begin(),password.end(),'\0');
    ImGuiFullscreen::OpenInfoMessageDialog("RetroAchievements",ok ? "Signed in. You can now download library achievement sets." : error.GetDescription());
  });
#endif
}

void Host::OnAchievementsLoginSuccess(const char* username, u32 points, u32 sc_points, u32 unread_messages)
{
  // noop
}

void Host::OnAchievementsRefreshed()
{
  // noop
}

void Host::OnAchievementsHardcoreModeChanged(bool enabled)
{
  // noop
}

void Host::OnCoverDownloaderOpenRequested()
{
  if (NoGUIHost::s_cover_download_running.load())
  {
    // Request cancellation without joining a network worker on the UI thread.
    std::unique_lock lock(NoGUIHost::s_async_op_mutex);
    if (NoGUIHost::s_async_op_progress)
      NoGUIHost::s_async_op_progress->SetCancelled();
    ImGuiFullscreen::ShowToast("Cover download", "Stopping the download...");
    return;
  }
  ImGuiFullscreen::OpenChoiceDialog("Download missing covers - xlenore/psx-covers", false,
    {{"Download flat covers", false}, {"Download 3D covers", false}, {"Cancel", false}},
    [](s32 choice, const std::string&, bool) {
      ImGuiFullscreen::CloseChoiceDialog();
      if (choice < 0 || choice > 1)
        return;
      Host::RunOnCPUThread([choice]() {
        if (NoGUIHost::s_cover_download_running.exchange(true))
          return;
        NoGUIHost::StartAsyncOp([choice](ProgressCallback* progress) {
          const std::string url = choice == 0 ?
            "https://raw.githubusercontent.com/xlenore/psx-covers/main/covers/default/${serial}.jpg" :
            "https://raw.githubusercontent.com/xlenore/psx-covers/main/covers/3d/${serial}.png";
          GameList::CoverDownloadResult result;
          GameList::DownloadCovers({url}, true, progress,
            [](const GameList::Entry*, std::string path) {
              Host::RunOnCPUThread([path = std::move(path)]() { ImGuiFullscreen::InvalidateCachedTexture(path); });
              FullscreenUI::InvalidateCoverCache();
            }, &result);
          const std::string title = result.cancelled ? "Cover download stopped" : "Cover download results";
          std::string message = fmt::format("Saved: {}\nAlready have covers: {}\nArtwork unavailable: {}\nUnidentified games: {}\nFailed: {}",
            result.saved, result.existing, result.unavailable, result.unidentified, result.failed);
          for (const std::string& issue : result.issues)
            message += "\n\n" + issue;
          message += "\n\nExisting covers were kept. Artwork: xlenore/psx-covers (credits: psxdatacenter.com and duckstation.org).";
          NoGUIHost::s_cover_download_running.store(false);
          Host::RunOnCPUThread([title, message = std::move(message)]() {
            ImGuiFullscreen::OpenInfoMessageDialog(title, message);
          });
        });
        ImGuiFullscreen::ShowToast("Downloading missing covers", "Select Download Covers again to stop. Existing covers are kept.");
      });
    });
}

void Host::SetMouseMode(bool relative, bool hide_cursor)
{
  // noop
}

void Host::PumpMessagesOnCPUThread()
{
  NoGUIHost::ProcessCPUThreadEvents(false);
}

std::unique_ptr<NoGUIPlatform> NoGUIHost::CreatePlatform()
{
  return NoGUIPlatform::CreateSwitchPlatform();
}

std::string NoGUIHost::GetWindowTitle(const std::string& game_title)
{
  std::string suffix(GetAppConfigSuffix());
  std::string window_title;
  if (System::IsShutdown() || game_title.empty())
    window_title = GetAppNameAndVersion() + suffix;
  else
    window_title = game_title;

  return window_title;
}

void NoGUIHost::UpdateWindowTitle(const std::string& game_title)
{
  g_nogui_window->SetPlatformWindowTitle(GetWindowTitle(game_title));
}

void Host::RunOnCPUThread(std::function<void()> function, bool block /* = false */)
{
  std::unique_lock lock(NoGUIHost::s_cpu_thread_events_mutex);
  NoGUIHost::s_cpu_thread_events.emplace_back(std::move(function), block);
  NoGUIHost::s_cpu_thread_event_posted.notify_one();
  if (block)
    NoGUIHost::s_cpu_thread_event_done.wait(lock, []() { return NoGUIHost::s_blocking_cpu_events_pending == 0; });
}

void NoGUIHost::StartAsyncOp(std::function<void(ProgressCallback*)> callback)
{
  CancelAsyncOp();
  s_async_op_thread = std::thread(AsyncOpThreadEntryPoint, std::move(callback));
}

void NoGUIHost::CancelAsyncOp()
{
  std::unique_lock lock(s_async_op_mutex);
  if (!s_async_op_thread.joinable())
    return;

  if (s_async_op_progress)
    s_async_op_progress->SetCancelled();

  lock.unlock();
  s_async_op_thread.join();
}

void NoGUIHost::AsyncOpThreadEntryPoint(std::function<void(ProgressCallback*)> callback)
{
  Threading::SetNameOfCurrentThread("Async Op");

  AsyncOpProgressCallback fs_callback("async_op");
  std::unique_lock lock(s_async_op_mutex);
  s_async_op_progress = &fs_callback;

  lock.unlock();
  callback(&fs_callback);
  lock.lock();

  s_async_op_progress = nullptr;
}

void Host::DownloadLibraryAchievementsAsync()
{
  static std::atomic<bool> running{false};
  if (running.load()) { NoGUIHost::CancelAsyncOp(); return; }
  if (System::IsValid()) return;
  running.store(true);
  NoGUIHost::StartAsyncOp([](ProgressCallback* progress) {
    const std::string summary = Achievements::DownloadLibrary(progress);
    running.store(false);
    Host::RunOnCPUThread([summary]() { ImGuiFullscreen::OpenInfoMessageDialog("Library achievements", summary); });
  });
  ImGuiFullscreen::ShowToast("Downloading library achievements", "Select the download action again to cancel. Completed sets are kept.");
}

void Host::RefreshAchievementSupportAsync(std::string path, bool advanced, bool download_profiles)
{
  if(NoGUIHost::s_support_scan_running.load()) { NoGUIHost::CancelAsyncOp(); return; }
  if(System::IsValidOrInitializing()) return;
  NoGUIHost::s_support_scan_running.store(true);
  NoGUIHost::StartAsyncOp([path=std::move(path), advanced, download_profiles](ProgressCallback* progress) {
    const auto mode=download_profiles ? AchievementSupport::ScanMode::DownloadProfiles : advanced ? AchievementSupport::ScanMode::Advanced : AchievementSupport::ScanMode::Scan;
    const std::string summary=AchievementSupport::Refresh(progress,path,mode);
    NoGUIHost::s_support_scan_running.store(false);
    Host::RunOnCPUThread([summary]() { if(!System::IsValidOrInitializing()) ImGuiFullscreen::OpenInfoMessageDialog("Library achievement support",summary); });
  });
  ImGuiFullscreen::ShowToast("Checking library achievement support", "Select Refresh again to cancel. No games or achievement unlocks are changed.");
}

#ifdef __SWITCH__
static std::string StripSwitchSwkbdIcons(std::string_view s)
{
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();)
  {
    const unsigned char b0 = static_cast<unsigned char>(s[i]);
    if ((b0 == 0xEE || b0 == 0xEF) && i + 2 < s.size())
    {
      const unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
      const unsigned char b2 = static_cast<unsigned char>(s[i + 2]);
      if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80)
      {
        const u32 cp = ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
        if (cp >= 0xE000u && cp <= 0xF8FFu)
        {
          i += 3;
          continue;
        }
      }
    }
    out.push_back(s[i++]);
  }
  const size_t first = out.find_first_not_of(" \t");
  return (first == std::string::npos) ? std::string() : out.substr(first);
}

static std::atomic<bool> s_swkbd_open{false};

bool Host::IsSwitchSoftwareKeyboardOpen()
{
  return s_swkbd_open.load(std::memory_order_acquire);
}

void Host::ShowSwitchSoftwareKeyboard(std::string header, std::string guide, std::string initial_text,
                                      u32 max_len, bool allow_empty, bool password,
                                      std::function<void(bool ok, std::string text)> on_done)
{
  if (!g_nogui_window)
  {
    if (on_done)
      Host::RunOnCPUThread([cb = std::move(on_done)]() { cb(false, {}); });
    return;
  }
  if (s_swkbd_open.exchange(true, std::memory_order_acq_rel))
    return;

  // Run blocking swkbdShow on the Switch main thread so appletMainLoop() pauses cleanly
  // instead of deadlocking when invoked from the CPU/Render thread while holding GameList lock.
  g_nogui_window->ExecuteInMessageLoop(
    [header = StripSwitchSwkbdIcons(header), guide = StripSwitchSwkbdIcons(guide),
     initial_text = std::move(initial_text), max_len, allow_empty, password,
     on_done = std::move(on_done)]() mutable {
      SwkbdConfig keyboard{};
      bool ok = false;
      std::string out_text;
      if (R_SUCCEEDED(swkbdCreate(&keyboard, 0)))
      {
        swkbdConfigMakePresetDefault(&keyboard);
        if (!header.empty())
          swkbdConfigSetHeaderText(&keyboard, header.c_str());
        if (!guide.empty())
          swkbdConfigSetGuideText(&keyboard, guide.c_str());
        if (!initial_text.empty())
          swkbdConfigSetInitialText(&keyboard, initial_text.c_str());
        swkbdConfigSetStringLenMin(&keyboard, allow_empty ? 0u : 1u);
        swkbdConfigSetStringLenMax(&keyboard, std::clamp<u32>(max_len, 1u, 500u));
        swkbdConfigSetReturnButtonFlag(&keyboard, 0);
        if (password)
          swkbdConfigSetPasswordFlag(&keyboard, 1);

        char value[512]{};
        SwitchInputSource::RequestInputReset();
        const Result rc = swkbdShow(&keyboard, value, sizeof(value));
        swkbdClose(&keyboard);
        SwitchInputSource::RequestInputReset();
        if (R_SUCCEEDED(rc))
        {
          ok = true;
          out_text = value;
        }
        std::fill(std::begin(value), std::end(value), 0);
      }
      s_swkbd_open.store(false, std::memory_order_release);
      if (on_done)
        Host::RunOnCPUThread([cb = std::move(on_done), ok, out_text = std::move(out_text)]() mutable {
          cb(ok, std::move(out_text));
        });
    });
}
#endif

void Host::ConfigureAchievementWebAPIKey()
{
#ifdef __SWITCH__
  Host::ShowSwitchSoftwareKeyboard(
    "RetroAchievements Web API key",
    "From your website account settings. Empty removes the key; not your login token.",
    {}, 128u, true, true,
    [](bool ok, std::string key) {
      if (!ok)
        return;
      if (!std::all_of(key.begin(), key.end(),
                       [](unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }))
      {
        std::fill(key.begin(), key.end(), 0);
        ImGuiFullscreen::OpenInfoMessageDialog(
          "Web API key", "Use the Web API key from your RetroAchievements account settings. No changes were saved.");
        return;
      }
      if (key.empty())
        Host::DeleteBaseSettingValue("Cheevos", "WebAPIKey");
      else
        Host::SetBaseStringSettingValue("Cheevos", "WebAPIKey", key.c_str());
      Host::CommitBaseSettingChanges();
      std::fill(key.begin(), key.end(), 0);
      ImGuiFullscreen::OpenInfoMessageDialog(
        "Supported-version details",
        "Web API key updated. Refresh Library Achievement Support to retrieve supported-version names. Local achievement unlocks and game settings are unchanged.");
    });
#endif
}

void Host::RefreshGameListAsync(bool invalidate_cache)
{
  NoGUIHost::StartAsyncOp(
    [invalidate_cache](ProgressCallback* progress) {
#ifdef __SWITCH__
      const u64 refresh_started=armGetSystemTick();
      SwitchStartup::Detail("library refresh started invalidate_cache=%u",invalidate_cache?1:0);
#endif
      GameList::Refresh(invalidate_cache, false, progress);
#ifdef __SWITCH__
      SwitchStartup::Detail("library refresh finished elapsed_ms=%llu cancelled=%u",
        static_cast<unsigned long long>((armGetSystemTick()-refresh_started)/19200),progress->IsCancelled()?1:0);
#endif
#ifdef __SWITCH__
      if (!progress->IsCancelled() && !GameList::GetScanIssues().empty())
        Host::RunOnCPUThread([]() {
          ImGuiFullscreen::ShowToast("Some games could not be added", "Open Game List Settings > Scan Issues for the filenames and reasons.");
        });
#endif
    });
}

void Host::CancelGameListRefresh()
{
  NoGUIHost::CancelAsyncOp();
}

bool Host::IsFullscreen()
{
  return NoGUIHost::s_is_fullscreen;
}

void Host::SetFullscreen(bool enabled)
{
  if (NoGUIHost::s_is_fullscreen == enabled)
    return;

  NoGUIHost::s_is_fullscreen = enabled;
  g_nogui_window->SetFullscreen(enabled);
}

std::optional<WindowInfo> Host::GetTopLevelWindowInfo()
{
  return g_nogui_window->GetPlatformWindowInfo();
}

void NoGUIHost::StopRunning()
{
  if (System::IsValid())
  {
    Host::RunOnCPUThread([]() { System::ShutdownSystem(g_settings.save_state_on_exit); });
  }

  // clear the running flag, this'll break out of the main CPU loop once the VM is shutdown.
  NoGUIHost::s_running.store(false, std::memory_order_release);
}

void Host::RequestSystemShutdown(bool allow_confirm, bool save_state)
{
  // TODO: Confirm
  if (System::IsValid())
  {
    Host::RunOnCPUThread([save_state]() { System::ShutdownSystem(save_state); });
  }
}

std::optional<u32> InputManager::ConvertHostKeyboardStringToCode(const std::string_view& str)
{
  return g_nogui_window->ConvertHostKeyboardStringToCode(str);
}

std::optional<std::string> InputManager::ConvertHostKeyboardCodeToString(u32 code)
{
  return g_nogui_window->ConvertHostKeyboardCodeToString(code);
}

const char* InputManager::ConvertHostKeyboardCodeToIcon(u32 code)
{
  return nullptr;
}

BEGIN_HOTKEY_LIST(g_host_hotkeys)
END_HOTKEY_LIST()

static void SignalHandler(int signal)
{
  // First try the normal (graceful) shutdown/exit.
  static bool graceful_shutdown_attempted = false;
  if (!graceful_shutdown_attempted)
  {
    std::fprintf(stderr, "Received CTRL+C, attempting graceful shutdown. Press CTRL+C again to force.\n");
    graceful_shutdown_attempted = true;
    NoGUIHost::StopRunning();
    return;
  }

  std::signal(signal, SIG_DFL);

  // MacOS is missing std::quick_exit() despite it being C++11...
#if !defined(__APPLE__) && !defined(__SWITCH__)
  std::quick_exit(1);
#else
  _Exit(1);
#endif
}

void NoGUIHost::HookSignals()
{
  std::signal(SIGINT, SignalHandler);
  std::signal(SIGTERM, SignalHandler);
}

void NoGUIHost::InitializeEarlyConsole()
{
  const bool was_console_enabled = Log::IsConsoleOutputEnabled();
  if (!was_console_enabled)
    Log::SetConsoleOutputParams(true);
}

void NoGUIHost::PrintCommandLineVersion()
{
  InitializeEarlyConsole();

  std::fprintf(stderr, "DuckStation Version %s (%s)\n", g_scm_tag_str, g_scm_branch_str);
  std::fprintf(stderr, "https://github.com/stenzek/duckstation\n");
  std::fprintf(stderr, "\n");
}

void NoGUIHost::PrintCommandLineHelp(const char* progname)
{
  InitializeEarlyConsole();

  PrintCommandLineVersion();
  std::fprintf(stderr, "Usage: %s [parameters] [--] [boot filename]\n", progname);
  std::fprintf(stderr, "\n");
  std::fprintf(stderr, "  -help: Displays this information and exits.\n");
  std::fprintf(stderr, "  -version: Displays version information and exits.\n");
  std::fprintf(stderr, "  -batch: Enables batch mode (exits after powering off).\n");
  std::fprintf(stderr, "  -fastboot: Force fast boot for provided filename.\n");
  std::fprintf(stderr, "  -slowboot: Force slow boot for provided filename.\n");
  std::fprintf(stderr, "  -bios: Boot into the BIOS shell.\n");
  std::fprintf(stderr, "  -resume: Load resume save state. If a boot filename is provided,\n"
                       "    that game's resume state will be loaded, otherwise the most\n"
                       "    recent resume save state will be loaded.\n");
  std::fprintf(stderr, "  -state <index>: Loads specified save state by index. If a boot\n"
                       "    filename is provided, a per-game state will be loaded, otherwise\n"
                       "    a global state will be loaded.\n");
  std::fprintf(stderr, "  -statefile <filename>: Loads state from the specified filename.\n"
                       "    No boot filename is required with this option.\n");
  std::fprintf(stderr, "  -exe <filename>: Boot the specified exe instead of loading from disc.\n");
  std::fprintf(stderr, "  -fullscreen: Enters fullscreen mode immediately after starting.\n");
  std::fprintf(stderr, "  -nofullscreen: Prevents fullscreen mode from triggering if enabled.\n");
  std::fprintf(stderr, "  -portable: Forces \"portable mode\", data in same directory.\n");
  std::fprintf(stderr, "  -settings <filename>: Loads a custom settings configuration from the\n"
                       "    specified filename. Default settings applied if file not found.\n");
  std::fprintf(stderr, "  -earlyconsole: Creates console as early as possible, for logging.\n");
  std::fprintf(stderr, "  --: Signals that no more arguments will follow and the remaining\n"
                       "    parameters make up the filename. Use when the filename contains\n"
                       "    spaces or starts with a dash.\n");
  std::fprintf(stderr, "\n");
}

std::optional<SystemBootParameters>& AutoBoot(std::optional<SystemBootParameters>& autoboot)
{
  if (!autoboot)
    autoboot.emplace();

  return autoboot;
}

bool NoGUIHost::ParseCommandLineParametersAndInitializeConfig(int argc, char* argv[],
                                                              std::optional<SystemBootParameters>& autoboot)
{
  std::optional<s32> state_index;
  std::string settings_filename;
  bool starting_bios = false;
#ifdef __SWITCH__
  std::string shortcut_key;
#endif

  bool no_more_args = false;

  for (int i = 1; i < argc; i++)
  {
    if (!no_more_args)
    {
#define CHECK_ARG(str) (std::strcmp(argv[i], (str)) == 0)
#define CHECK_ARG_PARAM(str) (std::strcmp(argv[i], (str)) == 0 && ((i + 1) < argc))

      if (CHECK_ARG("-help"))
      {
        PrintCommandLineHelp(argv[0]);
        return false;
      }
#ifdef __SWITCH__
      else if (CHECK_ARG_PARAM("--game-key"))
      {
        shortcut_key = argv[++i];
        continue;
      }
      else if (CHECK_ARG("--frontend-test"))
      {
        SwitchStartup::SetFrontendTest(true);
        continue;
      }
#endif
      else if (CHECK_ARG("-version"))
      {
        PrintCommandLineVersion();
        return false;
      }
      else if (CHECK_ARG("-batch"))
      {
        Log_InfoPrintf("Command Line: Using batch mode.");
        s_batch_mode = true;
        continue;
      }
      else if (CHECK_ARG("-bios"))
      {
        Log_InfoPrintf("Command Line: Starting BIOS.");
        AutoBoot(autoboot);
        starting_bios = true;
        continue;
      }
      else if (CHECK_ARG("-fastboot"))
      {
        Log_InfoPrintf("Command Line: Forcing fast boot.");
        AutoBoot(autoboot)->override_fast_boot = true;
        continue;
      }
      else if (CHECK_ARG("-slowboot"))
      {
        Log_InfoPrintf("Command Line: Forcing slow boot.");
        AutoBoot(autoboot)->override_fast_boot = false;
        continue;
      }
      else if (CHECK_ARG("-resume"))
      {
        state_index = -1;
        Log_InfoPrintf("Command Line: Loading resume state.");
        continue;
      }
      else if (CHECK_ARG_PARAM("-state"))
      {
        state_index = StringUtil::FromChars<s32>(argv[++i]);
        if (!state_index.has_value())
        {
          Log_ErrorPrintf("Invalid state index");
          return false;
        }

        Log_InfoPrintf("Command Line: Loading state index: %d", state_index.value());
        continue;
      }
      else if (CHECK_ARG_PARAM("-statefile"))
      {
        AutoBoot(autoboot)->save_state = argv[++i];
        Log_InfoPrintf("Command Line: Loading state file: '%s'", autoboot->save_state.c_str());
        continue;
      }
      else if (CHECK_ARG_PARAM("-exe"))
      {
        AutoBoot(autoboot)->override_exe = argv[++i];
        Log_InfoPrintf("Command Line: Overriding EXE file: '%s'", autoboot->override_exe.c_str());
        continue;
      }
      else if (CHECK_ARG("-fullscreen"))
      {
        Log_InfoPrintf("Command Line: Using fullscreen.");
        AutoBoot(autoboot)->override_fullscreen = true;
        // s_start_fullscreen_ui_fullscreen = true;
        continue;
      }
      else if (CHECK_ARG("-nofullscreen"))
      {
        Log_InfoPrintf("Command Line: Not using fullscreen.");
        AutoBoot(autoboot)->override_fullscreen = false;
        continue;
      }
      else if (CHECK_ARG("-portable"))
      {
        Log_InfoPrintf("Command Line: Using portable mode.");
        EmuFolders::DataRoot = EmuFolders::AppRoot;
        continue;
      }
      else if (CHECK_ARG_PARAM("-settings"))
      {
        settings_filename = argv[++i];
        Log_InfoPrintf("Command Line: Overriding settings filename: %s", settings_filename.c_str());
        continue;
      }
      else if (CHECK_ARG("-earlyconsole"))
      {
        InitializeEarlyConsole();
        continue;
      }
      else if (CHECK_ARG("--"))
      {
        no_more_args = true;
        continue;
      }
      else if (argv[i][0] == '-')
      {
        g_nogui_window->ReportError("Error", fmt::format("Unknown parameter: {}", argv[i]));
        return false;
      }

#undef CHECK_ARG
#undef CHECK_ARG_PARAM
    }

    if (autoboot && !autoboot->filename.empty())
      autoboot->filename += ' ';
    AutoBoot(autoboot)->filename += argv[i];
  }

  // To do anything useful, we need the config initialized.
  if (!NoGUIHost::InitializeConfig(std::move(settings_filename)))
  {
    // NOTE: No point translating this, because no config means the language won't be loaded anyway.
    g_nogui_window->ReportError("Error", "Failed to initialize config.");
    return false;
  }

  // Check the file we're starting actually exists.
#ifdef __SWITCH__
  if (!shortcut_key.empty())
  {
    Error error;
    std::string path;
    if (!SwitchShortcuts::Resolve(shortcut_key, &path, &error))
    {
      g_nogui_window->ReportError("HOME shortcut needs attention", error.GetDescription());
      autoboot.reset();
      return true; // Keep the library available for recovery.
    }
    AutoBoot(autoboot)->filename = std::move(path);
    autoboot->switch_pair_controllers = true;
  }
#endif

  if (autoboot && !autoboot->filename.empty() && !FileSystem::FileExists(autoboot->filename.c_str()))
  {
    g_nogui_window->ReportError("Error", fmt::format("File '{}' does not exist.", autoboot->filename));
    return false;
  }

  if (state_index.has_value())
  {
    AutoBoot(autoboot);

    if (autoboot->filename.empty())
    {
      // loading global state, -1 means resume the last game
      if (state_index.value() < 0)
        autoboot->save_state = System::GetMostRecentResumeSaveStatePath();
      else
        autoboot->save_state = System::GetGlobalSaveStateFileName(state_index.value());
    }
    else
    {
      // loading game state
      const std::string game_serial(GameDatabase::GetSerialForPath(autoboot->filename.c_str()));
      autoboot->save_state = System::GetGameSaveStateFileName(game_serial, state_index.value());
    }

    if (autoboot->save_state.empty() || !FileSystem::FileExists(autoboot->save_state.c_str()))
    {
      g_nogui_window->ReportError("Error", "The specified save state does not exist.");
      return false;
    }
  }

  // check autoboot parameters, if we set something like fullscreen without a bios
  // or disc, we don't want to actually start.
  if (autoboot && autoboot->filename.empty() && autoboot->save_state.empty() && !starting_bios)
    autoboot.reset();

  return true;
}

NoGUIHost::AsyncOpProgressCallback::AsyncOpProgressCallback(std::string name)
  : BaseProgressCallback(), m_name(std::move(name))
{
  ImGuiFullscreen::OpenBackgroundProgressDialog(m_name.c_str(), "", 0, 100, 0);
}

NoGUIHost::AsyncOpProgressCallback::~AsyncOpProgressCallback()
{
  ImGuiFullscreen::CloseBackgroundProgressDialog(m_name.c_str());
}

void NoGUIHost::AsyncOpProgressCallback::PushState()
{
  BaseProgressCallback::PushState();
}

void NoGUIHost::AsyncOpProgressCallback::PopState()
{
  BaseProgressCallback::PopState();
  Redraw(true);
}

void NoGUIHost::AsyncOpProgressCallback::SetCancellable(bool cancellable)
{
  BaseProgressCallback::SetCancellable(cancellable);
  Redraw(true);
}

void NoGUIHost::AsyncOpProgressCallback::SetTitle(const char* title)
{
  // todo?
}

void NoGUIHost::AsyncOpProgressCallback::SetStatusText(const char* text)
{
  BaseProgressCallback::SetStatusText(text);
  Redraw(true);
}

void NoGUIHost::AsyncOpProgressCallback::SetProgressRange(u32 range)
{
  u32 last_range = m_progress_range;

  BaseProgressCallback::SetProgressRange(range);

  if (m_progress_range != last_range)
    Redraw(false);
}

void NoGUIHost::AsyncOpProgressCallback::SetProgressValue(u32 value)
{
  u32 lastValue = m_progress_value;

  BaseProgressCallback::SetProgressValue(value);

  if (m_progress_value != lastValue)
    Redraw(false);
}

void NoGUIHost::AsyncOpProgressCallback::Redraw(bool force)
{
  const int percent =
    m_progress_range ? static_cast<int>((static_cast<float>(m_progress_value) / static_cast<float>(m_progress_range)) * 100.0f) : 0;
  if (percent == m_last_progress_percent && !force)
    return;

  m_last_progress_percent = percent;
  ImGuiFullscreen::UpdateBackgroundProgressDialog(m_name.c_str(), m_status_text, 0, 100, percent);
}

void NoGUIHost::AsyncOpProgressCallback::DisplayError(const char* message)
{
  Log_ErrorPrint(message);
  Host::ReportErrorAsync("Error", message);
}

void NoGUIHost::AsyncOpProgressCallback::DisplayWarning(const char* message)
{
  Log_WarningPrint(message);
}

void NoGUIHost::AsyncOpProgressCallback::DisplayInformation(const char* message)
{
  Log_InfoPrint(message);
}

void NoGUIHost::AsyncOpProgressCallback::DisplayDebugMessage(const char* message)
{
  Log_DebugPrint(message);
}

void NoGUIHost::AsyncOpProgressCallback::ModalError(const char* message)
{
  Log_ErrorPrint(message);
  Host::ReportErrorAsync("Error", message);
}

bool NoGUIHost::AsyncOpProgressCallback::ModalConfirmation(const char* message)
{
  return false;
}

void NoGUIHost::AsyncOpProgressCallback::ModalInformation(const char* message)
{
  Log_InfoPrint(message);
}

void NoGUIHost::AsyncOpProgressCallback::SetCancelled()
{
  m_cancel_requested.store(true, std::memory_order_relaxed);
}

#ifdef __SWITCH__

static int s_nxlink_stdio_handle=-1;
static Result s_romfs_result;
static bool s_socket_initialized;

extern "C" void userAppInit()
{
  SwitchStartup::Begin();
  SwitchStartup::Stage("user-app-init");
  // Optional network logging must not stop a local SD launch.
  const Result socket_result=socketInitializeDefault();
  s_socket_initialized=R_SUCCEEDED(socket_result);
  if(s_socket_initialized) s_nxlink_stdio_handle=nxlinkStdio();
  SwitchStartup::Detail("socket_result=0x%08x nxlink=%d",socket_result,s_nxlink_stdio_handle);
  s_romfs_result=romfsInit();
  SwitchStartup::Detail("romfs_result=0x%08x",s_romfs_result);
  SwitchStartup::Stage("constructors-pending");
}

extern "C" void userAppExit()
{
  SwitchStartup::End();
  if(R_SUCCEEDED(s_romfs_result)) romfsExit();
  if(s_socket_initialized) socketExit();
}
#endif

int main(int argc, char* argv[])
{
#ifdef __SWITCH__
  // Close the C++ log callback before global objects are destroyed on return.
  struct DiagnosticsScope { ~DiagnosticsScope() { SwitchStartup::End(); } } diagnostics_scope;
  SwitchStartup::Stage("main-entered");
  SwitchStartup::InstallLogSink();
  // the earlier we do this the lesser the chance
  // things crash and burn due to applet mode
  if (appletGetAppletType() != AppletType_Application)
  {
    SwitchStartup::Stage("restricted-applet-rejected");
    ErrorApplicationConfig errcfg;
    errorApplicationCreate(
      &errcfg,
      "duckstation requires to be run in application mode. It does not work in applet (\"Album\") mode!"
      "See details for more information.",
      "The hbmenu needs to be started with title override. By default this is"
      "accomplished by pressing R while starting any application from the homemenu\n\n"

      "With Atmosphere's override_config.ini config file this behaviour can be customised.");
    errorApplicationShow(&errcfg);

    return 0;
  }

  if(argc<1 || !argv || !argv[0] || !argv[0][0]) {
    ErrorApplicationConfig errcfg;
    errorApplicationCreate(&errcfg,"DuckStation launch path is missing.",
      "Launch the shared NRO through title override or recreate its DuckStation HOME shortcut. No settings were changed.");
    errorApplicationShow(&errcfg);
    return EXIT_FAILURE;
  }
  switch_program_path = argv[0];
  SwitchStartup::Detail("program_path=%s argc=%d",argv[0],argc);

  // slight hack, but passing arguments with a dash does
  // not seem to work via nxlink so we cannot enable
  // early logging via command line
  if (s_nxlink_stdio_handle != -1)
    NoGUIHost::InitializeEarlyConsole();
#endif

  CrashHandler::Install();

  g_nogui_window = NoGUIHost::CreatePlatform();
  if (!g_nogui_window)
    return EXIT_FAILURE;
#ifdef __SWITCH__
  if(R_FAILED(s_romfs_result)) {
    g_nogui_window->ReportError("Bundled resources unavailable",
      fmt::format("Cannot mount the NRO resources (result 0x{:08X}). Recopy the complete DuckStation-NX NRO to sdmc:/switch/duckstation-nx/duckstation.nro. Existing saves and settings are preserved.",s_romfs_result));
    return EXIT_FAILURE;
  }
#endif

  std::optional<SystemBootParameters> autoboot;
  if (!NoGUIHost::ParseCommandLineParametersAndInitializeConfig(argc, argv, autoboot))
    return EXIT_FAILURE;
#ifdef __SWITCH__
  if(FileSystem::FileExists(Path::Combine(EmuFolders::AppRoot,"frontend-test.flag").c_str()))
    SwitchStartup::SetFrontendTest(true);
  if(SwitchStartup::IsFrontendTest()) {
    autoboot.reset();
    SwitchStartup::Detail("frontend-test: automatic boot and library scan suppressed");
  }
  SwitchStartup::Stage("cpu-thread-start");
#endif

  // the rest of initialization happens on the CPU thread.
  NoGUIHost::HookSignals();
  if(!NoGUIHost::StartCPUThread()) return EXIT_FAILURE;

  if (autoboot)
    NoGUIHost::StartSystem(std::move(autoboot.value()));

  g_nogui_window->RunMessageLoop();

  NoGUIHost::CancelAsyncOp();
  NoGUIHost::StopCPUThread();

  // Ensure log is flushed.
  Log::SetFileOutputParams(false, nullptr);

  NoGUIHost::s_base_settings_interface.reset();
  g_nogui_window.reset();
  return EXIT_SUCCESS;
}
