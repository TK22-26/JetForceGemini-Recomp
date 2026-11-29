// Included inside Ui, which owns the launcher document and its controller polling.
  static constexpr std::array<const char*, 4> overlayTabs{"video", "audio", "controllers", "help"};
  FrontendVideoApply applyOverlayVideo;
  std::function<bool(bool)> applyOriginalBugFixes;
  bool originalBugFixes = true;
  jfg::frontend::VideoDialogSettings overlayVideo{};
  std::string overlayVideoNotice;
  bool combined = false, confirmQuit = false, videoLoaded = false;
  std::array<WORD, jfg::kControllerDeviceCount> overlaySticks{};

  struct DirectionHold {
    WORD direction = 0;
    std::string control;
    double next = 0;
  };
  std::array<DirectionHold, jfg::kControllerDeviceCount> directionHolds{};
  std::function<double()> overlayClock = [] { return Rml::GetSystemInterface()->GetElapsedTime(); };

  WORD repeatDirection(DWORD port, WORD held, WORD pressed, bool enabled) {
    auto& repeat = directionHolds[port];
    const WORD vertical = XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN;
    const WORD horizontal = XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT;
    const WORD direction = held & (vertical | horizontal);
    auto* focus = enabled ? doc->GetContext()->GetFocusElement() : nullptr;
    const bool moving = direction == XINPUT_GAMEPAD_DPAD_UP || direction == XINPUT_GAMEPAD_DPAD_DOWN;
    const bool adjusting = (direction == XINPUT_GAMEPAD_DPAD_LEFT || direction == XINPUT_GAMEPAD_DPAD_RIGHT) &&
      focus && (focus->GetAttribute<Rml::String>("type","") == "range" || focus->HasAttribute("data-repeat"));
    if (!focus || (!moving && !adjusting) || (pressed & ~direction)) {
      repeat = {};
      return 0;
    }
    // Vertical moves select a new row on each tick. Horizontal repeats belong to one setting.
    const std::string control = moving ? std::string{} : focus->GetId();
    const double now = overlayClock();
    if (pressed & direction) {
      repeat = {direction, control, now + 0.32};
    } else if (repeat.direction != direction || repeat.control != control) {
      repeat = {};
    } else if (now >= repeat.next) {
      repeat.next = now + (moving ? 0.14 : 0.055);
      return direction;
    }
    return 0;
  }
  bool overlayCapturing() const {
    return combined && (learning >= 0 || keyLearning >= 0 || modernPanel == "capture");
  }
  void openCombined() {
    el("game-popup")->SetInnerRML(""); // Its command IDs can also occur on About.
    combined = true;
    doc->SetClass("combined-settings", true);
    label("overlay-state", state.playing ? "JET FORCE GEMINI / GAME PAUSED" : "JET FORCE GEMINI");
    label("overlay-return", state.playing ? "Return to game" : "Return to launcher");
    overlayPage("video");
  }
  void overlayPage(const std::string& page) {
    directionHolds = {};
    resetPadPage();
    if (page == "video") {
      const auto settings = jfg::load_video_settings(profile / "video.ini");
      videoLoaded = settings.has_value();
      overlayVideoNotice = videoLoaded ? "" : "Could not read video.ini.";
      if (settings) overlayVideo.rendering = *settings;
      originalBugFixes = jfg::load_original_bug_fixes(profile).value_or(true);
      overlayVideo.fullscreen = state.fullscreen;
      overlayVideo.pause_inactive = state.pauseInactive;
      overlayVideo.window_size = 0;
      overlayVideo.actor_lod = jfg::load_actor_lod(profile).value_or(jfg::ActorLod::original);
      overlayVideo.shadows = jfg::load_shadow_quality(profile).value_or(jfg::ShadowQuality::original);
    } else if (page == "audio") loadAudio();
    else if (page == "controllers") { loadControllers(); loadPcInput(); }
    modal(page);
    auto* body = el("dialog-body");
    body->SetScrollTop(0);
    if (auto* list = el("pad-list")) list->SetScrollTop(0);
    doc->GetContext()->Update();
    focusFirstOption();
  }
  void focusFirstOption() {
    if (auto* body = el("dialog-body")) {
      Rml::ElementList items;
      body->QuerySelectorAll(items, "button, input, select");
      for (auto* item : items) {
        if (item->IsVisible(true) && !item->HasAttribute("disabled") && revealPadFocus(item)) return;
      }
    }
    el("overlay-return")->Focus(true);
  }
  std::string settingsRange(const std::string& id, const std::string& actionId, const std::string& valueId,
                            const std::string& title, const std::string& help, int value, int minimum, int maximum,
                            const std::string& unit) const {
    return "<div id=\"row-" + id + "\" class=\"pad-option setting-range\" data-action=\"select-range\" data-range=\"" + id +
      "\" data-title=\"" + escape(title) + "\" data-help=\"" + escape(help) + "\"><span class=\"pad-label\">" + escape(title) +
      "</span><div class=\"range-control\"><input class=\"volume\" type=\"range\" id=\"" + id + "\" data-action=\"" + actionId +
      "\" aria-label=\"" + escape(title) + "\" min=\"" + std::to_string(minimum) + "\" max=\"" + std::to_string(maximum) +
      "\" value=\"" + std::to_string(value) + "\" step=\"1\"/><span class=\"range-value\" id=\"" + valueId + "\">" +
      std::to_string(value) + unit + "</span></div></div>";
  }
  std::string overlayVideoHtml() {
    if (!videoLoaded) return "<p>Video settings could not be loaded.</p>";
    const auto& v = overlayVideo.rendering;
    std::string rows;
    auto section = [&](const char* title) {
      rows += std::string("<div class=\"setting-heading\">") + title + "</div>";
    };
    auto row = [&](const char* id, const char* title, const std::string& value, const char* help) {
      rows += padRow(std::string("ov-") + id,title,help,value,true);
    };
    const auto on = [](bool value) { return value ? "On" : "Off"; };
    section("Display");
    row("display", "Window mode", overlayVideo.fullscreen ? "Fullscreen" : "Windowed", "Choose a window or borderless fullscreen.");
    if (!overlayVideo.fullscreen) {
      const auto size = jfg::frontend::video_sizes[overlayVideo.window_size];
      row("size", "Window size", overlayVideo.window_size
          ? std::to_string(size[0]) + " x " + std::to_string(size[1]) : "Current", "Choose the size of the game window.");
    }
    row("focus", "Pause when inactive", on(overlayVideo.pause_inactive), "Pause the game when you switch to another window.");

    section("Rendering");
    constexpr const char* apis[]{"Automatic", "Direct3D 12", "Vulkan"};
    row("api", "Graphics API", apis[static_cast<unsigned>(v.graphics_api)], "Switch graphics devices while keeping your place in the game. Automatic selects a compatible renderer.");
    row("vsync", "VSync", on(v.vsync), "Synchronize frames with the display to prevent tearing.");
    constexpr const char* blur[]{"Off", "Reduced", "Original"};
    row("blur", "Motion blur", blur[static_cast<unsigned>(v.blur)], "Choose how much of the original motion trail is visible.");

    section("Frame rate");
    constexpr const char* modes[]{"Original", "Custom", "Unlimited"};
    row("mode", "Frame rate", modes[static_cast<unsigned>(v.mode)], "Use the original frame rate, choose a custom cap, or run uncapped.");
    if (v.mode == jfg::FrameRateMode::custom)
      rows += settingsRange("ov-fps","ov-fps","ov-value-fps","Frame-rate cap","Set the custom frame-rate limit from 60 to 1000 frames per second.",v.fps,60,1000,"");

    section("Enhancements");
    rows += settingsRange("ov-fog","ov-fog","ov-value-fog","Fog strength","At 100% the game uses the original fog. At 0% fog is removed.",v.fog_percent,0,100,"%");
    row("detail", "Actor detail", overlayVideo.actor_lod == jfg::ActorLod::high ? "High" : "Original", "High keeps characters at full detail in the distance.");
    row("shadows", "Shadows", overlayVideo.shadows == jfg::ShadowQuality::enhanced ? "Enhanced" : "Original", "Enhanced uses detailed, animated character shadows.");
    row("weapons", "Controller weapon shortcuts", on(v.weapon_shortcuts), "Show assigned weapons around a D-pad below the ammo panel when using a controller.");
    row("bug-fixes", "Fix native N64 bugs", on(originalBugFixes), "Correct original game bugs in music, cameras, pause screens and visual effects.");
    return settingsColumns(rows);
  }
  std::string overlayAudioHtml() {
    return settingsColumns(settingsRange("master-volume","volume","volume-value","Master volume",
      "Adjust music and sound effects together. Your volume is remembered while muted.",volume,0,100,"%") +
      padRow("action-mute","Mute","Silence the game while keeping the current master volume.",muted ? "On" : "Off",true));
  }
  void changeOverlayVideo(std::string id, int direction, int value = 0) {
    if (!videoLoaded) return;
    if (id == "ov-bug-fixes") {
      if (applyOriginalBugFixes && applyOriginalBugFixes(!originalBugFixes)) {
        originalBugFixes = !originalBugFixes;
        overlayVideoNotice.clear();
      } else overlayVideoNotice = "Could not save the native bug setting.";
      modal("video");
      revealPadFocus(el(id.c_str()));
      return;
    }
    auto next = overlayVideo;
    auto& v = next.rendering;
    const auto cycle = [direction](auto field) {
      return static_cast<decltype(field)>((static_cast<int>(field) + direction + 3) % 3);
    };
    if (id == "ov-display") next.fullscreen = !next.fullscreen;
    else if (id == "ov-size") {
      // These are the same protocol indices and display order as desktop Video Settings.
      constexpr std::array<unsigned, 4> presets{1, 3, 2, 4};
      const auto it = std::find(presets.begin(), presets.end(), next.window_size);
      const int index = it == presets.end() ? (direction > 0 ? -1 : 0) : int(it - presets.begin());
      next.window_size = presets[(index + direction + 4) % 4];
    }
    else if (id == "ov-focus") next.pause_inactive = !next.pause_inactive;
    else if (id == "ov-api") v.graphics_api = cycle(v.graphics_api);
    else if (id == "ov-mode") v.mode = cycle(v.mode);
    else if (id == "ov-vsync") v.vsync = !v.vsync;
    else if (id == "ov-blur") v.blur = cycle(v.blur);
    else if (id == "ov-fog") v.fog_percent = std::clamp(value, 0, 100);
    else if (id == "ov-fps") v.fps = std::clamp(value, 60, 1000);
    else if (id == "ov-detail") next.actor_lod = next.actor_lod == jfg::ActorLod::high ? jfg::ActorLod::original : jfg::ActorLod::high;
    else if (id == "ov-shadows") next.shadows = next.shadows == jfg::ShadowQuality::enhanced ? jfg::ShadowQuality::original : jfg::ShadowQuality::enhanced;
    else if (id == "ov-weapons") v.weapon_shortcuts = !v.weapon_shortcuts;
    else return;
    if (id != "ov-size") next.window_size = 0;
    std::wstring error;
    if (applyOverlayVideo && applyOverlayVideo(next, error)) {
      const auto lastSize = overlayVideo.window_size;
      overlayVideo = next;
      if (id != "ov-size") overlayVideo.window_size = lastSize;
      overlayVideoNotice = u8(error);
      if (id == "ov-fps" || id == "ov-fog") {
        label(("ov-value-" + id.substr(3)).c_str(), id == "ov-fps" ? std::to_string(v.fps) : std::to_string(v.fog_percent) + "%");
        return; // Keep the live slider while the mouse is dragging it.
      }
    } else overlayVideoNotice = error.empty() ? "Could not save video settings." : u8(error);
    modal("video");
    revealPadFocus(el(id.c_str()));
  }
  void overlayConfirm(bool show) {
    directionHolds = {};
    confirmQuit = show;
    el("overlay-confirm")->SetClass("open", show);
    doc->GetContext()->Update();
    el(show ? "overlay-cancel" : "overlay-quit")->Focus(true);
  }
  void overlayBack() {
    if (confirmQuit) overlayConfirm(false);
    else if (!modernPanel.empty()) modernCancel("Cancelled.");
    else if (learning >= 0 || keyLearning >= 0 || devicePicker) {
      learning = keyLearning = -1;
      devicePicker = false;
      modal("controllers");
    } else if (current == "controllers" && padPage != PadPage::settings) {
      openPadPage(padPage==PadPage::reset ? PadPage::bindings : PadPage::settings);
    } else if (auto* select = dynamic_cast<Rml::ElementFormControlSelect*>(doc->GetContext()->GetFocusElement());
             select && select->IsSelectBoxVisible()) select->CancelSelectBox();
    else close();
  }
  bool overlayEvent(Rml::Event& event, const std::string& actionId) {
    const bool click = event.GetType() == "click";
    if (confirmQuit) {
      if (click && actionId == "overlay-cancel") overlayConfirm(false);
      if (click && actionId == "overlay-confirm-quit") { close(); action("quit"); }
      return true;
    }
    if (actionId.starts_with("overlay-")) {
      if (!click) return true;
      if (actionId == "overlay-return") { close(); return true; }
      if (!modernPanel.empty() || devicePicker || overlayCapturing()) return true;
      if (actionId == "overlay-quit") overlayConfirm(true);
      else for (const auto* tab : overlayTabs)
        if (actionId == std::string("overlay-tab-") + tab) { overlayPage(tab); break; }
      return true;
    }
    if (actionId == "select-range" && click) {
      auto* target = event.GetTargetElement();
      auto* row = target->IsClassSet("setting-range") ? target : target->Closest(".setting-range");
      if (row) revealPadFocus(el(row->GetAttribute<Rml::String>("data-range","").c_str()));
      return true;
    }
    if (current == "audio" && actionId == "action-mute") {
      if (click) toggleMute();
      return true;
    }
    if (current == "controllers" && actionId.starts_with("pad-")) {
      if (click && modernPanel.empty() && !overlayCapturing()) {
        auto* target = event.GetTargetElement();
        const bool previous = target && (target->IsClassSet("pad-previous") || target->Closest(".pad-previous"));
        padActivate(actionId, previous ? -1 : 1);
      }
      return true;
    }
    if (actionId.starts_with("menu-")) return true;
    if (!actionId.starts_with("ov-")) return false;
    if (actionId == "ov-fps" || actionId == "ov-fog") {
      if (event.GetType() == "change")
        changeOverlayVideo(actionId, 0, event.GetParameter<int>("value", 0));
    } else if (click) {
      auto* target = event.GetTargetElement();
      const bool previous = target && (target->IsClassSet("pad-previous") || target->Closest(".pad-previous"));
      changeOverlayVideo(actionId, previous ? -1 : 1);
    }
    return true;
  }
  void switchOverlayTab(bool previous) {
    if (confirmQuit || !modernPanel.empty() || devicePicker || overlayCapturing()) return;
    const auto it = std::find(overlayTabs.begin(),overlayTabs.end(),current);
    if (it == overlayTabs.end()) return;
    const auto offset = previous ? overlayTabs.size()-1 : 1;
    overlayPage(overlayTabs[(static_cast<std::size_t>(it-overlayTabs.begin())+offset)%overlayTabs.size()]);
  }
  bool overlayKey(WPARAM key) {
    if (key == VK_ESCAPE) { overlayBack(); return true; }
    if (key == VK_TAB && (GetKeyState(VK_CONTROL) & 0x8000)) {
      switchOverlayTab((GetKeyState(VK_SHIFT) & 0x8000) != 0);
      return true;
    }
    auto* focus = doc->GetContext()->GetFocusElement();
    if (confirmQuit) {
      if (key == VK_RETURN || key == VK_SPACE) {
        if (focus == el("overlay-confirm-quit")) focus->Click(); else el("overlay-cancel")->Click();
      } else if (key == VK_LEFT || key == VK_RIGHT || key == VK_UP || key == VK_DOWN || key == VK_TAB)
        el(focus == el("overlay-cancel") ? "overlay-confirm-quit" : "overlay-cancel")->Focus(true);
      return true;
    }
    const bool direction = key == VK_LEFT || key == VK_RIGHT || key == VK_UP || key == VK_DOWN;
    if (direction && modernPanel.empty() && !devicePicker &&
        (!focus || (!focus->Closest("#dialog-body") && !focus->Closest(".combined-foot")))) {
      focusFirstOption();
      return true;
    }
    if (current == "controllers" && modernPanel.empty() && !devicePicker && padKey(focus, key)) return true;
    const bool range = focus && focus->GetAttribute<Rml::String>("type","") == "range";
    if (key == VK_RETURN) {
      if (range) return true;
      if (focus && focus->GetTagName()=="button" && !focus->HasAttribute("disabled")) focus->Click();
      else modernAdjustSelect(1);
      return true;
    }
    if (key != VK_LEFT && key != VK_RIGHT && key != VK_UP && key != VK_DOWN && key != VK_TAB) return false;
    const bool horizontal = key == VK_LEFT || key == VK_RIGHT;
    const int delta = (key == VK_LEFT || key == VK_UP || (key == VK_TAB && (GetKeyState(VK_SHIFT)&0x8000))) ? -1 : 1;
    if (range && horizontal) {
      auto* slider = static_cast<Rml::ElementFormControlInput*>(focus);
      const int before = std::atoi(slider->GetValue().c_str());
      const int step = slider->GetAttribute<int>("step",1);
      const int next = std::clamp(before+delta*step, slider->GetAttribute<int>("min",0),slider->GetAttribute<int>("max",100));
      // RmlUi's range widget emits change when SetValue updates the value.
      if (next != before) slider->SetValue(std::to_string(next));
    } else if (horizontal && focus && focus->GetId().starts_with("ov-")) changeOverlayVideo(focus->GetId(),delta);
    else if (horizontal && focus && focus->GetId()=="action-mute" && current=="audio") toggleMute();
    else if (horizontal && (!modernPanel.empty() || devicePicker)) {
      if (!modernAdjustSelect(delta)) modernFocusMove(delta);
    } else if (!horizontal || (focus && focus->Closest(".combined-foot"))) modernFocusMove(delta);
    return true;
  }
  bool overlayPad(WORD pressed) {
    if (!pressed) return false;
    if (pressed & XINPUT_GAMEPAD_B) overlayBack();
    else if (pressed & (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER)) {
      switchOverlayTab((pressed & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0);
    } else if (pressed & XINPUT_GAMEPAD_DPAD_UP) overlayKey(VK_UP);
    else if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) overlayKey(VK_DOWN);
    else if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) overlayKey(VK_LEFT);
    else if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) overlayKey(VK_RIGHT);
    else if (pressed & XINPUT_GAMEPAD_A) overlayKey(VK_RETURN);
    return true;
  }
