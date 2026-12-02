# DuckStation-NX baseline parity register

Source revision `3977ff31772387491be0e9405385d0df7a654e48`. Line numbers refer to that revision. The register indexes literal controls, hotkey declarations and configuration reads. Dynamic bindings, generated menus and native applets also require interaction on the console. A pending row records an observation in source and still requires functional verification.

| Original control or key | Original implementation | Menu or configuration location | Verification | Result |
|---|---|---|---|---|
| fullscreenui/address-book-new.png | `src/core/fullscreen_ui.cpp:1385` | Landing | Open page and exercise control | Pending |
| fullscreenui/media-cdrom.png | `src/core/fullscreen_ui.cpp:1391` | Landing | Open page and exercise control | Pending |
| fullscreenui/applications-system.png | `src/core/fullscreen_ui.cpp:1399` | Landing | Open page and exercise control | Pending |
| fullscreenui/controller.png | `src/core/fullscreen_ui.cpp:1406` | Landing | Open page and exercise control | Pending |
| fullscreenui/exit.png | `src/core/fullscreen_ui.cpp:1411` | Landing | Open page and exercise control | Pending |
| fullscreenui/start-file.png | `src/core/fullscreen_ui.cpp:1467` | StartGame | Open page and exercise control | Pending |
| fullscreenui/drive-cdrom.png | `src/core/fullscreen_ui.cpp:1473` | StartGame | Open page and exercise control | Pending |
| fullscreenui/start-bios.png | `src/core/fullscreen_ui.cpp:1479` | StartGame | Open page and exercise control | Pending |
| fullscreenui/back-icon.png | `src/core/fullscreen_ui.cpp:1486` | StartGame | Open page and exercise control | Pending |
| fullscreenui/back-icon.png | `src/core/fullscreen_ui.cpp:1538` | Exit | Open page and exercise control | Pending |
| fullscreenui/exit.png | `src/core/fullscreen_ui.cpp:1546` | Exit | Open page and exercise control | Pending |
| Use Global Setting | `src/core/fullscreen_ui.cpp:2563` | EnumSetting | Open page and exercise control | Pending |
| Unknown | `src/core/fullscreen_ui.cpp:2631` | FloatListSetting | Open page and exercise control | Pending |
| Details | `src/core/fullscreen_ui.cpp:3030` | Summary | Open page and exercise control | Pending |
| Title | `src/core/fullscreen_ui.cpp:3034` | Summary | Open page and exercise control | Pending |
| Serial | `src/core/fullscreen_ui.cpp:3036` | Summary | Open page and exercise control | Pending |
| Type | `src/core/fullscreen_ui.cpp:3038` | Summary | Open page and exercise control | Pending |
| Region | `src/core/fullscreen_ui.cpp:3044` | Summary | Open page and exercise control | Pending |
| Compatibility Rating | `src/core/fullscreen_ui.cpp:3050` | Summary | Open page and exercise control | Pending |
| Path | `src/core/fullscreen_ui.cpp:3056` | Summary | Open page and exercise control | Pending |
| Details unavailable for game not scanned in game list. | `src/core/fullscreen_ui.cpp:3063` | Summary | Open page and exercise control | Pending |
| Options | `src/core/fullscreen_ui.cpp:3066` | Summary | Open page and exercise control | Pending |
| Copy Settings | `src/core/fullscreen_ui.cpp:3068` | Summary | Open page and exercise control | Pending |
| Clear Settings | `src/core/fullscreen_ui.cpp:3073` | Summary | Open page and exercise control | Pending |
| Behavior | `src/core/fullscreen_ui.cpp:3087` | Interface | Open page and exercise control | Pending |
| Pause On Start | `src/core/fullscreen_ui.cpp:3089` | Interface | Open page and exercise control | Pending |
| Confirm Power Off | `src/core/fullscreen_ui.cpp:3097` | Interface | Open page and exercise control | Pending |
| Save State On Exit | `src/core/fullscreen_ui.cpp:3102` | Interface | Open page and exercise control | Pending |
| Apply Per-Game Settings | `src/core/fullscreen_ui.cpp:3121` | Interface | Open page and exercise control | Pending |
| Use Light Theme | `src/core/fullscreen_ui.cpp:3125` | Interface | Open page and exercise control | Pending |
| Swap confirm and back button | `src/core/fullscreen_ui.cpp:3132` | Interface | Open page and exercise control | Pending |
| On-Screen Display | `src/core/fullscreen_ui.cpp:3177` | Interface | Open page and exercise control | Pending |
| OSD Scale | `src/core/fullscreen_ui.cpp:3178` | Interface | Open page and exercise control | Pending |
| Show OSD Messages | `src/core/fullscreen_ui.cpp:3181` | Interface | Open page and exercise control | Pending |
| Show Speed | `src/core/fullscreen_ui.cpp:3184` | Interface | Open page and exercise control | Pending |
| Show FPS | `src/core/fullscreen_ui.cpp:3189` | Interface | Open page and exercise control | Pending |
| Show GPU Statistics | `src/core/fullscreen_ui.cpp:3194` | Interface | Open page and exercise control | Pending |
| Show Latency Statistics | `src/core/fullscreen_ui.cpp:3197` | Interface | Open page and exercise control | Pending |
| Show CPU Usage | `src/core/fullscreen_ui.cpp:3201` | Interface | Open page and exercise control | Pending |
| Show GPU Usage | `src/core/fullscreen_ui.cpp:3204` | Interface | Open page and exercise control | Pending |
| Show Frame Times | `src/core/fullscreen_ui.cpp:3207` | Interface | Open page and exercise control | Pending |
| Show Resolution | `src/core/fullscreen_ui.cpp:3210` | Interface | Open page and exercise control | Pending |
| Show Controller Input | `src/core/fullscreen_ui.cpp:3214` | Interface | Open page and exercise control | Pending |
| BIOS Selection | `src/core/fullscreen_ui.cpp:3231` | BIOS | Open page and exercise control | Pending |
| BIOS to use when emulating {} consoles. | `src/core/fullscreen_ui.cpp:3245` | BIOS | Open page and exercise control | Pending |
| BIOS Directory | `src/core/fullscreen_ui.cpp:3280` | BIOS | Open page and exercise control | Pending |
| Patches | `src/core/fullscreen_ui.cpp:3282` | BIOS | Open page and exercise control | Pending |
| Enable Fast Boot | `src/core/fullscreen_ui.cpp:3284` | BIOS | Open page and exercise control | Pending |
| Enable TTY Logging | `src/core/fullscreen_ui.cpp:3287` | BIOS | Open page and exercise control | Pending |
| Console Settings | `src/core/fullscreen_ui.cpp:3321` | Console | Open page and exercise control | Pending |
| Region | `src/core/fullscreen_ui.cpp:3323` | Console | Open page and exercise control | Pending |
| Enable 8MB RAM | `src/core/fullscreen_ui.cpp:3326` | Console | Open page and exercise control | Pending |
| Disable All Enhancements | `src/core/fullscreen_ui.cpp:3330` | Console | Open page and exercise control | Pending |
| Enable Cheats | `src/core/fullscreen_ui.cpp:3333` | Console | Open page and exercise control | Pending |
| CPU Emulation | `src/core/fullscreen_ui.cpp:3338` | Console | Open page and exercise control | Pending |
| Execution Mode | `src/core/fullscreen_ui.cpp:3340` | Console | Open page and exercise control | Pending |
| Enable Overclocking | `src/core/fullscreen_ui.cpp:3346` | Console | Open page and exercise control | Pending |
| Enable Recompiler ICache | `src/core/fullscreen_ui.cpp:3367` | Console | Open page and exercise control | Pending |
| CD-ROM Emulation | `src/core/fullscreen_ui.cpp:3371` | Console | Open page and exercise control | Pending |
| Read Speedup | `src/core/fullscreen_ui.cpp:3373` | Console | Open page and exercise control | Pending |
| Seek Speedup | `src/core/fullscreen_ui.cpp:3378` | Console | Open page and exercise control | Pending |
| Readahead Sectors | `src/core/fullscreen_ui.cpp:3384` | Console | Open page and exercise control | Pending |
| Preload Images to RAM | `src/core/fullscreen_ui.cpp:3389` | Console | Open page and exercise control | Pending |
| Apply Image Patches | `src/core/fullscreen_ui.cpp:3393` | Console | Open page and exercise control | Pending |
| Speed Control | `src/core/fullscreen_ui.cpp:3440` | Emulation | Open page and exercise control | Pending |
| Emulation Speed | `src/core/fullscreen_ui.cpp:3441` | Emulation | Open page and exercise control | Pending |
| Fast Forward Speed | `src/core/fullscreen_ui.cpp:3446` | Emulation | Open page and exercise control | Pending |
| Turbo Speed | `src/core/fullscreen_ui.cpp:3451` | Emulation | Open page and exercise control | Pending |
| Latency Control | `src/core/fullscreen_ui.cpp:3457` | Emulation | Open page and exercise control | Pending |
| Vertical Sync (VSync) | `src/core/fullscreen_ui.cpp:3458` | Emulation | Open page and exercise control | Pending |
| Sync To Host Refresh Rate | `src/core/fullscreen_ui.cpp:3463` | Emulation | Open page and exercise control | Pending |
| Optimal Frame Pacing | `src/core/fullscreen_ui.cpp:3468` | Emulation | Open page and exercise control | Pending |
| Reduce Input Latency | `src/core/fullscreen_ui.cpp:3475` | Emulation | Open page and exercise control | Pending |
| Frame Time Buffer | `src/core/fullscreen_ui.cpp:3481` | Emulation | Open page and exercise control | Pending |
| Runahead/Rewind | `src/core/fullscreen_ui.cpp:3487` | Emulation | Open page and exercise control | Pending |
| Enable Rewinding | `src/core/fullscreen_ui.cpp:3489` | Emulation | Open page and exercise control | Pending |
| Rewind Save Frequency | `src/core/fullscreen_ui.cpp:3492` | Emulation | Open page and exercise control | Pending |
| Rewind Save Slots | `src/core/fullscreen_ui.cpp:3496` | Emulation | Open page and exercise control | Pending |
| Runahead | `src/core/fullscreen_ui.cpp:3510` | Emulation | Open page and exercise control | Pending |
| Native Switch controllers | `src/core/fullscreen_ui.cpp:3677` | Controller | Open page and exercise control | Pending |
| Connect Controllers | `src/core/fullscreen_ui.cpp:3678` | Controller | Open page and exercise control | Pending |
| Automatic player ports and multitap | `src/core/fullscreen_ui.cpp:3680` | Controller | Open page and exercise control | Pending |
| Player order | `src/core/fullscreen_ui.cpp:3683` | Controller | Open page and exercise control | Pending |
| Controller layout | `src/core/fullscreen_ui.cpp:3692` | Controller | Open page and exercise control | Pending |
| PlayStation controller type | `src/core/fullscreen_ui.cpp:3699` | Controller | Open page and exercise control | Pending |
| SL/SR = L2/R2; corner shoulders = L1/R1. One stick cannot control both characters at once. | `src/core/fullscreen_ui.cpp:3713` | Controller | Open page and exercise control | Pending |
| The sideways stick drives the left analog stick and D-pad. Right analog stick is unavailable. | `src/core/fullscreen_ui.cpp:3716` | Controller | Open page and exercise control | Pending |
| Stick click = Select. Tap +/- for Start; hold 0.65 seconds for the quick menu. | `src/core/fullscreen_ui.cpp:3717` | Controller | Open page and exercise control | Pending |
| Physical face positions match PlayStation. Press both stick clicks for the quick menu. | `src/core/fullscreen_ui.cpp:3720` | Controller | Open page and exercise control | Pending |
| Reset this layout to automatic defaults | `src/core/fullscreen_ui.cpp:3722` | Controller | Open page and exercise control | Pending |
| Reset game mapping overrides | `src/core/fullscreen_ui.cpp:3728` | Controller | Open page and exercise control | Pending |
| This game's mappings (otherwise inherit global) | `src/core/fullscreen_ui.cpp:3736` | Controller | Open page and exercise control | Pending |
| {}##{} | `src/core/fullscreen_ui.cpp:3752` | Controller | Open page and exercise control | Pending |
| Hide advanced controller settings | `src/core/fullscreen_ui.cpp:3767` | Controller | Open page and exercise control | Pending |
| Configuration | `src/core/fullscreen_ui.cpp:3773` | Controller | Open page and exercise control | Pending |
| Per-Game Configuration | `src/core/fullscreen_ui.cpp:3777` | Controller | Open page and exercise control | Pending |
| Copy Global Settings | `src/core/fullscreen_ui.cpp:3800` | Controller | Open page and exercise control | Pending |
| Reset Settings | `src/core/fullscreen_ui.cpp:3806` | Controller | Open page and exercise control | Pending |
| Load Profile | `src/core/fullscreen_ui.cpp:3813` | Controller | Open page and exercise control | Pending |
| Save Profile | `src/core/fullscreen_ui.cpp:3818` | Controller | Open page and exercise control | Pending |
| Input Sources | `src/core/fullscreen_ui.cpp:3824` | Controller | Open page and exercise control | Pending |
| Multitap | `src/core/fullscreen_ui.cpp:3840` | Controller | Open page and exercise control | Pending |
| Multitap Mode | `src/core/fullscreen_ui.cpp:3841` | Controller | Open page and exercise control | Pending |
| Controller Port {}{} | `src/core/fullscreen_ui.cpp:3871` | Controller | Open page and exercise control | Pending |
| Controller Port {} | `src/core/fullscreen_ui.cpp:3876` | Controller | Open page and exercise control | Pending |
| {}##type{} | `src/core/fullscreen_ui.cpp:3884` | Controller | Open page and exercise control | Pending |
| Automatic Mapping | `src/core/fullscreen_ui.cpp:3912` | Controller | Open page and exercise control | Pending |
| Controller Port {}{} Macros | `src/core/fullscreen_ui.cpp:3926` | Controller | Open page and exercise control | Pending |
| Controller Port {} Macros | `src/core/fullscreen_ui.cpp:3931` | Controller | Open page and exercise control | Pending |
| Macro {} Buttons | `src/core/fullscreen_ui.cpp:3960` | Controller | Open page and exercise control | Pending |
| OK | `src/core/fullscreen_ui.cpp:4058` | Controller | Open page and exercise control | Pending |
| Controller Port {}{} Settings | `src/core/fullscreen_ui.cpp:4073` | Controller | Open page and exercise control | Pending |
| Controller Port {} Settings | `src/core/fullscreen_ui.cpp:4079` | Controller | Open page and exercise control | Pending |
| Hotkeys | `src/core/fullscreen_ui.cpp:4128` | Hotkey | Open page and exercise control | Pending |
| Settings and Operations | `src/core/fullscreen_ui.cpp:4149` | MemoryCard | Open page and exercise control | Pending |
| Memory Card Directory | `src/core/fullscreen_ui.cpp:4150` | MemoryCard | Open page and exercise control | Pending |
| Reset Memory Card Directory | `src/core/fullscreen_ui.cpp:4153` | MemoryCard | Open page and exercise control | Pending |
| Use Single Card For Multi-Disc Games | `src/core/fullscreen_ui.cpp:4160` | MemoryCard | Open page and exercise control | Pending |
| Memory Card Port {} | `src/core/fullscreen_ui.cpp:4167` | MemoryCard | Open page and exercise control | Pending |
| Memory Card {} Type | `src/core/fullscreen_ui.cpp:4171` | MemoryCard | Open page and exercise control | Pending |
| The selected memory card image will be used in shared mode for this slot. | `src/core/fullscreen_ui.cpp:4190` | MemoryCard | Open page and exercise control | Pending |
| Device Settings | `src/core/fullscreen_ui.cpp:4268` | Display | Open page and exercise control | Pending |
| GPU Renderer | `src/core/fullscreen_ui.cpp:4270` | Display | Open page and exercise control | Pending |
| Threaded Rendering | `src/core/fullscreen_ui.cpp:4398` | Display | Open page and exercise control | Pending |
| Use Software Renderer For Readbacks | `src/core/fullscreen_ui.cpp:4410` | Display | Open page and exercise control | Pending |
| Rendering | `src/core/fullscreen_ui.cpp:4417` | Display | Open page and exercise control | Pending |
| Internal Resolution | `src/core/fullscreen_ui.cpp:4419` | Display | Open page and exercise control | Pending |
| Texture Filtering | `src/core/fullscreen_ui.cpp:4424` | Display | Open page and exercise control | Pending |
| Line Detection | `src/core/fullscreen_ui.cpp:4429` | Display | Open page and exercise control | Pending |
| True Color Rendering | `src/core/fullscreen_ui.cpp:4436` | Display | Open page and exercise control | Pending |
| True Color Debanding | `src/core/fullscreen_ui.cpp:4440` | Display | Open page and exercise control | Pending |
| Widescreen Hack | `src/core/fullscreen_ui.cpp:4445` | Display | Open page and exercise control | Pending |
| PGXP Geometry Correction | `src/core/fullscreen_ui.cpp:4449` | Display | Open page and exercise control | Pending |
| Screen Display | `src/core/fullscreen_ui.cpp:4455` | Display | Open page and exercise control | Pending |
| Aspect Ratio | `src/core/fullscreen_ui.cpp:4457` | Display | Open page and exercise control | Pending |
| Deinterlacing Mode | `src/core/fullscreen_ui.cpp:4463` | Display | Open page and exercise control | Pending |
| Crop Mode | `src/core/fullscreen_ui.cpp:4471` | Display | Open page and exercise control | Pending |
| Position | `src/core/fullscreen_ui.cpp:4476` | Display | Open page and exercise control | Pending |
| Downsampling | `src/core/fullscreen_ui.cpp:4481` | Display | Open page and exercise control | Pending |
| Downsampling Display Scale | `src/core/fullscreen_ui.cpp:4493` | Display | Open page and exercise control | Pending |
| Scaling | `src/core/fullscreen_ui.cpp:4499` | Display | Open page and exercise control | Pending |
| Screenshot Size | `src/core/fullscreen_ui.cpp:4505` | Display | Open page and exercise control | Pending |
| Screenshot Format | `src/core/fullscreen_ui.cpp:4510` | Display | Open page and exercise control | Pending |
| Screenshot Quality | `src/core/fullscreen_ui.cpp:4515` | Display | Open page and exercise control | Pending |
| Enhancements | `src/core/fullscreen_ui.cpp:4519` | Display | Open page and exercise control | Pending |
| Scaled Dithering | `src/core/fullscreen_ui.cpp:4520` | Display | Open page and exercise control | Pending |
| Disable Interlacing | `src/core/fullscreen_ui.cpp:4526` | Display | Open page and exercise control | Pending |
| Force NTSC Timings | `src/core/fullscreen_ui.cpp:4531` | Display | Open page and exercise control | Pending |
| Force 4:3 For 24-Bit Display | `src/core/fullscreen_ui.cpp:4536` | Display | Open page and exercise control | Pending |
| Chroma Smoothing For 24-Bit Display | `src/core/fullscreen_ui.cpp:4540` | Display | Open page and exercise control | Pending |
| PGXP (Precision Geometry Transform Pipeline) | `src/core/fullscreen_ui.cpp:4545` | Display | Open page and exercise control | Pending |
| Perspective Correct Textures | `src/core/fullscreen_ui.cpp:4550` | Display | Open page and exercise control | Pending |
| Perspective Correct Colors | `src/core/fullscreen_ui.cpp:4554` | Display | Open page and exercise control | Pending |
| Culling Correction | `src/core/fullscreen_ui.cpp:4558` | Display | Open page and exercise control | Pending |
| Preserve Projection Precision | `src/core/fullscreen_ui.cpp:4561` | Display | Open page and exercise control | Pending |
| Depth Buffer | `src/core/fullscreen_ui.cpp:4565` | Display | Open page and exercise control | Pending |
| CPU Mode | `src/core/fullscreen_ui.cpp:4568` | Display | Open page and exercise control | Pending |
| Texture Replacements | `src/core/fullscreen_ui.cpp:4572` | Display | Open page and exercise control | Pending |
| Enable VRAM Write Texture Replacement | `src/core/fullscreen_ui.cpp:4574` | Display | Open page and exercise control | Pending |
| Preload Replacement Textures | `src/core/fullscreen_ui.cpp:4577` | Display | Open page and exercise control | Pending |
| Controls | `src/core/fullscreen_ui.cpp:4611` | PostProcessing | Open page and exercise control | Pending |
| Enable Post Processing | `src/core/fullscreen_ui.cpp:4613` | PostProcessing | Open page and exercise control | Pending |
| Reload Shaders | `src/core/fullscreen_ui.cpp:4617` | PostProcessing | Open page and exercise control | Pending |
| Operations | `src/core/fullscreen_ui.cpp:4625` | PostProcessing | Open page and exercise control | Pending |
| Add Shader | `src/core/fullscreen_ui.cpp:4627` | PostProcessing | Open page and exercise control | Pending |
| Clear Shaders | `src/core/fullscreen_ui.cpp:4661` | PostProcessing | Open page and exercise control | Pending |
| Remove From Chain | `src/core/fullscreen_ui.cpp:4691` | PostProcessing | Open page and exercise control | Pending |
| Move Up | `src/core/fullscreen_ui.cpp:4697` | PostProcessing | Open page and exercise control | Pending |
| Move Down | `src/core/fullscreen_ui.cpp:4704` | PostProcessing | Open page and exercise control | Pending |
| Audio Control | `src/core/fullscreen_ui.cpp:4979` | Audio | Open page and exercise control | Pending |
| Output Volume | `src/core/fullscreen_ui.cpp:4981` | Audio | Open page and exercise control | Pending |
| Fast Forward Volume | `src/core/fullscreen_ui.cpp:4984` | Audio | Open page and exercise control | Pending |
| Mute All Sound | `src/core/fullscreen_ui.cpp:4987` | Audio | Open page and exercise control | Pending |
| Mute CD Audio | `src/core/fullscreen_ui.cpp:4990` | Audio | Open page and exercise control | Pending |
| Backend Settings | `src/core/fullscreen_ui.cpp:4995` | Audio | Open page and exercise control | Pending |
| Audio Backend | `src/core/fullscreen_ui.cpp:4997` | Audio | Open page and exercise control | Pending |
| Stretch Mode | `src/core/fullscreen_ui.cpp:5002` | Audio | Open page and exercise control | Pending |
| Buffer Size | `src/core/fullscreen_ui.cpp:5006` | Audio | Open page and exercise control | Pending |
| Output Latency | `src/core/fullscreen_ui.cpp:5023` | Audio | Open page and exercise control | Pending |
| Settings | `src/core/fullscreen_ui.cpp:5067` | Achievements | Open page and exercise control | Pending |
| Enable Achievements | `src/core/fullscreen_ui.cpp:5068` | Achievements | Open page and exercise control | Pending |
| Local Offline Achievements | `src/core/fullscreen_ui.cpp:5075` | Achievements | Open page and exercise control | Pending |
| Library Achievement Support | `src/core/fullscreen_ui.cpp:5079` | Achievements | Open page and exercise control | Pending |
| Download Library Achievements | `src/core/fullscreen_ui.cpp:5082` | Achievements | Open page and exercise control | Pending |
| Hardcore Mode | `src/core/fullscreen_ui.cpp:5088` | Achievements | Open page and exercise control | Pending |
| Achievement Notifications | `src/core/fullscreen_ui.cpp:5097` | Achievements | Open page and exercise control | Pending |
| Leaderboard Notifications | `src/core/fullscreen_ui.cpp:5101` | Achievements | Open page and exercise control | Pending |
| Sound Effects | `src/core/fullscreen_ui.cpp:5104` | Achievements | Open page and exercise control | Pending |
| Enable In-Game Overlays | `src/core/fullscreen_ui.cpp:5108` | Achievements | Open page and exercise control | Pending |
| Encore Mode | `src/core/fullscreen_ui.cpp:5112` | Achievements | Open page and exercise control | Pending |
| Spectator Mode | `src/core/fullscreen_ui.cpp:5115` | Achievements | Open page and exercise control | Pending |
| Test Unofficial Achievements | `src/core/fullscreen_ui.cpp:5119` | Achievements | Open page and exercise control | Pending |
| Account | `src/core/fullscreen_ui.cpp:5127` | Achievements | Open page and exercise control | Pending |
| Username: {} | `src/core/fullscreen_ui.cpp:5131` | Achievements | Open page and exercise control | Pending |
| Login token generated on {} | `src/core/fullscreen_ui.cpp:5140` | Achievements | Open page and exercise control | Pending |
| Logout | `src/core/fullscreen_ui.cpp:5145` | Achievements | Open page and exercise control | Pending |
| Not Logged In | `src/core/fullscreen_ui.cpp:5152` | Achievements | Open page and exercise control | Pending |
| Login | `src/core/fullscreen_ui.cpp:5155` | Achievements | Open page and exercise control | Pending |
| Current Game | `src/core/fullscreen_ui.cpp:5159` | Achievements | Open page and exercise control | Pending |
| Game: {} ({}) | `src/core/fullscreen_ui.cpp:5165` | Achievements | Open page and exercise control | Pending |
| Rich presence inactive or unsupported. | `src/core/fullscreen_ui.cpp:5177` | Achievements | Open page and exercise control | Pending |
| Game not loaded or no RetroAchievements available. | `src/core/fullscreen_ui.cpp:5185` | Achievements | Open page and exercise control | Pending |
| Logging Settings | `src/core/fullscreen_ui.cpp:5199` | Advanced | Open page and exercise control | Pending |
| Log Level | `src/core/fullscreen_ui.cpp:5200` | Advanced | Open page and exercise control | Pending |
| Log To System Console | `src/core/fullscreen_ui.cpp:5204` | Advanced | Open page and exercise control | Pending |
| Log To Debug Console | `src/core/fullscreen_ui.cpp:5206` | Advanced | Open page and exercise control | Pending |
| Log To File | `src/core/fullscreen_ui.cpp:5208` | Advanced | Open page and exercise control | Pending |
| Debugging Settings | `src/core/fullscreen_ui.cpp:5211` | Advanced | Open page and exercise control | Pending |
| Use Debug GPU Device | `src/core/fullscreen_ui.cpp:5213` | Advanced | Open page and exercise control | Pending |
| Allow Booting Without SBI File | `src/core/fullscreen_ui.cpp:5223` | Advanced | Open page and exercise control | Pending |
| Create Save State Backups | `src/core/fullscreen_ui.cpp:5227` | Advanced | Open page and exercise control | Pending |
| Load Devices From Save States | `src/core/fullscreen_ui.cpp:5230` | Advanced | Open page and exercise control | Pending |
| Display Settings | `src/core/fullscreen_ui.cpp:5235` | Advanced | Open page and exercise control | Pending |
| Show Status Indicators | `src/core/fullscreen_ui.cpp:5236` | Advanced | Open page and exercise control | Pending |
| Show Enhancement Settings | `src/core/fullscreen_ui.cpp:5239` | Advanced | Open page and exercise control | Pending |
| Display FPS Limit | `src/core/fullscreen_ui.cpp:5242` | Advanced | Open page and exercise control | Pending |
| Stretch Display Vertically | `src/core/fullscreen_ui.cpp:5246` | Advanced | Open page and exercise control | Pending |
| Wireframe Rendering | `src/core/fullscreen_ui.cpp:5250` | Advanced | Open page and exercise control | Pending |
| PGXP Settings | `src/core/fullscreen_ui.cpp:5256` | Advanced | Open page and exercise control | Pending |
| Enable PGXP Vertex Cache | `src/core/fullscreen_ui.cpp:5260` | Advanced | Open page and exercise control | Pending |
| PGXP Geometry Tolerance | `src/core/fullscreen_ui.cpp:5263` | Advanced | Open page and exercise control | Pending |
| PGXP Depth Clear Threshold | `src/core/fullscreen_ui.cpp:5267` | Advanced | Open page and exercise control | Pending |
| Texture Dumping | `src/core/fullscreen_ui.cpp:5272` | Advanced | Open page and exercise control | Pending |
| Dump Replaceable VRAM Writes | `src/core/fullscreen_ui.cpp:5274` | Advanced | Open page and exercise control | Pending |
| Set VRAM Write Dump Alpha Channel | `src/core/fullscreen_ui.cpp:5277` | Advanced | Open page and exercise control | Pending |
| CPU Emulation | `src/core/fullscreen_ui.cpp:5281` | Advanced | Open page and exercise control | Pending |
| Enable Recompiler ICache | `src/core/fullscreen_ui.cpp:5283` | Advanced | Open page and exercise control | Pending |
| Enable Recompiler Memory Exceptions | `src/core/fullscreen_ui.cpp:5287` | Advanced | Open page and exercise control | Pending |
| Enable Recompiler Block Linking | `src/core/fullscreen_ui.cpp:5290` | Advanced | Open page and exercise control | Pending |
| Recompiler Fast Memory Access | `src/core/fullscreen_ui.cpp:5294` | Advanced | Open page and exercise control | Pending |
| CD-ROM Emulation | `src/core/fullscreen_ui.cpp:5299` | Advanced | Open page and exercise control | Pending |
| Enable Region Check | `src/core/fullscreen_ui.cpp:5301` | Advanced | Open page and exercise control | Pending |
| Resume Game | `src/core/fullscreen_ui.cpp:5439` | PauseMenu | Open page and exercise control | Pending |
| Connect Controllers | `src/core/fullscreen_ui.cpp:5443` | PauseMenu | Open page and exercise control | Pending |
| Toggle Fast Forward | `src/core/fullscreen_ui.cpp:5447` | PauseMenu | Open page and exercise control | Pending |
| Load State | `src/core/fullscreen_ui.cpp:5453` | PauseMenu | Open page and exercise control | Pending |
| Save State | `src/core/fullscreen_ui.cpp:5459` | PauseMenu | Open page and exercise control | Pending |
| Cheat List | `src/core/fullscreen_ui.cpp:5465` | PauseMenu | Open page and exercise control | Pending |
| Toggle Analog | `src/core/fullscreen_ui.cpp:5472` | PauseMenu | Open page and exercise control | Pending |
| Game Properties | `src/core/fullscreen_ui.cpp:5478` | PauseMenu | Open page and exercise control | Pending |
| Achievements | `src/core/fullscreen_ui.cpp:5483` | PauseMenu | Open page and exercise control | Pending |
| Save Screenshot | `src/core/fullscreen_ui.cpp:5493` | PauseMenu | Open page and exercise control | Pending |
| Change Disc | `src/core/fullscreen_ui.cpp:5499` | PauseMenu | Open page and exercise control | Pending |
| Settings | `src/core/fullscreen_ui.cpp:5505` | PauseMenu | Open page and exercise control | Pending |
| Close Game | `src/core/fullscreen_ui.cpp:5508` | PauseMenu | Open page and exercise control | Pending |
| Back To Pause Menu | `src/core/fullscreen_ui.cpp:5527` | PauseMenu | Open page and exercise control | Pending |
| Reset System | `src/core/fullscreen_ui.cpp:5530` | PauseMenu | Open page and exercise control | Pending |
| Exit And Save State | `src/core/fullscreen_ui.cpp:5536` | PauseMenu | Open page and exercise control | Pending |
| Exit Without Saving | `src/core/fullscreen_ui.cpp:5539` | PauseMenu | Open page and exercise control | Pending |
| Leaderboards | `src/core/fullscreen_ui.cpp:5558` | PauseMenu | Open page and exercise control | Pending |
| Load State | `src/core/fullscreen_ui.cpp:5874` | SaveStateSelector | Open page and exercise control | Pending |
| Delete Save | `src/core/fullscreen_ui.cpp:5886` | SaveStateSelector | Open page and exercise control | Pending |
| Close Menu | `src/core/fullscreen_ui.cpp:5912` | SaveStateSelector | Open page and exercise control | Pending |
| Load State | `src/core/fullscreen_ui.cpp:6126` | ResumeStateSelector | Open page and exercise control | Pending |
| Clean Boot | `src/core/fullscreen_ui.cpp:6132` | ResumeStateSelector | Open page and exercise control | Pending |
| Delete State | `src/core/fullscreen_ui.cpp:6138` | ResumeStateSelector | Open page and exercise control | Pending |
| Cancel | `src/core/fullscreen_ui.cpp:6151` | ResumeStateSelector | Open page and exercise control | Pending |
| Search Directories | `src/core/fullscreen_ui.cpp:6838` | GameListSettings | Open page and exercise control | Pending |
| Add Game / CUE File | `src/core/fullscreen_ui.cpp:6840` | GameListSettings | Open page and exercise control | Pending |
| Scan Issues | `src/core/fullscreen_ui.cpp:6886` | GameListSettings | Open page and exercise control | Pending |
| Add Search Directory | `src/core/fullscreen_ui.cpp:6893` | GameListSettings | Open page and exercise control | Pending |
| List Settings | `src/core/fullscreen_ui.cpp:6984` | GameListSettings | Open page and exercise control | Pending |
| Default View | `src/core/fullscreen_ui.cpp:6991` | GameListSettings | Open page and exercise control | Pending |
| Sort By | `src/core/fullscreen_ui.cpp:6994` | GameListSettings | Open page and exercise control | Pending |
| Sort Reversed | `src/core/fullscreen_ui.cpp:6997` | GameListSettings | Open page and exercise control | Pending |
| Cover Settings | `src/core/fullscreen_ui.cpp:7003` | GameListSettings | Open page and exercise control | Pending |
| Covers Directory | `src/core/fullscreen_ui.cpp:7005` | GameListSettings | Open page and exercise control | Pending |
| Download Covers | `src/core/fullscreen_ui.cpp:7006` | GameListSettings | Open page and exercise control | Pending |
| Operations | `src/core/fullscreen_ui.cpp:7017` | GameListSettings | Open page and exercise control | Pending |
| Scan For New Games | `src/core/fullscreen_ui.cpp:7019` | GameListSettings | Open page and exercise control | Pending |
| Rescan All Games | `src/core/fullscreen_ui.cpp:7024` | GameListSettings | Open page and exercise control | Pending |
| Close | `src/core/fullscreen_ui.cpp:7162` | About | Open page and exercise control | Pending |
| OpenPauseMenu | `src/core/hotkeys.cpp:152` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| FastForward | `src/core/hotkeys.cpp:159` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ToggleFastForward | `src/core/hotkeys.cpp:166` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Turbo | `src/core/hotkeys.cpp:172` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ToggleTurbo | `src/core/hotkeys.cpp:178` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ToggleFullscreen | `src/core/hotkeys.cpp:185` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| TogglePause | `src/core/hotkeys.cpp:191` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| PowerOff | `src/core/hotkeys.cpp:197` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Screenshot | `src/core/hotkeys.cpp:204` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| OpenAchievements | `src/core/hotkeys.cpp:211` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| OpenLeaderboards | `src/core/hotkeys.cpp:217` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Reset | `src/core/hotkeys.cpp:224` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ChangeDisc | `src/core/hotkeys.cpp:229` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| SwapMemoryCards | `src/core/hotkeys.cpp:240` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| FrameStep | `src/core/hotkeys.cpp:247` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Rewind | `src/core/hotkeys.cpp:254` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ToggleCheats | `src/core/hotkeys.cpp:261` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ToggleOverclocking | `src/core/hotkeys.cpp:274` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| IncreaseEmulationSpeed | `src/core/hotkeys.cpp:302` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| DecreaseEmulationSpeed | `src/core/hotkeys.cpp:314` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ResetEmulationSpeed | `src/core/hotkeys.cpp:326` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ToggleSoftwareRendering | `src/core/hotkeys.cpp:338` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| TogglePGXP | `src/core/hotkeys.cpp:344` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| IncreaseResolutionScale | `src/core/hotkeys.cpp:372` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| DecreaseResolutionScale | `src/core/hotkeys.cpp:378` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| TogglePostProcessing | `src/core/hotkeys.cpp:384` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ReloadPostProcessingShaders | `src/core/hotkeys.cpp:390` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ReloadTextureReplacements | `src/core/hotkeys.cpp:396` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| ToggleWidescreen | `src/core/hotkeys.cpp:406` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| TogglePGXPDepth | `src/core/hotkeys.cpp:412` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| TogglePGXPCPU | `src/core/hotkeys.cpp:433` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| AudioMute | `src/core/hotkeys.cpp:463` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| AudioCDAudioMute | `src/core/hotkeys.cpp:482` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| AudioVolumeUp | `src/core/hotkeys.cpp:494` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| AudioVolumeDown | `src/core/hotkeys.cpp:508` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| LoadSelectedSaveState | `src/core/hotkeys.cpp:524` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| SaveSelectedSaveState | `src/core/hotkeys.cpp:529` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| SelectPreviousSaveStateSlot | `src/core/hotkeys.cpp:534` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| SelectNextSaveStateSlot | `src/core/hotkeys.cpp:539` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| SaveStateAndSelectNextSlot | `src/core/hotkeys.cpp:544` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| UndoLoadState | `src/core/hotkeys.cpp:553` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 1 | `src/core/hotkeys.cpp:572` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 1 | `src/core/hotkeys.cpp:573` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 2 | `src/core/hotkeys.cpp:574` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 2 | `src/core/hotkeys.cpp:575` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 3 | `src/core/hotkeys.cpp:576` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 3 | `src/core/hotkeys.cpp:577` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 4 | `src/core/hotkeys.cpp:578` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 4 | `src/core/hotkeys.cpp:579` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 5 | `src/core/hotkeys.cpp:580` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 5 | `src/core/hotkeys.cpp:581` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 6 | `src/core/hotkeys.cpp:582` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 6 | `src/core/hotkeys.cpp:583` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 7 | `src/core/hotkeys.cpp:584` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 7 | `src/core/hotkeys.cpp:585` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 8 | `src/core/hotkeys.cpp:586` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 8 | `src/core/hotkeys.cpp:587` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 9 | `src/core/hotkeys.cpp:588` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 9 | `src/core/hotkeys.cpp:589` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Game State 10 | `src/core/hotkeys.cpp:590` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Game State 10 | `src/core/hotkeys.cpp:591` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 1 | `src/core/hotkeys.cpp:593` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 1 | `src/core/hotkeys.cpp:594` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 2 | `src/core/hotkeys.cpp:595` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 2 | `src/core/hotkeys.cpp:596` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 3 | `src/core/hotkeys.cpp:597` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 3 | `src/core/hotkeys.cpp:598` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 4 | `src/core/hotkeys.cpp:599` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 4 | `src/core/hotkeys.cpp:600` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 5 | `src/core/hotkeys.cpp:601` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 5 | `src/core/hotkeys.cpp:602` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 6 | `src/core/hotkeys.cpp:603` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 6 | `src/core/hotkeys.cpp:604` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 7 | `src/core/hotkeys.cpp:605` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 7 | `src/core/hotkeys.cpp:606` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 8 | `src/core/hotkeys.cpp:607` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 8 | `src/core/hotkeys.cpp:608` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 9 | `src/core/hotkeys.cpp:609` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 9 | `src/core/hotkeys.cpp:610` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Load Global State 10 | `src/core/hotkeys.cpp:611` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Save Global State 10 | `src/core/hotkeys.cpp:612` | Controllers / Hotkeys | Bind then trigger in applicable game state | Pending |
| Console / Region | `src/core/settings.cpp:134` | Stored configuration | Load non-default value and compare after restart | Pending |
| Console / Enable8MBRAM | `src/core/settings.cpp:136` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / EmulationSpeed | `src/core/settings.cpp:138` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / FastForwardSpeed | `src/core/settings.cpp:139` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / TurboSpeed | `src/core/settings.cpp:140` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / SyncToHostRefreshRate | `src/core/settings.cpp:141` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / IncreaseTimerResolution | `src/core/settings.cpp:142` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / InhibitScreensaver | `src/core/settings.cpp:143` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / StartPaused | `src/core/settings.cpp:144` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / StartFullscreen | `src/core/settings.cpp:145` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / PauseOnFocusLoss | `src/core/settings.cpp:146` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / SaveStateOnExit | `src/core/settings.cpp:147` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / CreateSaveStateBackups | `src/core/settings.cpp:148` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / CompressSaveStates | `src/core/settings.cpp:149` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / ConfirmPowerOff | `src/core/settings.cpp:150` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / LoadDevicesFromSaveStates | `src/core/settings.cpp:151` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / ApplyCompatibilitySettings | `src/core/settings.cpp:152` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / ApplyGameSettings | `src/core/settings.cpp:153` | Stored configuration | Load non-default value and compare after restart | Pending |
| Console / EnableCheats | `src/core/settings.cpp:154` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / DisableAllEnhancements | `src/core/settings.cpp:155` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / EnableDiscordPresence | `src/core/settings.cpp:156` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / RewindEnable | `src/core/settings.cpp:157` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / RewindFrequency | `src/core/settings.cpp:158` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / RewindSaveSlots | `src/core/settings.cpp:159` | Stored configuration | Load non-default value and compare after restart | Pending |
| Main / RunaheadFrameCount | `src/core/settings.cpp:160` | Stored configuration | Load non-default value and compare after restart | Pending |
| CPU / ExecutionMode | `src/core/settings.cpp:164` | Stored configuration | Load non-default value and compare after restart | Pending |
| CPU / OverclockNumerator | `src/core/settings.cpp:166` | Stored configuration | Load non-default value and compare after restart | Pending |
| CPU / OverclockDenominator | `src/core/settings.cpp:167` | Stored configuration | Load non-default value and compare after restart | Pending |
| CPU / OverclockEnable | `src/core/settings.cpp:168` | Stored configuration | Load non-default value and compare after restart | Pending |
| CPU / RecompilerMemoryExceptions | `src/core/settings.cpp:170` | Stored configuration | Load non-default value and compare after restart | Pending |
| CPU / RecompilerBlockLinking | `src/core/settings.cpp:171` | Stored configuration | Load non-default value and compare after restart | Pending |
| CPU / RecompilerICache | `src/core/settings.cpp:172` | Stored configuration | Load non-default value and compare after restart | Pending |
| CPU / FastmemMode | `src/core/settings.cpp:174` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / Renderer | `src/core/settings.cpp:177` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / Adapter | `src/core/settings.cpp:179` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / ResolutionScale | `src/core/settings.cpp:180` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / Multisamples | `src/core/settings.cpp:181` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / UseDebugDevice | `src/core/settings.cpp:182` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / DisableShaderCache | `src/core/settings.cpp:183` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / DisableDualSourceBlend | `src/core/settings.cpp:184` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / DisableFramebufferFetch | `src/core/settings.cpp:185` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / DisableTextureBuffers | `src/core/settings.cpp:186` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / DisableTextureCopyToSelf | `src/core/settings.cpp:187` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PerSampleShading | `src/core/settings.cpp:188` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / UseThread | `src/core/settings.cpp:189` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / UseSoftwareRendererForReadbacks | `src/core/settings.cpp:190` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / ThreadedPresentation | `src/core/settings.cpp:191` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / TrueColor | `src/core/settings.cpp:192` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / Debanding | `src/core/settings.cpp:193` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / ScaledDithering | `src/core/settings.cpp:194` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / TextureFilter | `src/core/settings.cpp:197` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / LineDetectMode | `src/core/settings.cpp:201` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / DownsampleMode | `src/core/settings.cpp:205` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / DownsampleScale | `src/core/settings.cpp:207` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / WireframeMode | `src/core/settings.cpp:210` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / DisableInterlacing | `src/core/settings.cpp:212` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / ForceNTSCTimings | `src/core/settings.cpp:213` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / WidescreenHack | `src/core/settings.cpp:214` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / ChromaSmoothing24Bit | `src/core/settings.cpp:215` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPEnable | `src/core/settings.cpp:216` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPCulling | `src/core/settings.cpp:217` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPTextureCorrection | `src/core/settings.cpp:218` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPColorCorrection | `src/core/settings.cpp:219` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPVertexCache | `src/core/settings.cpp:220` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPCPU | `src/core/settings.cpp:221` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPPreserveProjFP | `src/core/settings.cpp:222` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPTolerance | `src/core/settings.cpp:223` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPDepthBuffer | `src/core/settings.cpp:224` | Stored configuration | Load non-default value and compare after restart | Pending |
| GPU / PGXPDepthClearThreshold | `src/core/settings.cpp:225` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / DeinterlacingMode | `src/core/settings.cpp:228` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / CropMode | `src/core/settings.cpp:234` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / AspectRatio | `src/core/settings.cpp:238` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / CustomAspectRatioNumerator | `src/core/settings.cpp:241` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / CustomAspectRatioDenominator | `src/core/settings.cpp:243` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / Alignment | `src/core/settings.cpp:246` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / Scaling | `src/core/settings.cpp:249` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ExclusiveFullscreenControl | `src/core/settings.cpp:253` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ScreenshotMode | `src/core/settings.cpp:259` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ScreenshotFormat | `src/core/settings.cpp:263` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ScreenshotQuality | `src/core/settings.cpp:268` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / OptimalFramePacing | `src/core/settings.cpp:269` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / PreFrameSleep | `src/core/settings.cpp:270` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / PreFrameSleepBuffer | `src/core/settings.cpp:272` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / VSync | `src/core/settings.cpp:273` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / Force4_3For24Bit | `src/core/settings.cpp:274` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ActiveStartOffset | `src/core/settings.cpp:275` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ActiveEndOffset | `src/core/settings.cpp:276` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / LineStartOffset | `src/core/settings.cpp:277` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / LineEndOffset | `src/core/settings.cpp:278` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowOSDMessages | `src/core/settings.cpp:279` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowFPS | `src/core/settings.cpp:280` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowSpeed | `src/core/settings.cpp:281` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowGPUStatistics | `src/core/settings.cpp:282` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowResolution | `src/core/settings.cpp:283` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowLatencyStatistics | `src/core/settings.cpp:284` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowCPU | `src/core/settings.cpp:285` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowGPU | `src/core/settings.cpp:286` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowFrameTimes | `src/core/settings.cpp:287` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowStatusIndicators | `src/core/settings.cpp:288` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowInputs | `src/core/settings.cpp:289` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / ShowEnhancements | `src/core/settings.cpp:290` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / StretchVertically | `src/core/settings.cpp:291` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / MaxFPS | `src/core/settings.cpp:292` | Stored configuration | Load non-default value and compare after restart | Pending |
| Display / OSDScale | `src/core/settings.cpp:293` | Stored configuration | Load non-default value and compare after restart | Pending |
| CDROM / ReadaheadSectors | `src/core/settings.cpp:296` | Stored configuration | Load non-default value and compare after restart | Pending |
| CDROM / MechaconVersion | `src/core/settings.cpp:299` | Stored configuration | Load non-default value and compare after restart | Pending |
| CDROM / RegionCheck | `src/core/settings.cpp:301` | Stored configuration | Load non-default value and compare after restart | Pending |
| CDROM / LoadImageToRAM | `src/core/settings.cpp:302` | Stored configuration | Load non-default value and compare after restart | Pending |
| CDROM / LoadImagePatches | `src/core/settings.cpp:303` | Stored configuration | Load non-default value and compare after restart | Pending |
| CDROM / MuteCDAudio | `src/core/settings.cpp:304` | Stored configuration | Load non-default value and compare after restart | Pending |
| CDROM / ReadSpeedup | `src/core/settings.cpp:305` | Stored configuration | Load non-default value and compare after restart | Pending |
| CDROM / SeekSpeedup | `src/core/settings.cpp:306` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / Backend | `src/core/settings.cpp:309` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / Driver | `src/core/settings.cpp:311` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / OutputDevice | `src/core/settings.cpp:312` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / StretchMode | `src/core/settings.cpp:315` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / OutputLatencyMS | `src/core/settings.cpp:317` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / BufferMS | `src/core/settings.cpp:318` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / OutputVolume | `src/core/settings.cpp:319` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / FastForwardVolume | `src/core/settings.cpp:320` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / OutputMuted | `src/core/settings.cpp:322` | Stored configuration | Load non-default value and compare after restart | Pending |
| Audio / DumpOnBoot | `src/core/settings.cpp:323` | Stored configuration | Load non-default value and compare after restart | Pending |
| Hacks / UseOldMDECRoutines | `src/core/settings.cpp:325` | Stored configuration | Load non-default value and compare after restart | Pending |
| PCDrv / Enabled | `src/core/settings.cpp:326` | Stored configuration | Load non-default value and compare after restart | Pending |
| PCDrv / EnableWrites | `src/core/settings.cpp:327` | Stored configuration | Load non-default value and compare after restart | Pending |
| PCDrv / Root | `src/core/settings.cpp:328` | Stored configuration | Load non-default value and compare after restart | Pending |
| Hacks / DMAMaxSliceTicks | `src/core/settings.cpp:330` | Stored configuration | Load non-default value and compare after restart | Pending |
| Hacks / DMAHaltTicks | `src/core/settings.cpp:331` | Stored configuration | Load non-default value and compare after restart | Pending |
| Hacks / GPUFIFOSize | `src/core/settings.cpp:332` | Stored configuration | Load non-default value and compare after restart | Pending |
| Hacks / GPUMaxRunAhead | `src/core/settings.cpp:333` | Stored configuration | Load non-default value and compare after restart | Pending |
| BIOS / TTYLogging | `src/core/settings.cpp:335` | Stored configuration | Load non-default value and compare after restart | Pending |
| BIOS / PatchFastBoot | `src/core/settings.cpp:336` | Stored configuration | Load non-default value and compare after restart | Pending |
| ControllerPorts / MultitapMode | `src/core/settings.cpp:340` | Stored configuration | Load non-default value and compare after restart | Pending |
| MemoryCards / Card1Type | `src/core/settings.cpp:367` | Stored configuration | Load non-default value and compare after restart | Pending |
| MemoryCards / Card2Type | `src/core/settings.cpp:371` | Stored configuration | Load non-default value and compare after restart | Pending |
| MemoryCards / Card1Path | `src/core/settings.cpp:373` | Stored configuration | Load non-default value and compare after restart | Pending |
| MemoryCards / Card2Path | `src/core/settings.cpp:374` | Stored configuration | Load non-default value and compare after restart | Pending |
| MemoryCards / UsePlaylistTitle | `src/core/settings.cpp:375` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / Enabled | `src/core/settings.cpp:377` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / LocalOffline | `src/core/settings.cpp:378` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / ChallengeMode | `src/core/settings.cpp:379` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / Notifications | `src/core/settings.cpp:380` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / LeaderboardNotifications | `src/core/settings.cpp:381` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / SoundEffects | `src/core/settings.cpp:382` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / Overlays | `src/core/settings.cpp:383` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / EncoreMode | `src/core/settings.cpp:384` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / SpectatorMode | `src/core/settings.cpp:385` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / UnofficialTestMode | `src/core/settings.cpp:386` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / UseFirstDiscFromPlaylist | `src/core/settings.cpp:387` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / UseRAIntegration | `src/core/settings.cpp:388` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / NotificationsDuration | `src/core/settings.cpp:390` | Stored configuration | Load non-default value and compare after restart | Pending |
| Cheevos / LeaderboardsDuration | `src/core/settings.cpp:392` | Stored configuration | Load non-default value and compare after restart | Pending |
| Logging / LogLevel | `src/core/settings.cpp:394` | Stored configuration | Load non-default value and compare after restart | Pending |
| Logging / LogFilter | `src/core/settings.cpp:396` | Stored configuration | Load non-default value and compare after restart | Pending |
| Logging / LogTimestamps | `src/core/settings.cpp:397` | Stored configuration | Load non-default value and compare after restart | Pending |
| Logging / LogToConsole | `src/core/settings.cpp:398` | Stored configuration | Load non-default value and compare after restart | Pending |
| Logging / LogToDebug | `src/core/settings.cpp:399` | Stored configuration | Load non-default value and compare after restart | Pending |
| Logging / LogToWindow | `src/core/settings.cpp:400` | Stored configuration | Load non-default value and compare after restart | Pending |
| Logging / LogToFile | `src/core/settings.cpp:401` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / ShowVRAM | `src/core/settings.cpp:403` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / DumpCPUToVRAMCopies | `src/core/settings.cpp:404` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / DumpVRAMToCPUCopies | `src/core/settings.cpp:405` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / EnableGDBServer | `src/core/settings.cpp:406` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / GDBServerPort | `src/core/settings.cpp:407` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / ShowGPUState | `src/core/settings.cpp:408` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / ShowCDROMState | `src/core/settings.cpp:409` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / ShowSPUState | `src/core/settings.cpp:410` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / ShowTimersState | `src/core/settings.cpp:411` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / ShowMDECState | `src/core/settings.cpp:412` | Stored configuration | Load non-default value and compare after restart | Pending |
| Debug / ShowDMAState | `src/core/settings.cpp:413` | Stored configuration | Load non-default value and compare after restart | Pending |
| TextureReplacements / EnableVRAMWriteReplacements | `src/core/settings.cpp:416` | Stored configuration | Load non-default value and compare after restart | Pending |
| TextureReplacements / PreloadTextures | `src/core/settings.cpp:417` | Stored configuration | Load non-default value and compare after restart | Pending |
| TextureReplacements / DumpVRAMWrites | `src/core/settings.cpp:418` | Stored configuration | Load non-default value and compare after restart | Pending |
| TextureReplacements / DumpVRAMWriteForceAlphaChannel | `src/core/settings.cpp:420` | Stored configuration | Load non-default value and compare after restart | Pending |
| TextureReplacements / DumpVRAMWriteWidthThreshold | `src/core/settings.cpp:422` | Stored configuration | Load non-default value and compare after restart | Pending |
| TextureReplacements / DumpVRAMWriteHeightThreshold | `src/core/settings.cpp:424` | Stored configuration | Load non-default value and compare after restart | Pending |
