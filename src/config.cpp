#include "base.h"

namespace ufx {

Config g_cfg;

static const char kDefaultIni[] =
    "; UltimateFIXDP settings. 1 = on, 0 = off. Delete this file to restore the defaults.\r\n"
    "\r\n"
    "[General]\r\n"
    "; 1 = the mod puts a small quick-start program in place of DPLauncher.exe by itself, so the game starts at once\r\n"
    "; without the launcher window. The first start after installing still shows the stock launcher. The original is kept as\r\n"
    "; DPLauncher_original.exe; hold Shift when starting to open it. 0 = leave the launcher alone (and put the original back).\r\n"
    "; With Borderless=0, or with DPfix next to the game, the stock launcher stays (or comes back): real fullscreen comes only from\r\n"
    "; its Full Screen box.\r\n"
    "ReplaceLauncher=1\r\n"
    "; 1 = the game is exempt from Windows efficiency mode (EcoQoS: slow cores and low clocks for programs Windows does not know).\r\n"
    "NoPowerThrottling=1\r\n"
    "; 1 = on a processor with performance and efficiency cores the game runs only on the performance cores (test for a low frame rate).\r\n"
    "PerformanceCoresOnly=0\r\n"
    "; After this many hours of one session the mod shows a short hint once (top of the screen, 15 seconds): save, and restart the game\r\n"
    "; when convenient. Long sessions of this game are reported to become unstable; no cause was confirmed in its code. The same hint\r\n"
    "; comes earlier when 48 of the game's 64 sound load requests are in use (the game does not check for running out of them; the\r\n"
    "; number is logged every hour). 0 = never. 0..24. Changes at once (F10 -> Fixes -> Diagnostics).\r\n"
    "SessionReminderHours=3\r\n"
    "\r\n"
    "[Time]\r\n"
    "; QueryPerformanceCounter relative to the start of the game. Fixes the slowdown that\r\n"
    "; only a Windows reboot cured (the game keeps time in x87 single precision).\r\n"
    "RelativeQpc=1\r\n"
    "; Ask Windows for a 1 ms timer (smoother frame pacing and Sleep).\r\n"
    "TimerResolution=1\r\n"
    "; 1 = the game's time stands still while the F10 menu is open (the car stops, enemies freeze; can upset a few scripted scenes), 0 = it keeps running (default).\r\n"
    "PauseInMenu=0\r\n"
    "; The game takes 1 to 4 fixed physics steps per frame depending on the frame time, and every extra step lengthens the frame:\r\n"
    "; a spiral that ends near 20 frames/s (a guess, the real cause of the lag was found elsewhere). 1..3 = at most that many steps per frame, 0 = the game's own (default).\r\n"
    "; With 1 the physics (cars, props) runs slower than real time when the frame rate is below 60. Changes at once.\r\n"
    "PhysicsSteps=0\r\n"
    "; Above 120 frames/s (FramePacing=0 and nothing else limits the frames) a frame is shorter than half a physics step, yet the game\r\n"
    "; gives every frame a whole step of 1/60 s: a car drives frames/60 times too fast, burns fuel faster, and its inner timers stand\r\n"
    "; still. 1 = such short frames share whole steps as on the console (their time is gathered, a frame gets a step when a whole one\r\n"
    "; has passed): physics, car control, fuel, odometer, the car's timers and its tyre and engine sound ramps keep real time. Cars\r\n"
    "; and props then move 60 times per second however many frames are drawn. Frames of a whole step or longer (60 frames/s and below,\r\n"
    "; FramePacing=1..3) are not touched at all. 0 = as the game does it. Changes at once. Checked in the game at 180 frames/s.\r\n"
    "HighFpsPhysics=1\r\n"
    "; 1 = (experimental, not proven to help) when 60 frames in a row are slow (over 30 ms per frame, about 2 seconds; over 60 ms\r\n"
    "; in the 30 frames/s mode FramePacing=2, about 4 seconds), the game's clock and physics are held for 4 frames. It was made for a lag whose cause\r\n"
    "; turned out to be the pad poll (see ThrottleMissingPad). At most once per 20 seconds, written to the log.\r\n"
    "AutoRecover=0\r\n"
    "; Frame pacing. The PC code rounds the frame delta up from 0.5, so at 75-240 Hz the game runs physics and cars too fast.\r\n"
    "; 1 = frame limit (recommended): 60 frames per second on average at any refresh rate, and the game clock stays within half a\r\n"
    "; step of real time (the mod rounds a short frame up to a whole step itself and takes that time off the next one); 2 = 30 per\r\n"
    "; second like the console, 3 = 60 per second with the game time in whole 1/60 s steps (2 and 3 hitch when the game is below 60);\r\n"
    "; 0 = no limit (default): the frame rate follows the screen. The game rounds a delta of 0.5..0.99 steps up to a whole step, so\r\n"
    "; without a limit everything runs too fast at 61..139 Hz (75 Hz: 1.25 times, 120 Hz: twice): on such a screen the mod keeps the\r\n"
    "; limit of 1 by itself and says so in the log. From 140 Hz up the frames are short enough not to be rounded, and HighFpsPhysics\r\n"
    "; keeps the car in real time. Changes at once.\r\n"
    "FramePacing=0"
    "\r\n"
    "\r\n"
    "[Fixes]\r\n"
    "; 1 = the river is drawn with the values of the game's own \"_river\" water record (reflection, lit waves, sparkle), which\r\n"
    "; the PC version never applies (flat blue water), and with a wave map 16 times larger. Only in the scene by the river,\r\n"
    "; Welcome to Greenvale; everywhere else the water stays as the port draws it. 0 = off. Changes at once.\r\n"
    "; (Up to 0.8.9 the value 1 meant \"always\" and 2 this; \"always\" also changed puddles, road markings and hair, and is gone.)\r\n"
    "RiverWater=1\r\n"
    "; Muzzle flashes, splashes and hits take a fixed step: at the console's 30 frames/s that is half the speed of the other\r\n"
    "; effects, at the PC's 60 it is full speed, so they play twice as fast as on the console. 1 = console speed. Restart needed.\r\n"
    "HalveFlashEffects=1\r\n"
    "; Text drawn from single-byte strings (credits and a few formats): characters of code 80h and above, which is where a\r\n"
    "; Cyrillic code page lives, are read as signed and land outside the font. 1 = read them as unsigned. For translations that\r\n"
    "; put Cyrillic into those cells. Restart needed.\r\n"
    "ByteTextCyrillic=0\r\n"
    "; Zero frame delta turned movement speed into NaN and froze the game forever.\r\n"
    "ZeroDeltaGuard=1\r\n"
    "; An angle that is not a number (NaN) hung the game for good in the angle normalisation (a deliberate endless loop of the port).\r\n"
    "; 1 = it gives 0 and a line in ufx.log names the caller. Restart needed.\r\n"
    "NanTrapGuard=1\r\n"
    "; Keep XAudio2 and XACT loaded for the whole run: the game closes COM once more than it opens it after every video, and\r\n"
    "; Windows may then unload XAudio2 under a running sound thread (a crash with \"XAudio2_7.dll unloaded\" in the event log).\r\n"
    "PinAudio=1\r\n"
    "; Keep the x87 precision of the main thread at 24 bits, as a plain Direct3D 9 device sets it. The port compares float values\r\n"
    "; for equality (the aim limit), which holds only at 24 bits; DXVK or a Windows compatibility mode can leave 53. Changes at once.\r\n"
    "PinFpu=1\r\n"
    "; 1 = the loader thread waits 1 ms instead of 16 between requests: shorter hitches while the world streams in. Restart needed.\r\n"
    "FasterLoading=1\r\n"
    "; 1 = the mod gives DP.exe the 4 GB flag itself: it prepares the file while the game runs, the next\r\n"
    "; start has 4 GB of address space instead of 2. The original stays as DP.exe.bak. Done again after Steam restores the file.\r\n"
    "AutoLargeAddress=1\r\n"
    "; 1 = the stick-waggle QTE (alternate A/D) counts every swap as at 60 FPS; above 60 the game counted each swap less. Restart needed.\r\n"
    "QteFix=1\r\n"
    "; 1 = a dart flies straight, its point first. At a high frame rate the game flips it end over end and spins it about its axis.\r\n"
    "DartSpinFix=1\r\n"
    "; 1 = the flies round York in a dirty suit fly as fast as at 60 FPS. The game moves them by the frame, so above 60 they rush.\r\n"
    "SuitFliesFix=1\r\n"
    "; 1 = a footstep, a blow and any other sound or effect of an animation starts once. Above 60 FPS the game starts it again in\r\n"
    "; every frame that falls on the same animation frame, so several play on top of each other and distort.\r\n"
    "MotionSoundFix=1\r\n"
    "; 1 = a pose at the end of an animation stands still. Above 60 FPS the game moves it back and forth by a part of a frame: the lid of\r\n"
    "; York's lighter shakes.\r\n"
    "MotionEndFix=1\r\n"
    "; 1 = the pendulum of a clock swings once in two seconds at any frame rate. The game moves it by the frame.\r\n"
    "ClockFix=1\r\n"
    "; 1 = the static on the screen of a broken TV changes 30 times a second. The game changes it in every frame.\r\n"
    "TvStaticFix=1\r\n"
    "; 1 = York does not tremble in the pause menu and while he smokes to pass the time. The game puts that stage 100,000 units under\r\n"
    "; the world, where its numbers are too coarse. From the next opening of the menu on.\r\n"
    "MenuStageFix=1\r\n"
    "; Experiment, no visible change yet: 1 = smoke volumes (the doorways of the prologue) are not drawn into the G-buffer.\r\n"
    "FogFix=0\r\n"
    "; 1 = the light pillar of an objective is half transparent, as its texture says. The game draws it without blending when\r\n"
    "; you stand near, so it turns into a solid white block.\r\n"
    "MarkerLightFix=1\r\n"
    "; Brightness of that pillar in percent of its own colour, 10..200 (100 = as it is). At night the game brightens the whole\r\n"
    "; picture and the pillar goes white: lower it until it is green again. Needs MarkerLightFix=1. Changes at once.\r\n"
    "MarkerBrightness=100\r\n"
    "; 1 = the lock-on aims at the chest. The game aims at the waist bone and lowers the point by a tenth of the distance\r\n"
    "; (at 6 m the knees). This removes the drop and aims LockOnHeight tenths of a unit above the waist. Restart needed.\r\n"
    "LockOnAim=1\r\n"
    "LockOnHeight=40\r\n"
    "; Threads of the game that share data without locks (what the Windows 98 compatibility mode hid by one CPU core):\r\n"
    "; SerialSetThread=1 the main thread waits for the world builder at once, RouteFlushWait=1 a level change waits for the\r\n"
    "; resident route thread (at most 250 ms). Restart needed.\r\n"
    "SerialSetThread=1\r\n"
    "RouteFlushWait=1\r\n"
    "; Correct byte order of HOUSE_LIST.NOD (day/night state of buildings).\r\n"
    "HouseListFix=1\r\n"
    "; Drop the per-frame joyGetPosEx call that passes uninitialised memory.\r\n"
    "RemoveExtraJoyPoll=1\r\n"
    "; Skip the publisher logos at start.\r\n"
    "SkipIntro=1\r\n"
    "; The smoke by the door in the prologue: on PC it is a solid black blob with a straight rim and a black wedge beside\r\n"
    "; the door. 1 = the mod makes the smoke sheet again from the game's own and hides the black shape while the prologue\r\n"
    "; is loaded; with the smoke texture of the bundled Fix mod it is a dark smoke with grey wisps. Restart needed.\r\n"
    "SmokeSheet=1\r\n"
    "\r\n"
    "; Windowed Reset() after Alt+Tab no longer fails (the game used to freeze).\r\n"
    "ResetRefreshFix=1\r\n"
    "; A frame of zero length (a long Windows uptime, hundreds of frames per second, the mod's own pauses) made the toolbox drop back\r\n"
    "; to the WEAPONS/ITEMS choice (\"cannot take items out\"), and the side missions list or the map's mission view hang on an empty\r\n"
    "; screen with dead buttons: a panel that was just opening was taken for closed. 1 = it waits for the next frame. Restart needed.\r\n"
    "ZeroFrameMenus=1\r\n"
    "; A packed game file that does not unpack (damaged, or the disk cannot read it) was read again without end: a silent hang on a\r\n"
    "; loading screen. 1 = it is read 5 times at most, then reported to the game as missing and named in the log; the game may then\r\n"
    "; go on without it or stop with a crash report, but it does not hang silently. Unpacking also stops at the end of its buffer\r\n"
    "; instead of writing past it. Files that unpack are read exactly as before. Off in SafeMode. Restart needed.\r\n"
    "ResourceReadGuard=1\r\n"
    "\r\n"
    "[Display]\r\n"
    "; Borderless window over the whole monitor. The back buffer (1280x720, or OutputWidth) is presented as it is when it has the size\r\n"
    "; of the window, otherwise scaled to it (see ScaleToWindow).\r\n"
    "; Applies to the default windowed mode (start the game without arguments).\r\n"
    "Borderless=1\r\n"
    "HideCursor=1\r\n"
    "; Stop Windows from scaling the window on 125%/150% displays.\r\n"
    "DpiAware=1\r\n"
    "; In the borderless window, scale the back buffer to the window keeping 16:9 (black bars on other monitors), through an extra\r\n"
    "; swap chain of the mod.\r\n"
    "; 0 = the game's own Present fills the whole window without keeping 16:9 (no bars, stretched on a monitor that is not 16:9).\r\n"
    "ScaleToWindow=1\r\n"
    "; 1 = in the borderless window (Borderless=1, no DPfix) log the first frames and every change of the way the picture is\r\n"
    "; presented (with the back buffer size), and (always) the window geometry for about 4 seconds after each Esc press\r\n"
    "; (for finding display problems).\r\n"
    "Debug=0\r\n"
    "\r\n"
    "[Graphics]\r\n"
    "; Real resolution of the picture (back buffer): the game's 2D layer (interface, text, fades) becomes sharp.\r\n"
    "; 0 = off (the game's 1280x720). Set it to the width of your monitor: 1920 (1080p), 2560 (1440p), 3840\r\n"
    "; (2160p, the maximum). The height is always OutputWidth * 9 / 16: OutputHeight is ignored (the log says so when it is set).\r\n"
    "; Never larger than the monitor: a bigger value is cut to the widest 16:9 picture the monitor shows, for that run only\r\n"
    "; (written to the log, this file keeps your value). Needs a game restart. In the borderless window a back buffer of the\r\n"
    "; window's size is presented directly, any other size is scaled through the extra swap chain (ScaleToWindow).\r\n"
    "OutputWidth=0\r\n"
    "OutputHeight=0\r\n"
    "; Internal resolution of the 3D scene in percent. With OutputWidth set it is a percent of the OUTPUT\r\n"
    "; resolution (OutputWidth=1920: 100 = 1920x1080, 200 = 3840x2160 = exact 2x2 supersampling, the best\r\n"
    "; quality for 1080p); with OutputWidth=0 it is a percent of 1280x720. Never above 7680 pixels wide.\r\n"
    "; Changes at once in the F10 menu. More memory and a faster video card.\r\n"
    "RenderScale=100\r\n"
    "; Shadow map size in percent: 100 = original (512 and 1024), 200 = 1024 and 2048, 400 = 2048 and 4096.\r\n"
    "; Changes at once in the F10 menu.\r\n"
    "ShadowScale=100\r\n"
    "; With a bigger scene (RenderScale, OutputWidth) the game's blur, bloom and depth-of-field shrink on the screen.\r\n"
    "; 1 = keep their original size, as the 720p picture had it (like DPfix addDOFBlur). Changes at once.\r\n"
    "KeepBlurLook=0\r\n"
    "; Ambient occlusion (own implementation on the game's depth buffer): darkens creases and contact areas.\r\n"
    "; Strength in percent 0..100 (0 = off), radius in pixels at 720p. Changes at once.\r\n"
    "AmbientOcclusion=0\r\n"
    "AoRadius=10\r\n"
    "; 1 = horizon-based occlusion (8 directions, a depth-aware blur: soft, no stripes; radius up to 40), 0 = the plain pass\r\n"
    "; (12 taps, no blur, radius up to 20). Changes at once.\r\n"
    "AoMode=1\r\n"
    "; Edge smoothing of the final picture, percent 0..100. 0 = off. Changes at once.\r\n"
    "Antialias=0\r\n"
    "; How the edges are smoothed while Antialias is above 0. 0 (or FXAA) = the fast FXAA-like pass. 1 (or SMAA) = SMAA 1x,\r\n"
    "; our own implementation: it finds the jagged borders and straightens only them, so textures and text stay sharper\r\n"
    "; (use Antialias=100 with it); a little heavier for the video card. When SMAA cannot start, the log says why and the\r\n"
    "; FXAA-like pass is used. Changes at once.\r\n"
    "AntialiasMode=0\r\n"
    "; SMAA only: how far along an edge its end is looked for. 0 = low (about 8 pixels), 1 = medium (16), 2 = high (32:\r\n"
    "; the smoothest nearly horizontal and nearly vertical lines). Changes at once.\r\n"
    "SmaaQuality=2\r\n"
    "; Sharpen the final picture, percent 0..100. 0 = off, 50 by default. Changes at once.\r\n"
    "Sharpen=50\r\n"
    "; How Sharpen works. 1 = contrast-adaptive (our own code of AMD FidelityFX RCAS, MIT): soft, low-contrast detail gets\r\n"
    "; the full strength and contrasty edges only a little, so a dark branch against the sky gets no bright halo, and noise\r\n"
    "; is not raised; best with RenderScale 150..200. When its shader cannot start, the log says so and 0 is used.\r\n"
    "; 0 = the old unsharp mask, the same push on every edge. Changes at once.\r\n"
    "SharpenMode=1\r\n"
    "; 1 = smoothing, sharpening and GameLook go onto the 3D picture only, before the game draws its interface: subtitles,\r\n"
    "; icons, the map and the game's menus stay sharp (the console never filtered them either). The TV gamma and the photo\r\n"
    "; mode sliders still cover the whole frame. Frames without the game's 3D picture (title, loading screens, videos) are\r\n"
    "; filtered as a whole as before. 0 = everything on the finished frame with the interface. Changes at once.\r\n"
    "FiltersUnderHud=1\r\n"
    "; The game's own 4-tap filter in its final composite (g_vAlias): the PC version has the shader and still sets its\r\n"
    "; offset every frame, but never selects it. Whether the Xbox 360 used it is not confirmed. 0 = off, as on PC;\r\n"
    "; 1 = the game's own filter with the game's offset (a slightly softer picture); 2 = the same four taps a quarter of an\r\n"
    "; output pixel apart, which with RenderScale above 100 takes more of the scene's pixels into each screen pixel (less\r\n"
    "; shimmer on wires, fences and roof edges). Changes at once.\r\n"
    "GameAliasFilter=0\r\n"
    "; PNG screenshot of the picture without the menu into UltimateFix\\screenshots. Virtual key code, 122 = F11, 0 = off.\r\n"
    "ScreenshotKey=122\r\n"
    "; Interface icons. The game loads ONE icon atlas at start and only switches the coordinates between keyboard and\r\n"
    "; pad, so switching modes in the middle of the game shows pieces of the wrong icons. With the pad icons below\r\n"
    "; (UltimateFix\\glyphs\\gamepad\\xbox.png and playstation.png) the atlas is swapped with the mode.\r\n"
    "; 0 = off, 1 = automatic (PlayStation icons for a DualSense, else Xbox), 2 = Xbox, 3 = PlayStation. Restart needed.\r\n"
    "GlyphTheme=1\r\n"
    "; Replace textures from a pack (the DPfix / ZachFix format: <hash>.dds or .png in UltimateFix\\textures\\override,\r\n"
    "; dpfix\\tex_override or ZachFix\\textures\\override). Without a pack nothing is replaced. 0 switches packs off, also while\r\n"
    "; GlyphTheme or DumpTextures keep the texture hook in. Restart needed.\r\n"
    "TextureOverride=1\r\n"
    "; Mods switched while the game runs. 1 = the textures of a mod follow its switch on the Mods page at once, with no restart:\r\n"
    "; for every texture some mod replaces, the mod keeps the game's own picture and the replacement side by side (up to 256 MB\r\n"
    "; of the game's pictures). A mod's texts and game files still wait for the next start. 0 = a mod's textures change with\r\n"
    "; the next start, as before 0.8.33, and nothing is kept beside them. The switch is on the Mods page. Restart needed.\r\n"
    "LiveTextures=1\r\n"
    "; With OutputWidth set, the 2D layer (interface icons, text) is drawn at the real resolution; this keeps its\r\n"
    "; half-pixel offset right so that icons do not show a strip of the next one. Changes at once.\r\n"
    "FixPixelOffset=1\r\n"
    "; Shadow depth in 32-bit float instead of 16-bit: no banding on shadow edges (what DPfix and ZachFix do).\r\n"
    "; Changes at once in the F10 menu.\r\n"
    "ShadowPrecision=1\r\n"
    "; Enlarge the buffers of the blur (depth of field) and bloom passes together with the scene.\r\n"
    "ScalePostBuffers=0\r\n"
    "; Maximum anisotropic filtering, 1..16 (the game uses 8).\r\n"
    "Anisotropy=16\r\n"
    "; Field of view while playing, in percent of the game's own (about 65 degrees): 100 = as the game, 120 = about 78 degrees.\r\n"
    "; The game keeps its own zoom (aiming, the car); cutscenes and the photo mode keep their own view. Changes at once.\r\n"
    "FieldOfView=100\r\n"
    "; Near plane of the play camera in tenths of a unit (the game: 10 = 1.0, about 10 cm). Higher gives the depth buffer more\r\n"
    "; precision far away (default 200 = 20.0): far surfaces that lie on each other (roads, roofs, decals) stop flickering. Too high cuts what is very\r\n"
    "; close to the camera. 10..200; cutscenes keep their own. Changes at once.\r\n"
    "NearPlane=200\r\n"
    "; The same while York is on foot (default 25 = 2.5): he walks along walls, and a higher plane cuts a hole into a wall beside\r\n"
    "; the camera. NearPlane itself then counts behind the wheel. Never above NearPlane. 10..200. Changes at once.\r\n"
    "NearPlaneOnFoot=25\r\n"
    "; How far the light of street lamps and other lamps reaches, in % of the game's distance (100 = the game, up to 400): the\r\n"
    "; game drops a lamp's light 200 units from the camera in the town and 140 elsewhere. The fog still ends it. Changes at once.\r\n"
    "LampLightDistance=200\r\n"
    "; 1 = more depth bias on the two far sun shadow cascades: no crawling shadow stripes in the distance. Changes at once.\r\n"
    "ShadowBiasFix=1\r\n"
    "; 1 = the far sun shadow cascade (from about 200 units out) is filtered with the same four taps the game uses for the\r\n"
    "; two near ones: no hard, stair-stepped shadow edges crawling in the distance. Not a console feature. Changes at once.\r\n"
    "FarShadowFilter=1\r\n"
    "; 1 = world textures stored without mipmaps get them built when they load: far textures stop shimmering. Restart needed.\r\n"
    "GenerateMips=1\r\n"
    "; A photo mode filter applied all the time: 0 none, 1 warm, 2 cold, 3 B&W, 4 cinema, 5 vintage, 6 sepia, 7 noir, 8 film,\r\n"
    "; 9 bleach bypass, 10 dream, 11 VHS, 12 night, 13 fog, 14..17 your presets Mine 1..4 ([PhotoPresets]). Changes at once.\r\n"
    "GameLook=0\r\n"
    "; 1 = fades, loading screens and the item notice cover the screen to its last pixel above 1280x720 (no 1-pixel strip at the\r\n"
    "; right and the bottom). Changes at once.\r\n"
    "FullscreenEdgeFix=1\r\n"
    "; The game's own glow (bloom) in percent (0..300, 100 = as the game) and its exposure in tenths of a stop (-30..30,\r\n"
    "; 0 = as the game; 10 = one stop brighter). The game keeps adapting to the light as before. Changes at once.\r\n"
    "BloomStrength=100\r\n"
    "ExposureComp=0\r\n"
    "; 1 = the game's bloom and the blur of its depth of field are read from their small buffers with a smooth (bicubic\r\n"
    "; B-spline) filter instead of one bilinear tap: at 1440p and 4K the halos of lamps and headlights and the out-of-focus\r\n"
    "; edges lose their square steps. The same brightness, a slightly wider glow. Helps most with ScalePostBuffers=0 (with 1\r\n"
    "; the buffers are already larger). The final picture is then drawn with the mod's copy of the game's shader, with the\r\n"
    "; PC colours unless XboxLook is on; if that copy cannot be built, the game's own shader draws. Changes at once.\r\n"
    "SmoothBloom=1\r\n"
    "; 1 = a fixed, very fine noise of half a brightness level is added to the final picture just before it is stored with\r\n"
    "; 8 bits per colour (and again after the TV gamma of XboxLook): smooth gradients in night skies, fog, dark rooms and\r\n"
    "; around halos lose their contour bands. It does not move and is not visible as grain. Drawn by the same copy of the\r\n"
    "; game's shader as SmoothBloom, with the PC colours unless XboxLook is on. Not a console feature. Changes at once.\r\n"
    "Dither=1\r\n"
    "; The PC port darkens the picture by 0.85 (and 0.75 more in one cutscene state); the console did not.\r\n"
    "; 1 = remove the factors (about 15% brighter). Changes at once.\r\n"
    "XboxExposure=0\r\n"
    "; Xbox 360 look (experimental, not checked in the game yet; nothing happens in the main menu or with SafeMode=1). The game\r\n"
    "; still computes a contrast, a chroma value and a colour offset for the hour and the weather every frame, but the PC pixel\r\n"
    "; shader of the final picture does not read them. 1 = the mod's own copy of that shader applies them, and the finished\r\n"
    "; picture gets the console's TV gamma. XboxExposure above is separate and works with or without this. Changes at once.\r\n"
    "XboxLook=0\r\n"
    "; Strength of the scene grading in percent, 0..100 (0 = none, the PC colours).\r\n"
    "XboxGrade=100\r\n"
    "; The console's shader was read from a frame capture of the console version (0.8.7): 1 and 1 below are its formulas, the\r\n"
    "; other values are kept only for comparing.\r\n"
    "; Contrast k (the game also hands over p = 1 - 2k): 0 = not applied, 1 = (x - k) * p (the console's),\r\n"
    "; 2 = x * p + k (contrast around mid grey), 3 = (x - k) / p (stretch between a black and a white point).\r\n"
    "XboxContrastFormula=1\r\n"
    "; Chroma c: 0 = not applied, 1 = c is the amount of grey mixed in (0 keeps the colour), 2 = c is the saturation (1 keeps it).\r\n"
    "; 1 is the console's.\r\n"
    "XboxChromaFormula=1\r\n"
    "; The PC shader replaces a large part of the colour by a bluish grey in dark scenes (its night tone); the console's shader\r\n"
    "; has no such step, which is why the PC picture looked washed out and magenta next to the console. 0 = the look drops it\r\n"
    "; (as on the console), 1 = keep the PC night tone. Only with XboxLook=1. Changes at once.\r\n"
    "XboxNightTint=0\r\n"
    "; The console sends the picture to a TV through the BT.709 curve: darker, deeper shadows than a PC monitor shows. Percent\r\n"
    "; 0..100 on the whole frame with the game's interface (0 = off). A general rule of the console, not confirmed for this game:\r\n"
    "; a real console frame turned out brighter than the picture with it, so it is off by default since 0.8.7.\r\n"
    "XboxGamma=0\r\n"
    "; Soft highlights: bright areas roll off smoothly instead of clipping to white. Percent 0..100, 0 = off. Not a console\r\n"
    "; feature (an improvement that uses the same shader).\r\n"
    "XboxShoulder=0\r\n"
    "; The reflection matrix of the game uses the width twice instead of width and height (a bug of the\r\n"
    "; port): reflections were shifted slightly vertically. Off by default until checked in the game.\r\n"
    "ReflectionBiasFix=0\r\n"
    "\r\n"
    "[Language]\r\n"
    "; Text overlay for translators: put mes_all.json (the translation as the SWERY Localization Tool saves it, DPMsgTool's JSON)\r\n"
    "; and, if you changed it, the tool's glyphmap.json into UltimateFix\\text. The records whose text differs from the loaded\r\n"
    "; MES_ALL.MES are replaced in memory, the game's files stay as they are. Files *.txt with lines \"0x1234 = text\" (same\r\n"
    "; markers) correct single records. What is refused and why is in UltimateFix\\loc.log. With none of these files in the\r\n"
    "; folder nothing is hooked. The guide is docs/TEXT_OVERLAY.md of the mod. Restart needed.\r\n"
    "TextOverlay=1\r\n"
    "; For translators: 1 = the id of every text record is printed over it on the screen (the number the overlay files use).\r\n"
    "; Restart needed to switch it on.\r\n"
    "ShowMessageId=0\r\n"
    "; For translators: 1 = UltimateFix\\loc.log gets every message that uses a cell that is empty in the font atlas or lies beyond\r\n"
    "; it, and every draw that overflows the game's batch of 768 glyph quads (once per message and cell). Restart needed.\r\n"
    "GlyphLog=0\r\n"
    "; For translators: 1 = the MES_ALL.MES the game loaded is written to UltimateFix\\mes_dump.json in the form of the tool's\r\n"
    "; mes_all.json, at every start: switch it off afterwards. Restart needed.\r\n"
    "TextDump=0\r\n"
    "\r\n"
    "[World]\r\n"
    "; Culling distances of the camera, in game units. Objects farther away are not drawn. The game uses\r\n"
    "; 5000, 1000 and 500; the last class holds doors of buildings, booths, vending machines and other objects\r\n"
    "; that are then not drawn beyond 500 (an empty doorway across the street). Higher values draw more\r\n"
    "; objects: slightly more load on the processor. Applied at once.\r\n"
    "FarClass3=5000\r\n"
    "FarClass4=1000\r\n"
    "FarClass5=3000\r\n"
    "; 1 = the Milk Barn's storeroom job (the boxes) is seen from above, as on the Xbox 360; the PC port shows that view only while\r\n"
    "; asking whether to stop or reset. Walking turns with the view. 0 = the port's camera behind York. Not in the menu.\r\n"
    "WarehouseTopView=1\r\n"
    "; 1 = in the stage's fixed camera areas the camera takes the place the stage gives it, as on the Xbox 360 (for example at\r\n"
    "; the dog's body in the forest). The areas a player enters are written to ufx.log either way with TraceCamera.\r\n"
    "; 0 = the port's camera everywhere. Not in the menu.\r\n"
    "SceneCameras=1\r\n"
    "; Radius in which objects are updated (AI, animation) as a multiple of the game's 1000 units: 1..3.\r\n"
    "ActivationScale=1\r\n"
    "; Detailed models stay visible farther away, as a multiple of the game's distance: 1..4.\r\n"
    "LodScale=1\r\n"
    "; The outer cells of the world also load full detail. Needs a lot of memory (the 4 GB flag, AutoLargeAddress).\r\n"
    "HighDetail=0\r\n"
    "; Props vanish near walls and mirrors indoors (a faulty visibility test of the port). 0 = as the game,\r\n"
    "; 1 = bypass the test at the first place (what ZachFix does), 2 = at both places.\r\n"
    "InteriorVisibility=1\r\n"
    "; Far objects that the game shows as a low detail package get their full model from farther away: 1 = as the game,\r\n"
    "; 2 = one more ring of cells, 3 = the whole streamed area. Costs memory (the 4 GB flag, AutoLargeAddress). Changes at once.\r\n"
    "Alternate3DScale=1\r\n"
    "\r\n"
    "[Gameplay]\r\n"
    "; The PC port always starts new games on Easy. The console version defaults to Normal.\r\n"
    "; 1 = take control of the difficulty, 0 = leave the game as it is.\r\n"
    "DifficultyControl=1\r\n"
    "; 0 = easy, 1 = normal, 2 = hard. The selection screen of a new game opens on it; the menu changes it at once, also in a running game.\r\n"
    "Difficulty=1\r\n"
    "; Reflection gate of wet surfaces (idea of ZachFix; checked in the game, on by default). Changes at once.\r\n"
    "WetReflections=1\r\n"
    "; 1 = the picture of a TV stands still. The game goes between a lighter and a darker one 30 times a second, which shimmers.\r\n"
    "SteadyTvPicture=0\r\n"
    "; Camera angle limits compare with a tolerance. Only needed when the FPU runs in a precision other than\r\n"
    "; the 24 bits Direct3D sets (some wrappers); off by default. Changes at once.\r\n"
    "AimTolerance=0\r\n"
    "; 1 = York gets into and out of a car at once, without the animation. The game itself can skip it with Start or Esc; this does\r\n"
    "; the same every time and without the fade. Scenes are not touched.\r\n"
    "SkipCarAnimations=0\r\n"
    "; 1 = the driving camera stays behind the car in a bend. The game swings it aside with the steering, by up to 25 degrees. The\r\n"
    "; right stick still looks around. CarCameraLag: how far the camera hangs back then, in degrees in a hard bend (a quarter turn a\r\n"
    "; second): 3 = straight behind the car, 30 = very loose. Both change at once.\r\n"
    "CarCameraBehind=0\r\n"
    "CarCameraLag=10\r\n"
    "\r\n"
    "[FreeCam]\r\n"
    "; Free camera (idea of FreeCam by Behelit09, MIT). Enabled switches the F5 / F4 hotkeys (F6 always works). Key switches the camera,\r\n"
    "; HudKey hides the HUD (virtual key codes: 116 = F5, 115 = F4). W S A D move, Space/E up, C/Q down, Shift faster,\r\n"
    "; Ctrl slower, the mouse looks. Speed in world units per second; Fov in degrees (30..120, 0 = the game's).\r\n"
    "Enabled=1\r\n"
    "Key=116\r\n"
    "HudKey=115\r\n"
    "Speed=20\r\n"
    "FreezeGame=1\r\n"
    "Fov=0\r\n"
    "\r\n"
    "[Audio]\r\n"
    "; Surround sound as on the Xbox 360. It acts only when the Windows output device has more than two channels (5.1, 7.1, a\r\n"
    "; spatial sound format for headphones); on stereo nothing is changed. Every tick the game gives each playing sound a\r\n"
    "; volume matrix made for stereo only, which a wider device should not take: a sound then keeps the place and the volume it\r\n"
    "; started with (players report a brake sound that never stops; by the code volume fades are affected too).\r\n"
    "; 1 = automatic: a sound in the world gets the full X3DAudio matrix every tick (it follows its source, left and right as\r\n"
    "; the picture shows them), other sounds the console's stereo pan with the rear speakers at 0.8, a six-channel sound one\r\n"
    "; channel per speaker. 2 = the same with left and right the other way round (try it if the sides are wrong). 0 = off.\r\n"
    "; Not yet checked in the game; the lines starting with audio: in UltimateFix\\ufx.log say what was detected and done.\r\n"
    "; Changes at once.\r\n"
    "Surround=1\r\n"
    "\r\n"
    "[Map]\r\n"
    "; The map in the pause menu: all 64 tiles of the town at once, zoom out down to MinZoom, orientation fixed.\r\n"
    "; Ideas of MapFix by Behelit09 (MIT). Restart needed for Enabled; the rest changes at once from F10.\r\n"
    "Enabled=1\r\n"
    "; 0 = the map turns with the player (the game), 1 = north up, 2 = south up.\r\n"
    "Orientation=1\r\n"
    "; Smallest zoom and the zoom the map opens with, in percent (the game: 100 and 100).\r\n"
    "MinZoom=20\r\n"
    "DefaultZoom=20\r\n"
    "\r\n"
    "[Input]\r\n"
    "; DualSense: 1 = a light engine hum in a car (follows the right trigger) and a kick for every shot (by the kind of weapon).\r\n"
    "; Made from the game state, on the pad's two rumble motors; the game's own vibration (hits, crashes) is added on top. Works with\r\n"
    "; Vibration=0 too, while the game is in front and in pad mode; the car hum reads the triggers through NativeDualSense.\r\n"
    "; It is not the DualSense's fine haptics, which need an audio stream. Changes at once.\r\n"
    "SynthHaptics=1\r\n"
    "; 1 = when there is no pad, Windows is asked about it twice a second instead of every frame (each question costs the game thread most\r\n"
    "; of the frame on some systems). A pad plugged in is noticed within half a second. Used when PadPollThread=0.\r\n"
    "ThrottleMissingPad=1\r\n"
    "; 1 = a missing pad is asked about on a background thread of its own, twice a second, and the game gets its last answer at\r\n"
    "; once: the game no longer waits for Windows (18-60 ms per question on some systems, a hitch twice a second even with\r\n"
    "; ThrottleMissingPad). As soon as that thread sees a pad, the game reads it itself every frame again. Changes at once.\r\n"
    "PadPollThread=1\r\n"
    "; DualSense and DualShock 4 are shown to the game as an Xbox 360 controller (the camera no longer spins\r\n"
    "; on its own, buttons are in the right order).\r\n"
    "SonyLayout=1\r\n"
    "; DualSense adaptive triggers: the fire trigger feels like the weapon in hand (pistol click, machine gun vibration, shotgun, ...).\r\n"
    "; Only with TriggerFire=1 (aim and fire on the triggers); with SwapTriggers=1 the effect moves to the left trigger; no effect in a car.\r\n"
    "; Needs the DualSense to be visible to Windows (Steam Input turned off for the game).\r\n"
    "AdaptiveTriggers=1\r\n"
    "AdaptiveStrength=100\r\n"
    "; A light resistance on the aim trigger while a weapon is drawn. Only with TriggerFire=1; with SwapTriggers=1 it is the right trigger.\r\n"
    "AdaptiveAim=1\r\n"
    "; The game's rumble is never sent to the pad on PC. 1 = send it: to a DualSense directly over HID when the mod has\r\n"
    "; opened one (NativeDualSense, Steam Input off), otherwise through XInput (Xbox pads, or a DualSense shown as XInput\r\n"
    "; by Steam Input / DS4Windows). Percent strength below.\r\n"
    "Vibration=1\r\n"
    "VibrationStrength=100\r\n"
    "; Analog trigger values into the three vehicle functions (a ZachFix idea). The Director's Cut puts the brake and\r\n"
    "; boost of the car on the shoulder buttons, not on the triggers as on the console, so this is off by default.\r\n"
    "AnalogTriggers=0\r\n"
    "; Trigger dead zone out of 255 (the console used 30).\r\n"
    "TriggerDeadzone=30\r\n"
    "; The game commits the input snapshot before polling, so input reaches it one tick late. 1 = poll first.\r\n"
    "LowLatencyInput=0\r\n"
    "; Mouse look: speed in % of the game's (25..400) and inversion of each axis. Changes at once.\r\n"
    "MouseSensitivity=100\r\n"
    "InvertMouseX=0\r\n"
    "InvertMouseY=0\r\n"
    "; Stick curve: 1 = the console's (smooth 24% dead zone, no frame-rate dependent smoothing, camera dead zone\r\n"
    "; 0.25), 0 = the PC port's (a stick counts only past ~40% of its travel, then jumps). Controller mode only.\r\n"
    "StickProfile=1\r\n"
    "; Without configJ.cnf / configJex.cnf the game binds every pad action to button A (Select, cars and more do not\r\n"
    "; work). 1 = use the Xbox 360 layout in that case. Files that exist are never overridden.\r\n"
    "DefaultPadBindings=1\r\n"
    "; Read a DualSense directly over HID (USB or Bluetooth) instead of through Windows. On by default: the mod looks for a\r\n"
    "; DualSense (every 2 seconds) and, when Windows lets it open the device, reads it directly and hands that to the game\r\n"
    "; instead of the Windows pad. That can happen with Steam Input on too, and then Steam Input's mapping does not reach\r\n"
    "; the game: set 0 to use it. Over Bluetooth, rumble and adaptive triggers work only with 1; over USB also with 0.\r\n"
    "; With no DualSense nothing changes. Needs a restart.\r\n"
    "NativeDualSense=1\r\n"
    "; Pads that only XInput can see (Steam Input, DS4Windows, Xbox pads) are given to the game when WinMM has none.\r\n"
    "XInputFallback=1\r\n"
    "; 1 = the right stick of an Xbox-layout pad is compared with XInput and read from there when Windows describes its axes\r\n"
    "; wrongly (the camera turning sideways for up and down, mostly with the game started through Steam). Set 0 when a Steam\r\n"
    "; Input layout already corrects the stick for this game: both together turn it again. Changes at once.\r\n"
    "RightStickCheck=1\r\n"
    "; The game polls joystick slots 0..6 every tick but only ever uses slot 0; polling the empty ones can stall\r\n"
    "; for ~60 ms every 20 s. 1 = ask only slot 0.\r\n"
    "OnlyFirstPad=1\r\n"
    "; The game uses a controller only if configJ.cnf says so. 1 = switch between keyboard and gamepad mode\r\n"
    "; automatically by whichever you use.\r\n"
    "AutoSwitch=1\r\n"
    "; 1 = swap L2 and R2: the buttons, the trigger axis and the DualSense effects. Not on a Sony pad read through Windows with\r\n"
    "; SonyLayout=0, nor on 4-axis DirectInput pads whose Z axis is the right stick.\r\n"
    "SwapTriggers=0\r\n"
    "; 1 = aim on L2 and fire on R2 (run moves to L1, hold breath and lock-on to R1); 0 = the game's layout (aim L1, fire R1).\r\n"
    "; Behind the wheel see TriggerDrive. The game's own layout is used on a Sony pad read through Windows with SonyLayout=0. Changes at once.\r\n"
    "TriggerFire=1\r\n"
    "; 1 = behind the wheel the brake (and reverse) is on L2 and the gas on R2, as on the console, and what the game has on the\r\n"
    "; triggers (siren / boost) moves to L1 and R1. 0 = the game's layout in the car (brake L1, gas R1). Changes at once.\r\n"
    "TriggerDrive=1\r\n"
    "; DualSense adaptive triggers behind the wheel (with TriggerDrive and AdaptiveTriggers), each trigger on its own:\r\n"
    "; Effect: 0 = off, 1 = resistance, 2 = a click (a wall that gives way), 3 = vibration. Strength in percent.\r\n"
    "; Start: where along the trigger's travel it begins, 0 (at once) .. 8 (near the end). Changes at once.\r\n"
    "CarGasEffect=2\r\n"
    "CarGasStrength=30\r\n"
    "CarGasStart=2\r\n"
    "CarBrakeEffect=2\r\n"
    "CarBrakeStrength=60\r\n"
    "CarBrakeStart=3\r\n"
    "; Strafe with LB / RB in combat while locked on (the console had it, the PC code lost it). Both buttons are also bound (LB aim,\r\n"
    "; RB fire; with TriggerFire=1 L1 run, R1 hold breath and lock-on), so pressing either while locked on also sidesteps. Changes at once.\r\n"
    "CombatStrafe=0\r\n"
    "; Quick turn as on the Xbox 360 (the PC code kept the turn itself, player state 0Bh, but on foot without a weapon held ready\r\n"
    "; nothing starts it). On foot, with York's back to the camera: pull the left stick straight back (within 30 degrees) and press\r\n"
    "; Run at the same moment, at the latest about 0.2 s after the stick (later York has already turned by himself), and he turns\r\n"
    "; around on the spot. Run is the button the game runs with (the console's X): L1 with TriggerFire=1, the left trigger with the\r\n"
    "; game's layout; on the keyboard it is S together with the run key (Left Shift). Holding Run before the stick does nothing new:\r\n"
    "; York turns by himself as before. Not while aiming or in a weapon stance, not in a car, a cutscene or with the F10 menu open.\r\n"
    "; Not installed with [Debug] SafeMode=1. Changes at once.\r\n"
    "QuickTurn=1\r\n"
    "\r\n"
    "[Waypoint]\r\n"
    "; A waypoint: F7 on the pause map sets it at the middle of the map (the +), F7 in the world sets it where you stand (or where the\r\n"
    "; free camera is); in the world F7 on a set waypoint takes it away, and so does Shift+F7 anywhere. It is drawn like the game's own \"Yards\" label, in the game's font: over the place in the\r\n"
    "; world (on the screen edge with an arrow when it is off the screen; not in cutscenes), and a red X on the map when [Map] Enabled=1\r\n"
    "; and the map does not turn (Orientation 1 or 2). The DualSense touchpad click does the same as F7.\r\n"
    "Enabled=1\r\n"
    "; The distance is in yards with the game's own factor (the one of its \"Yards\" label). Key: virtual key code, 118 = F7.\r\n"
    "Key=118\r\n"
    "; 1 = the waypoint is also put into the game's own list of map points as an objective: the minimap shows the game's red\r\n"
    "; chevrons on its edge towards it (more of them the farther it is), the pause map its icon. Needs a restart.\r\n"
    "Minimap=1\r\n"
    "; 1 = while the place is on the screen, the game's own objective beacon stands over it instead of the bare label: the red arrows\r\n"
    "; (more of them the farther it is) with \"N Yards\" under them, drawn by the game's own code. The label stays for a place off the\r\n"
    "; screen or behind you, and while the game has not loaded the arrow picture. 0 = always the label. Turning it off works at\r\n"
    "; once, turning it on needs a restart.\r\n"
    "Beacon=1\r\n"
    "; Ctrl + this key puts the waypoint on the game's current objective (the story destination first, then the other objective\r\n"
    "; points of its map), so the distance and the arrow on the screen edge work for story goals. Press again for the next one when\r\n"
    "; there are several. Virtual key code: 118 = F7 (so Ctrl+F7), 0 = off. Changes at once.\r\n"
    "ObjectiveKey=118\r\n"
    "; 1 = when the waypoint is off the screen or behind you, its distance stays at the screen edge with an arrow.\r\n"
    "EdgeLabel=0\r\n"
    "\r\n"
    "[Experimental]\r\n"
    "; Found by comparing the game's code with the Xbox 360 build. None of this has been checked in the game yet: try, and report\r\n"
    "; with ufx.log. What proves itself moves to the main sections.\r\n"
    "; How long a tip window stays on screen, in % of the game's 2 seconds (100..400). Changes at once.\r\n"
    "TipTime=100\r\n"
    "; Where the sun's shadows end, in game units (1000 = the game, up to 3000). Farther shadows are softer. Changes at once.\r\n"
    "SunShadowDistance=1000\r\n"
    "; How far from the camera objects still get the sun's light, 1000 (the game) to 10000. Beyond it the game draws an object\r\n"
    "; with ambient light only, and since the distance is measured along the view, a far hillside turns dark and bright as the\r\n"
    "; camera turns (issue 21). Never below SunShadowDistance. More objects go through one more drawing pass. Changes at once.\r\n"
    "SunLightDistance=1000\r\n"
    "; 1 = the effects of items on hunger and sleep last by game time, as on the Xbox 360 (at 60 frames/s the port ends them\r\n"
    "; twice as early). Changes at once.\r\n"
    "ItemTimersByTime=0\r\n"
    "; 1 = in a chapter replay the enemies are as strong as in the chapter of your real save and the difficulty is the one the\r\n"
    "; replay menu chose, as on the Xbox 360. Needs a restart.\r\n"
    "ReplayBalance=0\r\n"
    "; Seconds the sounds of an event take to fade when the event is left (1 = the game, up to 10): lets a jingle play out.\r\n"
    "; Changes at once.\r\n"
    "EventSoundFade=1\r\n"
    "; 1 = thirteen more frame counters of the game that stand still above 120 frames/s get whole steps (with HighFpsPhysics).\r\n"
    "; Changes at once.\r\n"
    "MoreTickCounters=0\r\n"
    "; The player's car is twitchy at speed (issue 38). This narrows how far the wheels may turn the faster the car goes: the\r\n"
    "; number is the cut at the car's top speed in %, in proportion below it (0 = the game's handling, up to 80). Changes at once.\r\n"
    "SteerEase=0\r\n"
    "; The game gives the wheels of the player's car `torque x frame time`, so at 60 frames/s the car has half the pull and half\r\n"
    "; the brakes it has at 30 (the console's rate). These two scale them, in % of what the game gives at your frame rate\r\n"
    "; (100 = the game's, 25 to 300; at 60 frames/s 200 is the console's car). Change at once.\r\n"
    "CarEngine=100\r\n"
    "CarBrakes=100\r\n"
    "; How fast the steering of your car follows the stick or the keys, in % of the game's speed (25 to 200). The game turns the\r\n"
    "; wheels from straight to full lock in about 0.2 s; 50 takes twice as long. Changes at once.\r\n"
    "SteerRate=100\r\n"
    "; Tyre grip of the player's car in % of the game's (100 = the game's, 50 to 300): the overall scale of the force the tyres\r\n"
    "; give, along and across. More grip: the car slides and spins less. Changes at once; the first change away from 100 puts a\r\n"
    "; hook into the physics library's wheel, nothing is touched while it stays at 100.\r\n"
    "CarGrip=100\r\n"
    "; Sideways tyre grip of the player's car alone, in % of the game's (100 = the game's, 5 to 100); the pull and the brakes\r\n"
    "; keep their grip. The port multiplies the tyre force by 15 against the console's number, and by a player's log and report\r\n"
    "; the car does not slide: its path turns as fast as its body or faster. With less sideways force the tyres can give way\r\n"
    "; before the car pivots or tips. 7 is about the console's number. The curve scaled is the one the physics library itself\r\n"
    "; calls lateral. Changes at once. Not checked in the game.\r\n"
    "CarSideGrip=100\r\n"
    "; The car you drive, as the Xbox 360 version sets it up. The port multiplies the car's suspension spring by 0.9, its damper by\r\n"
    "; 12 and both tyre forces by 15; the console uses the numbers of the car's record as they are. 0 = the port, 1 = the\r\n"
    "; console's suspension, 2 = the console's suspension and tyre force. The suspension is read when you get into a car, the\r\n"
    "; tyre force changes at once. Found by comparing the two versions' code. A player who tried it found the car worse (the\r\n"
    "; body sways too much, with the console's tyre force it pulls badly); see CarStability below instead.\r\n"
    "CarSetup=0\r\n"
    "; Stability aid for the car you drive: 0 = off, 1 = mild, 2 = strong. Before every physics step the mod compares how fast\r\n"
    "; the body turns with how fast the car's path turns; the difference is the slide. A small one is left alone. When the body\r\n"
    "; turns much faster than the path (a spin starting on a bump or in a sharp move), the extra turn is taken off, and the\r\n"
    "; slide angle is kept near 30 degrees (mild) or 15 (strong). Steering, engine, tyres and suspension stay the game's. Off\r\n"
    "; below about a sixth of the car's top speed. Changes at once. Not checked in the game.\r\n"
    "CarStability=0\r\n"
    "; A record of the car you drive, for reports about its handling: 1 = on. It changes nothing in the game. When the body's\r\n"
    "; turn rate jumps (a spin starting), the log gets the sixteen physics steps around that moment: speed, velocity, turn rate,\r\n"
    "; steering, and for every wheel whether it stands on the ground, its load, slip and the force it passed on. Ten such\r\n"
    "; records a session at most, and once what the game gave the car's body and wheels. Changes at once.\r\n"
    "CarLog=0\r\n"
    "; Sideways tyre force of the car you drive while it is off its wheels: 0 = the game's, 1 = mild, 2 = medium, 3 = strong. A\r\n"
    "; player's record of ten spins shows that before nearly every one the car rides on two wheels or one, or is in the air, and\r\n"
    "; that the wheel still touching passes on a sideways force far beyond its load (about 240 times it at most), which swings the\r\n"
    "; whole car round. While fewer than three wheels carry the car this lowers the sideways force of its tyres to 10, 3 or 1 %\r\n"
    "; of the game's; once three carry it again the force comes back over a third of a second. On four wheels nothing changes.\r\n"
    "; The force is only ever lowered. Changes at once. Not checked in the game.\r\n"
    "CarTwoWheelGrip=0\r\n"
    "; Height of the mass centre of the car you drive: 0 = the game's, 1 / 2 / 3 = that many units higher (a unit is about 10 cm).\r\n"
    "; In 0.8.30 these levels put it lower, and a player's drive measured the result: all four wheels carried the car in 49 % of\r\n"
    "; the physics steps at 1 unit lower and in 14 % at 3 lower, against about 70 % at the game's height. So from 0.8.31 the\r\n"
    "; levels go the other way. The game itself lowers the mass centre as the speed grows (by up to 3.3 units at the top speed).\r\n"
    "; Set after every call of the game's own control of the car; with 0 the game's height is back at once. Changes at once. Not\r\n"
    "; checked in the game.\r\n"
    "CarMassCentre=0\r\n"
    "; A push down on the car you drive, against going onto two wheels in corners: 0 = off, 1 / 2 / 3 = every wheel touching the\r\n"
    "; road carries 1.5 / 2 / 3 times what it carries when the car stands. A player's trace showed that on four wheels they carry\r\n"
    "; only a quarter of the car's weight (the physics library divides gravity by the number of things the body touches), so the\r\n"
    "; suspension is almost fully extended and the inner wheels hang at two degrees of lean. With the push the mass centre is\r\n"
    "; raised by as much as the push presses the body down, so it stays level with the road as in the game. No push in the air\r\n"
    "; or at rest; it comes in between 5 and 30 % of the top speed. On the move the body sits lower and the suspension reaches\r\n"
    "; the end of its travel sooner on a hard bump. The levels of 0.8.30 to 0.8.35 were many times weaker and gave no gain.\r\n"
    "; Changes at once.\r\n"
    "CarDownforce=0\r\n"
    "; A test for issue 38: 1 = the physics library stops dividing gravity by the number of things a body touches (its\r\n"
    "; \"adaptive force\"), so a car rests on its springs with its whole weight instead of a quarter. It acts on every body of the\r\n"
    "; game, not only on your car: all cars sit about 23 cm lower, and things that lie or lean on something press with their whole\r\n"
    "; weight. The mod raises the mass centre of every driven car by the distance its springs give way. While it is on, the\r\n"
    "; downforce row does nothing. A model says it is about as good as the downforce at its Medium level; the point of the row\r\n"
    "; is to see whether the division is the cause. Changes at once.\r\n"
    "PhysicsFullWeight=0\r\n"
    "; The shadows' spray as on the Xbox 360 (issue 41): bright magenta drops instead of the PC game's dark splash. The PC game\r\n"
    "; has one description under the five names W0SPL008..012 and dark pictures in the packs BLOOD_SP07 / BLOOD_SP08; the\r\n"
    "; console's five descriptions and two pictures are rebuilt at start from the game's own \"green\" set (nothing is\r\n"
    "; downloaded) into UltimateFix\\cache\\spray and loaded in place of the game's. A mod's own file of the same name wins.\r\n"
    "; Takes effect after a restart. Not seen in the game yet.\r\n"
    "ConsoleShadowSpray=0\r\n"
    "; Slips in the game's own event scripts, corrected in memory when the game loads a script (the files are not changed):\r\n"
    "; side mission 2 gives its trading card also when the last talk is held on a sofa; the destination marks the game takes\r\n"
    "; off the map with the message about the destination come back by the timer; three paintings of the gallery show the\r\n"
    "; common remark of one chapter like the six beside them; six residents' angry gesture in a car is found by its name.\r\n"
    "; Made only when a script is exactly the game's own (number, size and checksum). Takes effect after a restart. Found\r\n"
    "; by reading the scripts, not seen in the game yet.\r\n"
    "ScriptFixes=0\r\n"
    "; The residents' timetables name what a resident does at an hour; thirteen of the names are typing slips (idirng, idring,\r\n"
    "; shoping, relaxr ...), the game finds no routine under them and the resident just stands. With 1 the mod asks once\r\n"
    "; more under the name as it is spelt everywhere else. A name the game finds is never changed. Takes effect after a\r\n"
    "; restart. Found by reading the game's tables, not seen in the game yet.\r\n"
    "RoutineNames=0\r\n"
    "; The coat tails, tie and hair of a figure move by a physics of their own. In free play it takes one step of 1/30 s for\r\n"
    "; every frame shown: real time at 30 frames a second, twice as fast at 60, four times at 120. With 1 a step is as long\r\n"
    "; as the frame really was (never longer than the game's step, never shorter than 1/240 s). Cars and the rest of the\r\n"
    "; world's physics are not touched. Takes effect after a restart. Worked out from the code, not seen in the game yet.\r\n"
    "ClothTiming=0\r\n"
    "; The full trace of the car you drive, for reports about its handling: 1 = on. It changes nothing in the game. While the car\r\n"
    "; moves, every call of its control becomes one line of UltimateFix\\car_trace.csv: time, speed, steering, the body's place,\r\n"
    "; orientation, velocity and turn rate, the mass centre, and for every wheel its load, the point and directions of its\r\n"
    "; contact, slip, the force it passed on, suspension, axle speed, steering angle, motor and brake torque, and what the mod's\r\n"
    "; own rules did. About 4 MB a minute, 48 MB at most; a new file with every start of the game. Changes at once.\r\n"
    "CarTrace=0\r\n"
    "; The underside of June Bridge closed, as on the Xbox 360 (issue 19): the game's own picture of it has a rusty plate behind the\r\n"
    "; girders, but the PC cuts the plate out and the sky shows through. 1 = the plate is drawn. A texture pack that replaces this\r\n"
    "; picture (68cf7e2d) decides for itself. Takes effect after a restart. Not seen in the game yet.\r\n"
    "BridgeUnderside=0\r\n"
    "; A check for see-through models (it was made for issue 19; no menu row since 1.0.1): 1 = every world model is drawn from both sides. Not for\r\n"
    "; normal play (back sides are lit wrongly). Shadows and reflections are not changed. Changes at once.\r\n"
    "TwoSidedModels=0\r\n"
    "; Issue 41 (the blood of the shadows is black on PC and purple on the console): 1 = the scene is kept at zero and above\r\n"
    "; before the final picture is made, as the console's picture format does by itself. Particles that take light away then\r\n"
    "; leave a colour instead of black. Changes at once. Up to 0.8.31 the game's videos were black with it on; since 0.8.32 it\r\n"
    "; works only in the game world and was switched off once in every file. If the videos are black, keep it at 0.\r\n"
    "SceneFloor=0\r\n"
    "; The console's blur. The final picture mixes the sharp scene with a blurred copy of it: by the distance (depth of field)\r\n"
    "; and everywhere by the soft focus of the hour. The copy is soft because it is small: 256x144 on the Xbox 360 whatever\r\n"
    "; the scene, but 0.35 of the scene on PC (448x252 at 1280x720, 1344x756 at 3840x2160), so on PC the blur all but goes.\r\n"
    "; 1 = the mod makes a copy of the console's size and mixes it by the console's formula. Works with or without the Xbox\r\n"
    "; 360 look. Changes at once.\r\n"
    "ConsoleBlur=0\r\n"
    "; Rows of that copy: 144 is the console's. More rows = a weaker blur (252 is about the PC game at its own 1280x720).\r\n"
    "ConsoleBlurRows=144\r\n"
    "; The console's bloom (the glow round lamps and bright surfaces). The same story as the blur: the glow is a small picture\r\n"
    "; stretched over the screen, 256x144 on the Xbox 360 whatever the scene, 0.175 of the scene on PC (224x126 at 1280x720,\r\n"
    "; 672x378 at 3840x2160), so with a raised 3D resolution the glow gets narrower. 1 = the mod makes a copy of the console's\r\n"
    "; size from the game's bloom. Does nothing at 1280x720 and below (the game's bloom is already that small). Changes at once.\r\n"
    "; Not compared with the console; best together with SmoothBloom=1, or the small picture shows its squares.\r\n"
    "ConsoleBloom=0\r\n"
    "; Rows of that copy: 144 is the console's.\r\n"
    "ConsoleBloomRows=144\r\n"
    "; Steady sun shadows (issue 39: shadow edges crawl and dance as the camera moves; the game alone does it too). The game\r\n"
    "; fits each of its three shadow maps to the view anew every frame, turned and warped along the camera's direction, so no\r\n"
    "; texel of a map stays on its spot of the ground. 1 = the mod fits them instead: a map keeps its direction in the world,\r\n"
    "; keeps its size while the camera turns, and moves in whole texels. The price: the game's fit spends more of the map close\r\n"
    "; to the camera, so the nearest shadows can be a little softer (raise ShadowScale), and the shadow bias was tuned for the\r\n"
    "; game's fit, so thin stripes on lit surfaces or a shadow standing off its object are possible. Changes at once. Not\r\n"
    "; confirmed in the game yet.\r\n"
    "StableShadows=0\r\n"
    "; How far towards the sun, beyond the part of the view a map covers, objects still cast into it, game units (200..5000).\r\n"
    "; 2000 is the game's own number in the open world. Less = finer depth steps and a smaller bias, but a tall or far object\r\n"
    "; may lose its shadow.\r\n"
    "StableShadowsPad=2000\r\n"
    "; Soft sun shadows. The game averages four readings of a shadow map half a texel apart, so the edge of a shadow is about\r\n"
    "; one texel wide: hard, and stair-stepped where the map is coarse. 1 = sixteen readings on a grid, 2 = thirty-six, in\r\n"
    "; all three cascades; the far one, which the game reads once, is filtered the same way. The price is the card's time,\r\n"
    "; and it grows with the 3D resolution: 57 or 117 readings a pixel instead of the game's 9. Changes at once. A first run\r\n"
    "; (1.0.3-test68, width 0) showed the card takes the shaders; the picture is not confirmed yet.\r\n"
    "SoftShadows=0\r\n"
    "; How wide the soft edge is. 0 = the grid's steps are one texel of the map as it is, so the edge is four or six texels:\r\n"
    "; with maps of 4096 hardly wider than the game's. 1, 2, 3 = a fixed width whatever the map's size: 6, 12, 24 texels of\r\n"
    "; a map of 1024 in the nearest cascade (about 9, 18 and 36 cm near the camera in the open world with StableShadows=1),\r\n"
    "; a third of that in the middle one and a tenth in the far one, so far shadows stay as sharp as the game's. The steps\r\n"
    "; of such a grid are several texels, so the grid is turned and shifted differently in every pixel and its holes show\r\n"
    "; as fine grain; a high 3D resolution averages the grain away. Every reading is taken at the depth the pixel's own\r\n"
    "; surface has there, or a lit slope would shadow itself. Changes at once. Not run in the game yet.\r\n"
    "SoftShadowWidth=2\r\n"
    "; A talk whose voiced line never ends (issue 24: York's mumbling in the third storeroom job goes on until the scene is\r\n"
    "; skipped): the game waits for the voice of a line with no time limit. This is how many seconds past the end of the line's\r\n"
    "; text it may wait before the mod stops that voice and lets the talk go on. 0 = no limit (the game), up to 15. Changes at\r\n"
    "; once. Waits over two seconds are written to ufx.log with or without a limit.\r\n"
    "VoiceWaitLimit=0\r\n"
    "\r\n"
    "[Debug]\r\n"
    "; 1 = a run with fewer hooks: no free camera, physics hook, strafe/costume/pose/cheat bridge, alternate 3D, waypoint, icon index fix,\r\n"
    "; effect fix, SSAO, blur look; the frame limit, physics cap, auto recovery, trigger layout, haptics, pause in menu, FXAA, sharpening\r\n"
    "; and the FPS panels are off. Everything else stays on (also the hang watchdog, profiler, map, DualSense reader and output, icon\r\n"
    "; themes, launcher stub, processor settings). This file is not changed. For finding out what crashes after an update: turn it on,\r\n"
    "; and if the crash is gone turn the features back one by one.\r\n"
    "SafeMode=0\r\n"
    "; 1 = show FPS, frame time and the GPU time of the mod's own passes in the corner (also in F10 -> Display).\r\n"
    "PerfOverlay=0\r\n"
    "; Where that panel sits: 0 top left (over the game's health bars), 1 top right, 2 bottom left, 3 bottom right.\r\n"
    "PerfOverlayCorner=0\r\n"
    "; 1 = only frames per second and frame time, a small box.\r\n"
    "PerfOverlayCompact=0\r\n"
    "; The panel's size and the density of its background in percent, and its own place (Moved=1: X and Y of its top left corner\r\n"
    "; in a 1280x720 screen). Easier in F10 -> System -> Panel -> Place of the panels; the frame statistics have the same keys\r\n"
    "; (FrameStatsScale ...), the start card (StartHintScale ...) and the notices (NoticeScale ...) theirs in [Menu].\r\n"
    "PerfOverlayScale=100\r\n"
    "PerfOverlayOpacity=70\r\n"
    "PerfOverlayMoved=0\r\n"
    "PerfOverlayX=0\r\n"
    "PerfOverlayY=0\r\n"
    "; Separate frame statistics panel (top right): total, game, physics, Present, worst frame, graph.\r\n"
    "FrameStats=0\r\n"
    "; How that panel looks: 0 = everything (the rate, the graph, the parts of a frame, the computer), 1 = one line,\r\n"
    "; 2 = the rate and the graph.\r\n"
    "FrameStatsCompact=0\r\n"
    "; 1 = every ten seconds the log gets where an average frame and the worst frame went: the game's world update (and the\r\n"
    "; physics in it), the drawing (and the draw calls in it), the mod's own work, the frame limit's wait and the Present, with\r\n"
    "; the number of draw calls and how busy the processor was. Changes nothing in the game. For finding what holds the frame\r\n"
    "; rate back: play a few minutes where it is slow, then send UltimateFix\\ufx.log. Also in F10 -> System -> Diagnostics.\r\n"
    "FrameProfile=0\r\n"
    "; Labels over characters (name, position, motion) and a log line when one moves oddly; Numpad 5 lists them all\r\n"
    "CharacterWatch=0\r\n"
    "; 1 = write every texture, render target and depth surface the game creates (and the viewports it\r\n"
    "; uses) to the log. Changes nothing in the game. Play a minute, then send UltimateFix\\ufx.log.\r\n"
    "TraceResources=0\r\n"
    "; 1 = after 300 slow frames in a row (over 20 ms each, over 40 ms in the 30 frames/s mode, under 120 ms; about 7 s at 40 frames/s)\r\n"
    "; the sampling profiler runs by itself for 10 seconds (twice at most per start) and\r\n"
    "; writes where the game spends its time to the log (profile: lines). Ctrl+F9 starts it by hand.\r\n"
    "AutoProfile=1\r\n"
    "; Guards against a known crash: an NPC after a cutscene is sent to a navigation node that does not exist and\r\n"
    "; the game reads outside its table. 1 = refuse such lookups instead of crashing.\r\n"
    "CrashGuards=1\r\n"
    "; 1 = on a crash write a report to the log and a minidump (UltimateFix\\crash_*.dmp). Changes nothing otherwise.\r\n"
    "CrashDump=1\r\n"
    "; 1 = write every texture the game loads (DDS, cube maps too) to UltimateFix\\textures\\dump\\<hash>.dds; the name is the hash a\r\n"
    "; replacement is looked up by (cube maps are only dumped, not replaced).\r\n"
    "; For finding textures to replace, e.g. the interface icons. Delete the folder afterwards.\r\n"
    "DumpTextures=0\r\n"
    "; 1 = Numpad 0 writes the next frame draw by draw to UltimateFix\\capture_<time>\\ (frame.txt: every draw with its caller, shaders,\r\n"
    "; render target, states and textures; every shader disassembled once; every texture up to 1024 as PNG once; the picture).\r\n"
    "; A tool like RenderDoc for this Direct3D 9 game. A capture takes some seconds.\r\n"
    "FrameCapture=0\r\n"
    "; Experiments for the mission creator, off: 1 = Numpad 7 registers the mod's own event script (number 900) with the game's\r\n"
    "; interpreter and runs its smallest event (the screen fades out and in). Save first.\r\n"
    "MissionLab=0\r\n"
    "; Unfinished, off: the prologue smoke drawn the Xbox 360 way (work in progress, not yet like the console). Changes at once.\r\n"
    "SmokeFix=0\r\n"
    "; 1 = log the player state changes, the game's camera mode changes, scripted camera requests and sudden camera (eye) jumps, each\r\n"
    "; with the cutscene flag, and the car input once a second while driving; at most 600 lines per start. Play to the place where the\r\n"
    "; camera should change, then send UltimateFix\\ufx.log. Off by default (every line is written on the game thread).\r\n"
    "; With it on, Numpad 2 writes a \"camera mark\" line at the moment the camera goes wrong.\r\n"
    "TraceCamera=0\r\n"
    "; Test switch for ZeroFrameMenus: N = every Nth frame the game gets the same time as the frame before (a frame of zero length).\r\n"
    "; With ZeroFrameMenus=0 the toolbox and the side missions list then break the way they do after days of Windows uptime; with\r\n"
    "; ZeroFrameMenus=1 they must not. 0 = off (always leave it at 0 for play). 2..600, read at the start.\r\n"
    "ForceZeroFrame=0\r\n"
    "\r\n"
    "[Menu]\r\n"
    "; 1 = a small card in the top right corner for the first seconds of a start: the mod's settings are on F10.\r\n"
    "StartHint=1\r\n"
    "; For how many seconds (3..60), and how long the mod's notices stay, percent of their usual time (50..300).\r\n"
    "StartHintSeconds=15\r\n"
    "NoticeTime=100\r\n"
    "; 1 = ask GitHub once at the start whether a newer release is out (one anonymous request). F9 on the start card or on the About\r\n"
    "; page then downloads it, replaces X3DAudio1_7.dll and UltimateFix\\glyphs, keeps this file, mods and backups, and restarts the game.\r\n"
    "CheckUpdates=1\r\n"
    "; How dark the game behind the F10 menu is, percent 20..100 (lower: more of the game shows). Changes at once.\r\n"
    "Opacity=80\r\n"
    "; 1 = quiet motion in the F10 menu: it fades in (0.14 s), a switch knob slides across. 0 = everything changes at once.\r\n"
    "; The menu always closes at once.\r\n"
    "Animations=1\r\n"
    "; 1 = the F10 menu also works on a gamepad: View + Menu held together (Create + Options on a DualSense) opens and closes it,\r\n"
    "; the D-pad or the left stick moves, A / Cross picks, B / Circle goes back, LB / RB (L1 / R1) the section, LT / RT the tab,\r\n"
    "; X / Square the default, Y / Triangle the search, R3 the whole description. The game does not see the pad while the menu is open. View or\r\n"
    "; Menu pressed alone reaches the game 0.12 s later, so that the pair does not also pause the game. A change counts from the\r\n"
    "; next opening.\r\n"
    "PadControl=1\r\n"
    "; Settings pinned to the menu's Home page (P on a setting), up to five: Section.Key;Section.Key. Empty = the usual four.\r\n"
    "Pins=\r\n"
    "; Language of the menu: 0 = Ukrainian, 1 = English (System, Language in the menu changes it).\r\n"
    "Language=-1\r\n"
    "; Settings menu inside the game, opened with F10.\r\n"
    "Enabled=1\r\n"
    "\r\n"
    "[Save]\r\n"
    "; dp.sav is written to a temporary file and replaced atomically.\r\n"
    "Guard=1\r\n"
    "; How many dated backups of dp.sav to keep (1..200). Each is named by when it was made and where the story stood in it.\r\n"
    "Backups=60\r\n"
    "; 1 = the backup folder is compressed by Windows (NTFS): 60 copies of 8 MB take a fraction of 480 MB.\r\n"
    "CompressBackups=1\r\n"
    "; If dp.sav has the wrong size at load time, restore the newest good backup.\r\n"
    "RestoreDamaged=1\r\n"
    "; Show a message when a save could not be committed or was restored.\r\n"
    "Warnings=1\r\n"
    "\r\n"
    "[Coop]\r\n"
    "; Multiplayer for two (experimental): F10 -> Multiplayer starts a server or joins one; these are only what that page\r\n"
    "; remembers. NetNick = the name the other player sees (up to 15 characters), ServerName = the name of your server in\r\n"
    "; the other players' lists, NetPort = the UDP port a server listens on (open it in the firewall on the host).\r\n"
    "NetNick=York\r\n"
    "ServerName=Greenvale\r\n"
    "NetPort=47900\r\n"
    "; Switches for the two riskiest parts, should the game crash near the other player: his car can be bumped into,\r\n"
    "; and his weapon, aiming and shot flash are shown. 1 = on.\r\n"
    "NetCarCollision=1\r\n"
    "; 1 = the players do not walk through each other (after a second and a half of pressing York gets through). 0 = they do.\r\n"
    "NetBodies=1\r\n"
    "NetWeapons=1\r\n"
    "; 1 = the game that joined follows the server's clock and weather (its own clock runs faster or stands until they agree;\r\n"
    "; never in scenes, interiors or while its own story sets the weather). 0 = each game keeps its own day.\r\n"
    "NetWorldSync=1\r\n"
    "; 1 = the other player's car has its engine sound.\r\n"
    "NetCarSound=1\r\n"
    "; 1 = the sound events of the other York's motions run. The same switch of the game also runs the motions' item events\r\n"
    "; (things put into his hands), which may clash with the weapon the mod shows: off until it has been seen in the game.\r\n"
    "NetFigureSounds=0\r\n"
    "; The camera while York rides beside the driver of the other player's car: 1 = the mod's own view from behind the car\r\n"
    "; (default; up to test18 this number meant the walking camera, which looked through the car), 2 = the game's own car\r\n"
    "; camera (the game froze with it in the first test), 3 = the walking camera, 0 = nothing is done about the camera.\r\n"
    "NetRideCamera=1\r\n"
    "; 1 = the other player is a point of the game's map while he is in the same area: the minimap's arrows point at him and\r\n"
    "; the pause map shows an objective icon where he is (needs [Waypoint] Minimap=1, which is the default).\r\n"
    "NetMinimap=1\r\n"
    "; A TEST, off unless you switch it on. CoopStory: 1 = a server can play the whole story together (the Online entry of\r\n"
    "; the main menu); 0 = no entry and none of its hooks in the game. CoopFoes: 1 = enemies are common in that story, 0 = each\r\n"
    "; player has enemies of their own; it should be the same for everybody.\r\n"
    "CoopStory=0\r\n"
    "CoopFoes=1\r\n";

int g_clampedOutput = 0;

// The current mode of the monitor the game window is on. At load time the window does not exist yet: then the primary monitor,
// where the game opens its window. EnumDisplaySettings gives real pixels whatever the DPI awareness is.
static bool MonitorMode(int* width, int* height) {
    const wchar_t* device = nullptr;
    MONITORINFOEXW mi;
    // GameWindowHandle reads a DP.exe 1.01b variable: only on that build (LoadConfig also runs on a renamed, other exe)
    HWND w = IsSupportedBuild(GetModuleHandleW(nullptr)) ? GameWindowHandle() : nullptr;
    if (w && IsWindow(w)) {
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi)) device = mi.szDevice;
    }
    DEVMODEW dm;
    dm.dmSize = sizeof(dm);
    dm.dmDriverExtra = 0;
    if (!EnumDisplaySettingsW(device, ENUM_CURRENT_SETTINGS, &dm) || dm.dmPelsWidth < 640 || dm.dmPelsHeight < 360) return false;
    *width = (int)dm.dmPelsWidth;
    *height = (int)dm.dmPelsHeight;
    return true;
}

