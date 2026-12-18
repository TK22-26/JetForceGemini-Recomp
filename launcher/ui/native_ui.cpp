#include "notification_stack.hpp"
// Native launcher presentation and live settings over the game viewport.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_ui.hpp"
#include "../../include/jfg/runtime/original_bug_fixes.hpp"
#include "../native/video_settings_protocol.hpp"
#include "fallback_overlay.hpp"
#include "frontend_build_info.hpp"
#include "home_scene.hpp"
#include "rom_cartridge.hpp"
#include "live_tools.hpp"
#include "video_settings_ui.hpp"
#include "storage_settings_ui.hpp"
#include "audio_settings_ui.hpp"
#include <iomanip>
#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <RmlUi_Platform_Win32.h>
#include <RmlUi_Renderer_DX11.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <commdlg.h>
#include <dcomp.h>
#include <deque>
#include <filesystem>
#include <fstream>
#include <jfg/audio/master_volume.hpp>
#include <jfg/runtime/controller_ports.hpp>
#include <jfg/runtime/async_config_files.hpp>
#include <jfg/runtime/sdl_controller_backend.hpp>
#include <jfg/runtime/pc_input.hpp>
#include <jfg/runtime/modern_controls.hpp>
#include <memory>
#include <shellapi.h>
#include <sstream>
#include <string>
#include <windows.h>
#include <windowsx.h>
#include <wrl/client.h>
#include <xinput.h>
namespace fs = std::filesystem;
static std::string u8(const std::wstring &s) {
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                              nullptr, 0, nullptr, nullptr);
  std::string out(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), n, nullptr, nullptr);
  return out;
}
static std::string escape(std::string s) {
  std::string out;
  for (char c : s) {
    if (c == '&')
      out += "&amp;";
    else if (c == '<')
      out += "&lt;";
    else if (c == '>')
      out += "&gt;";
    else if (c == '"')
      out += "&quot;";
    else
      out += c;
  }
  return out;
}
struct LogSystem : Rml::SystemInterface {
  Rml::SystemInterface *platform;
  std::ofstream file;
  explicit LogSystem(Rml::SystemInterface *p) : platform(p), file() {}
  double GetElapsedTime() override { return platform->GetElapsedTime(); }
  void SetMouseCursor(const Rml::String &s) override {
    platform->SetMouseCursor(s);
  }
  void SetClipboardText(const Rml::String &s) override {
    platform->SetClipboardText(s);
  }
  void GetClipboardText(Rml::String &s) override {
    platform->GetClipboardText(s);
  }
  bool LogMessage(Rml::Log::Type type, const Rml::String &message) override {
    file << int(type) << ": " << message << "\n";
    file.flush();
    return true;
  }
};
struct Ui : Rml::EventListener {
  bool building = false, controllerWindow = false, aboutWindow = false;
  HWND window = nullptr;
  std::function<void(const std::string &)> action;
  FrontendUiState state;
  double operationStarted = -1;
  jfg::ControllerPorts assignments;
  std::unique_ptr<jfg::AsyncConfigFiles> controllerProfileReader;
  std::shared_ptr<const jfg::AsyncConfigFiles::Values> controllerProfileSnapshot;
  jfg::ControllerCatalog controllerCatalog;
  jfg::SdlControllerBackend sdlControllers;
  std::function<std::vector<jfg::ControllerDeviceInfo>()> sdlDiscovery;
  jfg::ControllerMapping resolvedMapping(const jfg::ControllerMapping& saved) {
    auto resolved=saved;
    if(saved.device==-4)resolved.device=controllerCatalog.reserve(saved.device_key);
    return resolved;
  }
  std::string deviceName(int device) const {
    if(const auto* info=controllerCatalog.get(device))return info->name;
    return device>=0?(device<4?"Xbox / XInput ":"Controller ")+std::to_string(device+1):device==-3?"Mouse and keyboard":"No device";
  }
  ULONGLONG sdlLoadAttempt=0;
  fs::path controllerSdkDirectory() {
    if(!state.runtime.empty())return fs::path(state.runtime).parent_path();
    // The separate mapping process has no frontend state. Read the runtime
    // selected in its own profile, including Unicode paths.
    auto value=read("frontend-runtime.txt");
    while(!value.empty() && (value.back()=='\r' || value.back()=='\n'))value.pop_back();
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
    if(count<=0)return {};
    std::wstring path(static_cast<std::size_t>(count),L'\0');
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),path.data(),count);
    return fs::path(path).parent_path();
  }
  void pollSdl() {
    if(sdlDiscovery)controllerCatalog.update(sdlDiscovery());
    else {
      const auto now=GetTickCount64();
      if(!sdlControllers.available() && now>=sdlLoadAttempt) {
        sdlLoadAttempt=now+2000;sdlControllers.open(controllerSdkDirectory());
      }
      controllerCatalog.update(sdlControllers.poll());
    }
  }
  DWORD readController(DWORD device,XINPUT_STATE* out) {
    if(device<4)return controllerState(device,out);
    *out={};const auto* info=controllerCatalog.get(static_cast<int>(device));
    if(!info || !info->connected || info->session_only)return ERROR_DEVICE_NOT_CONNECTED;
    const auto& pad=info->sample;
    constexpr WORD masks[]={0x1000,0x2000,0x4000,0x8000,0x20,0,0x10,0x40,0x80,0x100,0x200,1,2,4,8};
    for(std::size_t i=0;i<15;++i)if(pad.buttons[i])out->Gamepad.wButtons|=masks[i];
    out->Gamepad.sThumbLX=static_cast<SHORT>(pad.axes[0]);
    out->Gamepad.sThumbLY=static_cast<SHORT>(std::clamp(-pad.axes[1],-32768,32767));
    out->Gamepad.sThumbRX=static_cast<SHORT>(pad.axes[2]);
    out->Gamepad.sThumbRY=static_cast<SHORT>(std::clamp(-pad.axes[3],-32768,32767));
    out->Gamepad.bLeftTrigger=static_cast<BYTE>(pad.axes[4]*255/32767);
    out->Gamepad.bRightTrigger=static_cast<BYTE>(pad.axes[5]*255/32767);
    return ERROR_SUCCESS;
  }
  std::array<jfg::ControllerMapping, 4> mappings{};
  std::array<jfg::PcInputConfig,4> pcInput{};
  std::array<int, 4> devices{-2, -2, -2, -2};
  int learning = -1, keyLearning = -1;
  bool keyReleased = false, devicePicker = false, controllerSettings = false;
  int pickerType = 0, pickerDevice = -2;
  double keyDeadline = 0;
  // The UI and its integration checks share the same discovery path.
  std::function<DWORD(DWORD, XINPUT_STATE *)> controllerState = XInputGetState;
  std::function<bool()> hasControllerFocus = [this] { return GetForegroundWindow() == window; };
  bool learnReleased = false;
  double learnDeadline = 0;
  #include "modern_controls_ui.inl"
  #include "combined_controls.inl"
  #include "combined_settings.inl"
  void close() {
    if (combined) {
      resetPadPage();
      combined = false;
      directionHolds = {};
      confirmQuit = false;
      devicePicker = false;
      keyLearning = -1;
      doc->SetClass("combined-settings", false);
      el("overlay-confirm")->SetClass("open", false);
    }
    modernCapture=-1;modernPanel.clear();modernRetry.reset();modernNavReady=false;
    if(controllerWindow || aboutWindow){PostMessageW(window,WM_CLOSE,0,0);return;}
    current.clear();
    doc->SetClass("panel-open", false);
    doc->SetClass("menu-open", false);
    for (const auto *name :
         {"game", "controllers", "video", "audio", "tools", "help"})
      el((std::string("menu-") + name).c_str())->SetClass("selected", false);
    learning = -1;
    el("modal")->SetProperty("display", "none");
    el("game-popup")->SetProperty("display", "none");
  }
  bool writeFile(const std::string &name, const std::string &value) {
    auto dest = profile / name, tmp = profile / (name + ".ui.tmp");
    {
      std::ofstream f(tmp, std::ios::binary);
      f << value;
      f.flush();
      if (!f) {
        status("Cannot save settings.");
        return false;
      }
    }
    if (!MoveFileExW(tmp.c_str(), dest.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
      status("Cannot save settings.");
      return false;
    }
    return true;
  }
  bool pcKeyboard() const { return mappings[player].device==-3 || (mappings[player].device==-1 && devices[player]==-3); }
  std::string pcFile() const { return player ? "pc-input-"+std::to_string(player+1)+".ini" : "pc-input.ini"; }
  void loadPcInput() {
    pcInput[static_cast<std::size_t>(player)]={};
    (void)jfg::parse_pc_input(read(pcFile().c_str()),pcInput[static_cast<std::size_t>(player)]);
  }
  bool savePcInput() {
    if (!writeFile(pcFile(),jfg::serialize_pc_input(pcInput[static_cast<std::size_t>(player)]))) {
      label("dialog-note","Could not save keyboard settings.");
      return false;
    }
    label("dialog-note","Saved. Release controls before returning to the game.");
    return true;
  }
  static std::string pcKeyName(int key) {
    switch(key) {
      case 0:return "Unbound";case 1:return "Mouse left";case 2:return "Mouse right";
      case 4:return "Mouse middle";case 5:return "Mouse side 1";case 6:return "Mouse side 2";
      case 256:return "Wheel up";case 257:return "Wheel down";
    }
    wchar_t text[64]{};
    auto scan=MapVirtualKeyW(static_cast<UINT>(key),MAPVK_VK_TO_VSC);
    if(key>=VK_PRIOR && key<=VK_DELETE)scan|=0x100;
    if(GetKeyNameTextW(static_cast<LONG>(scan<<16),text,64)>0)return u8(text);
    return "Key "+std::to_string(key);
  }
  bool mappingAdvanced=false, mappingDiagram=false;
  #include "controller_mapping_presentation.inl"
  std::string controllerFile(int p) {
    return p ? "controller-" + std::to_string(p + 1) + ".ini"
             : "controller.ini";
  }
  void loadControllers() {
    const auto policyText=read("controller-auto.ini");
    if(policyText.empty()) {
      std::error_code error;
      if(!fs::exists(profile/"controller-auto.ini",error) && !error)assignments.auto_assignment={};
    } else (void)jfg::parse_controller_auto_assignment(policyText,assignments.auto_assignment);
    for (int p = 0; p < 4; p++) {
      jfg::parse_controller_mapping(read(controllerFile(p).c_str()),
                                    mappings[p]);
      assignments.configure(p, resolvedMapping(mappings[p]));
    }
    devices=assignments.devices(connected,&controllerCatalog);
    loadModern();
  }
  void refreshControllerAssignments() {
    // The mapping window saves in another process. Keep the main toolbar live
    // without filesystem reads on each UI frame or replacing editor state.
    if(controllerWindow || current=="controllers")return;
    if(!controllerProfileReader) {
      auto reader=std::make_unique<jfg::AsyncConfigFiles>();
      std::vector<jfg::ConfigFileRequest> files{{profile/"controller-auto.ini",8192}};
      for(int p=0;p<4;++p)files.push_back({profile/controllerFile(p),8192});
      reader->start(std::move(files)); // One initial read, then the existing background worker.
      controllerProfileReader=std::move(reader);
    }
    const auto snapshot=controllerProfileReader->latest();
    if(!snapshot || snapshot==controllerProfileSnapshot)return;
    controllerProfileSnapshot=snapshot;
    using Status=jfg::ConfigFileValue::Status;
    const auto& policy=(*snapshot)[0];
    if(policy.status==Status::missing)assignments.auto_assignment={};
    else if(policy.status==Status::ready)
      (void)jfg::parse_controller_auto_assignment(policy.text,assignments.auto_assignment);
    for(int p=0;p<4;++p) {
      const auto& file=(*snapshot)[static_cast<std::size_t>(p)+1];
      if(file.status==Status::ready && jfg::parse_controller_mapping(file.text,mappings[p]))
        assignments.configure(p,resolvedMapping(mappings[p]));
    }
    devices=assignments.devices(connected,&controllerCatalog);
  }
  bool saveController() {
    auto &m = mappings[player];
    if (writeFile(controllerFile(player), jfg::serialize_controller_mapping(m))) {
      assignments.configure(player, resolvedMapping(m));
      label("dialog-note", "Saved. Applied to the game immediately.");
      return true;
    }
    return false;
  }
  bool deviceAvailable(int d) const {
    return jfg::controller_device_available(static_cast<std::size_t>(player),d,assignments.mappings,devices,connected);
  }
  void discoverDevices() {
    pollSdl();
    for(DWORD d=0;d<jfg::kControllerDeviceCount;++d){XINPUT_STATE sample{};connected[d]=readController(d,&sample)==ERROR_SUCCESS;}
    devices=assignments.devices(connected,&controllerCatalog);
  }
  void normalizePicker() {
    if(pickerType==-3 || pickerType==-1){pickerDevice=pickerType;return;}
    if(pickerDevice>=0 && deviceAvailable(pickerDevice))return;
    pickerDevice=-2;
    for(int d=0;d<static_cast<int>(jfg::kControllerDeviceCount);++d)if(deviceAvailable(d)){pickerDevice=d;break;}
  }
  bool assignDevice(int d) {
    discoverDevices(); // Revalidate immediately before saving a selection.
    if(!deviceAvailable(d)) {
      normalizePicker();modal("controllers");
      label("dialog-note","That device is disconnected or belongs to another player. Choose an available device.");
      return false;
    }
    const auto previous=mappings[player];
    const auto previousPolicy=assignments.auto_assignment;
    auto policy=previousPolicy;
    // Selecting a new device also releases the previous pad. Keep that pad
    // free instead of handing it to another Automatic player. An explicit
    // Automatic selection retains normal discovery; explicit Add re-enables
    // only the selected physical device.
    const auto selectedKey=jfg::controller_assignment_key(d,&controllerCatalog);
    const int released=d!=-1 && d!=devices[player]?devices[player]:-2;
    const auto releasedKey=jfg::controller_assignment_key(released,&controllerCatalog);
    if((!selectedKey.empty() && !policy.set_excluded(selectedKey,false)) ||
       (!releasedKey.empty() && !policy.set_excluded(releasedKey,true))) {
      label("dialog-note","Could not save the controller removal preference.");return false;
    }
    const bool policyChanged=policy.excluded!=previousPolicy.excluded;
    if(policyChanged && !writeFile("controller-auto.ini",jfg::serialize_controller_auto_assignment(policy)))
      return false;
    mappings[player].device=d>=4?-4:d;
    mappings[player].device_key=d>=4?controllerCatalog.get(d)->key:std::string{};
    if(!saveController()){
      mappings[player]=previous;
      const bool restored=!policyChanged || writeFile("controller-auto.ini",jfg::serialize_controller_auto_assignment(previousPolicy));
      // If storage also rejects rollback, retain the policy actually on disk.
      assignments.auto_assignment=restored?previousPolicy:policy;
      devices=assignments.devices(connected,&controllerCatalog);
      label("dialog-note",restored?"Could not save the device assignment.":"Could not save the device assignment or restore its removal preference.");
      return false;
    }
    assignments.auto_assignment=std::move(policy);
    devices=assignments.devices(connected,&controllerCatalog);learning=keyLearning=-1;
    devicePicker=false;controllerSettings=false;modernSelected=-100;modernNavReady=false;
    if(pcKeyboard() && modernAdvanced){modernAdvanced=false;modernSettings=true;}
    modal("controllers");el("dialog-body")->SetScrollTop(0);return true;
  }
  std::string deviceSetupHtml() {
    const int configured=mappings[player].device,d=devices[player];
    const bool online=d==-3 || (d>=0 && connected[d]);
    const std::string name=escape(deviceName(d));
    std::string html="<div class=\"input-device-card\"><div class=\"device-summary\"><div class=\"grow\"><div class=\"label\">INPUT DEVICE</div><div class=\"device-name\">"+name+
      "</div><div id=\"assignment\" class=\"muted\"></div></div><span class=\"connection-state "+std::string(online?"online":"offline")+"\">"+(online?"Connected":"Disconnected")+"</span>"+
      button("device-open",configured==-2?"+ Add device":"Change device")+
      button("device-remove","Remove",configured==-2)+"</div></div>";
    if(const auto* info=controllerCatalog.get(d);info && info->session_only)
      html+="<p class=\"muted\">This device has no persistent identity. Select it again after restarting or reconnecting.</p>";
    if(devicePicker) {
      bool unidentifiable=false;
      for(int slot=4;slot<static_cast<int>(jfg::kControllerDeviceCount);++slot) {
        const auto* info=controllerCatalog.get(slot);unidentifiable|=info->connected&&info->session_only;
      }
      if(unidentifiable)html+="<p class=\"muted\">A controller does not provide a stable device ID. Try a USB connection to assign it.</p>";
    }
    if(!devicePicker)return html;
    normalizePicker();
    html+="<div id=\"device-picker\" class=\"device-picker\"><div class=\"label\">CHOOSE INPUT DEVICE</div><div class=\"device-row\"><span>Input type</span><select id=\"input-type\" data-action=\"input-type\">";
    for(int type:{0,-3,-1})html+="<option value=\""+std::to_string(type)+"\""+(type==pickerType?" selected=\"selected\"":"")+">"+(type==0?"Gamepad":type==-3?"Mouse and keyboard":"Automatic")+"</option>";
    html+="</select></div>";
    bool available=pickerType!=0?deviceAvailable(pickerDevice):pickerDevice>=0;
    if(pickerType==0){
      html+="<div class=\"device-row\"><span>Controller</span><select id=\"available-device\" data-action=\"device\""+std::string(available?"":" disabled=\"disabled\"")+">";
      if(!available)html+="<option value=\"-2\">No available controllers</option>";
      for(int slot=0;slot<static_cast<int>(jfg::kControllerDeviceCount);++slot)if(deviceAvailable(slot))html+="<option value=\""+std::to_string(slot)+"\""+(slot==pickerDevice?" selected=\"selected\"":"")+">"+escape(deviceName(slot))+"</option>";
      html+="</select>"+button("device-refresh","Refresh")+"</div><p class=\"muted\">Only connected controllers available to this player are listed. Remove a device from another player to move it here.</p>";
    } else if(pickerType==-3)html+="<p class=\"muted\">"+std::string(available?"Use keyboard keys, mouse buttons and mouse look.":"Mouse and keyboard belong to another player. Remove them there first.")+"</p>";
    else html+="<p class=\"muted\">Use the next free controller. Player 1 falls back to keyboard when no controller has been assigned.</p>";
    html+="<div class=\"picker-actions\">"+button("device-apply",configured==-2?"Add":"Use device",!available)+button("device-cancel","Cancel")+"</div></div>";
    return html;
  }
  bool bindingMessage(UINT message,WPARAM key) {
    if(keyLearning<0)return false;
    if(message==WM_KILLFOCUS || (message==WM_ACTIVATEAPP && !key)) {
      keyLearning=-1;modal("controllers");return false;
    }
    if((message==WM_KEYDOWN || message==WM_SYSKEYDOWN) && key==VK_ESCAPE) {
      keyLearning=-1;modal("controllers");label("dialog-note","Binding cancelled.");return true;
    }
    int binding=-1;
    if(message==WM_KEYDOWN || message==WM_SYSKEYDOWN)binding=static_cast<int>(key);
    else if(message==WM_LBUTTONDOWN)binding=VK_LBUTTON;
    else if(message==WM_RBUTTONDOWN)binding=VK_RBUTTON;
    else if(message==WM_MBUTTONDOWN)binding=VK_MBUTTON;
    else if(message==WM_XBUTTONDOWN)binding=GET_XBUTTON_WPARAM(key)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2;
    else if(message==WM_MOUSEWHEEL)binding=GET_WHEEL_DELTA_WPARAM(key)>0?256:257;
    if(binding>=0){
      if(keyReleased && binding!=VK_F11 && (pcKeyboard() || (combined && padPage==PadPage::bindings))) {
        auto& keySlot=pcInput[player].keys[keyLearning];
        const int previous=keySlot;
        keySlot=binding;
        keyLearning=-1;
        const bool saved=savePcInput();
        if (!saved) keySlot=previous;
        modal("controllers");
        if (!saved) label("dialog-note","Could not save keyboard settings.");
      }
      return true;
    }
    // Keep release events away from RmlUi so the capture click cannot activate another field.
    return message==WM_KEYUP || message==WM_SYSKEYUP || message==WM_CHAR ||
      message==WM_LBUTTONUP || message==WM_RBUTTONUP || message==WM_MBUTTONUP || message==WM_XBUTTONUP;
  }
  static std::string bindingName(int b) {
    static const char *names[] = {
        "A / Cross",        "B / Circle",        "X / Square",
        "Y / Triangle",     "Back / Share",      "Guide",
        "Start / Menu",     "Left stick click",  "Right stick click",
        "LB / L1",          "RB / R1",           "D-pad up",
        "D-pad down",       "D-pad left",        "D-pad right",
        "Left stick right", "Left stick left",   "Left stick down",
        "Left stick up",    "Right stick right", "Right stick left",
        "Right stick down", "Right stick up",    "LT / L2",
        "LT negative",      "RT / R2",           "RT negative"};
    return b >= 0 && b < 27 ? names[b] : "Unbound";
  }
  static std::array<bool, 27> sample(const XINPUT_STATE &s) {
    constexpr WORD masks[] = {0x1000, 0x2000, 0x4000, 0x8000, 0x20,
                              0,      0x10,   0x40,   0x80,   0x100,
                              0x200,  1,      2,      4,      8};
    std::array<bool, 27> out{};
    for (int i = 0; i < 15; i++)
      out[i] = (s.Gamepad.wButtons & masks[i]) != 0;
    int axes[] = {s.Gamepad.sThumbLX,
                  -int(s.Gamepad.sThumbLY),
                  s.Gamepad.sThumbRX,
                  -int(s.Gamepad.sThumbRY),
                  s.Gamepad.bLeftTrigger * 32767 / 255,
                  s.Gamepad.bRightTrigger * 32767 / 255};
    for (int i = 0; i < 6; i++) {
      out[15 + i * 2] = axes[i] > 16000;
      out[16 + i * 2] = axes[i] < -16000;
    }
    return out;
  }

  Rml::ElementDocument *doc = nullptr;
  fs::path profile;
  int volume = 100, player = 0;
  bool muted = false;
  double decorationTick = -1;
  std::array<bool, jfg::kControllerDeviceCount> connected{};
  std::array<WORD, jfg::kControllerDeviceCount> buttons{};
  std::array<bool, jfg::kControllerDeviceCount> activated{};
  NotificationStack notifications;
  std::function<double()> notificationClock=[] {return Rml::GetSystemInterface()->GetElapsedTime();};
  bool reducedMotion = false;
  bool updatePending = false, updatePreview = false;
  double updateDeadline = 0, updatePoll = 0;
  std::string updateState, updateTag, updateMessage, availableUpdate;
  void beginUpdateCheck() {
    if (controllerWindow || updatePending || jfg::frontend::managed_by_recomplauncher()) return;
    if (updatePreview) {
      // Explicit, process-local UI preview. Never writes an update result or
      // changes installed-version metadata, and never requests a download.
      updateState = "available"; updateTag = "v1.3.0"; availableUpdate = updateTag;
      updateMessage = "Design preview: this is a sample update, not a GitHub result.";
      label("update-current", std::string("You're on v") + jfg::frontend::version + ".");
      label("update-version", availableUpdate);
      doc->SetClass("has-update", true);
      return;
    }
    updatePending = true; updateState = "checking"; updateMessage = "Checking GitHub for the latest stable release...";
    updateDeadline = Rml::GetSystemInterface()->GetElapsedTime() + 30;
    updatePoll = 0;
    action("updates");
  }
  void pollUpdateCheck() {
    if (!updatePending) return;
    const double now = Rml::GetSystemInterface()->GetElapsedTime();
    if (now < updatePoll) return;
    updatePoll = now + .25;
    std::istringstream response(read("frontend-update.txt"));
    std::string result, tag, message;
    std::getline(response, result); std::getline(response, tag); std::getline(response, message);
    for (auto* line : {&result, &tag, &message})
      if (!line->empty() && line->back() == '\r') line->pop_back();
    if (result != "available" && result != "current" && result != "error") {
      if (now < updateDeadline) return;
      result = "error"; message = "The update check timed out. Try again later. You can keep playing offline.";
    }
    updatePending = false; updateState = result; updateTag = tag; updateMessage = message;
    label("update-current", std::string("You're on v") + jfg::frontend::version + ".");
    if (result == "available") availableUpdate = tag;
    else if (result == "current") availableUpdate.clear();
    label("update-version", availableUpdate);
    doc->SetClass("has-update", !availableUpdate.empty());
    if (current == "updates" || current == "menu-help") modal(current);
  }
  std::string current, sessionList, selectedSession;
  Rml::Element *el(const char *id) { return doc->GetElementById(id); }
  void label(const char *id, const std::string &s) {
    auto* element=el(id);
    if(std::string_view(id)=="dialog-note") {
      if(current=="controllers") {
        // Keep the footer quiet during normal editing; real failures stay visible.
        const bool actionable=s.starts_with("Could not") || s.starts_with("That device") || learning>=0 || keyLearning>=0 || s.find("disconnected")!=std::string::npos || s.find("timed out")!=std::string::npos;
        const auto message=actionable?s:std::string{};
        element->SetProperty("display",message.empty()?"none":"block");
        element->SetInnerRML(escape(message));return;
      }
      element->RemoveProperty("display");
    }
    element->SetInnerRML(escape(s));
  }
  std::string read(const char *file) {
    std::ifstream f(profile / file, std::ios::binary | std::ios::ate);
    if (!f || f.tellg() < 0 || f.tellg() > 65536)
      return {};
    f.seekg(0);
    return {std::istreambuf_iterator<char>(f), {}};
  }
  void status(const std::string &s) { label("status", s); }
  void toast(const std::string &s) { notifications.show(*doc,s,notificationClock()); }
  void refreshController() {
    if (current != "controllers" || !el("assignment"))
      return;
    const int d = devices[player];
    const int configured = mappings[player].device;
    std::string description;
    if (configured == -2)
      description = "Choose an input device";
    else if (pcKeyboard())
      description = configured == -1 ? "Automatic keyboard fallback"
                                    : "Assigned to Player " + std::to_string(player + 1);
    else if (d >= 0 && connected[d])
      description = configured == -1 ? "Automatically selected"
                                    : "Assigned to Player " + std::to_string(player + 1);
    else if (configured >= 0 || configured == -4 || d >= 0)
      description = "Reconnect or change device";
    else
      description = "No available input device";
    label("assignment", description);
    for (int p = 0; p < 4; p++) {
      const int assigned = devices[p];
      label(("tab-device" + std::to_string(p)).c_str(),
            assigned == -3 ? "Keyboard"
            : assigned < 0 ? "Not connected"
                           : deviceName(assigned) +
                                 (connected[assigned] ? "" : " (offline)"));
    }
    const bool disabled = d < 0 || !connected[d];
    for (int i = 0; i < 14; i++)
      if (auto *b = el(("action-learn" + std::to_string(i)).c_str())) {
        b->SetClass("disabled", disabled);
        if (disabled)
          b->SetAttribute("disabled", "disabled");
        else
          b->RemoveAttribute("disabled");
      }
  }
  bool handlePopupKey(WPARAM key) {
    if (key == VK_LEFT || key == VK_RIGHT) {
      constexpr std::array menus{"menu-game", "menu-controllers", "menu-video",
                                 "menu-audio", "menu-tools", "menu-help"};
      auto it = std::find(menus.begin(), menus.end(), current);
      if (it == menus.end()) return false;
      const auto next = key == VK_RIGHT ? 1 : menus.size() - 1;
      modal(menus[(static_cast<std::size_t>(it - menus.begin()) + next) % menus.size()]);
      return true;
    }
    auto* focus = doc->GetContext()->GetFocusElement();
    if (key == VK_RETURN) {
      if (focus && focus->GetId().starts_with("action-") && !focus->HasAttribute("disabled"))
        focus->Click();
      return true;
    }
    if (key != VK_UP && key != VK_DOWN && key != VK_HOME && key != VK_END) return false;
    Rml::ElementList items;
    el("game-popup")->QuerySelectorAll(items, "button");
    std::erase_if(items, [](Rml::Element* item) { return item->HasAttribute("disabled"); });
    if (items.empty()) return true;
    auto it = std::find(items.begin(), items.end(), focus);
    if (key == VK_HOME) it = items.begin();
    else if (key == VK_END) it = std::prev(items.end());
    else if (key == VK_UP) it = std::prev(it == items.begin() ? items.end() : it);
    else it = (it == items.end() || std::next(it) == items.end()) ? items.begin() : std::next(it);
    (*it)->Focus(true);
    return true;
  }
  // Poll raw buttons so this launcher shortcut works with either game control style.
  bool handleControllerMenu(WORD held, WORD pressed) {
    constexpr WORD chord = XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK;
    if ((held & chord) == chord) {
      if (pressed & chord) {
        if (combined) {
          if (confirmQuit) overlayBack(); else close();
        } else openCombined();
      }
      return pressed != 0;
    }
    if (combined) return overlayPad(pressed);
    if (!popup() || !pressed) return false;
    if (pressed & XINPUT_GAMEPAD_B) close();
    else if (pressed & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT)) {
      handlePopupKey((pressed & XINPUT_GAMEPAD_DPAD_LEFT) ? VK_LEFT : VK_RIGHT);
      handlePopupKey(VK_HOME);
    } else if (pressed & XINPUT_GAMEPAD_DPAD_UP) handlePopupKey(VK_UP);
    else if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) handlePopupKey(VK_DOWN);
    else if (pressed & XINPUT_GAMEPAD_A) handlePopupKey(VK_RETURN);
    return true;
  }
  bool menuPadFocused = false;
  void ports() {
    const bool focused = !controllerWindow && hasControllerFocus();
    const bool captureAtStart = overlayCapturing();
    const bool acceptMenu = focused && menuPadFocused && (current.empty() || popup() || combined);
    menuPadFocused = focused;
    bool menuHandled = false;
    refreshControllerAssignments();
    const bool wasKeyboard=pcKeyboard();
    const auto wasConnected=connected;const auto wasDevices=devices;
    pollSdl();
    for (DWORD i = 0; i < jfg::kControllerDeviceCount; i++) {
      const bool previouslyConnected = connected[i];
      std::string assignedPlayer;
      for (int p = 0; p < 4; p++)
        if (devices[p] == int(i))
          assignedPlayer = " - Player " + std::to_string(p + 1);
      XINPUT_STATE s{};
      bool on = readController(i, &s) == ERROR_SUCCESS;
      const WORD pressed =
          on ? static_cast<WORD>(s.Gamepad.wButtons & ~buttons[i]) : 0;
      if (on != connected[i]) {
        connected[i] = on;
        activated[i] = false;
        devices = assignments.devices(connected,&controllerCatalog);
        std::string port;
        for (int p = 0; p < 4; p++)
          if (devices[p] == int(i))
            port = " - Player " + std::to_string(p + 1);
        toast(deviceName(static_cast<int>(i)) +
              (on ? " connected" : " disconnected") +
              (on ? port : assignedPlayer));
      } else if (pressed && !activated[i]) {
        activated[i] = true;
        toast(deviceName(static_cast<int>(i)) + " active" +
              assignedPlayer);
      }

      if (captureAtStart && acceptMenu && !menuHandled && on && previouslyConnected &&
          (keyLearning>=0 || (modernPanel=="capture" && bindingKeyboard())) && (pressed & XINPUT_GAMEPAD_B)) {
        overlayBack(); menuHandled=true;
      }
      if (learning >= 0 && devices[player] == int(i)) {
        if (!on) {
          learning = -1;
          modal("controllers");
          label("dialog-note",
                "Controller disconnected. Select a device and retry.");
        } else {
          auto active = sample(s);
          if(const auto* info=controllerCatalog.get(static_cast<int>(i))) {
            for(std::size_t b=0;b<15;++b)active[b]=info->sample.buttons[b];
            for(std::size_t axis=0;axis<6;++axis) {
              active[15+axis*2]=info->sample.axes[axis]>16000;
              active[16+axis*2]=info->sample.axes[axis]<-16000;
            }
          }
          bool neutral = std::none_of(active.begin(), active.end(),
                                      [](bool b) { return b; });
          if (filterCaptureBack(active,learnReleased)) {
            // The hold cancelled this capture.
          } else if (!learnReleased) {
            if (neutral) {
              learnReleased = true;
              label("dialog-note",
                    combined ? "Press a button or move an axis. Hold B to cancel." : "Press the new button or move an axis. Esc cancels.");
            }
          } else
            for (int b = 0; b < 27; b++)
              if (active[b]) {
                auto& slot=mappings[player].bindings[learning];
                const int previous=slot;
                slot=b;
                learning=-1;
                const bool saved=saveController();
                if (!saved) slot=previous;
                modal("controllers");
                if (!saved) label("dialog-note","Could not save controller settings.");
                break;
              }
        }
      }
      WORD stick = 0;
      if (s.Gamepad.sThumbLY > 18000) stick |= XINPUT_GAMEPAD_DPAD_UP;
      if (s.Gamepad.sThumbLY < -18000) stick |= XINPUT_GAMEPAD_DPAD_DOWN;
      if (s.Gamepad.sThumbLX > 18000) stick |= XINPUT_GAMEPAD_DPAD_RIGHT;
      if (s.Gamepad.sThumbLX < -18000) stick |= XINPUT_GAMEPAD_DPAD_LEFT;
      const WORD stickPressed = stick & ~overlaySticks[i];
      overlaySticks[i] = on ? stick : 0;
      const bool canNavigate = acceptMenu && !captureAtStart && !menuHandled && on && previouslyConnected;
      const WORD edges = pressed | (combined ? stickPressed : 0);
      const WORD repeated = repeatDirection(i, s.Gamepad.wButtons | stick, edges,
                                             canNavigate && combined && !confirmQuit && modernPanel.empty());
      if (canNavigate) menuHandled = handleControllerMenu(s.Gamepad.wButtons, edges | repeated);
      if (acceptMenu && !menuHandled && pressed && on && previouslyConnected && current.empty() &&
          !state.playing && !state.busy && !state.rom.empty() && !state.runtime.empty() && (pressed & XINPUT_GAMEPAD_A))
        action("play");
      buttons[i] = on ? s.Gamepad.wButtons : 0;
    }

    devices = assignments.devices(connected,&controllerCatalog);
    if(current=="controllers" && (wasConnected!=connected || wasDevices!=devices || wasKeyboard!=pcKeyboard())) {
      learning=keyLearning=-1;
      if(wasDevices[player]!=devices[player] || wasKeyboard!=pcKeyboard())modernSelected=-100;
      if(modernPanel=="capture"){modernCapture=-1;modernPanel.clear();modernNotice="Capture cancelled because a device changed.";}
      normalizePicker();modal("controllers");
      if(wasKeyboard!=pcKeyboard())el("dialog-body")->SetScrollTop(0);
    }
    if(keyLearning>=0) {
      bool released=true;for(int k=1;k<256;++k)if(GetAsyncKeyState(k)&0x8000){released=false;break;}
      if(released && !keyReleased){keyReleased=true;label("dialog-note","Press a key, mouse button or scroll the wheel. Esc cancels. F11 is reserved.");}
      if(Rml::GetSystemInterface()->GetElapsedTime()>keyDeadline){keyLearning=-1;modal("controllers");label("dialog-note","Binding timed out. No binding was changed.");}
    }
    modernPoll();
    if (combined && (current == "controllers" || current == "video" || current == "audio")) syncPadHelp();
    refreshController();
    for (int p = 0; p < 4; p++) {
      bool on = devices[p] == -3 || (devices[p] >= 0 && connected[devices[p]]);
      el(("p" + std::to_string(p + 1)).c_str())->SetClass("connected", on);
    }
    if (learning >= 0 &&
        Rml::GetSystemInterface()->GetElapsedTime() > learnDeadline) {
      learning = -1;
      modal("controllers");
      label("dialog-note", "Mapping timed out. No binding was changed.");
    }
    notifications.tick(notificationClock(),reducedMotion);
  }

  void loadAudio() {
    if (auto settings = jfg::audio::read_volume(profile / "audio.ini")) {
      volume = static_cast<int>(settings->percent);
      muted = settings->muted;
    }
  }
  void saveAudio() {
    std::error_code ec;
    fs::create_directories(profile, ec);
    if (ec) {
      status("Cannot save audio settings.");
      return;
    }
    const auto tmp = profile / "audio.ini.ui.tmp", dest = profile / "audio.ini";
    {
      std::ofstream f(tmp, std::ios::binary);
      f << "version=1\nvolume=" << volume << "\nmuted=" << (muted ? 1 : 0)
        << "\n";
      f.flush();
      if (!f) {
        status("Cannot save audio settings.");
        return;
      }
    }
    if (!MoveFileExW(tmp.c_str(), dest.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
      status("Cannot save audio settings.");
  }
  std::string button(const std::string &action, const std::string &text,
                     bool disabled = false, const std::string &shortcut = "") {
    return "<button id=\"action-" + action + "\" data-action=\"" + action +
           "\"" +
           (disabled ? " disabled=\"disabled\" class=\"disabled\"" : "") + ">" +
           escape(text) + (shortcut.empty() ? "" :
               "<span class=\"menu-shortcut\">" + escape(shortcut) + "</span>") + "</button>";
  }
  ULONGLONG aboutRequested = 0, aboutBuilt = 0;
  unsigned aboutSequence = 0;
  DWORD aboutMessageAge = 0;
  void recordAboutPresentation(ULONGLONG frameStart) {
    if (!aboutRequested || current != "help") return;
    const auto finished = GetTickCount64();
    try {
      const auto path = profile / "frontend-ui-timing.log";
      std::error_code error;
      const auto bytes = fs::file_size(path, error);
      if (error || bytes < 65536) {
        std::ofstream log(path, std::ios::app);
        log << "panel=about/open=" << ++aboutSequence
            << "/message_age_ms=" << aboutMessageAge
            << "/build_ms=" << (aboutBuilt - aboutRequested)
            << "/wait_ms=" << (frameStart > aboutBuilt ? frameStart - aboutBuilt : 0)
            << "/frame_ms=" << (finished - frameStart)
            << "/total_ms=" << (finished - aboutRequested) << "\n";
      }
    } catch (...) { }
    aboutRequested = 0;
  }
  std::string aboutHtml() const {
    const auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(209), RT_RCDATA);
    const auto data = resource ? LockResource(LoadResource(nullptr, resource)) : nullptr;
    if (!data) return "<p>About information is unavailable. Rebuild the launcher.</p>";
    std::string html(static_cast<const char *>(data), SizeofResource(nullptr, resource));
    auto fill = [&](const std::string &key, const std::string &value) {
      const auto at = html.find(key);
      if (at != std::string::npos) html.replace(at, key.size(), escape(value));
    };
    fill("@VERSION@", jfg::frontend::version);
    fill("@BUILD@", jfg::frontend::revision);
    fill("@DATE@", jfg::frontend::built);
    fill("@ROM@", state.rom.empty() ? "Not imported" : state.playing ? libraryRegion+" \xC2\xB7 verified" : "Imported on this PC");
    return html;
  }
  void toggleMute() {
    loadAudio();
    muted = !muted;
    saveAudio();
    if (current == "audio" || current == "menu-audio")
      modal(current);
    else
      toast(muted ? "Audio muted" : "Audio unmuted");
  }
  bool popup() const { return current.rfind("menu-", 0) == 0; }
  void modal(const std::string &page) {
    if (page == "help" && !aboutWindow && !combined) { close(); action("about"); return; }
    if(page=="pc-input"){modal("controllers");return;}
    struct Building {
      bool &b;
      Building(bool &v) : b(v) { b = true; }
      ~Building() { b = false; }
    } guard(building);
    auto *focused = doc->GetContext()->GetFocusElement();
    const std::string focusId =
        current == page && focused ? focused->GetId() : "";
    const auto scroll = (current == page && el("dialog-body"))
                            ? el("dialog-body")->GetScrollTop()
                            : 0.f;
    current = page;
    doc->SetClass("panel-open", !popup());
    doc->SetClass("menu-open", popup());
    for (const auto *name :
         {"game", "controllers", "video", "audio", "tools", "help"})
      el((std::string("menu-") + name).c_str())
          ->SetClass("selected",
                     page == name || page == std::string("menu-") + name ||
                         ((page == "support" || page == "updates") && std::string(name) == "help"));
    el("dialog")->SetClassNames("dialog " + page);
    el("game-popup")->SetProperty("display", "none");
    if (popup()) {
      const auto menuName = page.substr(5);
      el("modal")->SetProperty("display", "none");
      doc->GetContext()->Update(); // Restore fullscreen menu layout before focusing its anchor.
      auto *anchor = el(page.c_str());
      anchor->Focus(true);
      el("game-popup")->SetProperty("left", std::to_string(anchor->GetAbsoluteOffset(Rml::BoxArea::Border).x) + "px");
      std::string menu;
      if (menuName == "controllers") {
        menu = button("controllers", "Controller mapping...");
      } else if (menuName == "video") {
        menu = button("video", "Video settings...") + button("fullscreen", state.fullscreen ? "Leave fullscreen" : "Fullscreen", false, "F11");
      } else if (menuName == "audio") {
        loadAudio();
        menu = button("audio", "Audio settings...") + button("mute", muted ? "Unmute" : "Mute", false, "Ctrl+M");
      } else if (menuName == "help") {
        menu = button("guide", "Setup guide") + button("support", "Support report...");
        if (jfg::frontend::managed_by_recomplauncher())
          menu += button("check-updates", "Updates via RecompLauncher", true);
        else
          menu += button("check-updates", availableUpdate.empty() ? "Check for updates..." : "Check for updates... (available)");
        menu += "<div class=\"separator\"/>" + button("help", "About Jet Force Gemini...");
      } else if (menuName == "tools") {
        menu = button("map", "Live map") +
               button("inventory", "Live inventory");
      } else {
        if (state.playing) {
          const bool paused = GetPropW(window, L"JfgFrontendPaused") != nullptr;
          menu = button(paused ? "resume" : "pause", paused ? "Resume game" : "Pause game") +
                 button("stop", "Stop / return home");
        }
        menu += button("setup", "Verify game files...", state.playing) +
                button("rom", "Select ROM...", state.busy);
        menu += button("shortcut", "Save direct-launch shortcut...", state.busy || state.rom.empty() || state.runtime.empty());
        menu += button("settings", "Settings...", state.busy);
        menu += button("saves", "Open save folder");
        menu += "<div class=\"separator\"/>";
        menu += button("quit", "Quit");
      }
      el("game-popup")->SetInnerRML(menu);
      el("game-popup")->SetProperty("display", "block");
      return;
    }
    el("modal")->SetProperty("display", combined ? "flex" : "block");
    std::string html, note = "Settings are saved to your game profile.";
    label("dialog-title", page == "pc-input" ? "KEYBOARD, MOUSE AND AIM"
                          : page == "controllers" ? "CONTROLS"
                          : page == "setup"     ? "VERIFY GAME FILES"
                          : page == "updates"   ? "CHECK FOR UPDATES"
                          : page == "support"   ? "SUPPORT REPORT"
                          : page == "video"     ? "VIDEO"
                          : page == "audio"     ? "AUDIO"
                                                : "JFG RECOMP");
    el("dialog")->SetProperty("width", page == "controllers" ? "880dp"
                                       : page == "audio"     ? "480dp"
                                       : page == "setup"     ? "640dp"
                                       : page == "support"   ? "720dp"
                                       : page == "help"      ? "960dp"
                                                             : "760dp");
    el("dialog")->SetProperty("height", page == "controllers" ? "600dp"
                                        : page == "audio"     ? "280dp"
                                        : page == "video"     ? "500dp"
                                        : page == "setup"     ? "420dp"
                                        : page == "help"      ? "640dp"
                                                              : "460dp");
    el("dialog-extra")
        ->SetInnerRML(
            page == "controllers" && !combined ? (modernMode()?modernFooterHtml():
              (mappings[player].device!=-2?mcControl(pcKeyboard()?"pc-reset":controllerSettings?"mapping-reset-tuning":"reset",pcKeyboard()?"Restore keyboard defaults":controllerSettings?"Reset sensitivity &amp; behavior":"Restore controller defaults"):"")) : "");
    if (combined && (page == "video" || page == "audio" || page == "controllers"))
      el("dialog")->SetClass("pad-controls",true);
    if (combined && page == "video") {
      html = overlayVideoHtml();
      note = overlayVideoNotice;
    } else if (combined && page == "audio") {
      html = overlayAudioHtml();
      note.clear();
    } else if (page == "pc-input") {
      html=mappingHtml();
      el("dialog")->SetProperty("width","880dp");el("dialog")->SetProperty("height","640dp");
      note="Changes apply live. Mouse bindings work on the player assigned Keyboard.";
    } else if (page == "audio") {
      html = "<div class=\"row\"><div class=\"grow\">Master volume<div "
             "class=\"muted\">Music and effects</div></div><span "
             "id=\"volume-value\" class=\"title-font\" "
             "style=\"font-size:36dp;color:#ffb23e\">" +
             (muted ? std::string("MUTED") : std::to_string(volume) + "%") +
             "</span></div>";
      html += "<div class=\"row\">" + button("down", "-") +
              "<input id=\"master-volume\" class=\"volume\" type=\"range\" min=\"0\" max=\"100\" "
              "step=\"1\" value=\"" +
              std::to_string(volume) + "\" data-action=\"volume\"/>" +
              button("up", "+") + "</div>";
      note = "Applied immediately. Volume is remembered when muted.";
    } else if (combined && page == "controllers") {
      html = padControlsHtml();
      note.clear();
    } else if (page == "controllers") {
      loadPcInput();
      html=modernHeaderHtml()+modernStyleHtml();
      el("dialog")->SetClass("modern-layout",true);
      if(modernMode()) {
        html+=modernHtml();note=modernNotice.empty()?"Saved automatically":modernNotice;
      } else {
        html+=mappingHtml();note="";
      }
    } else if (page == "setup") {
      html = "<div class=\"steps\"><span>1 &nbsp; Import ROM</span><span>2 &nbsp; Verify</span><span>3 &nbsp; Play</span></div>"
             "<div class=\"name\">" + std::string(state.busy ? "Verifying files..." : "Verify game files") + "</div>"
             "<p class=\"muted\">The game is already built. Import your supported ROM once, then click Play. The original file is no longer needed after import.</p>";
      html += "<div class=\"setup-log\" id=\"setup-status\"><span>" + escape(u8(state.status)) + "</span></div>";
      if(state.busy)html += "<div class=\"verify-progress\"><div id=\"verify-progress-fill\"/></div>"
                            "<p class=\"muted\" id=\"verify-progress-time\">Verification is running...</p>";
      html += "<div class=\"panel-actions\">" + button("setup-start", state.busy ? "Verifying..." : "Verify files", state.busy || state.rom.empty()) + "</div>";
      note = "No development tools or additional downloads are needed.";
    } else if (page == "updates") {
      html = "<div class=\"name\">" + escape(updateState == "available" ? "Update " + updateTag + " is available" : updateState == "checking" ? "Checking for updates" : updateState == "current" ? "You're up to date" : "Unable to check for updates") + "</div>";
      html += "<p>Installed launcher: v" + escape(jfg::frontend::version) + "</p>";
      if (!updateTag.empty() && updateState != "checking") html += std::string("<p>") + (updatePreview ? "Sample release: " : "Latest stable release: ") + escape(updateTag) + "</p>";
      html += "<p class=\"muted\">" + escape(updateMessage) + "</p>";
      html += "<div class=\"panel-actions\">";
      html += button("releases", "View release / download") + button("retry-updates", "Check again", updatePending) + "</div>";
      note = "Checks run at startup. Downloads open in your browser; nothing is installed automatically.";
    } else if (page == "support") {
      html = "<div class=\"split\"><div class=\"grow\"><p>Which session had "
             "the problem?</p><div class=\"session-list\">";
      std::istringstream lines(read("frontend-sessions.tsv"));
      std::string line;
      bool any = false;
      while (std::getline(lines, line)) {
        auto split = line.find('\t');
        if (split == std::string::npos)
          continue;
        auto id = line.substr(0, split);
        if (selectedSession.empty())
          selectedSession = id;
        html += "<button class=\"session " +
                std::string(id == selectedSession ? "selected" : "") +
                "\" data-action=\"report-" + escape(id) + "\">" +
                escape(line.substr(split + 1)) + "</button>";
        any = true;
      }
      if (!any)
        html += "<p class=\"muted\">No recorded sessions yet. Start the game "
                "to create a session report.</p>";
      html +=
          "</div>" + button("refresh-sessions", "Refresh sessions") +
          "</div><div class=\"about\"><div class=\"label\">THE ZIP "
          "INCLUDES</div><p>Game and launcher logs</p><p>Settings and "
          "mapping</p><p>System and GPU info</p><p class=\"muted\">No ROM or "
          "save data. Review it, then attach it to your GitHub issue.</p>" +
          button("zip", "CREATE ZIP", !any) +
          "</div></div><div class=\"freeze-row\"><span class=\"grow "
          "muted\">Game frozen right now? Capture it before closing the "
          "game.</span>" +
          button("freeze", "Capture freeze", !state.playing) + "</div>";
      note = "Nothing is uploaded automatically.";
    } else {
      html = aboutHtml();
      el("dialog-title")->SetInnerRML("JFG RECOMP<span class=\"about-title-divider\">/</span><span class=\"about-title-section\">About</span>");
    }
    if(controllerWindow) {
      el("dialog")->SetProperty("width","100%");el("dialog")->SetProperty("height","100%");
    }
    std::vector<std::pair<std::string,float>> controlScroll;
    const std::string viewIdentity=page=="controllers" && modernMode()?
      std::to_string(player)+"/"+std::to_string(devices[player])+"/"+std::to_string(modernContext)+"/"+
      std::to_string(modernSettings)+"/"+std::to_string(modernAdvanced)+"/"+std::to_string(modernDiagram):"";
    if(!viewIdentity.empty() && modernViewIdentity==viewIdentity)
      for(const char* id:{"mc-settings-scroll","mc-diagram-list","mc-column-0","mc-column-1","mc-column-2"})
        if(auto* host=el(id))controlScroll.emplace_back(id,host->GetScrollTop());
    modernViewIdentity=viewIdentity;
    el("dialog-body")->SetInnerRML(html);
    if(!controlScroll.empty()) {
      doc->GetContext()->Update();
      for(const auto& [id,position]:controlScroll)if(auto* host=el(id.c_str()))host->SetScrollTop(position);
    }
    el("dialog-body")->SetScrollTop(scroll);
    label("dialog-note", note);
    if (!combined && !focusId.empty())
      if (auto *focus = el(focusId.c_str())) focus->Focus(true);
    if (combined) {
      label("overlay-hint", (page == "video" || page == "audio" || page == "controllers")
        ? (page == "controllers" && padPage == PadPage::bindings ? "Up/down: Action   Left/right: Input   A: Edit   B: Back" : "Up/down: Choose   Left/right: Change   A: Select   B: Back")
        : "D-pad / stick: Move   A: Select   B: Back");
      el("dialog")->SetProperty("width", "920dp");
      el("dialog")->SetProperty("height", "690dp");
      for (const auto* tab : overlayTabs)
        el((std::string("overlay-tab-") + tab).c_str())->SetClass("selected", current == tab);
    }
    if (!combined && page == "video")
      el(state.fullscreen ? "action-borderless" : "action-windowed")
          ->SetClass("selected", true);
    if (page == "controllers") {
      if(auto *e=el("action-invertx"))e->SetClass("selected", mappings[player].invert_x);
      if(auto *e=el("action-inverty"))e->SetClass("selected", mappings[player].invert_y);
      refreshController();
      if(!modernNotice.empty())label("dialog-note",modernNotice);
    }
    modernOverlay();
    if (combined && modernPanel.empty() && !focusId.empty()) {
      // RmlUi needs the rebuilt option's layout before it can restore its focus and scroll position.
      doc->GetContext()->Update();
      if (auto* option = el(focusId.c_str()); option && option->IsVisible(true) && !option->Closest(".combined-tabs"))
        revealPadFocus(option);
    }
  }
  std::string libraryWire,libraryRegion="us";
  double libraryPoll=0;
  bool libraryBusy=false,libraryReady=false;
  void pollRomLibrary(const FrontendUiState& next) {
    if(controllerWindow || !el("rom-card"))return;
    const double now=Rml::GetSystemInterface()->GetElapsedTime();
    const bool busy=next.busy || next.playing;
    if(now<libraryPoll && busy==libraryBusy)return;
    libraryPoll=now+.2;
    const auto wire=read("frontend-rom-library.tsv");
    const bool ready=!next.rom.empty() && !next.runtime.empty();
    if(wire==libraryWire && busy==libraryBusy && ready==libraryReady && !libraryWire.empty())return;
    libraryWire=wire;libraryBusy=busy;libraryReady=ready;
    std::istringstream input(wire);std::string header,selected,line;std::getline(input,header);std::getline(input,selected);
    const bool valid=header=="jfg-rom-library-1" && (selected=="us" || selected=="pal" || selected=="jpn");
    libraryRegion=valid?selected:"us";int count=0;bool selectedLoaded=false;std::string selectedLabel;
    for(const auto* code:{"us","pal","jpn"}) {
      std::string state="empty",path;std::istringstream rows(wire);std::getline(rows,line);std::getline(rows,line);
      while(std::getline(rows,line)) {
        const auto first=line.find('\t'),second=first==std::string::npos?first:line.find('\t',first+1);
        if(valid && first!=std::string::npos && second!=std::string::npos && line.substr(0,first)==code) {state=line.substr(first+1,second-first-1);path=line.substr(second+1);break;}
      }
      const bool loaded=state=="verified" && !path.empty(),on=libraryRegion==code;
      const std::string region=std::string(code)=="us"?"USA":std::string(code)=="pal"?"PAL":"JP";
      auto* tile=el((std::string("action-region-")+code).c_str());
      tile->SetClass("loaded",loaded);tile->SetClass("selected",on);tile->SetClass("invalid",state=="invalid");
      tile->SetAttribute("aria-checked",on?"true":"false");tile->SetAttribute("aria-label",region+(loaded?", verified":state=="invalid"?", needs replacement":", not loaded"));
      if(busy)tile->SetAttribute("disabled","");else tile->RemoveAttribute("disabled");
      label((std::string("rom-state-")+code).c_str(),loaded?"VERIFIED":state=="invalid"?"INVALID":"EMPTY");
      label((std::string("rom-title-")+code).c_str(),loaded?(std::string(code)=="jpn"?"Star Twins (Japan)":"Jet Force Gemini ("+region+")"):"No "+region+" ROM loaded");
      auto* location=el((std::string("rom-path-")+code).c_str());
      const auto separator=path.find_last_of("/\\");
      label(location->GetId().c_str(),loaded?(separator==std::string::npos?path:path.substr(0,separator+1)):"Select, then Add ROM...");location->SetAttribute("title",path);
      if(loaded)++count;if(on){selectedLoaded=loaded;selectedLabel=region;}
    }
    label("rom-count",std::to_string(count)+" of 3 regions loaded");
    label("rom-library-import",(selectedLoaded?"Change ":"Add ")+selectedLabel+" ROM...");
    el("rom-library-import")->SetClass("add-rom",!selectedLoaded);
    if(busy)el("rom-library-import")->SetAttribute("disabled","");else el("rom-library-import")->RemoveAttribute("disabled");
    if(busy || !selectedLoaded || !ready)el("action-play")->SetAttribute("disabled","");else el("action-play")->RemoveAttribute("disabled");
    label("rom-play-note",!selectedLoaded?"Add the "+selectedLabel+" ROM or pick a loaded region to play.":!ready?"Verify game files to play the "+selectedLabel+" version.":"Plays the "+selectedLabel+" version in this window.");
  }
  void ProcessEvent(Rml::Event &event) override {
    if (building)
      return;
    auto *t = event.GetTargetElement();
    while (t && !t->HasAttribute("data-action"))
      t = t->GetParentNode();
    if (event.GetType() == "mouseover") {
      if (t && t->GetId().rfind("menu-", 0) == 0 &&
          popup()) {
        auto page = t->GetAttribute<Rml::String>("data-action", "");
        if (page != current) modal(page);
      }
      return;
    }
    if (!t) {
      if (event.GetType() == "click" && popup()) close();
      return;
    }
    if (t->HasAttribute("disabled")) return;
    auto a = t->GetAttribute<Rml::String>("data-action", "");
    if (aboutWindow) {
      if (event.GetType() == "click") { if (a == "close") close(); else action(a); }
      return;
    }
    if (combined && overlayEvent(event, a)) return;
    if(modernEvent(event,t,a))return;
    if (event.GetType() == "change") {
      if(a.rfind("pc-key",0)==0) {
        const auto i=static_cast<std::size_t>(std::stoi(a.substr(6)));
        if(i<20){pcInput[static_cast<std::size_t>(player)].keys[i]=std::clamp(event.GetParameter<int>("value",0),0,257);savePcInput();}
        return;
      }
      if(a.rfind("pc-tune",0)==0) {
        const int i=std::stoi(a.substr(7));auto &c=pcInput[static_cast<std::size_t>(player)];
        if(i<0 || i>7)return;
        int* values[]={&c.mouse_sensitivity,&c.aim_sensitivity,&c.aim_deadzone,&c.mouse_aim_sensitivity,&c.camera_sensitivity,&c.mouse_vertical_sensitivity,&c.stick_vertical_sensitivity,&c.rumble_strength};
        int* value=values[i];
        *value=std::clamp(event.GetParameter<int>("value",*value),(i==2 || i==7)?0:10,i==7?100:i==2?30000:(i==0 || i==3)?500:300);
        savePcInput();label(("pc-value"+std::to_string(i)).c_str(),std::to_string(*value));return;
      }
      if (a.rfind("tune-", 0) == 0) {
        auto key = a.substr(5);
        auto &m = mappings[player];
        int *value = key == "deadzone"    ? &m.deadzone
                     : key == "threshold" ? &m.threshold
                                          : &m.trigger;
        *value = std::clamp(event.GetParameter<int>("value", *value),
                            key == "deadzone" ? 0 : 1000,
                            key == "deadzone" ? 30000 : 32000);
        saveController();
        label(("value-" + key).c_str(),
              std::to_string((*value * 100 + 16383) / 32767) + "%");
        return;
      }
      if (a == "volume") {
        volume = std::clamp(event.GetParameter<int>("value", volume), 0, 100);
        saveAudio();
        label("volume-value", !combined && muted ? "MUTED" : std::to_string(volume) + "%");
        return;
      }
      if (a == "session") {
        selectedSession = event.GetParameter<Rml::String>("value", "");
        return;
      }
      if(a=="input-type") {
        const int type=event.GetParameter<int>("value",0);
        if(type==0 || type==-3 || type==-1){pickerType=type;normalizePicker();modal("controllers");}
        return;
      }
      if(a=="device") {
        const int d=event.GetParameter<int>("value",-2);
        if(d>=0 && deviceAvailable(d))pickerDevice=d;
        return;
      }
      return;
    }
    if(a=="device-open") {
      learning=keyLearning=-1;discoverDevices();devicePicker=true;
      pickerType=pcKeyboard()?-3:0;pickerDevice=devices[player];normalizePicker();
      modal("controllers");el("dialog-body")->SetScrollTop(0);
      if(modernMode()) {
        auto* target=el(("action-mc-device-pick-"+std::to_string(devices[player])).c_str());
        if(!target)target=el("action-device-cancel");
        if(target)target->Focus(true);
      }
      return;
    }
    if(a=="device-refresh"){discoverDevices();normalizePicker();modal("controllers");return;}
    if(a=="device-cancel"){devicePicker=false;modal("controllers");if(auto* input=el("action-device-open"))input->Focus(true);return;}
    if(a=="device-apply"){if(devicePicker && (pickerType!=0 || pickerDevice>=0))assignDevice(pickerDevice);return;}
    if(a=="device-remove"){assignDevice(-2);return;}
    if(a=="mapping-tab-buttons" || a=="mapping-tab-settings" || a=="mapping-tab-advanced") {
      controllerSettings=a!="mapping-tab-buttons";mappingAdvanced=a=="mapping-tab-advanced";learning=keyLearning=-1;modal("controllers");return;
    }
    if(a=="mapping-diagram"){mappingDiagram=!mappingDiagram;modal("controllers");return;}
    if(a=="mapping-stick-left" || a=="mapping-stick-right"){mappings[player].stick=a=="mapping-stick-right";saveController();modal("controllers");return;}
    if(a=="mapping-reset-tuning"){
      const jfg::ControllerMapping defaults;
      auto& m=mappings[player];m.deadzone=defaults.deadzone;m.threshold=defaults.threshold;m.trigger=defaults.trigger;m.invert_x=m.invert_y=0;
      saveController();modal("controllers");return;
    }
    if(a=="controller-settings"){controllerSettings=!controllerSettings;modal("controllers");return;}
    if(a.rfind("pc-bind",0)==0 && pcKeyboard()) {
      const int index=std::stoi(a.substr(7));if(index<0 || index>=20)return;
      learning=-1;keyLearning=index;keyReleased=false;
      keyDeadline=Rml::GetSystemInterface()->GetElapsedTime()+12;
      modal("controllers");label(("action-pc-bind"+std::to_string(index)).c_str(),"Press an input...");
      label("dialog-note","Release keys and mouse buttons first. Esc cancels.");return;
    }
    if(a.rfind("pc-unbind",0)==0 && pcKeyboard()) {
      const int index=std::stoi(a.substr(9));if(index<0 || index>=20)return;
      keyLearning=-1;pcInput[static_cast<std::size_t>(player)].keys[static_cast<std::size_t>(index)]=0;
      savePcInput();modal("controllers");return;
    }
    if(a.rfind("pc-key",0)==0 || a.rfind("pc-tune",0)==0)return;
    if(a=="pc-input") {if(controllerWindow)modal("controllers");else {close();action("controllers");}return;}
    if(a.rfind("pc-player",0)==0) {player=std::clamp(a.back()-'0',0,3);loadPcInput();modal("pc-input");return;}
    if(a.rfind("pc-",0)==0) {
      auto &c=pcInput[static_cast<std::size_t>(player)];
      if(a=="pc-pad-normal" || a=="pc-pad-expert") {
        const auto previous=mappings[player];mappings[player]=jfg::ControllerMapping{};mappings[player].device=previous.device;mappings[player].device_key=previous.device_key;
        mappings[player].bindings=originalPadPreset(a=="pc-pad-expert");
        saveController();
      }
      else if(a=="pc-normal" || a=="pc-expert" || (a=="pc-reset" && pcKeyboard())) {
        auto next=a=="pc-reset"?jfg::PcInputConfig{}:jfg::pc_keyboard_preset(a=="pc-expert");
        next.rumble_strength=c.rumble_strength;next.dual_stick=c.dual_stick;next.aim_sensitivity=c.aim_sensitivity;
        next.aim_deadzone=c.aim_deadzone;next.aim_invert_y=c.aim_invert_y;next.aim_invert_x=c.aim_invert_x;
        next.camera_sensitivity=c.camera_sensitivity;next.aim_curve=c.aim_curve;next.stick_vertical_sensitivity=c.stick_vertical_sensitivity;c=next;
      }
      else if(a=="pc-reset"){c.rumble_strength=0;c.dual_stick=0;c.aim_sensitivity=100;c.camera_sensitivity=100;c.aim_curve=0;c.stick_vertical_sensitivity=100;c.aim_deadzone=7849;c.aim_invert_y=0;c.aim_invert_x=0;c.modern=0;}
      else if(a=="pc-curve")c.aim_curve=(c.aim_curve+1)%3;
      else if(a=="pc-modern")c.modern=!c.modern;
      else if(a=="pc-mouse")c.mouse_aim=!c.mouse_aim;
      else if(a=="pc-dual")c.dual_stick=!c.dual_stick;
      else if(a=="pc-invert-mouse-x")c.mouse_invert_x=!c.mouse_invert_x;
      else if(a=="pc-invert-stick-x")c.aim_invert_x=!c.aim_invert_x;
      else if(a=="pc-invert-mouse")c.mouse_invert_y=!c.mouse_invert_y;
      else if(a=="pc-invert-stick")c.aim_invert_y=!c.aim_invert_y;
      else return;
      savePcInput();modal("controllers");return;
    }
    if (a == "device" || a == "input-type" || a == "session" || a == "volume" ||
        a.rfind("tune-", 0) == 0)
      return;
    if (a.rfind("report-", 0) == 0) {
      selectedSession = a.substr(7);
      modal("support");
      return;
    }
    if (a == "windowed" || a == "borderless") {
      if ((a == "borderless") != state.fullscreen)
        action("fullscreen");
      return;
    }
    if (a.rfind("menu-", 0) == 0) {
      if (current == a) close(); else modal(a);
      return;
    }
    if (a == "zip") {
      if (writeFile("frontend-report.txt", selectedSession))
        action("export");
      return;
    }
    if (a == "freeze") {
      writeFile("frontend-capture.request", "1");
      label("dialog-note",
            "Capture requested. Leave the game open while diagnostics finish.");
      return;
    }
    if (a == "refresh-sessions") {
      action("sessions");
      return;
    }
    if (a == "close") {
      close();
      return;
    }
    if (a == "mute") {
      toggleMute();
      return;
    }
    if (a == "up" || a == "down") {
      volume = std::clamp(volume + (a == "up" ? 5 : -5), 0, 100);
      saveAudio();
      modal("audio");
      return;
    }
    if (a.rfind("player", 0) == 0) {
      learning = -1;
      player = std::clamp(a.back() - '0', 0, 3);
      keyLearning=-1;devicePicker=false;controllerSettings=false;
      modal("controllers");
      el("dialog-body")->SetScrollTop(0);
      return;
    }
    if (a.rfind("learn", 0) == 0) {
      const int next = std::stoi(a.substr(5));
      if (learning == next) {
        learning = -1;
        modal("controllers");
        return;
      }
      if (learning >= 0)
        modal("controllers");
      learning = next;
      el(("action-learn" + std::to_string(learning)).c_str())
          ->SetInnerRML("Cancel");
      el(("binding-" + std::to_string(learning)).c_str())
          ->SetClass("selected", true);
      learnReleased = false;
      learnDeadline = Rml::GetSystemInterface()->GetElapsedTime() + 12;
      label("dialog-note", "Release all controls first...");
      return;
    }
    if (a.rfind("clear", 0) == 0) {
      learning = -1;
      mappings[player].bindings[std::stoi(a.substr(5))] = -1;
      saveController();
      modal("controllers");
      return;
    }
    auto &m = mappings[player];
    bool changed = true;
    if (a == "stick")
      m.stick = !m.stick;
    else if (a == "invertx")
      m.invert_x = !m.invert_x;
    else if (a == "inverty")
      m.invert_y = !m.invert_y;
    else if (a == "reset") {
      const auto previous=m;
      m = jfg::ControllerMapping{};
      m.device = previous.device;m.device_key=previous.device_key;
    } else if (a.rfind("deadzone", 0) == 0)
      m.deadzone =
          std::clamp(m.deadzone + (a.back() == '+' ? 1000 : -1000), 0, 30000);
    else if (a.rfind("threshold", 0) == 0)
      m.threshold = std::clamp(m.threshold + (a.back() == '+' ? 1000 : -1000),
                               1000, 32000);
    else if (a.rfind("trigger", 0) == 0)
      m.trigger =
          std::clamp(m.trigger + (a.back() == '+' ? 1000 : -1000), 1000, 32000);
    else
      changed = false;
    if (changed) {
      learning = -1;
      saveController();
      modal("controllers");
      return;
    }
    if (a == "check-updates" || a == "retry-updates") {
      beginUpdateCheck(); modal("updates"); return;
    }
    if (a == "show-update") { modal("updates"); return; }
    if (a == "audio") {
      close();
      action(a);
    } else if (a == "controllers") {
      if(controllerWindow){loadControllers();modal(a);}
      else {close();action("controllers");}
    } else if (a == "support") {
      action("sessions");
      modal(a);
    } else if (a == "video" || a == "settings") {
      close();
      action(a);
    } else if (a == "setup" || a == "game" || a == "tools" ||
               a == "help")
      modal(a);
    else {
      if (a == "pause" || a == "resume" || a == "play" || a == "stop" || a == "map" || a == "inventory" || a == "saves" || a == "quit" || a == "guide" || a == "rom" || a == "fullscreen" || a == "shortcut")
        close();
      action(a);
    }
  }
};

