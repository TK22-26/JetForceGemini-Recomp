// Offscreen native input routing check. No desktop input or gameplay.
#include "../native_ui.cpp"
#include "../../native/ui_capture_windows.hpp"
#include <stdexcept>
static fs::path output;
static int checks=0;
static void require(bool ok,const char* message) { ++checks; if(!ok)throw std::runtime_error(message); }
static FrontendUiState frameState;
static void frame() { for(int i=0;i<2;++i)FrontendUiFrame(frameState); }
static Rml::Element* item(const char* id) {auto* e=surface->ui.el(id);require(e!=nullptr,id);return e;}
static LPARAM point(const char* id) {
 auto* e=item(id);auto p=e->GetAbsoluteOffset(Rml::BoxArea::Border)+Rml::Vector2f(e->GetClientWidth()/2,e->GetClientHeight()/2);
 auto q=p;require(e->Project(q),"project target");p+=p-q;
 return MAKELPARAM(int(p.x),int(p.y));
}
// Drive the same XInput/SDL polling and RmlUi focus paths used by Play.
static void captureMenuPixels(const char* name);
static void checkControllerMenu(std::string& action) {
  auto& ui = surface->ui;
  auto oldRead = ui.controllerState;
  auto oldFocus = ui.hasControllerFocus;
  auto oldSdl = ui.sdlDiscovery;
  auto oldApply = ui.applyOverlayVideo;
  auto oldBugApply = ui.applyOriginalBugFixes;
  std::optional<bool> appliedBugFixes;
  ui.applyOriginalBugFixes = [&](bool enabled) { appliedBugFixes = enabled; return true; };
  unsigned videoWrites = 0;
  ui.applyOverlayVideo = [&](const jfg::frontend::VideoDialogSettings& s, std::wstring&) {
    ++videoWrites;
    std::ofstream(ui.profile / "video.ini", std::ios::binary) << jfg::serialize_video_settings(s.rendering);
    return true;
  };
  int stickY = 0;
  action.clear();
  std::array<WORD, 2> held{};
  bool focused = true;
  bool connected = true;
  ui.hasControllerFocus = [&] { return focused; };
  ui.controllerState = [&](DWORD port, XINPUT_STATE* state) -> DWORD {
    if (port >= held.size() || !connected) return ERROR_DEVICE_NOT_CONNECTED;
    *state = {};
    state->Gamepad.wButtons = held[port];
    if (port == 0) state->Gamepad.sThumbLY = static_cast<SHORT>(stickY);
    return ERROR_SUCCESS;
  };
  auto sample = [&](WORD buttons) { held[0] = buttons; frame(); };
  auto tap = [&](WORD button) { sample(0); sample(button); };
  constexpr WORD chord = XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK;
  const bool fullscreen = frameState.fullscreen, busy = frameState.busy;
  frameState.fullscreen = true;
  frameState.busy = true; // The normal launcher session is running during Play.
  sample(chord);
  require(!FrontendUiCapturing(), "connecting with the chord held leaves gameplay alone");
  sample(XINPUT_GAMEPAD_START);
  held[1] = XINPUT_GAMEPAD_BACK;
  frame();
  require(!FrontendUiCapturing(), "separate pads cannot form the menu chord");
  held[1] = 0;
  sample(chord);
  require(ui.combined && ui.current=="video" && FrontendUiModalOpen(), "fullscreen chord opens the paused combined Video page");
  require(item("overlay-tab-video")->IsClassSet("selected") && item("overlay-return")->IsVisible(true), "combined tabs and footer are visible");
  require(!item("game-popup")->IsVisible(true), "combined overlay does not open the Game dropdown");
  require(surface->context->GetFocusElement()==item("ov-display"), "video starts focused on a usable setting");
  require(!item("menu-game")->IsVisible(true), "the desktop menu bar is hidden inside combined settings");
  const auto realClock=ui.overlayClock;
  double clock=1.0; ui.overlayClock=[&]{return clock;};
  auto focusIs = [&](const char* id) { return surface->context->GetFocusElement()==item(id); };
  auto bodyOptions = [&] {
    Rml::ElementList options;
    item("dialog-body")->QuerySelectorAll(options,"button, input, select");
    options.erase(std::remove_if(options.begin(),options.end(),[](auto* e) {
      return !e->IsVisible(true) || e->HasAttribute("disabled");
    }),options.end());
    return options;
  };
  auto verifyNavigation = [&] {
    const auto options=bodyOptions();
    require(!options.empty() && surface->context->GetFocusElement()==options.front(),
            "tab entry selects the first enabled setting");
    for(auto* option:options) {
      require(surface->context->GetFocusElement()==option,"Down visits each setting once in screen order");
      tap(XINPUT_GAMEPAD_DPAD_DOWN);
    }
    require(focusIs("overlay-quit"),"Quit follows the page options");
    tap(XINPUT_GAMEPAD_DPAD_DOWN);require(focusIs("overlay-return"),"Return follows Quit");
    tap(XINPUT_GAMEPAD_DPAD_DOWN);
    require(surface->context->GetFocusElement()==options.front(),"Down wraps straight to page content");
    tap(XINPUT_GAMEPAD_DPAD_UP);require(focusIs("overlay-return"),"Up wraps straight to the footer");
    tap(XINPUT_GAMEPAD_DPAD_DOWN);
  };
  verifyNavigation();
  // Preserve keyboard-only tab switching while the tab buttons stay outside directional navigation.
  BYTE savedKeys[256]{}, keys[256]{};
  require(GetKeyboardState(savedKeys)!=FALSE,"read the test thread's key state");
  std::copy_n(savedKeys,256,keys);keys[VK_CONTROL]=0x80;keys[VK_SHIFT]=0;
  SetKeyboardState(keys);FrontendUiMessage(WM_KEYDOWN,VK_TAB,0);
  const bool keyboardNext=ui.current=="audio" && focusIs("master-volume");
  keys[VK_SHIFT]=0x80;SetKeyboardState(keys);FrontendUiMessage(WM_KEYDOWN,VK_TAB,0);
  SetKeyboardState(savedKeys);
  require(keyboardNext && ui.current=="video" && focusIs("ov-display"),"Ctrl+Tab and Ctrl+Shift+Tab select page content");
  Rml::ElementList headings;item("pad-list")->QuerySelectorAll(headings,".setting-heading");
  require(headings.size()==4 && headings[0]->GetInnerRML()=="Display" && headings[1]->GetInnerRML()=="Rendering" &&
          headings[2]->GetInnerRML()=="Frame rate" && headings[3]->GetInnerRML()=="Enhancements","Video uses the desktop section order");
  tap(XINPUT_GAMEPAD_DPAD_DOWN);require(focusIs("ov-focus"),"Down moves immediately");
  clock+=0.30;frame();require(focusIs("ov-focus"),"holding Down waits before repeating");
  clock+=0.03;frame();require(focusIs("ov-api"),"holding Down crosses a section heading in one step");
  clock+=0.10;frame();require(focusIs("ov-api"),"held navigation remains readable");
  clock+=0.05;frame();require(focusIs("ov-vsync"),"holding Down continues row by row");
  sample(0);clock+=1;frame();require(focusIs("ov-vsync"),"direction release stops repeat");
  stickY=25000;frame();require(focusIs("ov-api"),"upward stick moves immediately");
  clock+=0.34;frame();require(focusIs("ov-focus"),"held stick repeats upward across a section");
  stickY=0;frame();clock+=1;frame();require(focusIs("ov-focus"),"returning stick to neutral stops repeat");
  ui.overlayClock=realClock;
  if (!FrontendUiCanOverlayGame()) {
    HWND panel = surface->fallbackOverlay.window();
    require(panel && IsWindowVisible(panel) && GetParent(panel) == surface->window &&
            (GetWindowLongPtrW(panel, GWL_STYLE) & WS_CHILD), "fallback settings render inside the launcher window");
  }
  const auto compactBounds = [&](const char* id) {
    auto* e = item(id);
    const float top = e->GetAbsoluteOffset(Rml::BoxArea::Border).y;
    return std::pair{top,top+e->GetBox().GetSize(Rml::BoxArea::Border).y};
  };
  const auto fitsBody = [&](const char* id) {
    const auto [top,bottom] = compactBounds(id);
    const auto [bodyTop,bodyBottom] = compactBounds("dialog-body");
    return top >= bodyTop-1.f && bottom <= bodyBottom+1.f && bottom <= compactBounds("overlay-return").first;
  };
  surface->context->SetDensityIndependentPixelRatio(1.25f); frame();
  item("ov-shadows")->Focus(true);
  ui.overlayKey(VK_DOWN); frame();
  require(surface->context->GetFocusElement()==item("ov-weapons") && fitsBody("ov-weapons"), "weapon shortcuts row is fully visible at 125 percent");
  item("ov-bug-fixes")->Click();frame();
  require(appliedBugFixes == false && !ui.originalBugFixes, "overlay disables native fixes");
  item("ov-bug-fixes")->Click();frame();
  require(appliedBugFixes == true && ui.originalBugFixes, "overlay restores native fixes");
  captureMenuPixels("combined-video-last-row.ppm");
  item("overlay-tab-video")->Click();frame();
  require(focusIs("ov-display") && fitsBody("ov-display") && item("pad-list")->GetScrollTop()<1,
          "reselecting Video scrolls its nested list back to the first setting");
  require(compactBounds("overlay-return").second-compactBounds("overlay-return").first <= 34.f, "footer buttons stay compact at 125 percent");
  item("ov-display")->Focus(true);item("ov-display")->ScrollIntoView(true);
  surface->context->SetDensityIndependentPixelRatio(1);frame();
  const auto hitControl = [&](const char* id) {
    const auto xy=point(id);
    auto* target=surface->context->GetElementAtPoint({float(short(LOWORD(xy))),float(short(HIWORD(xy)))});
    while(target && !target->HasAttribute("data-action")) target=target->GetParentNode();
    return target==item(id);
  };
  require(hitControl("overlay-tab-audio") && hitControl("ov-display") && hitControl("overlay-return"),
          "visible controls receive pointer hits at the header, body and footer");
  captureMenuPixels("combined-video.ppm");
  // The input shield and root can deliver a leave between the physical click edges.
  const auto audioTab=point("overlay-tab-audio");
  surface->context->ProcessMouseLeave();
  FrontendUiMessage(WM_LBUTTONDOWN,MK_LBUTTON,audioTab);
  surface->context->ProcessMouseLeave();
  FrontendUiMessage(WM_LBUTTONUP,0,audioTab);
  frame();require(ui.current=="audio" && focusIs("master-volume"),"clicking an Audio tab selects its first option after hover loss");
  const auto videoTab=point("overlay-tab-video");
  FrontendUiMessage(WM_LBUTTONDOWN,MK_LBUTTON,videoTab);
  FrontendUiMessage(WM_LBUTTONUP,0,videoTab);
  frame();require(ui.current=="video" && focusIs("ov-display"),"clicking Video puts controller focus back on its first option");
  FrontendUiMessage(WM_LBUTTONDOWN,MK_LBUTTON,audioTab);
  FrontendUiMessage(WM_CANCELMODE,0,0);
  FrontendUiMessage(WM_LBUTTONUP,0,audioTab);frame();
  require(ui.current=="video" && !surface->combinedPointerDown,"an interrupted mouse press releases capture without activating the tab");
  item("ov-display")->Focus(true);
  frame();
  require(ui.current=="video", "holding the chord opens only once");
  sample(0);
  stickY=-25000; frame();
  require(surface->context->GetFocusElement()==item("ov-focus"), "left stick navigates content");
  stickY=0; frame();
  item("ov-vsync")->Focus(true);
  const auto before=jfg::load_video_settings(ui.profile/"video.ini")->vsync;
  tap(XINPUT_GAMEPAD_A);
  require(videoWrites==1 && jfg::load_video_settings(ui.profile/"video.ini")->vsync!=before,"controller saves a video change through the launcher callback");
  item("ov-fog")->Focus(true);
  tap(XINPUT_GAMEPAD_DPAD_LEFT);
  require(videoWrites == 2 && jfg::load_video_settings(ui.profile/"video.ini")->fog_percent == 99,
          "the displayed fog slider saves one controller step");
  require(item("row-ov-fog")->IsClassSet("pad-selected") && item("pad-help-title")->GetInnerRML()=="Fog strength",
          "fog highlights the full row and explains the selected setting");
  tap(XINPUT_GAMEPAD_A);tap(XINPUT_GAMEPAD_DPAD_UP);
  require(!focusIs("ov-fog") && !item("row-ov-fog")->IsClassSet("pad-selected"),
          "A never traps vertical movement in a slider");
  item("ov-mode")->Focus(true);
  for(int i=0;i<3 && ui.overlayVideo.rendering.mode!=jfg::FrameRateMode::custom;++i) tap(XINPUT_GAMEPAD_DPAD_RIGHT);
  tap(XINPUT_GAMEPAD_DPAD_DOWN);
  require(focusIs("ov-fps"),"custom frame-rate cap is one option");
  const auto cap=ui.overlayVideo.rendering.fps;
  tap(cap<1000?XINPUT_GAMEPAD_DPAD_RIGHT:XINPUT_GAMEPAD_DPAD_LEFT);
  require(ui.overlayVideo.rendering.fps==(cap<1000?cap+1:cap-1) && item("row-ov-fps")->IsClassSet("pad-selected"),
          "left and right adjust frame-rate cap directly from the highlighted row");
  auto* rangeLabel=item("row-ov-fog")->QuerySelector(".pad-label");
  require(rangeLabel!=nullptr,"fog row exposes its label");
  rangeLabel->Click();frame();
  require(focusIs("ov-fog") && item("row-ov-fog")->IsClassSet("pad-selected"),
          "clicking a slider label selects the entire row");
  tap(XINPUT_GAMEPAD_DPAD_UP);
  require(focusIs("ov-fps") && item("row-ov-fps")->IsClassSet("pad-selected") && !item("row-ov-fog")->IsClassSet("pad-selected"),
          "moving between ranges leaves one full row selected");
  captureMenuPixels("combined-video-slider.ppm");
  const auto beforeRecovery = ui.overlayVideo.rendering;
  ui.overlayVideo.rendering.graphics_api = jfg::GraphicsApi::vulkan;
  FrontendUiVideoApplied(beforeRecovery.graphics_api, true);
  frame();
  require(ui.overlayVideo.rendering.graphics_api == beforeRecovery.graphics_api &&
              ui.overlayVideoNotice.find("unavailable") != std::string::npos &&
              ui.overlayVideo.rendering.fps == beforeRecovery.fps,
          "controller Video shows the restored API and retains the new frame cap");

  tap(XINPUT_GAMEPAD_RIGHT_SHOULDER);
  require(ui.current=="audio" && item("action-mute")->IsVisible(true),"RB opens the in-place Audio page");
  verifyNavigation();
  require(item("pad-help-title")->GetInnerRML()=="Master volume" && item("row-master-volume")->IsClassSet("pad-selected"),
          "Audio opens with help and the entire volume option highlighted");
  captureMenuPixels("combined-audio.ppm");
  clock=3.0; ui.overlayClock=[&]{return clock;};
  item("master-volume")->Focus(true);
  const int startVolume=ui.volume;
  const WORD direction=startVolume>=10 ? XINPUT_GAMEPAD_DPAD_LEFT : XINPUT_GAMEPAD_DPAD_RIGHT;
  const int step=direction==XINPUT_GAMEPAD_DPAD_LEFT ? -1 : 1;
  tap(direction); require(ui.volume==startVolume+step,"slider tap is exactly one step");
  clock+=0.25;frame();require(ui.volume==startVolume+step,"holding initially waits");
  clock+=0.10;frame();clock+=0.06;frame();
  require(ui.volume==startVolume+3*step,"holding repeats without more button edges");
  sample(0);clock+=1;frame();require(ui.volume==startVolume+3*step,"releasing stops slider repeat");
  ui.overlayClock=realClock;
  require(jfg::audio::read_volume(ui.profile/"audio.ini")->percent==unsigned(ui.volume),"changing volume persists to the profile");
  const auto originalMute=ui.muted;
  tap(XINPUT_GAMEPAD_DPAD_DOWN);require(focusIs("action-mute"),"Down moves from the volume option to Mute");
  tap(XINPUT_GAMEPAD_DPAD_RIGHT);
  require(ui.muted!=originalMute && focusIs("action-mute") && item("pad-help-title")->GetInnerRML()=="Mute",
          "editing Mute keeps focus and help on that option");
  tap(XINPUT_GAMEPAD_A);
  require(ui.muted==originalMute && jfg::audio::read_volume(ui.profile/"audio.ini")->muted==originalMute,"A toggles and saves mute");
  tap(XINPUT_GAMEPAD_RIGHT_SHOULDER);
  require(ui.current=="controllers" && item("pad-opt-player")->IsVisible(true),"RB opens the controller-first settings list");
  verifyNavigation();
  const auto activeModern=[&]() {
    jfg::ModernControlsConfig saved;
    require(jfg::parse_modern_controls(ui.read(ui.modernFile(ui.player).c_str()),saved),"runtime accepts saved Modern profile");
    return saved;
  };
  captureMenuPixels("combined-controls.ppm");
  item("pad-opt-deadzone")->Focus(true);
  const int originalDeadzone=ui.mappings[0].deadzone;
  tap(XINPUT_GAMEPAD_DPAD_RIGHT);
  require(ui.mappings[0].deadzone==originalDeadzone+328 && item("pad-help-title")->GetInnerRML()=="Stick dead zone",
          "right adjusts the selected setting and its own help is shown");
  sample(0);
  auto* decrement=item("pad-opt-deadzone")->QuerySelector(".pad-previous");
  require(decrement!=nullptr,"adjustable rows present a left arrow");
  decrement->Click();frame();
  require(ui.mappings[0].deadzone==originalDeadzone,"clicking the left arrow decrements its setting");
  item("pad-bindings")->Focus(true);tap(XINPUT_GAMEPAD_A);
  require(surface->context->GetFocusElement()==item("pad-pad-0"),"bindings opens on the first available gamepad cell");
  captureMenuPixels("combined-bindings.ppm");
  item("pad-preset")->Focus(true);tap(XINPUT_GAMEPAD_DPAD_RIGHT);
  require(ui.layoutPresetName()=="Normal","right applies the Normal layout preset");
  tap(XINPUT_GAMEPAD_DPAD_LEFT);require(ui.layoutPresetName()=="Default","left restores the default layout");
  item("pad-pad-0")->Focus(true);
  tap(XINPUT_GAMEPAD_A);sample(0);tap(XINPUT_GAMEPAD_Y);
  require(ui.learning<0 && ui.mappings[0].bindings[0]==3,"original binding capture saves the physical button");
  item("pad-pad-0")->Focus(true);tap(XINPUT_GAMEPAD_A);sample(0);
  double backClock=0;ui.overlayClock=[&]{return backClock;};
  tap(XINPUT_GAMEPAD_B);backClock=0.65;frame();sample(0);
  require(ui.learning<0 && ui.mappings[0].bindings[0]==3,"holding B cancels capture without losing the previous binding");
  ui.overlayClock=realClock;
  item("pad-pad-0")->Focus(true);tap(XINPUT_GAMEPAD_DPAD_RIGHT);
  require(surface->context->GetFocusElement()==item("pad-key-0"),"right moves to the keyboard column on the same action");
  tap(XINPUT_GAMEPAD_DPAD_DOWN);
  require(surface->context->GetFocusElement()==item("pad-key-1"),"down preserves the current binding column");
  tap(XINPUT_GAMEPAD_A);sample(0);tap(XINPUT_GAMEPAD_B);
  require(ui.keyLearning<0 && ui.padPage==Ui::PadPage::bindings,"B cancels keyboard capture from a controller");
  item("pad-key-1")->Focus(true);tap(XINPUT_GAMEPAD_A);sample(0);ui.keyReleased=true;
  FrontendUiMessage(WM_KEYDOWN,VK_F7,0);frame();
  require(ui.pcInput[0].keys[1]==VK_F7 && ui.devices[0]==0,"keyboard binding can be edited without reassigning the gamepad");
  tap(XINPUT_GAMEPAD_B);
  require(surface->context->GetFocusElement()==item("pad-bindings"),"Back restores focus to Button bindings");
  item("pad-opt-style")->Focus(true);tap(XINPUT_GAMEPAD_DPAD_RIGHT);
  require(activeModern().enabled && item("pad-opt-camera")->IsVisible(true),"Modern control style exposes stick and camera settings");
  item("pad-opt-aim")->Focus(true);tap(XINPUT_GAMEPAD_DPAD_RIGHT);
  require(activeModern().aim_toggle,"the controller changes the saved aiming mode");
  item("pad-bindings")->Focus(true);tap(XINPUT_GAMEPAD_A);
  const auto realNeutral=ui.modernKeysNeutral;ui.modernKeysNeutral=[] {return true;};
  item("pad-key-0")->Focus(true);tap(XINPUT_GAMEPAD_A);sample(0);
  require(ui.modernPanel=="capture","a Modern key opens the binding prompt");
  FrontendUiMessage(WM_KEYDOWN,VK_F7,0);frame();ui.modernKeysNeutral=realNeutral;
  require(activeModern().keys[0]==VK_F7 && ui.devices[0]==0,"Modern captures a keyboard binding for a player with a gamepad");
  item("pad-pad-2")->Focus(true);tap(XINPUT_GAMEPAD_A);sample(0);tap(XINPUT_GAMEPAD_Y);
  require(activeModern().pad[2]==3,"Modern captures a gamepad binding in the same table");
  item("pad-reset-2")->Focus(true);tap(XINPUT_GAMEPAD_A);
  require(item("pad-default-gamepad")->IsVisible(true) && item("pad-default-keyboard")->IsVisible(true),"per-row reset identifies the input being restored");
  item("pad-default-gamepad")->Focus(true);tap(XINPUT_GAMEPAD_A);
  require(activeModern().pad[2]==jfg::ModernControlsConfig{}.pad[2],"row reset restores the gamepad binding");
  tap(XINPUT_GAMEPAD_B);
  tap(XINPUT_GAMEPAD_RIGHT_SHOULDER);
  require(ui.current=="help" && item("about-version")->IsVisible(true) && !ui.el("pad-list"),"About keeps its own layout");
  verifyNavigation();
  surface->context->SetDensityIndependentPixelRatio(1.25f);frame();
  item("action-support")->Focus(true);ui.overlayKey(VK_DOWN);frame();
  require(hitControl("action-project"),"focused About link accepts a pointer hit at 125 percent");
  require(surface->context->GetFocusElement()==item("action-project") && fitsBody("action-project"), "focused About link is fully above the footer at 125 percent");
  captureMenuPixels("combined-about-selection.ppm");
  surface->context->SetDensityIndependentPixelRatio(1);frame();
  require(action.empty(),"browsing and editing tabs never request an external settings window");
  tap(XINPUT_GAMEPAD_RIGHT_SHOULDER);
  require(ui.current=="video","RB wraps from About to Video");
  tap(XINPUT_GAMEPAD_LEFT_SHOULDER);
  require(ui.current=="help","LB wraps to About");
  item("overlay-quit")->Focus(true);
  tap(XINPUT_GAMEPAD_A);
  require(ui.confirmQuit && surface->context->GetFocusElement()==item("overlay-cancel"),"Quit requires confirmation with Cancel focused");
  tap(XINPUT_GAMEPAD_B);
  require(!ui.confirmQuit && ui.combined && action.empty(),"B cancels Quit without leaving settings");
  tap(XINPUT_GAMEPAD_B);
  require(!FrontendUiCapturing(),"B returns to the game");
  sample(XINPUT_GAMEPAD_BACK);
  require(!FrontendUiCapturing(),"Back alone leaves game control active");
  sample(chord);
  require(ui.combined && ui.current=="video","Back then Start opens the combined settings");
  item("overlay-return")->Focus(true);
  tap(XINPUT_GAMEPAD_A);
  require(!FrontendUiCapturing(),"Return to game releases input capture");
  focused = false;
  tap(chord);
  focused = true;
  frame();
  require(!FrontendUiCapturing(), "holding while unfocused never opens on focus return");
  tap(chord);
  tap(chord);
  require(!FrontendUiCapturing(), "a fresh chord dismisses the open menu");
  connected = false;
  frame();
  jfg::ControllerDeviceInfo sdl;
  sdl.key = "sdl:" + std::string(64, 'b');
  sdl.name = "SDL fixture";
  sdl.connected = true;
  ui.sdlDiscovery = [&] { return std::vector{ sdl }; };
  frame();
  sdl.sample.buttons[4] = sdl.sample.buttons[6] = true;
  frame();
  require(ui.combined && ui.current == "video", "SDL Start and Back open the combined overlay");
  sdl.sample = {};
  frame();
  sdl.sample.buttons[1] = true;
  frame();
  require(!FrontendUiCapturing(), "SDL B dismisses the menu");
  frameState.fullscreen = false;
  sdl.sample = {};
  frame();
  sdl.sample.buttons[4] = sdl.sample.buttons[6] = true;
  frame();
  require(ui.combined && ui.current == "video", "windowed Play uses the same combined overlay");
  frameState.fullscreen = true; frame();
  require(ui.combined && ui.overlayVideo.fullscreen && !ui.el("ov-size"),
          "changing display mode outside the overlay refreshes the open page");
  frameState.fullscreen = false; frame();
  require(ui.combined && !ui.overlayVideo.fullscreen && item("ov-size")->IsVisible(true),
          "returning to windowed mode exposes the window presets");
  item("overlay-quit")->Click(); frame();
  item("overlay-confirm-quit")->Click(); frame();
  require(action == "quit" && !FrontendUiCapturing(),"explicit Quit dispatches the normal shutdown command");
  sdl.sample = {}; frame();
  sdl.sample.buttons[4] = sdl.sample.buttons[6] = true; frame();
  item("overlay-tab-help")->Click(); frame();
  frameState.playing = false; frame();
  require(!ui.combined && !FrontendUiCapturing() && !item("modal")->IsVisible(true),
          "ending Play with About open dismisses settings completely");
  sdl.sample = {}; frame();
  sdl.sample.buttons[4] = sdl.sample.buttons[6] = true; frame();
  require(ui.combined && item("overlay-return")->GetInnerRML() == "Return to launcher",
          "the shortcut on Home offers a return to the launcher");
  sdl.sample = {}; frame(); sdl.sample.buttons[1] = true; frame(); sdl.sample = {}; frame();
  frameState.playing = true; frame();
  FrontendUiPanel("setup");
  sdl.sample = {};
  frame();
  sdl.sample.buttons[4] = sdl.sample.buttons[6] = true;
  frame();
  require(ui.current == "setup", "shortcut leaves an existing settings panel in control");
  FrontendUiPanel("");
  frameState.fullscreen = fullscreen;
  frameState.busy = busy;
  ui.applyOverlayVideo = oldApply;
  ui.applyOriginalBugFixes = oldBugApply;
  ui.controllerState = oldRead;
  ui.hasControllerFocus = oldFocus;
  ui.sdlDiscovery = oldSdl;
  frame();
}
static void captureMenuPixels(const char* name="menu.ppm") {
 auto& s=*surface;frame();ComPtr<ID3D11Resource> resource;s.target->GetResource(&resource);
 ComPtr<ID3D11Texture2D> target;check(resource.As(&target));D3D11_TEXTURE2D_DESC desc{};target->GetDesc(&desc);
 desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
 ComPtr<ID3D11Texture2D> staging;check(s.device->CreateTexture2D(&desc,nullptr,&staging));s.gpu->CopyResource(staging.Get(),target.Get());
 D3D11_MAPPED_SUBRESOURCE mapped{};check(s.gpu->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
 std::ofstream file(output/name,std::ios::binary);file<<"P6\n"<<desc.Width<<' '<<desc.Height<<"\n255\n";
 unsigned bright=0;
 for(unsigned y=0;y<desc.Height;++y)for(unsigned x=0;x<desc.Width;++x){
  const auto* pixel=static_cast<const unsigned char*>(mapped.pData)+std::size_t(y)*mapped.RowPitch+x*4U;
  const char rgb[]={static_cast<char>(pixel[2]),static_cast<char>(pixel[1]),static_cast<char>(pixel[0])};file.write(rgb,3);
  if(pixel[0]>160&&pixel[1]>160&&pixel[2]>160)++bright;
 }
 s.gpu->Unmap(staging.Get(),0);
 require(bright>500,"menu swapchain contains rendered text, not a blank background");
}
static void input(HWND source,UINT m,WPARAM w=0,LPARAM l=0) {
 FrontendUiMessage(m,w,l,source);
}
static void press(HWND source,const char* id) {
 auto p=point(id);input(source,WM_MOUSEMOVE,0,p);input(source,WM_LBUTTONDOWN,MK_LBUTTON,p);input(source,WM_LBUTTONUP,0,p);frame();
}
static LRESULT CALLBACK testWindowProcedure(HWND window, UINT message, WPARAM w, LPARAM l) {
 if(surface && ((message>=WM_MOUSEFIRST && message<=WM_MOUSELAST) || message==WM_CANCELMODE)) {
  FrontendUiMessage(message,w,l,window);return 0;
 }
 return DefWindowProcW(window,message,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int) {
 HWND window=nullptr;bool ready=false;
 try {
  int argc=0;auto** argv=CommandLineToArgvW(GetCommandLineW(),&argc);
  if(argc!=2){LocalFree(argv);return 2;}output=argv[1];LocalFree(argv);
  if(fs::exists(output))return 3;fs::create_directories(output);
  WNDCLASSW cls{};cls.lpfnWndProc=testWindowProcedure;cls.hInstance=instance;cls.lpszClassName=L"JfgMenuInputTests";RegisterClassW(&cls);
  window=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"Offscreen menu checks",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,-30000,-30000,1280,780,nullptr,nullptr,instance,nullptr);
  HWND shield=CreateWindowExW(0,L"STATIC",L"",WS_CHILD,0,24,1200,700,window,nullptr,instance,nullptr);
  std::string action;fs::create_directories(output/"profile");
  require(FrontendUiInit(window,output/"profile",[&](const std::string& a){action=a;}),"initialize");ready=true;FrontendUiInputChild(shield);
#ifdef JFG_UI_TEST_COMPOSITION_UNAVAILABLE
  require(!FrontendUiCanOverlayGame(),"unsupported composition selects HWND presentation");
  ComPtr<IDXGISwapChain1> windowSwap=surface->swap;
  HWND swapWindow=nullptr;require(SUCCEEDED(windowSwap->GetHwnd(&swapWindow)) && swapWindow==window,"fallback presents to actual launcher HWND");
#else
  require(FrontendUiCanOverlayGame(),"Windows retains composition presentation");
#endif

  surface->ui.sdlDiscovery=[] {return std::vector<jfg::ControllerDeviceInfo>{};};
  surface->ui.controllerState=[](DWORD,XINPUT_STATE*)->DWORD{return ERROR_DEVICE_NOT_CONNECTED;};
  ShowWindow(window,SW_SHOWNOACTIVATE);FrontendUiResize();surface->context->SetDensityIndependentPixelRatio(1);frame();
  require(SUCCEEDED(surface->swap->Present(0,0)),"selected backend presents successfully");
  action.clear();press(window,"menu-help");press(window,"action-help");
  require(action=="about","About action requests a separate native window");
  require(!FrontendUiCapturing(),"About dismisses the main-window menu instead of embedding a modal");


  HWND viewport=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE,0,24,1200,700,window,nullptr,instance,nullptr);
  HWND game=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE,0,0,1200,700,viewport,nullptr,instance,nullptr);
  // The same helper is used by the actual launcher, including repeated calls.
  const bool overlays=FrontendUiCanOverlayGame();
  require((GetWindowLongPtrW(window,GWL_STYLE)&WS_CLIPCHILDREN)!=0,"host clipping style matches launcher");
  frameState.playing=true;frame();
  checkControllerMenu(action);
  for(int cycle=0;cycle<3;++cycle) {
    auto target=jfg::frontend::sync_ui_capture_windows(window,viewport,game,shield,overlays,true);
    require(target==(overlays?shield:window),"capture selects a visible input surface");
    require((IsWindowVisible(shield)!=FALSE)==overlays,"HWND UI is never clipped by the input shield");
    require(IsWindowVisible(viewport) && IsWindowVisible(game),"opening a menu keeps hosted gameplay visible on both backends");
    press(window,"menu-video");
    if(!overlays) {
      HWND overlay=surface->fallbackOverlay.window();
      require(overlay && IsWindowVisible(overlay),"fallback menu has a visible owned presentation window");
      require(GetWindow(overlay,GW_OWNER)==window,"overlay stays owned by the launcher");
      require(IsWindowVisible(viewport) && IsWindowVisible(game),"rendering the dropdown never hides the game");
      RECT menuRect{},rootRect{};GetWindowRect(overlay,&menuRect);GetWindowRect(window,&rootRect);
      require(menuRect.right-menuRect.left < (rootRect.right-rootRect.left)/2 && menuRect.bottom-menuRect.top < (rootRect.bottom-rootRect.top)/2,"overlay covers only the dropdown bounds, not the whole viewport");
      HWND presented=nullptr;
      require(SUCCEEDED(surface->fallbackOverlay.swapChain()->GetHwnd(&presented)) && presented==overlay,"panel pixels present to the owned overlay HWND");
    }
    if(cycle==0)captureMenuPixels();
    if(!overlays) {
      HWND overlay=surface->fallbackOverlay.window();auto packed=point("action-video");
      POINT local{static_cast<short>(LOWORD(packed)),static_cast<short>(HIWORD(packed))};
      MapWindowPoints(window,overlay,&local,1);auto position=MAKELPARAM(local.x,local.y);
      action.clear();SendMessageW(overlay,WM_MOUSEMOVE,0,position);
      SendMessageW(overlay,WM_LBUTTONDOWN,MK_LBUTTON,position);
      SendMessageW(overlay,WM_LBUTTONUP,0,position);frame();
      require(action=="video","owned popup forwards a real menu click in root coordinates");
      require(!FrontendUiCapturing(),"forwarded selection closes dropdown");
      press(window,"menu-game");input(window,WM_ACTIVATEAPP,0);frame();
      require(!FrontendUiCapturing() && !IsWindowVisible(overlay),"app deactivation dismisses the fallback dropdown");
      press(window,"menu-game");SetCapture(window);surface->ownsMouseCapture=true;
      input(window,WM_CANCELMODE);frame();
      require(GetCapture()!=window && !FrontendUiCapturing(),"cancel mode releases mouse capture and dismisses the dropdown");
    }
    FrontendUiPanel("");frame();
    if(!overlays)require(!IsWindowVisible(surface->fallbackOverlay.window()),"closing the menu hides only the overlay");
    target=jfg::frontend::sync_ui_capture_windows(window,viewport,game,shield,overlays,false);
    require(IsWindowVisible(viewport)&&!IsWindowVisible(shield),"closing menus restores hosted game");
    require(target==window,"no hidden shield receives fallback focus");
  }
  DestroyWindow(viewport);frameState={};frame();
  press(window,"menu-game");
  require(item("action-rom")!=item("rom-library-import"),"menu and library ROM actions have distinct DOM identities");
  require(std::abs(item("action-rom")->GetBox().GetSize(Rml::BoxArea::Border).y-item("action-setup")->GetBox().GetSize(Rml::BoxArea::Border).y)<1.0f,"Select ROM uses ordinary dropdown row height");
  FrontendUiPanel("");frame();

  SetWindowPos(window,nullptr,0,0,1024,700,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
  FrontendUiResize();frame();
  DXGI_SWAP_CHAIN_DESC1 resized{};RECT client{};GetClientRect(window,&client);
  require(SUCCEEDED(surface->swap->GetDesc1(&resized)) &&
          resized.Width==static_cast<UINT>(client.right) &&
          resized.Height==static_cast<UINT>(client.bottom),"swap chain follows window resize");
  require(SUCCEEDED(surface->swap->Present(0,0)),"resized backend presents successfully");
  SetWindowPos(window,nullptr,0,0,1280,780,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
  FrontendUiResize();frame();
  input(window,WM_MOUSEMOVE,0,point("menu-controllers"));frame();
  require(item("menu-controllers")->IsPseudoClassSet("hover"),"top menu hover appears");
  input(window,WM_MOUSELEAVE);frame();
  require(!item("menu-controllers")->IsPseudoClassSet("hover"),"leaving UI clears idle hover");
  for(auto [menu,command,expected]:{std::tuple{"menu-video","action-video","video"},std::tuple{"menu-game","action-settings","settings"},std::tuple{"menu-help","action-guide","guide"}}) {
   action.clear();press(window,menu);require(surface->ui.current==menu,"dropdown opens");
   auto p=point(command);input(shield,WM_MOUSEMOVE,0,p);
   // Windows posts the parent's leave while pointer messages arrive from its input child.
   input(window,WM_MOUSELEAVE);
   input(shield,WM_LBUTTONDOWN,MK_LBUTTON,p);input(shield,WM_LBUTTONUP,0,p);frame();
   require(action==expected,"dropdown item remains clickable after parent-to-shield handoff");
   require(!FrontendUiCapturing(),"selection closes dropdown");
   // Re-enter the menu while an already-queued shield leave arrives.
   input(window,WM_MOUSEMOVE,0,point(menu));input(shield,WM_MOUSELEAVE);frame();
   require(item(menu)->IsPseudoClassSet("hover"),"stale child leave preserves parent hover");
   input(window,WM_MOUSELEAVE);frame();
   require(!item(menu)->IsPseudoClassSet("hover"),"real parent exit clears hover after handoff");
  }
  press(window,"menu-video");input(shield,WM_MOUSEMOVE,0,point("action-video"));input(shield,WM_MOUSELEAVE);frame();
  require(!item("action-video")->IsPseudoClassSet("hover"),"leaving input child clears dropdown hover");
  FrontendUiPanel("");frame();require(!FrontendUiCapturing(),"host dismissal closes menu");
  input(window,WM_KEYDOWN,VK_F10);frame();require(FrontendUiCapturing(),"F10 opens menu");
  input(window,WM_KEYDOWN,VK_F10);frame();require(!FrontendUiCapturing(),"F10 closes menu");

  FrontendUiState verifying;
  verifying.rom=L"fixture.z64";verifying.busy=true;
  verifying.status=L"Verifying game files: 1 of 14 (jfg-native-boot.exe)...";
  auto verificationFrame=[&] {for(int i=0;i<2;++i)FrontendUiFrame(verifying);};
  verificationFrame();FrontendUiPanel("setup");verificationFrame();
  require(item("action-setup-start")->HasAttribute("disabled"),"verify button disabled while hashing");
  require(item("action-setup-start")->GetInnerRML().find("Verifying")!=std::string::npos,"verify button shows busy label");
  require(item("verify-progress-fill")->GetClientWidth()>0,"verification activity bar is visible");
  require(item("verify-progress-time")->GetInnerRML().find("running")!=std::string::npos,"verification elapsed status is visible");
  action.clear();
  auto verifyPoint=point("action-setup-start");input(window,WM_MOUSEMOVE,0,verifyPoint);
  input(window,WM_LBUTTONDOWN,MK_LBUTTON,verifyPoint);input(window,WM_LBUTTONUP,0,verifyPoint);verificationFrame();
  require(action.empty(),"busy verification cannot be submitted twice");
  Sleep(1100);verificationFrame();
  require(item("verify-progress-time")->GetInnerRML().find("0s")==std::string::npos,"elapsed time continues while worker runs");
  require(item("status")->GetInnerRML().find("Verifying game files")!=std::string::npos,"home footer reports active verification");
  surface->ui.reducedMotion=true;verificationFrame();
  require(item("verify-progress-fill")->GetClientWidth()>0,"reduced motion keeps verification activity visible");
  verifying.busy=false;verifying.status=L"ROM and game files verified. Click Play.";verificationFrame();
  require(!item("action-setup-start")->HasAttribute("disabled"),"verification completion enables button");
  require(surface->ui.el("verify-progress-fill")==nullptr,"verification completion clears activity display");
  require(item("action-setup-start")->GetInnerRML().find("Verify files")!=std::string::npos,"completion restores button label");
  verifying.busy=true;verificationFrame();
  verifying.busy=false;verifying.status=L"Game files are missing or changed.";verificationFrame();
  require(!item("action-setup-start")->HasAttribute("disabled"),"failed verification can be retried");
  require(item("setup-status")->GetInnerRML().find("missing or changed")!=std::string::npos,"failed verification shows result");
  FrontendUiShutdown();ready=false;frameState={};
  require(FrontendUiInit(window,output/"profile",[&](const std::string& a){action=a;},"about"),"dedicated About document initializes");ready=true;
  SetWindowPos(window,nullptr,0,0,960,680,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);FrontendUiResize();frame();captureMenuPixels("about.ppm");
  require(surface->ui.el("home-scene")==nullptr && surface->ui.el("modal")==nullptr && surface->ui.el("menu-help")==nullptr,"About window does not contain the main-screen modal or menus");
  require(item("dialog-body")->GetInnerRML().find("@VERSION@")==std::string::npos,"About build placeholders are resolved");
  for(const char* name:{"guide","known-issues","support","project","notices"}) {
    const auto id=std::string("action-")+name;item(id.c_str())->ScrollIntoView(false);frame();
    action.clear();press(window,id.c_str());require(action==name,"About link dispatches its existing launcher action");
  }
  for(const auto size:{std::pair{960,700},std::pair{720,480}}) {
    SetWindowPos(window,nullptr,0,0,size.first,size.second,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);FrontendUiResize();frame();
    const auto box=item("dialog")->GetBox().GetSize(Rml::BoxArea::Border);
    require(std::abs(box.x-surface->width)<1 && std::abs(box.y-surface->height)<1,"About content resizes to its own client area");
    require(item("about-done")->GetAbsoluteOffset().y+item("about-done")->GetClientHeight()<=surface->height,"About Done remains inside the window after resize");
  }
  input(window,WM_KEYDOWN,VK_ESCAPE);MSG closed{};
  require(PeekMessageW(&closed,window,WM_CLOSE,WM_CLOSE,PM_REMOVE)!=FALSE,"Escape closes the About native window");
  press(window,"about-done");
  require(PeekMessageW(&closed,window,WM_CLOSE,WM_CLOSE,PM_REMOVE)!=FALSE,"Done closes the About native window");
  std::ofstream(output/"result.json")<<"{\"passed\":true,\"checks\":"<<checks<<"}";
  FrontendUiShutdown();ready=false;DestroyWindow(window);return 0;
 } catch(const std::exception& e) {std::ofstream(output/"error.txt")<<e.what();if(ready)FrontendUiShutdown();if(window)DestroyWindow(window);return 1;}
}