// The widest 16:9 picture that fits the monitor (see MonitorMode): 1920 on a 1080p screen, 2560 on 1440p.
// A bigger output than the monitor shows a white strip at the bottom in the loading screens, so this is the largest output allowed.
int MonitorFitWidth() {
    int mw = 0, mh = 0;
    int w = 1920;
    if (MonitorMode(&mw, &mh)) {
        long long byHeight = (long long)mh * 16 / 9;
        w = (int)(mw < byHeight ? mw : byHeight);
    }
    w &= ~7;
    if (w < 1280) w = 1280;
    if (w > 3840) w = 3840;
    return w;
}

// The default ini with OutputWidth set to the monitor (the line is replaced once, in a copy).
const char* DefaultIniText(unsigned long* length) {
    static char text[sizeof(kDefaultIni) + 16];
    static unsigned long len = 0;
    if (!len) {
        const char* key = "OutputWidth=0\r\n";
        int keyLen = 0;
        while (key[keyLen]) ++keyLen;
        unsigned long n = 0, i = 0, total = (unsigned long)(sizeof(kDefaultIni) - 1);
        bool done = false;
        while (i < total) {
            bool match = !done;
            for (int k = 0; match && key[k]; ++k)
                if (i + k >= total || kDefaultIni[i + k] != key[k]) match = false;
            if (match) {
                n += (unsigned long)wsprintfA(text + n, "OutputWidth=%d\r\n", MonitorFitWidth());
                i += (unsigned long)keyLen;
                done = true;
            } else {
                text[n++] = kDefaultIni[i++];
            }
        }
        text[n] = 0;
        len = n;
    }
    *length = len;
    return text;
}