namespace {
using Microsoft::WRL::ComPtr;
struct MemoryFile {
  const unsigned char *data;
  size_t size, position = 0;
  std::vector<unsigned char> owned;
};
struct Resources : Rml::FileInterface {
  fs::path liveAssets;
  Rml::FileHandle Open(const Rml::String &path) override {
    struct Entry {
      const char *name;
      int id;
    };
    constexpr Entry entries[] = {{"main.rml", 201},
                                 {"theme.rcss", 202},
                                 {"Barlow-Regular.ttf", 203},
                                 {"Barlow-SemiBold.ttf", 204},
                                 {"ChakraPetch-Bold.ttf", 205}, {"live-map.rml", 206}, {"live-inventory.rml", 207}, {"live-tools.rcss", 208}, {"about.rml", 209}, {"about.rcss", 210}, {"modern-controls.rcss",211}, {"xbox.tga",212}, {"dualsense.tga",213}, {"mouse.tga",214}, {"generic.tga",212}, {"chips.tga",216}, {"highlights.tga",217},{"toolbar-pad.tga",218},{"ui-details.tga",219},{"video-settings.rml",220},{"video-settings.rcss",221},{"settings.rml",222},{"settings.rcss",223},{"video-icons.tga",224},{"mods-icons.tga",225},{"audio-settings.rml",226},{"audio-settings.rcss",227},{"about-window.rml",228},{"github-mark.tga",229}};
    for (auto &e : entries)
      if (fs::path(path).filename() == e.name) {
        auto r = FindResourceW(nullptr, MAKEINTRESOURCEW(e.id), RT_RCDATA);
        if (!r)
          return 0;
        auto p = LockResource(LoadResource(nullptr, r));
        if (!p)
          return 0;
        return reinterpret_cast<Rml::FileHandle>(new MemoryFile{
            static_cast<const unsigned char *>(p), SizeofResource(nullptr, r)});
      }
    if (!liveAssets.empty() && path.rfind("rom-asset/", 0) == 0) {
      auto name=path.substr(10);
      if (name.find_first_of("/\\:") != std::string::npos || name.rfind("asset-",0)!=0 || !name.ends_with(".tga")) return 0;
      std::ifstream file(liveAssets/name,std::ios::binary|std::ios::ate);
      if(!file || file.tellg()<18 || file.tellg()>128*128*4+18)return 0;
      auto memory=std::make_unique<MemoryFile>();memory->size=static_cast<size_t>(file.tellg());memory->owned.resize(memory->size);file.seekg(0);file.read(reinterpret_cast<char*>(memory->owned.data()),memory->size);
      if(!file)return 0;
      auto& b=memory->owned;unsigned width=b[12]+256u*b[13],height=b[14]+256u*b[15];
      if(b[0]!=0 || b[2]!=2 || b[16]!=32 || width==0 || height==0 || width>128 || height>128 || memory->size!=18+width*height*4)return 0;
      memory->data=memory->owned.data();return reinterpret_cast<Rml::FileHandle>(memory.release());
    }
    return 0;
  }
  void Close(Rml::FileHandle f) override {
    delete reinterpret_cast<MemoryFile *>(f);
  }
  size_t Read(void *b, size_t n, Rml::FileHandle f) override {
    auto &m = *reinterpret_cast<MemoryFile *>(f);
    n = std::min(n, m.size - m.position);
    memcpy(b, m.data + m.position, n);
    m.position += n;
    return n;
  }
  bool Seek(Rml::FileHandle f, long off, int origin) override {
    auto &m = *reinterpret_cast<MemoryFile *>(f);
    auto p = (origin == SEEK_SET   ? 0LL
              : origin == SEEK_CUR ? static_cast<long long>(m.position)
                                   : static_cast<long long>(m.size)) +
             off;
    if (p < 0 || p > static_cast<long long>(m.size))
      return false;
    m.position = size_t(p);
    return true;
  }
  size_t Tell(Rml::FileHandle f) override {
    return reinterpret_cast<MemoryFile *>(f)->position;
  }
};
struct Surface {
  HWND window = nullptr, inputChild = nullptr, mouseWindow = nullptr;
  jfg::frontend::FallbackOverlay fallbackOverlay;
  bool ownsMouseCapture = false, closing = false;
  bool combinedPointerDown = false;
  void cancelCombinedPointer() {
    if (!combinedPointerDown) return;
    combinedPointerDown=false;
    context->ProcessMouseLeave();
    context->ProcessMouseButtonUp(0,RmlWin32::GetKeyModifierState());
    if (composition && inputChild && GetCapture()==inputChild) ReleaseCapture();
  }
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> gpu;
  ComPtr<IDXGISwapChain1> swap;
  ComPtr<ID3D11RenderTargetView> target;
  ComPtr<IDCompositionDevice> composition;
  ComPtr<IDCompositionTarget> compositionTarget;
  ComPtr<IDCompositionVisual> visual;
  SystemInterface_Win32 platform;
  TextInputMethodEditor_Win32 ime;
  Resources files;
  Rml::ElementInstancerGeneric<HomeScene> homeInstancer;
  Rml::ElementInstancerGeneric<RomCartridge> cartridgeInstancer;
  Rml::ElementInstancerGeneric<jfg_live::MapScene> mapInstancer;
  std::unique_ptr<jfg_live::ToolUi> live;
  std::unique_ptr<jfg_video::Ui> video;
  std::unique_ptr<jfg_storage::Ui> storage;
  std::unique_ptr<jfg_audio::Ui> audio;
  std::unique_ptr<LogSystem> log;
  std::unique_ptr<RenderInterface_DX11> renderer;
  Rml::Context *context = nullptr;
  Ui ui;
  bool initialized = false;
  int width = 0, height = 0;
  void cancelMouseTracking() {
    if (mouseWindow) {
      TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT), TME_CANCEL | TME_LEAVE, mouseWindow, 0};
      TrackMouseEvent(&tracking);
      mouseWindow = nullptr;
    }
  }
  void mouseMove(HWND source, LPARAM position) {
    if (mouseWindow != source) cancelMouseTracking();
    mouseWindow = source;
    TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT), TME_LEAVE, source, 0};
    TrackMouseEvent(&tracking);
    context->ProcessMouseMove(int(short(LOWORD(position))), int(short(HIWORD(position))),
                              RmlWin32::GetKeyModifierState());
  }
  void mouseLeave(HWND source) {
    // A queued leave from the old HWND must not erase a newer child/root hover.
    if (mouseWindow != source) return;
    cancelMouseTracking();
    POINT cursor{};
    if (GetCursorPos(&cursor)) {
      const HWND next = WindowFromPoint(cursor);
      // The hosted game is deliberately excluded: it is not part of this UI.
      if (next == window || next == fallbackOverlay.window() || (inputChild && next == inputChild)) {
        POINT local = cursor;
        ScreenToClient(window, &local);
        RECT client{};
        GetClientRect(window, &client);
        if (PtInRect(&client, local)) {
          mouseMove(next, MAKELPARAM(local.x, local.y));
          return;
        }
      }
    }
    context->ProcessMouseLeave();
  }
  void syncOverlayInput() {
    const bool capture = !closing && GetForegroundWindow() == window && !composition && !ui.current.empty() && !ui.controllerWindow && !ui.aboutWindow &&
                         !live && !video && !storage && !audio;
    if (capture && !ownsMouseCapture) {
      ownsMouseCapture = true;
      SetCapture(window);
    } else if (!capture && ownsMouseCapture) {
      ownsMouseCapture = false;
      if (GetCapture() == window) ReleaseCapture();
    }
    if (!capture) fallbackOverlay.hide();
  }
  void presentOverlay() {
    if (composition || ui.current.empty() || ui.controllerWindow || ui.aboutWindow || !ui.state.playing ||
        live || video || storage || audio) { fallbackOverlay.hide(); return; }
    auto* panel = ui.el(ui.popup() ? "game-popup" : "dialog");
    if (!panel || !panel->IsVisible(true)) { fallbackOverlay.hide(); return; }
    const auto size = panel->GetBox().GetSize(Rml::BoxArea::Border);
    auto origin = panel->GetAbsoluteOffset(Rml::BoxArea::Border);
    auto center = origin + size * 0.5f;
    auto projected = center;
    if (panel->Project(projected)) origin += center - projected;
    RECT bounds{std::max(0L, static_cast<LONG>(std::floor(origin.x))),
                std::max(0L, static_cast<LONG>(std::floor(origin.y))),
                std::min(static_cast<LONG>(width), static_cast<LONG>(std::ceil(origin.x + size.x))),
                std::min(static_cast<LONG>(height), static_cast<LONG>(std::ceil(origin.y + size.y)))};
    Microsoft::WRL::ComPtr<ID3D11Resource> buffer;
    target->GetResource(&buffer);
    gpu->OMSetRenderTargets(0, nullptr, nullptr);
    fallbackOverlay.present(window, device.Get(), gpu.Get(), buffer.Get(), bounds, ui.combined);
  }
  ~Surface() {
    closing = true;
    ownsMouseCapture = false;
    if (GetCapture() == window) ReleaseCapture();
    fallbackOverlay.hide();
    cancelMouseTracking();
    if (initialized) {
      if (ui.doc) {
        ui.doc->RemoveEventListener("click", &ui);
        ui.doc->RemoveEventListener("change", &ui);
      }
      Rml::Shutdown();
    }
  }
};
std::unique_ptr<Surface> surface;
void check(HRESULT r) {
  if (FAILED(r))
    throw std::runtime_error("UI graphics error " +
                             std::to_string(static_cast<unsigned long>(r)));
}
} // namespace
bool FrontendUiInit(HWND w, const fs::path &profile,
                    std::function<void(const std::string &)> action, const std::string &tool, bool previewUpdate, FrontendVideoApply applyVideo,
                    std::function<bool(bool)> applyOriginalBugFixes) {
  try {
    surface = std::make_unique<Surface>();
    auto &s = *surface;
    s.window = w;
    const UINT iconDpi = GetDpiForWindow(w);
    const auto module = GetModuleHandleW(nullptr);
    for (const bool smallIcon : {false, true}) {
      const auto icon = LoadImageW(module, MAKEINTRESOURCEW(1), IMAGE_ICON,
          GetSystemMetricsForDpi(smallIcon ? SM_CXSMICON : SM_CXICON, iconDpi),
          GetSystemMetricsForDpi(smallIcon ? SM_CYSMICON : SM_CYICON, iconDpi), LR_SHARED);
      if (icon)
        SendMessageW(w, WM_SETICON, smallIcon ? ICON_SMALL : ICON_BIG,
                     reinterpret_cast<LPARAM>(icon));
    }
    check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                            D3D11_SDK_VERSION, &s.device, nullptr, &s.gpu));
    ComPtr<IDXGIDevice> dxgi;
    check(s.device.As(&dxgi));
    ComPtr<IDXGIAdapter> adapter;
    check(dxgi->GetAdapter(&adapter));
    ComPtr<IDXGIFactory2> factory;
    check(adapter->GetParent(IID_PPV_ARGS(&factory)));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = 1;
    desc.Height = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    // DirectComposition is optional: Wine/Proton can expose the API while
    // returning E_NOTIMPL. Test it before requesting a composition swap chain.
    const auto createComposition = [&]() -> HRESULT {
#ifdef JFG_UI_TEST_COMPOSITION_UNAVAILABLE
      return E_NOTIMPL;
#else
      HRESULT result = DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&s.composition));
      if (FAILED(result)) return result;
      result = factory->CreateSwapChainForComposition(s.device.Get(), &desc, nullptr, &s.swap);
      if (FAILED(result)) return result;
      result = s.composition->CreateTargetForHwnd(w, TRUE, &s.compositionTarget);
      if (FAILED(result)) return result;
      result = s.composition->CreateVisual(&s.visual);
      if (FAILED(result)) return result;
      result = s.visual->SetContent(s.swap.Get());
      if (FAILED(result)) return result;
      result = s.compositionTarget->SetRoot(s.visual.Get());
      return FAILED(result) ? result : s.composition->Commit();