static void WriteDefaultIniIfMissing(const wchar_t* iniFile) {
    HANDLE h = CreateFileW(iniFile, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;  // exists already (or cannot be created)
    DWORD w;
    unsigned long iniLen = 0;
    const char* iniText = DefaultIniText(&iniLen);
    WriteFile(h, iniText, iniLen, &w, nullptr);
    CloseHandle(h);
}

// Up to 0.5.124 the default ini put these five keys under [Gameplay], while the mod and the menu read and write them in [World]:
// the [Gameplay] copies were never read (the defaults or the menu's [World] values were used). They are removed and NOT moved to
// [World]: an old template could hold other values there (HighDetail=1 once), and moving them would change what an existing
// install runs. Whatever [World] says, or the default, stays in effect. Once removed there is nothing left to do.
static void DropStaleWorldKeysFromGameplay(const wchar_t* ini) {
    static const wchar_t* const kKeys[5] = {L"ActivationScale", L"LodScale", L"HighDetail", L"InteriorVisibility", L"Alternate3DScale"};
    int removed = 0;
    for (int i = 0; i < 5; ++i) {
        wchar_t old[32];
        if (GetPrivateProfileStringW(L"Gameplay", kKeys[i], L"", old, 32, ini) == 0) continue;
        WritePrivateProfileStringW(L"Gameplay", kKeys[i], nullptr, ini);
        ++removed;
    }
    if (removed)
        Log("config: %d unused [Gameplay] copies of the [World] keys removed (they never had an effect; [World] or the defaults apply)", removed);
}

// Keys of older templates that nothing reads any more ([General] LogLevel and SkipLauncher) or that were never used ([Waypoint]
// UnitsPerMeter, HudX, HudY, MapCenterX, MapCenterY). Their comments said they had an effect, so they are removed; nothing
// changes, since none of them was read. The old comment lines above them stay in the file.
static void DropUnreadKeys(const wchar_t* ini) {
    struct Key {
        const wchar_t* section;
        const wchar_t* key;
    };
    static const Key kKeys[7] = {{L"General", L"LogLevel"},   {L"General", L"SkipLauncher"}, {L"Waypoint", L"UnitsPerMeter"},
                                 {L"Waypoint", L"HudX"},      {L"Waypoint", L"HudY"},        {L"Waypoint", L"MapCenterX"},
                                 {L"Waypoint", L"MapCenterY"}};
    int removed = 0;
    for (int i = 0; i < 7; ++i) {
        wchar_t old[32];
        if (GetPrivateProfileStringW(kKeys[i].section, kKeys[i].key, L"", old, 32, ini) == 0) continue;
        WritePrivateProfileStringW(kKeys[i].section, kKeys[i].key, nullptr, ini);
        ++removed;
    }
    if (removed) Log("config: %d keys that are no longer read removed (LogLevel, SkipLauncher, old [Waypoint] keys)", removed);
}

// ---- the panels over the game (PanelId): the same five keys each, in their own sections
struct PanelKeys {
    const wchar_t *section, *prefix;
    int opacity;
};
static const PanelKeys kPanelKeys[kPanelCount] = {{L"Menu", L"StartHint", 93}, {L"Menu", L"Notice", 100}, {L"Debug", L"PerfOverlay", 70}, {L"Debug", L"FrameStats", 70}};

void PanelDefaults(int id) { g_cfg.panel[id] = {0, 0, 0, 100, kPanelKeys[id].opacity}; }

static void LoadPanels(const wchar_t* ini) {
    for (int i = 0; i < kPanelCount; ++i) {
        const PanelKeys& k = kPanelKeys[i];
        PanelCfg& p = g_cfg.panel[i];
        PanelDefaults(i);
        if (i == kPanelStats) p.scale = g_cfg.panel[kPanelFps].scale, p.opacity = g_cfg.panel[kPanelFps].opacity;  // one pair for both once
        auto read = [&](const wchar_t* name, int usual, int lo, int hi) {
            wchar_t key[40];
            wsprintfW(key, L"%s%s", k.prefix, name);
            const int v = (int)GetPrivateProfileIntW(k.section, key, usual, ini);
            return v < lo ? lo : v > hi ? hi : v;
        };
        p.moved = read(L"Moved", 0, 0, 1);
        p.x = read(L"X", 0, 0, 1280);
        p.y = read(L"Y", 0, 0, 720);
        p.scale = read(L"Scale", p.scale, 60, 200);
        p.opacity = read(L"Opacity", p.opacity, 0, 100);
    }
}

// Writes everything the panel editor changes.
void SavePanels() {
    wchar_t v[16], key[40];
    auto write = [&](const wchar_t* section, const wchar_t* name, int value) {
        wsprintfW(v, L"%d", value);
        WritePrivateProfileStringW(section, name, v, g_paths.iniFile);
    };
    static const wchar_t* const names[5] = {L"Moved", L"X", L"Y", L"Scale", L"Opacity"};
    for (int i = 0; i < kPanelCount; ++i) {
        const PanelCfg& p = g_cfg.panel[i];
        const int values[5] = {p.moved, p.x, p.y, p.scale, p.opacity};
        for (int n = 0; n < 5; ++n) {
            wsprintfW(key, L"%s%s", kPanelKeys[i].prefix, names[n]);
            write(kPanelKeys[i].section, key, values[n]);
        }
    }
    write(L"Menu", L"StartHint", g_cfg.startHint);
    write(L"Menu", L"StartHintSeconds", g_cfg.startHintSeconds);
    write(L"Menu", L"NoticeTime", g_cfg.noticeTime);
    write(L"Debug", L"PerfOverlay", g_cfg.perfOverlay);
    write(L"Debug", L"PerfOverlayCompact", g_cfg.perfCompact);
    write(L"Debug", L"FrameStats", g_cfg.frameStats);
    write(L"Debug", L"FrameStatsCompact", g_cfg.statsCompact);
}

void LoadConfig(const wchar_t* ini) {
    WriteDefaultIniIfMissing(ini);
    DropStaleWorldKeysFromGameplay(ini);
    DropUnreadKeys(ini);
    g_cfg.relativeQpc = (int)GetPrivateProfileIntW(L"Time", L"RelativeQpc", 1, ini);
    g_cfg.halveFlashes = (int)GetPrivateProfileIntW(L"Fixes", L"HalveFlashEffects", 1, ini);
    g_cfg.byteTextCyrillic = (int)GetPrivateProfileIntW(L"Fixes", L"ByteTextCyrillic", 0, ini);
    g_cfg.keepBlurLook = (int)GetPrivateProfileIntW(L"Graphics", L"KeepBlurLook", 0, ini);
    g_cfg.alt3dScale = (int)GetPrivateProfileIntW(L"World", L"Alternate3DScale", 1, ini);
    if (g_cfg.alt3dScale < 1) g_cfg.alt3dScale = 1;
    if (g_cfg.alt3dScale > 3) g_cfg.alt3dScale = 3;
    g_cfg.perfOverlay = (int)GetPrivateProfileIntW(L"Debug", L"PerfOverlay", 0, ini);
    g_cfg.perfCompact = (int)GetPrivateProfileIntW(L"Debug", L"PerfOverlayCompact", 0, ini);
    LoadPanels(ini);
    g_cfg.perfCorner = (int)GetPrivateProfileIntW(L"Debug", L"PerfOverlayCorner", 0, ini);
    g_cfg.frameStats = (int)GetPrivateProfileIntW(L"Debug", L"FrameStats", 0, ini);
    g_cfg.statsCompact = (int)GetPrivateProfileIntW(L"Debug", L"FrameStatsCompact", 0, ini);
    if (g_cfg.statsCompact < 0 || g_cfg.statsCompact >= kStatsLooks) g_cfg.statsCompact = 0;
    g_cfg.frameProfile = (int)GetPrivateProfileIntW(L"Debug", L"FrameProfile", 0, ini) ? 1 : 0;
    g_cfg.charWatch = (int)GetPrivateProfileIntW(L"Debug", L"CharacterWatch", 0, ini);
    g_cfg.triggerFire = (int)GetPrivateProfileIntW(L"Input", L"TriggerFire", 1, ini);
    g_cfg.triggerDrive = (int)GetPrivateProfileIntW(L"Input", L"TriggerDrive", 1, ini);
    g_cfg.safeMode = (int)GetPrivateProfileIntW(L"Debug", L"SafeMode", 0, ini);
    g_cfg.bisect = (int)GetPrivateProfileIntW(L"Debug", L"Bisect", 0, ini);
    g_cfg.traceStates = (int)GetPrivateProfileIntW(L"Debug", L"TraceStates", 0, ini);
    g_cfg.combatStrafe = (int)GetPrivateProfileIntW(L"Input", L"CombatStrafe", 0, ini);
    g_cfg.quickTurn = (int)GetPrivateProfileIntW(L"Input", L"QuickTurn", 1, ini);
    g_cfg.synthHaptics = (int)GetPrivateProfileIntW(L"Input", L"SynthHaptics", 1, ini);
    g_cfg.noPowerThrottling = (int)GetPrivateProfileIntW(L"General", L"NoPowerThrottling", 1, ini);
    g_cfg.performanceCoresOnly = (int)GetPrivateProfileIntW(L"General", L"PerformanceCoresOnly", 0, ini);
    g_cfg.autoProfile = (int)GetPrivateProfileIntW(L"Debug", L"AutoProfile", 1, ini);
    g_cfg.throttleMissingPad = (int)GetPrivateProfileIntW(L"Input", L"ThrottleMissingPad", 1, ini);
    g_cfg.padPollThread = (int)GetPrivateProfileIntW(L"Input", L"PadPollThread", 1, ini);
    g_cfg.waypoint = (int)GetPrivateProfileIntW(L"Waypoint", L"Enabled", 1, ini);
    g_cfg.waypointKey = (int)GetPrivateProfileIntW(L"Waypoint", L"Key", 0x76, ini);
    g_cfg.waypointMinimap = (int)GetPrivateProfileIntW(L"Waypoint", L"Minimap", 1, ini);
    g_cfg.waypointEdge = (int)GetPrivateProfileIntW(L"Waypoint", L"EdgeLabel", 0, ini);
    g_cfg.warehouseTopView = (int)GetPrivateProfileIntW(L"World", L"WarehouseTopView", 1, ini) ? 1 : 0;
    g_cfg.sceneCameras = GetPrivateProfileIntW(L"World", L"SceneCameras", 1, ini) ? 1 : 0;
    if (GetPrivateProfileIntW(L"World", L"SceneCamerasDefaultOn", 0, ini) == 0) {  // off was the default of 0.8.1; on since 0.8.2, once
        WritePrivateProfileStringW(L"World", L"SceneCamerasDefaultOn", L"1", ini);
        if (!g_cfg.sceneCameras) {
            g_cfg.sceneCameras = 1;
            WritePrivateProfileStringW(L"World", L"SceneCameras", L"1", ini);
        }
        if (!g_cfg.warehouseTopView) {  // the same for the storeroom view: both were menu rows that are gone now
            g_cfg.warehouseTopView = 1;
            WritePrivateProfileStringW(L"World", L"WarehouseTopView", L"1", ini);
        }
    }
    {
        auto ranged = [&](const wchar_t* key, int def, int lo, int hi) {
            int v = (int)GetPrivateProfileIntW(L"Experimental", key, def, ini);
            return v < lo ? lo : v > hi ? hi : v;
        };
        {   // [Graphics] since 0.8.4 (confirmed by a player); a value set in [Experimental] before that is kept
            const int old = (int)GetPrivateProfileIntW(L"Experimental", L"LampLightDistance", 0, ini);
            int v = (int)GetPrivateProfileIntW(L"Graphics", L"LampLightDistance", old > 100 ? old : 200, ini);
            g_cfg.expLampLight = v < 100 ? 100 : v > 400 ? 400 : v;
        }
        g_cfg.expTipTime = ranged(L"TipTime", 100, 100, 400);
        g_cfg.expSunShadow = ranged(L"SunShadowDistance", 1000, 1000, 3000);
        g_cfg.expSunLight = ranged(L"SunLightDistance", 1000, 1000, 10000);
        g_cfg.expItemTimers = ranged(L"ItemTimersByTime", 0, 0, 1);
        g_cfg.expReplayBalance = ranged(L"ReplayBalance", 0, 0, 1);
        g_cfg.expEventFade = ranged(L"EventSoundFade", 1, 1, 10);
        g_cfg.expMoreTicks = ranged(L"MoreTickCounters", 0, 0, 1);
        g_cfg.expSteerEase = ranged(L"SteerEase", 0, 0, 80);
        g_cfg.expCarEngine = ranged(L"CarEngine", 100, 25, 300);
        g_cfg.expCarBrakes = ranged(L"CarBrakes", 100, 25, 300);
        g_cfg.expCarGrip = ranged(L"CarGrip", 100, 50, 300);
        g_cfg.expCarSetup = ranged(L"CarSetup", 0, 0, 2);
        g_cfg.expCarStability = ranged(L"CarStability", 0, 0, 2);
        g_cfg.expCarSideGrip = ranged(L"CarSideGrip", 100, 5, 100);
        g_cfg.expCarLog = ranged(L"CarLog", 0, 0, 1);
        g_cfg.expCarTrace = ranged(L"CarTrace", 0, 0, 1);
        g_cfg.expFullWeight = ranged(L"PhysicsFullWeight", 0, 0, 1);
        g_cfg.expConsoleSpray = ranged(L"ConsoleShadowSpray", 0, 0, 1);
        g_cfg.expScriptFixes = ranged(L"ScriptFixes", 0, 0, 1);
        g_cfg.expRoutineNames = ranged(L"RoutineNames", 0, 0, 1);
        g_cfg.expClothTiming = ranged(L"ClothTiming", 0, 0, 1);
        g_cfg.expCarTwoWheelGrip = ranged(L"CarTwoWheelGrip", 0, 0, 3);
        g_cfg.expCarMassCentre = ranged(L"CarMassCentre", 0, 0, 3);
        g_cfg.expCarDownforce = ranged(L"CarDownforce", 0, 0, 3);
        g_cfg.expSteerRate = ranged(L"SteerRate", 100, 25, 200);
        g_cfg.expTwoSided = ranged(L"TwoSidedModels", 0, 0, 1);
        g_cfg.expBridge = ranged(L"BridgeUnderside", 0, 0, 1);
        g_cfg.expSceneFloor = ranged(L"SceneFloor", 0, 0, 1);
        // 0.8.32: with the option on, the game's videos were black. It is switched off once in every file that has it on.
        if (GetPrivateProfileIntW(L"Experimental", L"SceneFloorMigrated", 0, ini) == 0) {
            WritePrivateProfileStringW(L"Experimental", L"SceneFloorMigrated", L"1", ini);
            if (g_cfg.expSceneFloor) {
                g_cfg.expSceneFloor = 0;
                WritePrivateProfileStringW(L"Experimental", L"SceneFloor", L"0", ini);
                Log("config: SceneFloor=1 changed to 0 (with it on the game's videos were black; it can be set to 1 again)");
            }
        }
        g_cfg.expConsoleBlur = ranged(L"ConsoleBlur", 0, 0, 1);
        g_cfg.expConsoleBlurRows = ranged(L"ConsoleBlurRows", 144, 72, 720);
        g_cfg.expConsoleBloom = ranged(L"ConsoleBloom", 0, 0, 1);
        g_cfg.expConsoleBloomRows = ranged(L"ConsoleBloomRows", 144, 72, 720);
        g_cfg.expStableShadows = ranged(L"StableShadows", 0, 0, 1);
        g_cfg.expStableShadowsPad = ranged(L"StableShadowsPad", 2000, 200, 5000);
        g_cfg.expSoftShadows = ranged(L"SoftShadows", 0, 0, 2);
        g_cfg.expSoftShadowWidth = ranged(L"SoftShadowWidth", 2, 0, 3);
        g_cfg.expVoiceWait = ranged(L"VoiceWaitLimit", 0, 0, 15);
    }
    g_cfg.waypointBeacon = (int)GetPrivateProfileIntW(L"Waypoint", L"Beacon", 1, ini);
    g_cfg.waypointObjectiveKey = (int)GetPrivateProfileIntW(L"Waypoint", L"ObjectiveKey", 0x76, ini);
    if (g_cfg.waypointObjectiveKey < 0 || g_cfg.waypointObjectiveKey > 254) g_cfg.waypointObjectiveKey = 0;
    g_cfg.replaceLauncher = (int)GetPrivateProfileIntW(L"General", L"ReplaceLauncher", 1, ini);
    g_cfg.autoRecover = (int)GetPrivateProfileIntW(L"Time", L"AutoRecover", 0, ini);
    g_cfg.physicsSteps = (int)GetPrivateProfileIntW(L"Time", L"PhysicsSteps", 0, ini);
    if (g_cfg.physicsSteps < 0 || g_cfg.physicsSteps > 3) g_cfg.physicsSteps = 0;
    g_cfg.highFpsPhysics = (int)GetPrivateProfileIntW(L"Time", L"HighFpsPhysics", 1, ini);
    g_cfg.pauseInMenu = (int)GetPrivateProfileIntW(L"Time", L"PauseInMenu", 0, ini);
    g_cfg.surround = (int)GetPrivateProfileIntW(L"Audio", L"Surround", 1, ini);
    if (g_cfg.surround < 0 || g_cfg.surround > 2) g_cfg.surround = 1;
    g_cfg.framePacing = (int)GetPrivateProfileIntW(L"Time", L"FramePacing", 0, ini);
    if (g_cfg.framePacing < 0 || g_cfg.framePacing > 3) g_cfg.framePacing = 0;
    // Migration 2 of 0.5.x turned a 0 into 1 once. Since 0.7.0 no limit is the default again and is safe (PacingMode keeps the
    // limit on screens of 61..139 Hz), so nothing is migrated any more; the mark stays for files that still lack it.
    if (GetPrivateProfileIntW(L"Time", L"PacingMigrated", 0, ini) < 2) WritePrivateProfileStringW(L"Time", L"PacingMigrated", L"2", ini);
    g_cfg.zeroDeltaGuard = (int)GetPrivateProfileIntW(L"Fixes", L"ZeroDeltaGuard", 1, ini);
    g_cfg.nanTrapGuard = (int)GetPrivateProfileIntW(L"Fixes", L"NanTrapGuard", 1, ini);
    g_cfg.pinAudio = (int)GetPrivateProfileIntW(L"Fixes", L"PinAudio", 1, ini);
    g_cfg.pinFpu = (int)GetPrivateProfileIntW(L"Fixes", L"PinFpu", 1, ini);
    g_cfg.houseListFix = (int)GetPrivateProfileIntW(L"Fixes", L"HouseListFix", 1, ini);
    g_cfg.removeExtraJoyPoll = (int)GetPrivateProfileIntW(L"Fixes", L"RemoveExtraJoyPoll", 1, ini);
    g_cfg.skipIntro = (int)GetPrivateProfileIntW(L"Fixes", L"SkipIntro", 1, ini);
    g_cfg.resetRefreshFix = (int)GetPrivateProfileIntW(L"Fixes", L"ResetRefreshFix", 1, ini);
    g_cfg.zeroFrameMenus = GetPrivateProfileIntW(L"Fixes", L"ZeroFrameMenus", 1, ini) ? 1 : 0;
    g_cfg.forceZeroFrame = (int)GetPrivateProfileIntW(L"Debug", L"ForceZeroFrame", 0, ini);
    if (g_cfg.forceZeroFrame < 0) g_cfg.forceZeroFrame = 0;
    if (g_cfg.forceZeroFrame == 1) g_cfg.forceZeroFrame = 2;  // every frame would stop the game's time altogether
    if (g_cfg.forceZeroFrame > 600) g_cfg.forceZeroFrame = 600;
    g_cfg.borderless = (int)GetPrivateProfileIntW(L"Display", L"Borderless", 1, ini);
    g_cfg.hideCursor = (int)GetPrivateProfileIntW(L"Display", L"HideCursor", 1, ini);
    g_cfg.dpiAware = (int)GetPrivateProfileIntW(L"Display", L"DpiAware", 1, ini);
    g_cfg.scaleToWindow = (int)GetPrivateProfileIntW(L"Display", L"ScaleToWindow", 1, ini);
    g_cfg.displayDebug = (int)GetPrivateProfileIntW(L"Display", L"Debug", 0, ini);
    g_cfg.forceUsSlot = 0;  // removed: the game keeps the language of config.cnf (mods replace files whatever the slot); old ini keys are ignored
    g_cfg.textOverlay = (int)GetPrivateProfileIntW(L"Language", L"TextOverlay", 1, ini);
    g_cfg.showMessageId = (int)GetPrivateProfileIntW(L"Language", L"ShowMessageId", 0, ini);
    g_cfg.glyphLog = (int)GetPrivateProfileIntW(L"Language", L"GlyphLog", 0, ini);
    g_cfg.textDump = (int)GetPrivateProfileIntW(L"Language", L"TextDump", 0, ini);
    g_cfg.farClass3 = (int)GetPrivateProfileIntW(L"World", L"FarClass3", 5000, ini);
    g_cfg.farClass4 = (int)GetPrivateProfileIntW(L"World", L"FarClass4", 1000, ini);
    g_cfg.farClass5 = (int)GetPrivateProfileIntW(L"World", L"FarClass5", 3000, ini);
    // An ini made by an early version still says 500 (the game's own value: doors, booths and vending machines not drawn until
    // one stands next to them), and one of 0.7.x says 2000. Both were defaults nobody chose: moved once to the present one.
    if (GetPrivateProfileIntW(L"World", L"FarClass5Migrated", 0, ini) == 0) {
        WritePrivateProfileStringW(L"World", L"FarClass5Migrated", L"1", ini);
        if (g_cfg.farClass5 == 500 || g_cfg.farClass5 == 2000) {
            g_cfg.farClass5 = 3000;
            WritePrivateProfileStringW(L"World", L"FarClass5", L"3000", ini);
        }
    }
    // Never below what the game itself uses: a lower value only makes the world vanish sooner.
    if (g_cfg.farClass3 < 5000) g_cfg.farClass3 = 5000;
    if (g_cfg.farClass4 < 1000) g_cfg.farClass4 = 1000;
    if (g_cfg.farClass5 < 500) g_cfg.farClass5 = 500;
    // Nor above the loaded area (about 10000 around the player): more changes nothing.
    if (g_cfg.farClass3 > 10000) g_cfg.farClass3 = 10000;
    if (g_cfg.farClass4 > 5000) g_cfg.farClass4 = 5000;
    if (g_cfg.farClass5 > 10000) g_cfg.farClass5 = 10000;
    g_cfg.sonyLayout = (int)GetPrivateProfileIntW(L"Input", L"SonyLayout", 1, ini);
    g_cfg.adaptiveTriggers = (int)GetPrivateProfileIntW(L"Input", L"AdaptiveTriggers", 1, ini);
    g_cfg.adaptiveStrength = (int)GetPrivateProfileIntW(L"Input", L"AdaptiveStrength", 100, ini);
    if (g_cfg.adaptiveStrength < 0) g_cfg.adaptiveStrength = 0;
    if (g_cfg.adaptiveStrength > 100) g_cfg.adaptiveStrength = 100;
    g_cfg.adaptiveAim = (int)GetPrivateProfileIntW(L"Input", L"AdaptiveAim", 1, ini);
    {
        struct { int* v; const wchar_t* key; int def, hi; } car[6] = {
            {&g_cfg.carGasEffect, L"CarGasEffect", 2, 3},     {&g_cfg.carGasStrength, L"CarGasStrength", 30, 100},     {&g_cfg.carGasStart, L"CarGasStart", 2, 8},
            {&g_cfg.carBrakeEffect, L"CarBrakeEffect", 2, 3}, {&g_cfg.carBrakeStrength, L"CarBrakeStrength", 60, 100}, {&g_cfg.carBrakeStart, L"CarBrakeStart", 3, 8}};
        for (auto& c : car) {
            int v = (int)GetPrivateProfileIntW(L"Input", c.key, c.def, ini);
            *c.v = v < 0 ? 0 : v > c.hi ? c.hi : v;
        }
    }
    // 1.0: the click (a wall that gives way) is the default behind the wheel. An ini that still has the old default of both
    // triggers gets the new one, once; any other choice stays.
    if (GetPrivateProfileIntW(L"Input", L"CarEffectMigrated", 0, ini) == 0) {
        WritePrivateProfileStringW(L"Input", L"CarEffectMigrated", L"1", ini);
        if (g_cfg.carGasEffect == 1 && g_cfg.carBrakeEffect == 1) {
            g_cfg.carGasEffect = g_cfg.carBrakeEffect = 2;
            WritePrivateProfileStringW(L"Input", L"CarGasEffect", L"2", ini);
            WritePrivateProfileStringW(L"Input", L"CarBrakeEffect", L"2", ini);
        }
    }
    g_cfg.triggerTest = 0;
    g_cfg.vibration = (int)GetPrivateProfileIntW(L"Input", L"Vibration", 1, ini);
    g_cfg.vibrationStrength = (int)GetPrivateProfileIntW(L"Input", L"VibrationStrength", 100, ini);
    if (g_cfg.vibrationStrength < 0) g_cfg.vibrationStrength = 0;
    if (g_cfg.vibrationStrength > 100) g_cfg.vibrationStrength = 100;
    g_cfg.analogTriggers = (int)GetPrivateProfileIntW(L"Input", L"AnalogTriggers", 0, ini);
    g_cfg.triggerDeadzone = (int)GetPrivateProfileIntW(L"Input", L"TriggerDeadzone", 30, ini);
    if (g_cfg.triggerDeadzone < 0) g_cfg.triggerDeadzone = 0;
    if (g_cfg.triggerDeadzone > 254) g_cfg.triggerDeadzone = 254;
    g_cfg.lowLatencyInput = (int)GetPrivateProfileIntW(L"Input", L"LowLatencyInput", 0, ini);
    g_cfg.mouseSensitivity = (int)GetPrivateProfileIntW(L"Input", L"MouseSensitivity", 100, ini);
    if (g_cfg.mouseSensitivity < 25) g_cfg.mouseSensitivity = 25;
    if (g_cfg.mouseSensitivity > 400) g_cfg.mouseSensitivity = 400;
    g_cfg.invertMouseX = GetPrivateProfileIntW(L"Input", L"InvertMouseX", 0, ini) ? 1 : 0;
    g_cfg.invertMouseY = GetPrivateProfileIntW(L"Input", L"InvertMouseY", 0, ini) ? 1 : 0;
    g_cfg.stickProfile = (int)GetPrivateProfileIntW(L"Input", L"StickProfile", 1, ini);
    g_cfg.defaultPadBindings = (int)GetPrivateProfileIntW(L"Input", L"DefaultPadBindings", 1, ini);
    g_cfg.nativeDualSense = (int)GetPrivateProfileIntW(L"Input", L"NativeDualSense", 1, ini);
    if (GetPrivateProfileIntW(L"Input", L"NativeDualSenseMigrated", 0, ini) == 0) {  // the old file says 0 only because that used to be the default
        WritePrivateProfileStringW(L"Input", L"NativeDualSenseMigrated", L"1", ini);
        if (!g_cfg.nativeDualSense) {
            g_cfg.nativeDualSense = 1;
            WritePrivateProfileStringW(L"Input", L"NativeDualSense", L"1", ini);
        }
    }
    g_cfg.xinputFallback = (int)GetPrivateProfileIntW(L"Input", L"XInputFallback", 1, ini);
    g_cfg.rightStickCheck = (int)GetPrivateProfileIntW(L"Input", L"RightStickCheck", 1, ini);
    g_cfg.onlyFirstPad = (int)GetPrivateProfileIntW(L"Input", L"OnlyFirstPad", 1, ini);
    g_cfg.timerResolution = (int)GetPrivateProfileIntW(L"Time", L"TimerResolution", 1, ini);
    g_cfg.autoSwitchInput = (int)GetPrivateProfileIntW(L"Input", L"AutoSwitch", 1, ini);
    g_cfg.swapTriggers = (int)GetPrivateProfileIntW(L"Input", L"SwapTriggers", 0, ini);
    g_cfg.outputWidth = (int)GetPrivateProfileIntW(L"Graphics", L"OutputWidth", 0, ini);
    if (g_cfg.outputWidth < 0) g_cfg.outputWidth = 0;
    if (g_cfg.outputWidth > 3840) g_cfg.outputWidth = 3840;  // 4K is the limit: larger buffers do not fit in video memory
    g_cfg.outputHeight = (int)GetPrivateProfileIntW(L"Graphics", L"OutputHeight", 0, ini);
    if (g_cfg.outputHeight < 0) g_cfg.outputHeight = 0;
    if (g_cfg.outputHeight > 2160) g_cfg.outputHeight = 2160;
    {   // an output bigger than the monitor shows a white strip at the bottom in loading screens: the monitor is the limit, the upscale
        // is chosen with RenderScale (supersampling) instead. Only this run is limited: the ini keeps the player's value, so one start
        // with a smaller monitor mode (a TV, a laptop panel) does not destroy it. main.cpp logs a cut width (g_clampedOutput), after
        // the DPfix check. The height is always 9/16 of the width (output_resolution.cpp logs an OutputHeight it ignores).
        int fit = MonitorFitWidth();
        if (g_cfg.outputWidth > fit) {
            g_clampedOutput = g_cfg.outputWidth;
            g_cfg.outputWidth = fit;
            g_cfg.outputHeight = 0;  // a height set for the cut width means nothing now
        }
    }
    g_cfg.renderScale = (int)GetPrivateProfileIntW(L"Graphics", L"RenderScale", 100, ini);
    if (g_cfg.renderScale < 100) g_cfg.renderScale = 100;
    if (g_cfg.renderScale > 400) g_cfg.renderScale = 400;
    g_cfg.shadowScale = (int)GetPrivateProfileIntW(L"Graphics", L"ShadowScale", 100, ini);
    if (g_cfg.shadowScale < 100) g_cfg.shadowScale = 100;
    if (g_cfg.shadowScale > 400) g_cfg.shadowScale = 400;
    g_cfg.ambientOcclusion = (int)GetPrivateProfileIntW(L"Graphics", L"AmbientOcclusion", 0, ini);
    if (g_cfg.ambientOcclusion < 0) g_cfg.ambientOcclusion = 0;
    if (g_cfg.ambientOcclusion > 100) g_cfg.ambientOcclusion = 100;
    g_cfg.aoRadius = (int)GetPrivateProfileIntW(L"Graphics", L"AoRadius", 10, ini);
    if (g_cfg.aoRadius < 2) g_cfg.aoRadius = 2;
    if (g_cfg.aoRadius > 40) g_cfg.aoRadius = 40;  // the plain pass stops at 20 by itself (overlay.cpp)
    g_cfg.aoMode = (int)GetPrivateProfileIntW(L"Graphics", L"AoMode", 1, ini);
    if (g_cfg.aoMode < 0 || g_cfg.aoMode > 1) g_cfg.aoMode = 1;
    g_cfg.antialias = (int)GetPrivateProfileIntW(L"Graphics", L"Antialias", 0, ini);
    if (g_cfg.antialias < 0) g_cfg.antialias = 0;
    if (g_cfg.antialias > 100) g_cfg.antialias = 100;
    {   // a number as the menu writes it (read like every other number here, so text after it does no harm), or the
        // name of the method
        wchar_t mode[16];
        GetPrivateProfileStringW(L"Graphics", L"AntialiasMode", L"", mode, 16, ini);
        mode[4] = 0;  // "SMAA" and whatever follows it on the line
        g_cfg.antialiasMode =
            (GetPrivateProfileIntW(L"Graphics", L"AntialiasMode", 0, ini) == 1 || lstrcmpiW(mode, L"SMAA") == 0) ? 1 : 0;
    }
    g_cfg.smaaQuality = (int)GetPrivateProfileIntW(L"Graphics", L"SmaaQuality", 2, ini);
    if (g_cfg.smaaQuality < 0 || g_cfg.smaaQuality > 2) g_cfg.smaaQuality = 2;
    // the four numbers below were picked in the game by the user on 2026-11-23 (0.7.17-test25); the menu shows only the switch
    g_cfg.smokeTune = GetPrivateProfileIntW(L"Fixes", L"SmokeSheet", 1, ini) ? 1 : 0;
    g_cfg.smokeDensity = (int)GetPrivateProfileIntW(L"Fixes", L"SmokeDensity", 25, ini);
    g_cfg.smokeCurve = (int)GetPrivateProfileIntW(L"Fixes", L"SmokeCurve", 15, ini);
    g_cfg.smokeEdge = (int)GetPrivateProfileIntW(L"Fixes", L"SmokeEdge", 6, ini);
    g_cfg.smokeGrey = (int)GetPrivateProfileIntW(L"Fixes", L"SmokeGrey", 0, ini);
    g_cfg.smokeVoid = (int)GetPrivateProfileIntW(L"Fixes", L"SmokeVoid", 0, ini);
    g_cfg.sharpen = (int)GetPrivateProfileIntW(L"Graphics", L"Sharpen", 50, ini);
    if (g_cfg.sharpen < 0) g_cfg.sharpen = 0;
    if (g_cfg.sharpen > 100) g_cfg.sharpen = 100;
    g_cfg.sharpenMode = GetPrivateProfileIntW(L"Graphics", L"SharpenMode", 1, ini) == 0 ? 0 : 1;
    g_cfg.filtersUnderHud = GetPrivateProfileIntW(L"Graphics", L"FiltersUnderHud", 1, ini) != 0 ? 1 : 0;
    g_cfg.gameAlias = (int)GetPrivateProfileIntW(L"Graphics", L"GameAliasFilter", 0, ini);
    if (g_cfg.gameAlias < 0 || g_cfg.gameAlias > 2) g_cfg.gameAlias = 0;
    g_cfg.screenshotKey = (int)GetPrivateProfileIntW(L"Graphics", L"ScreenshotKey", 122, ini);
    g_cfg.glyphTheme = (int)GetPrivateProfileIntW(L"Graphics", L"GlyphTheme", 1, ini);
    if (g_cfg.glyphTheme < 0 || g_cfg.glyphTheme > 3) g_cfg.glyphTheme = 1;
    g_cfg.textureOverride = (int)GetPrivateProfileIntW(L"Graphics", L"TextureOverride", 1, ini);
    g_cfg.liveTextures = GetPrivateProfileIntW(L"Graphics", L"LiveTextures", 1, ini) != 0 ? 1 : 0;
    g_cfg.pixelOffsetFix = (int)GetPrivateProfileIntW(L"Graphics", L"FixPixelOffset", 1, ini);
    g_cfg.shadowPrecision = (int)GetPrivateProfileIntW(L"Graphics", L"ShadowPrecision", 1, ini);
    g_cfg.scalePostBuffers = (int)GetPrivateProfileIntW(L"Graphics", L"ScalePostBuffers", 0, ini);
    g_cfg.anisotropy = (int)GetPrivateProfileIntW(L"Graphics", L"Anisotropy", 16, ini);
    g_cfg.gameFov = (int)GetPrivateProfileIntW(L"Graphics", L"FieldOfView", 100, ini);
    g_cfg.nearPlane = (int)GetPrivateProfileIntW(L"Graphics", L"NearPlane", 200, ini);
    if (GetPrivateProfileIntW(L"Graphics", L"NearPlaneMigrated", 0, ini) == 0) {  // 30 was the default of 0.7.0-test20..24
        WritePrivateProfileStringW(L"Graphics", L"NearPlaneMigrated", L"1", ini);
        if (g_cfg.nearPlane == 30) {
            g_cfg.nearPlane = 200;
            WritePrivateProfileStringW(L"Graphics", L"NearPlane", L"200", ini);
        }
    }
    if (g_cfg.nearPlane < 10) g_cfg.nearPlane = 10;
    if (g_cfg.nearPlane > 200) g_cfg.nearPlane = 200;
    g_cfg.nearPlaneFoot = (int)GetPrivateProfileIntW(L"Graphics", L"NearPlaneOnFoot", 25, ini);
    if (g_cfg.nearPlaneFoot < 10) g_cfg.nearPlaneFoot = 10;
    if (g_cfg.nearPlaneFoot > 200) g_cfg.nearPlaneFoot = 200;
    g_cfg.shadowBiasFix = GetPrivateProfileIntW(L"Graphics", L"ShadowBiasFix", 1, ini) ? 1 : 0;
    g_cfg.dollBodySet = 1;  // the residents' motions for the doll
    g_cfg.photoDollId = 6;  // Emily: the first pick of the photo page's character row (not saved)
    // On or off; on = only in the scene by the river. The earlier values 1 ("always", removed in 0.8.10: issue #33) and 2 ("only in
    // the scene") both read as on.
    g_cfg.riverWater = GetPrivateProfileIntW(L"Fixes", L"RiverWater", 1, ini) ? 1 : 0;
    g_cfg.farShadowFilter = GetPrivateProfileIntW(L"Graphics", L"FarShadowFilter", 1, ini) ? 1 : 0;
    g_cfg.generateMips = GetPrivateProfileIntW(L"Graphics", L"GenerateMips", 1, ini) ? 1 : 0;
    g_cfg.gameLook = (int)GetPrivateProfileIntW(L"Graphics", L"GameLook", 0, ini);
    g_cfg.fullscreenEdgeFix = GetPrivateProfileIntW(L"Graphics", L"FullscreenEdgeFix", 1, ini) ? 1 : 0;
    g_cfg.bloomStrength = (int)GetPrivateProfileIntW(L"Graphics", L"BloomStrength", 100, ini);
    if (g_cfg.bloomStrength < 0) g_cfg.bloomStrength = 0;
    if (g_cfg.bloomStrength > 300) g_cfg.bloomStrength = 300;
    g_cfg.smoothBloom = GetPrivateProfileIntW(L"Graphics", L"SmoothBloom", 1, ini) ? 1 : 0;
    g_cfg.dither = GetPrivateProfileIntW(L"Graphics", L"Dither", 1, ini) ? 1 : 0;
    g_cfg.exposureComp = (int)GetPrivateProfileIntW(L"Graphics", L"ExposureComp", 0, ini);
    if (g_cfg.exposureComp < -30) g_cfg.exposureComp = -30;
    if (g_cfg.exposureComp > 30) g_cfg.exposureComp = 30;
    if (g_cfg.gameLook < 0 || g_cfg.gameLook > 17) g_cfg.gameLook = 0;
    if (g_cfg.gameFov < 70) g_cfg.gameFov = 70;
    if (g_cfg.gameFov > 150) g_cfg.gameFov = 150;
    if (g_cfg.anisotropy < 1) g_cfg.anisotropy = 1;
    if (g_cfg.anisotropy > 16) g_cfg.anisotropy = 16;
    g_cfg.xboxExposure = (int)GetPrivateProfileIntW(L"Graphics", L"XboxExposure", 0, ini);
    g_cfg.xboxLook = (int)GetPrivateProfileIntW(L"Graphics", L"XboxLook", 0, ini);
    g_cfg.xboxGrade = (int)GetPrivateProfileIntW(L"Graphics", L"XboxGrade", 100, ini);
    if (g_cfg.xboxGrade < 0) g_cfg.xboxGrade = 0;
    if (g_cfg.xboxGrade > 100) g_cfg.xboxGrade = 100;
    g_cfg.xboxContrast = (int)GetPrivateProfileIntW(L"Graphics", L"XboxContrastFormula", 1, ini);
    if (g_cfg.xboxContrast < 0 || g_cfg.xboxContrast > 3) g_cfg.xboxContrast = 1;
    g_cfg.xboxChroma = (int)GetPrivateProfileIntW(L"Graphics", L"XboxChromaFormula", 1, ini);
    if (g_cfg.xboxChroma < 0 || g_cfg.xboxChroma > 2) g_cfg.xboxChroma = 1;
    g_cfg.xboxNightTint = (int)GetPrivateProfileIntW(L"Graphics", L"XboxNightTint", 0, ini) ? 1 : 0;
    g_cfg.xboxGamma = (int)GetPrivateProfileIntW(L"Graphics", L"XboxGamma", 0, ini);
    // 0.8.7: the TV gamma is off by default. An ini that still carries the old default of 100 gets the new one, once; a
    // value the player sets afterwards stays.
    if (GetPrivateProfileIntW(L"Graphics", L"XboxGammaMigrated", 0, ini) == 0) {
        WritePrivateProfileStringW(L"Graphics", L"XboxGammaMigrated", L"1", ini);
        if (g_cfg.xboxGamma == 100) {
            g_cfg.xboxGamma = 0;
            WritePrivateProfileStringW(L"Graphics", L"XboxGamma", L"0", ini);
        }
    }
    if (g_cfg.xboxGamma < 0) g_cfg.xboxGamma = 0;
    if (g_cfg.xboxGamma > 100) g_cfg.xboxGamma = 100;
    g_cfg.xboxShoulder = (int)GetPrivateProfileIntW(L"Graphics", L"XboxShoulder", 0, ini);
    if (g_cfg.xboxShoulder < 0) g_cfg.xboxShoulder = 0;
    if (g_cfg.xboxShoulder > 100) g_cfg.xboxShoulder = 100;
    g_cfg.reflectionBiasFix = (int)GetPrivateProfileIntW(L"Graphics", L"ReflectionBiasFix", 0, ini);
    g_cfg.difficultyEnabled = (int)GetPrivateProfileIntW(L"Gameplay", L"DifficultyControl", 1, ini);
    g_cfg.difficulty = (int)GetPrivateProfileIntW(L"Gameplay", L"Difficulty", 1, ini);
    if (g_cfg.difficulty < 0) g_cfg.difficulty = 0;
    if (g_cfg.difficulty > 2) g_cfg.difficulty = 2;
    g_cfg.difficultyDialog = 1;  // always: the game's own difficulty screen before a new game
    g_cfg.keepSavedDifficulty = 1;  // always: a loaded slot keeps its difficulty
    g_cfg.wetReflections = (int)GetPrivateProfileIntW(L"Gameplay", L"WetReflections", 1, ini);
    g_cfg.steadyTv = GetPrivateProfileIntW(L"Gameplay", L"SteadyTvPicture", 0, ini) ? 1 : 0;
    g_cfg.aimTolerance = (int)GetPrivateProfileIntW(L"Gameplay", L"AimTolerance", 0, ini);
    g_cfg.skipCarDoors = GetPrivateProfileIntW(L"Gameplay", L"SkipCarAnimations", 0, ini) ? 1 : 0;
    g_cfg.carCamBehind = GetPrivateProfileIntW(L"Gameplay", L"CarCameraBehind", 0, ini) ? 1 : 0;
    g_cfg.carCamLag = (int)GetPrivateProfileIntW(L"Gameplay", L"CarCameraLag", 10, ini);
    if (g_cfg.carCamLag < 3) g_cfg.carCamLag = 3;
    if (g_cfg.carCamLag > 30) g_cfg.carCamLag = 30;
    g_cfg.activationScale = (int)GetPrivateProfileIntW(L"World", L"ActivationScale", 1, ini);
    if (g_cfg.activationScale < 1) g_cfg.activationScale = 1;
    if (g_cfg.activationScale > 3) g_cfg.activationScale = 3;
    g_cfg.lodScale = (int)GetPrivateProfileIntW(L"World", L"LodScale", 1, ini);
    if (g_cfg.lodScale < 1) g_cfg.lodScale = 1;
    if (g_cfg.lodScale > 4) g_cfg.lodScale = 4;
    g_cfg.highDetail = (int)GetPrivateProfileIntW(L"World", L"HighDetail", 0, ini);
    g_cfg.interiorVisibility = (int)GetPrivateProfileIntW(L"World", L"InteriorVisibility", 1, ini);
    if (g_cfg.interiorVisibility < 0) g_cfg.interiorVisibility = 0;
    if (g_cfg.interiorVisibility > 2) g_cfg.interiorVisibility = 2;
    g_cfg.crashGuards = (int)GetPrivateProfileIntW(L"Debug", L"CrashGuards", 1, ini);
    g_cfg.resourceReadGuard = (int)GetPrivateProfileIntW(L"Fixes", L"ResourceReadGuard", 1, ini);
    g_cfg.sessionReminderHours = (int)GetPrivateProfileIntW(L"General", L"SessionReminderHours", 3, ini);
    if (g_cfg.sessionReminderHours < 0) g_cfg.sessionReminderHours = 0;
    if (g_cfg.sessionReminderHours > 24) g_cfg.sessionReminderHours = 24;
    g_cfg.photoSuitSet = 1;
    g_cfg.cheatClockSpeed = 10;
    if (g_cfg.safeMode) {  // one switch to find what broke the picture or the camera: everything added lately is off (the file is not changed)
        g_cfg.framePacing = 0;
        g_cfg.physicsSteps = 0;
        g_cfg.autoRecover = 0;
        g_cfg.triggerFire = 0;
        g_cfg.triggerDrive = 0;
        g_cfg.synthHaptics = 0;
        g_cfg.pauseInMenu = 0;
        g_cfg.halveFlashes = 0;
        g_cfg.keepBlurLook = 0;
        g_cfg.antialias = 0;
        g_cfg.ambientOcclusion = 0;
        g_cfg.xboxLook = 0;  // its composite hook (the SSAO one) and its world test are not installed in this mode
        g_cfg.smoothBloom = 0;  // the same composite hook
        g_cfg.dither = 0;       // the same composite hook
        g_cfg.sharpen = 0;
        g_cfg.frameStats = 0;
        g_cfg.charWatch = 0;
        g_cfg.perfOverlay = 0;
        Log("config: SafeMode: frame limit, physics cap, auto recovery, trigger layout, haptics, pause in menu, effect speed, blur look, FXAA, SSAO, sharpening and the FPS panels are off for this run");
    }
    g_cfg.freeCam = (int)GetPrivateProfileIntW(L"FreeCam", L"Enabled", 1, ini);
    g_cfg.freeCamKey = (int)GetPrivateProfileIntW(L"FreeCam", L"Key", 0x74, ini);
    g_cfg.freeCamHudKey = (int)GetPrivateProfileIntW(L"FreeCam", L"HudKey", 0x73, ini);
    g_cfg.flyKey = (int)GetPrivateProfileIntW(L"Cheats", L"FlyKey", 0x72, ini);  // F3 (F4..F7 are the free camera, the HUD, the photo mode, the waypoint)
    g_cfg.flySpeed = (int)GetPrivateProfileIntW(L"Cheats", L"FlySpeed", 120, ini);
    if (g_cfg.flySpeed < 10) g_cfg.flySpeed = 10;
    if (g_cfg.flySpeed > 500) g_cfg.flySpeed = 500;
    g_cfg.freeCamSpeed = (int)GetPrivateProfileIntW(L"FreeCam", L"Speed", 20, ini);
    if (g_cfg.freeCamSpeed < 1) g_cfg.freeCamSpeed = 1;
    if (g_cfg.freeCamSpeed > 500) g_cfg.freeCamSpeed = 500;
    g_cfg.freeCamFreeze = (int)GetPrivateProfileIntW(L"FreeCam", L"FreezeGame", 1, ini);
    g_cfg.freeCamFov = (int)GetPrivateProfileIntW(L"FreeCam", L"Fov", 0, ini);
    if (g_cfg.freeCamFov != 0 && (g_cfg.freeCamFov < 30 || g_cfg.freeCamFov > 120)) g_cfg.freeCamFov = 0;
    g_cfg.photoFovOn = g_cfg.freeCamFov >= 30;
    if (!g_cfg.photoFovOn) g_cfg.freeCamFov = 65;  // the game's own field of view is about 65 degrees
    g_cfg.mapFix = (int)GetPrivateProfileIntW(L"Map", L"Enabled", 1, ini);
    g_cfg.mapOrientation = (int)GetPrivateProfileIntW(L"Map", L"Orientation", 1, ini);
    if (g_cfg.mapOrientation < 0 || g_cfg.mapOrientation > 2) g_cfg.mapOrientation = 1;
    g_cfg.mapMinZoom = (int)GetPrivateProfileIntW(L"Map", L"MinZoom", 20, ini);
    if (g_cfg.mapMinZoom < 10) g_cfg.mapMinZoom = 10;
    if (g_cfg.mapMinZoom > 100) g_cfg.mapMinZoom = 100;
    g_cfg.mapDefaultZoom = (int)GetPrivateProfileIntW(L"Map", L"DefaultZoom", 20, ini);
    if (g_cfg.mapDefaultZoom < 10) g_cfg.mapDefaultZoom = 10;
    if (g_cfg.mapDefaultZoom > 350) g_cfg.mapDefaultZoom = 350;
    g_cfg.crashDump = (int)GetPrivateProfileIntW(L"Debug", L"CrashDump", 1, ini);
    g_cfg.dumpTextures = (int)GetPrivateProfileIntW(L"Debug", L"DumpTextures", 0, ini);
    g_cfg.traceCamera = (int)GetPrivateProfileIntW(L"Debug", L"TraceCamera", 0, ini);
    if (GetPrivateProfileIntW(L"Debug", L"TraceCameraMigrated", 0, ini) == 0) {  // the old file says 1 only because that used to be the default
        WritePrivateProfileStringW(L"Debug", L"TraceCameraMigrated", L"1", ini);
        if (g_cfg.traceCamera) {
            g_cfg.traceCamera = 0;
            WritePrivateProfileStringW(L"Debug", L"TraceCamera", L"0", ini);
            Log("config: TraceCamera=1 changed to 0 (the old default; set it to 1 again to trace the camera)");
        }
    }
    g_cfg.traceResources = (int)GetPrivateProfileIntW(L"Debug", L"TraceResources", 0, ini);
    g_cfg.traceWater = (int)GetPrivateProfileIntW(L"Debug", L"TraceWater", 0, ini);
    g_cfg.frameCapture = (int)GetPrivateProfileIntW(L"Debug", L"FrameCapture", 0, ini);
    g_cfg.missionLab = (int)GetPrivateProfileIntW(L"Debug", L"MissionLab", 0, ini);
    g_cfg.questTexts = GetPrivateProfileIntW(L"Debug", L"QuestTexts", 1, ini) ? 1 : 0;
    g_cfg.netPartner = (int)GetPrivateProfileIntW(L"Coop", L"NetPartner", 0, ini);
    g_cfg.netPort = (int)GetPrivateProfileIntW(L"Coop", L"NetPort", 47900, ini);
    g_cfg.netPeerPort = (int)GetPrivateProfileIntW(L"Coop", L"NetPeerPort", g_cfg.netPort, ini);
    g_cfg.netCarCollision = (int)GetPrivateProfileIntW(L"Coop", L"NetCarCollision", 1, ini);
    g_cfg.netBodies = GetPrivateProfileIntW(L"Coop", L"NetBodies", 1, ini) ? 1 : 0;
    g_cfg.netWeapons = (int)GetPrivateProfileIntW(L"Coop", L"NetWeapons", 1, ini);
    g_cfg.netFire = GetPrivateProfileIntW(L"Coop", L"FriendlyFire", 0, ini) ? 1 : 0;
    g_cfg.netFoes = GetPrivateProfileIntW(L"Coop", L"CoopFoes", 1, ini) ? 1 : 0;
    g_cfg.netStory = GetPrivateProfileIntW(L"Coop", L"CoopStory", 0, ini) ? 1 : 0;
    g_cfg.netWorldSync = (int)GetPrivateProfileIntW(L"Coop", L"NetWorldSync", 1, ini) ? 1 : 0;
    g_cfg.netRideCamera = (int)GetPrivateProfileIntW(L"Coop", L"NetRideCamera", 1, ini);
    g_cfg.netMinimap = GetPrivateProfileIntW(L"Coop", L"NetMinimap", 1, ini) != 0;
    if (g_cfg.netRideCamera < 0 || g_cfg.netRideCamera > 3) g_cfg.netRideCamera = 1;
    g_cfg.netCarSound = (int)GetPrivateProfileIntW(L"Coop", L"NetCarSound", 1, ini) ? 1 : 0;
    g_cfg.netFigureSounds = (int)GetPrivateProfileIntW(L"Coop", L"NetFigureSounds", 0, ini) ? 1 : 0;
    g_cfg.netTest = (int)GetPrivateProfileIntW(L"Coop", L"NetTest", 0, ini);  // the "test for one" button of the multiplayer page
    GetPrivateProfileStringW(L"Coop", L"NetPeer", L"", g_cfg.netPeer, 48, ini);
    GetPrivateProfileStringW(L"Coop", L"NetNick", L"York", g_cfg.netNick, 16, ini);
    GetPrivateProfileStringW(L"Coop", L"ServerName", L"Greenvale", g_cfg.netServerName, 24, ini);
    g_cfg.waterTest = (int)GetPrivateProfileIntW(L"Debug", L"WaterTest", 0, ini);
    g_cfg.menu = (int)GetPrivateProfileIntW(L"Menu", L"Enabled", 1, ini);
    auto within = [ini](const wchar_t* key, int usual, int lo, int hi) {
        const int v = (int)GetPrivateProfileIntW(L"Menu", key, usual, ini);
        return v < lo ? lo : v > hi ? hi : v;
    };
    g_cfg.startHintSeconds = within(L"StartHintSeconds", 15, 3, 60);
    g_cfg.noticeTime = within(L"NoticeTime", 100, 50, 300);
    g_cfg.startHint = (int)GetPrivateProfileIntW(L"Menu", L"StartHint", 1, ini);
    g_cfg.checkUpdates = GetPrivateProfileIntW(L"Menu", L"CheckUpdates", 1, ini) ? 1 : 0;
    g_cfg.menuOpacity = (int)GetPrivateProfileIntW(L"Menu", L"Opacity", 80, ini);
    if (g_cfg.menuOpacity < 20) g_cfg.menuOpacity = 20;
    if (g_cfg.menuOpacity > 100) g_cfg.menuOpacity = 100;
    g_cfg.menuAnimations = GetPrivateProfileIntW(L"Menu", L"Animations", 1, ini) ? 1 : 0;
    g_cfg.menuPadControl = GetPrivateProfileIntW(L"Menu", L"PadControl", 1, ini) ? 1 : 0;
    g_cfg.language = (int)GetPrivateProfileIntW(L"Menu", L"Language", -1, ini);
    if (g_cfg.language < 0) {  // not chosen yet: Ukrainian or Russian Windows -> Ukrainian, anything else -> English
        WORD lang = PRIMARYLANGID(GetUserDefaultUILanguage());
        g_cfg.language = (lang == LANG_UKRAINIAN || lang == LANG_RUSSIAN) ? 0 : 1;
    }
    g_cfg.saveGuard = (int)GetPrivateProfileIntW(L"Save", L"Guard", 1, ini);
    g_cfg.saveBackups = (int)GetPrivateProfileIntW(L"Save", L"Backups", 60, ini);
    if (GetPrivateProfileIntW(L"Save", L"BackupsMigrated", 0, ini) == 0) {  // 20 was the old default: an untouched file gets the new one
        WritePrivateProfileStringW(L"Save", L"BackupsMigrated", L"1", ini);
        if (g_cfg.saveBackups == 20) {
            g_cfg.saveBackups = 60;
            WritePrivateProfileStringW(L"Save", L"Backups", L"60", ini);
        }
    }
    g_cfg.saveRestoreDamaged = (int)GetPrivateProfileIntW(L"Save", L"RestoreDamaged", 1, ini);
    g_cfg.saveWarnings = (int)GetPrivateProfileIntW(L"Save", L"Warnings", 1, ini);
    g_cfg.compressBackups = GetPrivateProfileIntW(L"Save", L"CompressBackups", 1, ini) ? 1 : 0;
    g_cfg.fasterLoading = GetPrivateProfileIntW(L"Fixes", L"FasterLoading", 1, ini) ? 1 : 0;
    g_cfg.qteFix = GetPrivateProfileIntW(L"Fixes", L"QteFix", 1, ini) ? 1 : 0;
    g_cfg.dartSpinFix = GetPrivateProfileIntW(L"Fixes", L"DartSpinFix", 1, ini) ? 1 : 0;
    g_cfg.suitFliesFix = GetPrivateProfileIntW(L"Fixes", L"SuitFliesFix", 1, ini) ? 1 : 0;
    g_cfg.motionMarkFix = GetPrivateProfileIntW(L"Fixes", L"MotionSoundFix", 1, ini) ? 1 : 0;
    g_cfg.motionEndFix = GetPrivateProfileIntW(L"Fixes", L"MotionEndFix", 1, ini) ? 1 : 0;
    g_cfg.clockFix = GetPrivateProfileIntW(L"Fixes", L"ClockFix", 1, ini) ? 1 : 0;
    g_cfg.menuStageFix = GetPrivateProfileIntW(L"Fixes", L"MenuStageFix", 1, ini) ? 1 : 0;
    g_cfg.tvStaticFix = GetPrivateProfileIntW(L"Fixes", L"TvStaticFix", 1, ini) ? 1 : 0;
    g_cfg.smokeFix = GetPrivateProfileIntW(L"Debug", L"SmokeFix", 0, ini) ? 1 : 0;  // [Fixes] SmokeFix of the 0.7.8 test builds is not read: unfinished
    g_cfg.fogFix = GetPrivateProfileIntW(L"Fixes", L"FogFix", 0, ini) ? 1 : 0;
    g_cfg.markerLightFix = GetPrivateProfileIntW(L"Fixes", L"MarkerLightFix", 1, ini) ? 1 : 0;
    g_cfg.markerBrightness = (int)GetPrivateProfileIntW(L"Fixes", L"MarkerBrightness", 100, ini);
    if (g_cfg.markerBrightness < 10) g_cfg.markerBrightness = 10;
    if (g_cfg.markerBrightness > 200) g_cfg.markerBrightness = 200;
    g_cfg.lockOnAim = GetPrivateProfileIntW(L"Fixes", L"LockOnAim", 1, ini) ? 1 : 0;
    g_cfg.lockOnHeight = (int)GetPrivateProfileIntW(L"Fixes", L"LockOnHeight", 40, ini);
    if (g_cfg.lockOnHeight < -100) g_cfg.lockOnHeight = -100;
    if (g_cfg.lockOnHeight > 150) g_cfg.lockOnHeight = 150;
    g_cfg.autoLargeAddress = GetPrivateProfileIntW(L"Fixes", L"AutoLargeAddress", 1, ini) ? 1 : 0;
    g_cfg.serialSetThread = GetPrivateProfileIntW(L"Fixes", L"SerialSetThread", 1, ini) ? 1 : 0;
    g_cfg.routeFlushWait = GetPrivateProfileIntW(L"Fixes", L"RouteFlushWait", 1, ini) ? 1 : 0;
    if (g_cfg.saveBackups < 1) g_cfg.saveBackups = 1;
    if (g_cfg.saveBackups > 200) g_cfg.saveBackups = 200;
}

}  // namespace ufx