#endif
    };
    const HRESULT compositionResult = createComposition();
    if (FAILED(compositionResult)) {
      s.visual.Reset();s.compositionTarget.Reset();s.composition.Reset();s.swap.Reset();
      desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
      desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
      check(factory->CreateSwapChainForHwnd(s.device.Get(), w, &desc, nullptr, nullptr, &s.swap));
      check(factory->MakeWindowAssociation(w, DXGI_MWA_NO_ALT_ENTER));
    }
    {
      std::ofstream presentation(profile / (tool.empty() ? "frontend-presentation.log" : "live-" + tool + "-presentation.log"));
      presentation << "backend=" << (s.composition ? "directcomposition" : "window")
                   << "\ncomposition_hresult=0x" << std::hex
                   << static_cast<unsigned long>(compositionResult) << "\n";
    }
    s.platform.SetWindow(w);
    s.log = std::make_unique<LogSystem>(&s.platform);
    s.log->file.close();
    s.log->file.open(profile / (tool.empty()?"frontend-ui.log":"live-"+tool+"-ui.log"), std::ios::trunc);
    s.renderer = std::make_unique<RenderInterface_DX11>(s.device.Get());
    Rml::SetSystemInterface(s.log.get());
    Rml::SetRenderInterface(s.renderer.get());
    Rml::SetFileInterface(&s.files);
    Rml::SetTextInputHandler(&s.ime);
    if (!Rml::Initialise())
      throw std::runtime_error("Cannot initialize RmlUi");
    s.initialized = true;
    Rml::Factory::RegisterElementInstancer("home-scene", &s.homeInstancer);
    Rml::Factory::RegisterElementInstancer("rom-cartridge", &s.cartridgeInstancer);
    Rml::Factory::RegisterElementInstancer("map-scene", &s.mapInstancer);
    for (const char *font :
         {"Barlow-Regular.ttf", "Barlow-SemiBold.ttf", "ChakraPetch-Bold.ttf"})
      if (!Rml::LoadFontFace(font))
        throw std::runtime_error("Cannot load UI font");
    s.context = Rml::CreateContext("frontend", {1, 1});
    s.ui.window = w;
    s.ui.profile = profile;
    s.ui.updatePreview = previewUpdate;
    s.ui.action = std::move(action);
    s.ui.applyOverlayVideo = std::move(applyVideo);
    s.ui.applyOriginalBugFixes = std::move(applyOriginalBugFixes);
    s.ui.controllerWindow=tool=="controllers";
    s.ui.aboutWindow=tool=="about";
    s.ui.doc = s.context->LoadDocument(tool=="about"?"about-window.rml":tool=="audio"?"audio-settings.rml":tool=="settings"?"settings.rml":tool=="video"?"video-settings.rml":tool.empty() || s.ui.controllerWindow?"main.rml":tool=="map"?"live-map.rml":"live-inventory.rml");
    if (!s.ui.doc)
      throw std::runtime_error("Cannot load UI document");
    if (s.ui.aboutWindow) {
      auto& ui=s.ui;
      ui.current="help";ui.aboutRequested=GetTickCount64();ui.aboutMessageAge=60001;
      ui.state.rom=RmlWin32::ConvertToUTF16(ui.read("frontend-rom.txt"));
      ui.el("dialog-body")->SetInnerRML(ui.aboutHtml());
      ui.doc->AddEventListener("click",&ui);ui.doc->Show();FrontendUiResize();
      ui.aboutBuilt=GetTickCount64();return true;
    }
    if(tool=="audio") {
      s.audio=std::make_unique<jfg_audio::Ui>();s.audio->init(w,s.ui.doc,profile);
      s.ui.doc->Show();FrontendUiResize();return true;
    }
    if(tool=="settings") {
      s.storage=std::make_unique<jfg_storage::Ui>();s.storage->init(w,s.ui.doc);
      s.ui.doc->Show();FrontendUiResize();return true;
    }
    if(tool=="video") {
      s.video=std::make_unique<jfg_video::Ui>();s.video->init(w,s.ui.doc,profile);
      s.ui.doc->Show();FrontendUiResize();return true;
    }
    if(!tool.empty() && !s.ui.controllerWindow) {
      s.files.liveAssets=profile/("live-tool-"+std::to_string(reinterpret_cast<std::uintptr_t>(w))+"-"+std::to_string(reinterpret_cast<std::uintptr_t>(GetPropW(w,L"JfgLiveToken"))));
      std::error_code error;fs::create_directories(s.files.liveAssets,error);
      s.live=std::make_unique<jfg_live::ToolUi>();s.live->init(w,s.ui.doc,s.files.liveAssets,tool,s.ui.action);
      s.ui.doc->Show();FrontendUiResize();return true;
    }
    s.ui.doc->AddEventListener("click", &s.ui);
    s.ui.doc->AddEventListener("mouseover", &s.ui);
    s.ui.doc->AddEventListener("change", &s.ui);
    s.ui.doc->Show();
    s.ui.loadAudio();
    s.ui.loadControllers();
    s.ui.doc->SetClass("controller-window",s.ui.controllerWindow);
    if(s.ui.controllerWindow)s.ui.modal("controllers");
    else s.ui.beginUpdateCheck();
    BOOL animations = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
    s.ui.reducedMotion = !animations;
    s.ui.doc->SetClass("reduced-motion", s.ui.reducedMotion);
    FrontendUiResize();
    return true;
  } catch (const std::exception &e) {
    MessageBoxW(w, RmlWin32::ConvertToUTF16(e.what()).c_str(),
                L"Cannot start interface", MB_OK | MB_ICONERROR);
    surface.reset();
    return false;
  }
}
void FrontendUiShutdown() { surface.reset(); }
bool FrontendUiCanOverlayGame() { return surface && surface->composition != nullptr; }
void FrontendUiResize() {
  if (!surface || !surface->context)
    return;
  auto &s = *surface;
  RECT r{};
  GetClientRect(s.window, &r);
  int w = std::max(1L, r.right), h = std::max(1L, r.bottom);
  s.context->SetDensityIndependentPixelRatio(GetDpiForWindow(s.window) / 96.f);
  if (w == s.width && h == s.height)
    return;
  s.width = w;
  s.height = h;
  s.gpu->OMSetRenderTargets(0, nullptr, nullptr);
  s.target.Reset();
  check(s.swap->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0));
  ComPtr<ID3D11Texture2D> buffer;
  check(s.swap->GetBuffer(0, IID_PPV_ARGS(&buffer)));
  check(s.device->CreateRenderTargetView(buffer.Get(), nullptr, &s.target));
  s.context->SetDimensions({w, h});
  s.renderer->SetViewport(w, h);
}
void FrontendUiFrame(const FrontendUiState &state) {
  if (!surface || !surface->context) return;
  if (IsIconic(surface->window)) {
    surface->ui.menuPadFocused = false;
    surface->fallbackOverlay.hide();
    return;
  }
  auto &s = *surface;
  auto &ui = s.ui;
  const auto frameStart = GetTickCount64();
  if (ui.aboutWindow) {
    s.context->Update();const float clear[]={0,0,0,0};s.gpu->ClearRenderTargetView(s.target.Get(),clear);
    s.renderer->BeginFrame();s.context->Render();s.renderer->EndFrame(s.target.Get());s.swap->Present(1,0);
    ui.recordAboutPresentation(frameStart);return;
  }
  if(ui.modernDeferredRefresh){ui.modernDeferredRefresh=false;if(ui.current=="controllers")ui.modal("controllers");}
  if (s.live || s.video || s.storage || s.audio) {
    if(s.live)s.live->tick();if(s.audio)s.audio->tick();s.context->Update();const float clear[]={0,0,0,0};s.gpu->ClearRenderTargetView(s.target.Get(),clear);s.renderer->BeginFrame();s.context->Render();s.renderer->EndFrame(s.target.Get());s.swap->Present(1,0);return;
  }
  ui.pollUpdateCheck();
  const bool wasOperationBusy = ui.state.busy && !ui.state.playing;
  const bool operationBusy = state.busy && !state.playing;
  const double operationNow = Rml::GetSystemInterface()->GetElapsedTime();
  if(operationBusy && ui.operationStarted < 0)ui.operationStarted=operationNow;
  if(!operationBusy)ui.operationStarted=-1;
  const auto operationSeconds=operationBusy?static_cast<unsigned>(operationNow-ui.operationStarted):0U;
  const bool paused = state.playing && GetPropW(s.window, L"JfgFrontendPaused") != nullptr;
  const bool pauseChanged = ui.doc->IsClassSet("paused") != paused;
  const bool refreshPanel =
      (pauseChanged && ui.current == "menu-game") ||
      (state.mods != ui.state.mods || state.busy != ui.state.busy ||
       state.playing != ui.state.playing) &&
          (ui.current == "menu-game" || ui.current == "setup") ||
      (state.fullscreen != ui.state.fullscreen && (ui.current == "video" || ui.current == "menu-video")) ||
      (state.pauseInactive != ui.state.pauseInactive && ui.current == "video") ||
      (ui.current == "help" && (state.rom != ui.state.rom || state.playing != ui.state.playing));
  if (ui.combined && state.playing != ui.state.playing) ui.close();
  if (ui.combined && ui.current == "video") {
    // F11 and the desktop command can also change display state while this page is open.
    if (state.fullscreen != ui.state.fullscreen) ui.overlayVideo.fullscreen = state.fullscreen;
    if (state.pauseInactive != ui.state.pauseInactive) ui.overlayVideo.pause_inactive = state.pauseInactive;
  }
  if (state.playing != ui.state.playing) {
    if (state.playing) {
      ui.assignments = jfg::ControllerPorts{};
      ui.loadControllers();
      ui.devices = ui.assignments.devices(ui.connected,&ui.controllerCatalog);
    }
    ui.doc->SetClass("playing", state.playing);
    if (state.playing)
      for (int p = 0; p < 4; p++)
        if (ui.devices[p] >= 0 && ui.connected[ui.devices[p]])
          ui.toast(ui.deviceName(ui.devices[p]) +
                   " connected - Player " + std::to_string(p + 1));
  }
  if (state.fullscreen != ui.state.fullscreen)
    ui.doc->SetClass("fullscreen", state.fullscreen);
  ui.pollRomLibrary(state);
  if (state.status != ui.state.status) {
    ui.status(u8(state.status));
    if (auto *e = ui.el("setup-status"))
      e->SetInnerRML("<span>" + escape(u8(state.status)) + "</span>");
  }
  ui.doc->SetClass("paused", paused);
  ui.state = state;
  if (refreshPanel && !ui.current.empty())
    ui.modal(ui.current);
  if(operationBusy) {
    const auto elapsed=std::to_string(operationSeconds)+"s";
    ui.status(u8(state.status)+"  ("+elapsed+")");
    if(auto* e=ui.el("verify-progress-time"))
      e->SetInnerRML("Verification is running &middot; "+elapsed);
    if(auto* e=ui.el("verify-progress-fill")) {
      // Indeterminate motion signals activity, not invented percentage progress.
      const double phase=std::fmod(operationNow-ui.operationStarted,1.8)/1.8;
      e->SetProperty("margin-left",std::to_string(ui.reducedMotion?0.0:phase*75.0)+"%");
    }
  } else if(wasOperationBusy)ui.status(u8(state.status));
  if (ui.current == "support") {
    auto list = ui.read("frontend-sessions.tsv");
    if (list != ui.sessionList) {
      ui.sessionList = list;
      ui.modal("support");
    }
  }
  if (!state.playing) {
    auto* scene = static_cast<HomeScene*>(ui.el("home-scene"));
    scene->reducedMotion = ui.reducedMotion;
    scene->ships.Source(ui.profile / "frontend-ships.bin", u8(state.rom));
    const double now = Rml::GetSystemInterface()->GetElapsedTime();
    if (ui.decorationTick < 0 || (!ui.reducedMotion && now - ui.decorationTick >= .14)) {
      ui.decorationTick = now;
      const double t = ui.reducedMotion ? 0 : now;
      std::ostringstream readout;
      readout << std::fixed << std::setprecision(2) << "X +" << 482.19 + t * 2.64
              << "   Y " << -1137.04 - t * 1.5 << "   Z +" << 29.77 + std::sin(t*.4)*.8;
      ui.label("coordinates", readout.str());
      readout.str(""); readout << std::setprecision(1) << "HDG " << 214.6 + std::sin(t*.17)*2
              << " deg   VEL " << std::setprecision(3) << .830 + std::sin(t*.23)*.012 << "c";
      ui.label("heading", readout.str());
    }
  }
  ui.ports();
  if (!ui.combined) s.cancelCombinedPointer();
  s.context->Update();
  const float clear[] = {0, 0, 0, 0};
  s.gpu->ClearRenderTargetView(s.target.Get(), clear);
  s.renderer->BeginFrame();
  s.context->Render();
  s.renderer->EndFrame(s.target.Get());
  s.syncOverlayInput();
  s.presentOverlay();
  s.swap->Present(1, 0);
  ui.recordAboutPresentation(frameStart);
}
void FrontendUiInputChild(HWND child) { if (surface) surface->inputChild = child; }
void FrontendUiMessage(UINT m, WPARAM w, LPARAM l, HWND source) {
  if (surface && (m==WM_CANCELMODE || (m==WM_ACTIVATEAPP && !w) ||
      (m==WM_CAPTURECHANGED && surface->composition && reinterpret_cast<HWND>(l)!=surface->inputChild)))
    surface->cancelCombinedPointer();
  if (surface && m == WM_ACTIVATEAPP && !w) surface->ui.menuPadFocused = false;
  if (surface && !surface->composition &&
      ((m == WM_ACTIVATEAPP && !w) || m == WM_CANCELMODE || (m == WM_CAPTURECHANGED && surface->ownsMouseCapture &&
                             reinterpret_cast<HWND>(l) != surface->window))) {
    surface->ownsMouseCapture = false;
    if (surface->ui.popup()) surface->ui.close();
    if (GetCapture() == surface->window) ReleaseCapture();
    surface->fallbackOverlay.hide();
  }
  if (surface && surface->context && (m == WM_MOUSEMOVE || m == WM_MOUSELEAVE)) {
    // RmlUi's generic Win32 backend assumes one input HWND. Our launcher also
    // receives pointer events through a child shield over the embedded game.
    if (!source) source = surface->window;
    if (m == WM_MOUSEMOVE) surface->mouseMove(source, l);
    else surface->mouseLeave(source);
    return;
  }
  if (surface && surface->ui.aboutWindow) {
    if (m==WM_KEYDOWN && w==VK_ESCAPE) {surface->ui.close();return;}
    RmlWin32::WindowProcedure(surface->context,surface->ime,surface->window,m,w,l);return;
  }
  if(surface && surface->audio) {
    if(surface->audio->keyboard(m,w))return;
    RmlWin32::WindowProcedure(surface->context,surface->ime,surface->window,m,w,l);return;
  }
  if(surface && surface->storage) {
    if(surface->storage->keyboard(m,w))return;
    RmlWin32::WindowProcedure(surface->context,surface->ime,surface->window,m,w,l);return;
  }
  if(surface && surface->video) {
    // Windows supplies the click position on both button events. A capture
    // change or queued mouse leave can clear RmlUi's hover between them.
    if (m == WM_LBUTTONDOWN || m == WM_LBUTTONUP) {
      surface->context->ProcessMouseMove(GET_X_LPARAM(l), GET_Y_LPARAM(l),
                                         RmlWin32::GetKeyModifierState());
    }
    if(surface->video->keyboard(m,w))return;
    RmlWin32::WindowProcedure(surface->context,surface->ime,surface->window,m,w,l);return;
  }
  if(surface && surface->live) {
    if(surface->live->keyboard(m,w))return;
    RmlWin32::WindowProcedure(surface->context,surface->ime,surface->window,m,w,l);return;
  }
  if (surface && surface->context) {
    auto &ui = surface->ui;
    if((m==WM_KILLFOCUS || (m==WM_ACTIVATEAPP && !w)) && ui.learning>=0) {
      ui.learning=-1;ui.modal("controllers");
    }
    if (ui.combined && m == WM_KEYDOWN && !ui.overlayCapturing()) {
      if (w == VK_ESCAPE) { ui.overlayBack(); return; }
      if (w == VK_F10) { ui.close(); ui.modal("menu-game"); return; }
      if (ui.overlayKey(w)) return;
    }
    if (ui.combined && m == WM_SYSKEYDOWN) return;
    if(ui.modernMessage(m,w,l))return;
    if(ui.bindingMessage(m,w))return;
    if (ui.combined && (m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_LBUTTONDBLCLK)) {
      // The shield forwards clicks in root coordinates. Capture transitions can deliver a
      // leave between down and up. Resolve both ends of a click from their own coordinates.
      auto& s = *surface;
      const int modifiers = RmlWin32::GetKeyModifierState();
      s.context->ProcessMouseMove(short(LOWORD(l)),short(HIWORD(l)),modifiers);
      if (m == WM_LBUTTONUP) {
        s.combinedPointerDown=false;
        s.context->ProcessMouseButtonUp(0,modifiers);
        if (s.composition && GetCapture() == s.inputChild && s.inputChild) ReleaseCapture();
      } else {
        ui.directionHolds = {};
        if (s.composition && s.inputChild) SetCapture(s.inputChild);
        s.combinedPointerDown=true;
        s.context->ProcessMouseButtonDown(0,modifiers);
      }
      return;
    }
    if(ui.controllerWindow) {
      if(m==WM_KEYDOWN && w==VK_ESCAPE){
        if(ui.learning>=0){ui.learning=-1;ui.modal("controllers");}
        else if(ui.devicePicker){ui.devicePicker=false;ui.modal("controllers");}
        else ui.close();
        return;
      }
      if(m==WM_SYSKEYDOWN || m==WM_SYSKEYUP || (m==WM_KEYDOWN && w==VK_F10))return;
    }
    const bool popup = ui.popup();
    if (m == WM_ACTIVATEAPP && !w && popup) ui.close();
    if ((m == WM_KEYDOWN || m == WM_SYSKEYDOWN) &&
        (w == VK_F10 || (m == WM_SYSKEYDOWN && (w == 'G' || w == 'T' || w == 'C' || w == 'V' || w == 'A' || w == 'H')))) {
      const char *page = w == 'T' ? "tools" : w == 'C' ? "controllers" : w == 'V' ? "video" : w == 'A' ? "audio" : w == 'H' ? "help" : "game";
      if (w == VK_F10 && popup) ui.close(); else ui.modal(std::string("menu-") + page);
      return;
    }
    if (m == WM_KEYDOWN && popup && ui.handlePopupKey(w)) return;
  }
  if (surface && surface->context && m == WM_KEYDOWN && w == VK_TAB &&
      !surface->ui.current.empty()) {
    auto &ui = surface->ui;
    auto *root =
        ui.el(ui.popup() ? "game-popup" : !ui.modernPanel.empty() ? "modern-overlay" : "dialog");
    Rml::ElementList controls;
    root->QuerySelectorAll(controls, "button, input, select");
    controls.erase(std::remove_if(controls.begin(), controls.end(),
                                  [](Rml::Element *e) {
                                    return !e->IsVisible(true) ||
                                           e->HasAttribute("disabled");
                                  }),
                   controls.end());
    if (!controls.empty()) {
      auto it = std::find(controls.begin(), controls.end(),
                          surface->context->GetFocusElement());
      const bool back = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
      int i =
          it == controls.end() ? (back ? 0 : -1) : int(it - controls.begin());
      i = (i + (back ? -1 : 1) + int(controls.size())) % int(controls.size());
      controls[i]->Focus(true);
      controls[i]->ScrollIntoView(false);
    }
    return;
  }
  if (surface && surface->context)
    RmlWin32::WindowProcedure(surface->context, surface->ime, surface->window,
                              m, w, l);
}
void FrontendUiVideoApplied(jfg::GraphicsApi api, bool recovered) {
  if (!surface) return;
  auto& ui = surface->ui;
  const char* notice = "The requested graphics API was unavailable. The previous renderer is active.";
  if (recovered) ui.toast(notice);
  if (ui.combined && ui.current == "video" &&
      (recovered || ui.overlayVideo.rendering.graphics_api != api)) {
    ui.overlayVideo.rendering.graphics_api = api;
    if (recovered) ui.overlayVideoNotice = notice;
    ui.modal("video");
  }
}
void FrontendUiPanel(const std::string &name) {
  if (surface) {
    if (name.empty()) {
      if (surface->ui.combined) { surface->ui.overlayBack(); return; }
      if (surface->ui.learning >= 0) {
        surface->ui.learning = -1;
        surface->ui.modal("controllers");
      } else
        surface->ui.close();
    } else if (name == "video" || name == "audio") {
      surface->ui.close();
      surface->ui.action(name);
    } else {
      if (surface->ui.combined) surface->ui.close();
      surface->ui.modal(name == "game" ? "menu-game" : name);
    }
  }
}
void FrontendUiToggleMute() { if(surface && surface->audio)surface->audio->toggleMute();else if (surface && !surface->live) surface->ui.toggleMute(); }
bool FrontendUiCapturing() { if (surface) surface->syncOverlayInput(); return surface && !surface->ui.current.empty(); }

bool FrontendUiModalOpen() { return surface && !surface->ui.current.empty() && !surface->ui.popup(); }
