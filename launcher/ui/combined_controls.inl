// The Start + Back Controls tab shares the desktop editor's saved profiles.
  enum class PadPage { settings, bindings, devices, reset };
  PadPage padPage = PadPage::settings;
  std::optional<bool> padBindingKey;
  std::string padHelpId;
  int padResetRow = 0;
  std::optional<double> captureBackSince;
  bool filterCaptureBack(std::array<bool,27>& active, bool released) {
    if (!combined || padPage!=PadPage::bindings || !released) return false;
    if (active[1]) {
      const double now=overlayClock();
      if (!captureBackSince) captureBackSince=now;
      active[1]=false;
      if (now-*captureBackSince >= 0.6) {
        captureBackSince.reset(); overlayBack(); return true;
      }
    } else if (captureBackSince) {
      captureBackSince.reset(); active[1]=true; // A tap can still be assigned to B.
    }
    return false;
  }
  bool padConnected() const {
    return devices[player] >= 0 && connected[devices[player]];
  }
  bool bindingKeyboard() const {
    if (combined && padPage == PadPage::bindings && padBindingKey) return *padBindingKey;
    return pcKeyboard();
  }
  void resetPadPage() {
    padPage = PadPage::settings;
    captureBackSince.reset();
    padBindingKey.reset();
    padHelpId.clear();
  }
  void showPadHelp(Rml::Element* row) {
    auto* title = el("pad-help-title");
    if (!title || !row || !row->HasAttribute("data-help") || row->GetId() == padHelpId) return;
    padHelpId = row->GetId();
    if (auto* list = el("pad-list")) {
      if (auto* old = list->QuerySelector(".pad-selected")) old->SetClass("pad-selected",false);
      if (row->IsClassSet("setting-range")) row->SetClass("pad-selected",true);
      else if (auto* group = row->Closest(".pad-grid-row")) group->SetClass("pad-selected",true);
    }
    label("pad-help-title", row->GetAttribute<Rml::String>("data-title",""));
    label("pad-help-text", row->GetAttribute<Rml::String>("data-help",""));
  }
  void syncPadHelp() {
    auto* focus = doc->GetContext()->GetFocusElement();
    if (focus && modernPanel.empty()) {
      if (focus->HasAttribute("data-col")) {
        const int column=focus->GetAttribute<int>("data-col",-1);
        if (column==0 || column==1) padBindingKey=column==1;
      }
      auto* row = focus->HasAttribute("data-help") ? focus : focus->Closest("[data-help]");
      if (row) showPadHelp(row);
      else if (!padHelpId.empty()) {
        if (auto* list = el("pad-list"))
          if (auto* old = list->QuerySelector(".pad-selected")) old->SetClass("pad-selected",false);
        padHelpId.clear();
      }
    }
  }
  static bool revealPadFocus(Rml::Element* row) {
    if (!row || !row->Focus(true)) return false;
    Rml::ScrollIntoViewOptions options;
    options.vertical = Rml::ScrollAlignment::Nearest;
    options.behavior = Rml::ScrollBehavior::Instant;
    row->ScrollIntoView(options);
    return true;
  }
  void openPadPage(PadPage page) {
    directionHolds = {};
    const auto previous = padPage;
    padPage = page;
    padBindingKey.reset();
    modal("controllers");
    const char* initial = page == PadPage::bindings ? "pad-pad-0" :
                          page == PadPage::devices ? "pad-device--1" :
                          previous == PadPage::bindings ? "pad-bindings" : "pad-devices";
    std::string restore;
    if (page == PadPage::reset) restore = padConnected() && el("pad-default-gamepad") ? "pad-default-gamepad" : "pad-default-keyboard";
    if (previous == PadPage::reset && page == PadPage::bindings) restore = "pad-reset-" + std::to_string(padResetRow);
    auto* focus = el(restore.empty() ? initial : restore.c_str());
    if (!focus || focus->HasAttribute("disabled")) focus = el("pad-key-0");
    revealPadFocus(focus);
    showPadHelp(focus);
  }
  std::string padButton(const std::string& id, const std::string& title, const std::string& help,
                        const std::string& contents, const std::string& attributes = {}) const {
    return "<button id=\"" + id + "\" data-action=\"" + id + "\" data-title=\"" + escape(title) +
           "\" data-help=\"" + escape(help) + "\" " + attributes + ">" + contents + "</button>";
  }
  std::string padRow(const std::string& id, const std::string& title, const std::string& help,
                     const std::string& value, bool adjustable = false, bool repeat = false) const {
    const std::string arrows = adjustable ? "<span class=\"pad-previous\">&lt;</span>" : "";
    return padButton(id, title, help, "<span class=\"pad-label\">" + escape(title) +
                     "</span><span class=\"pad-value\">" + arrows + "<span>" + escape(value) +
                     "</span><span class=\"pad-next\">&gt;</span></span>",
                     repeat ? "class=\"pad-option\" data-repeat=\"1\"" : "class=\"pad-option\"");
  }
  std::string padOptions(const std::string& change = {}, int delta = 0) {
    auto candidate = modern[player];
    auto original = mappings[player];
    auto& look = candidate.look;
    std::string html;
    auto value = [&](const char* key, const char* name, const char* help, int currentValue, int minimum, int maximum,
                     int step, const std::string& display, bool cycle) {
      const std::string id = std::string("pad-opt-") + key;
      if (change.empty()) html += padRow(id, name, help, display, true, !cycle);
      if (change != id) return currentValue;
      const int next = currentValue + delta * step;
      if (cycle && (next > maximum || next < minimum)) return delta > 0 ? minimum : maximum;
      return std::clamp(next, minimum, maximum);
    };
    auto choice = [&](const char* key, const char* name, const char* help, auto& field,
                      std::initializer_list<const char*> choices) {
      const int currentValue = int(field);
      field = static_cast<std::decay_t<decltype(field)>>(value(key, name, help, currentValue, 0,
        int(choices.size()) - 1, 1, choices.begin()[currentValue], true));
    };
    auto amount = [&](const char* key, const char* name, const char* help, int& field,
                      int minimum, int maximum, int step, bool stickUnits = false) {
      const auto percentage = stickUnits ? (field * 100 + 16383) / 32767 : field;
      field = value(key, name, help, field, minimum, maximum, step, std::to_string(percentage) + "%", false);
    };

    int selected = value("player","Player","Choose the player whose controls you want to edit.",player,0,3,1,
                         "Player " + std::to_string(player + 1),true);
    if (change=="pad-opt-player") { player=selected; loadPcInput(); return {}; }
    if (change.empty()) html += padRow("pad-devices","Input device","Assign a connected controller, keyboard and mouse, or automatic selection to this player.", deviceName(devices[player]));
    choice("style","Control style","Original maps inputs to the N64 controller. Modern uses named gameplay actions and independent aiming.",candidate.enabled,{"Original","Modern"});
    if (change.empty()) html += padRow("pad-bindings","Button bindings","Choose a game action, then select its Gamepad or Keyboard binding to change it.", "Configure");
    const bool keyboard=pcKeyboard();
    if (!keyboard)
      choice("prompts","Button prompts","Choose button names and symbols for this controller.",candidate.glyph_style,{"Automatic","Xbox","PlayStation"});
    if (candidate.enabled) {
      choice("aim","Aim mode","Hold the aim button to aim, or press it once to toggle aiming.",candidate.aim_toggle,{"Hold","Toggle"});
      amount("camera","Camera sensitivity",keyboard ? "Adjust how quickly mouse movement turns the camera." : "Adjust how quickly the look stick turns the camera.",
             keyboard ? look.mouse_sensitivity : look.camera_sensitivity,10,keyboard ? 500 : 300,5);
      amount("aim-speed","Aim sensitivity","Adjust the look speed while aiming.",
             keyboard ? look.mouse_aim_sensitivity : look.aim_sensitivity,10,keyboard ? 500 : 300,5);
      amount("scope","Scoped sensitivity","Adjust the aiming speed while looking through a scope.",
             keyboard ? candidate.mouse_scope_sensitivity : candidate.pad_scope_sensitivity,10,300,5);
      amount("vertical","Vertical sensitivity","Scale vertical look movement relative to horizontal movement.",
             keyboard ? look.mouse_vertical_sensitivity : look.stick_vertical_sensitivity,10,300,5);
      choice("invert-x","Invert horizontal look","Reverse horizontal camera and aiming input.",
             keyboard ? look.mouse_invert_x : look.aim_invert_x,{"Off","On"});
      choice("invert-y","Invert vertical look","Reverse vertical camera and aiming input.",
             keyboard ? look.mouse_invert_y : look.aim_invert_y,{"Off","On"});
      if (keyboard) {
        choice("acceleration","Original mouse acceleration","Use the game's original acceleration for mouse aiming.",candidate.mouse_original_acceleration,{"Off","On"});
      } else {
        choice("stick","Movement stick","Choose which stick moves your character. The other stick controls the camera.",candidate.movement_stick,{"Left","Right"});
        amount("deadzone","Movement dead zone","Ignore small movements near the center of the movement stick.",candidate.movement_deadzone,0,30000,328,true);
        amount("look-deadzone","Look dead zone","Ignore small movements near the center of the look stick.",look.aim_deadzone,0,30000,328,true);
        choice("curve","Response curve","Choose how stick deflection changes turning speed.",look.aim_curve,{"Linear","Quadratic","Cubic"});
        if (devices[player]>=0 && devices[player]<4)
          amount("rumble","Vibration strength","Adjust vibration on the assigned XInput controller.",look.rumble_strength,0,100,5);
        amount("axis","Axis threshold","Choose how far a stick must move to trigger a digital binding.",candidate.axis_threshold,1000,32000,328,true);
        amount("trigger","Trigger threshold","Choose how far a trigger must be pulled to activate its binding.",candidate.trigger_threshold,1000,32000,328,true);
        choice("floyd","Invert Floyd flight","Reverse vertical stick input during Floyd flight.",candidate.pad_floyd_flight_invert_y,{"Off","On"});
      }
      choice("strafe","Movement mode","Choose whether the character strafes or turns toward movement by default.",candidate.free_movement,{"Strafe","Free movement"});
      choice("roll","Automatic roll","Allow sideways movement to roll the character while crouching or crawling.",candidate.automatic_roll,{"Off","On"});
      choice("fade","Combat transparency","Fade the player while aiming or firing.",candidate.combat_transparency,{"Off","On"});
    } else if (!keyboard) {
      choice("stick","Movement stick","Choose the physical stick that drives the original N64 stick.",original.stick,{"Left","Right"});
      amount("deadzone","Stick dead zone","Ignore small movements close to the center of the N64 movement stick.",original.deadzone,0,30000,328,true);
      choice("invert-x","Invert horizontal stick","Reverse the original N64 stick's horizontal axis.",original.invert_x,{"Off","On"});
      choice("invert-y","Invert vertical stick","Reverse the original N64 stick's vertical axis.",original.invert_y,{"Off","On"});
      amount("axis","Axis threshold","Set the deflection needed for an axis mapped to an N64 button.",original.threshold,1000,32000,328,true);
      amount("trigger","Trigger threshold","Set how far a trigger must be pulled for a digital button press.",original.trigger,1000,32000,328,true);
    }
    if (!change.empty()) {
      if (change == "pad-opt-style" || change == "pad-opt-prompts" || modernMode()) saveModern(candidate);
      else { const auto previous=mappings[player]; mappings[player]=original; if(!saveController()) mappings[player]=previous; }
    }
    return html;
  }

  std::string layoutPresetName() const {
    if (pcKeyboard()) {
      for(bool expert : {false,true}) if(pcInput[player].keys==jfg::pc_keyboard_preset(expert).keys) return expert?"Expert":"Normal";
      if(pcInput[player].keys==jfg::PcInputConfig{}.keys) return "Default";
    } else {
      for(bool expert : {false,true}) if(mappings[player].bindings==originalPadPreset(expert)) return expert?"Expert":"Normal";
      if(mappings[player].bindings==jfg::ControllerMapping{}.bindings) return "Default";
    }
    return "Custom";
  }
  std::string padBindingsHtml() const {
    std::string html = padRow("pad-back","Button bindings","Return to the controls settings.", "Back");
    if (!modernMode()) html += padRow("pad-preset","Layout preset","Choose Default, Normal or Expert for the assigned input. Changing a binding makes this layout Custom.",layoutPresetName(),true);
    html += "<div class=\"pad-grid-head\"><span>Action</span><span>Gamepad</span><span>Keyboard</span><span/></div>";
    const bool modernStyle = modernMode();
    const int count = modernStyle ? int(jfg::kModernActionCount) : int(std::size(mappingNames));
    for (int i = 0; i < count; ++i) {
      const std::string number = std::to_string(i);
      const std::string name = modernStyle ? std::string(jfg::kModernActions[i].label) : mappingNames[i];
      const bool hasPad = modernStyle ? jfg::kModernActions[i].gamepad : i < int(mappings[player].bindings.size());
      const int pad = hasPad ? (modernStyle ? modern[player].pad[i] : mappings[player].bindings[i]) : -1;
      const int key = modernStyle ? modern[player].keys[i] : pcInput[player].keys[i];
      html += "<div class=\"pad-grid-row\"><span class=\"pad-grid-name\">" + escape(name) + "</span>";
      auto cell = [&](const std::string& prefix, int column, const std::string& caption, const std::string& help, bool disabled) {
        return padButton(prefix + number,name,help,escape(caption),"class=\"pad-cell\" data-row=\"" + number +
                         "\" data-col=\"" + std::to_string(column) + "\"" + (disabled ? " disabled=\"disabled\"" : ""));
      };
      html += cell("pad-pad-",0,learning==i ? "Listening..." : hasPad ? jfg::modern_pad_name(pad, modernGlyphs()) : "-",
                   "Press A to assign a controller button or axis to " + name + ".",!hasPad || !padConnected());
      html += cell("pad-key-",1,keyLearning==i ? "Listening..." : pcKeyName(key),
                   "Press A, then press the keyboard key or mouse input for " + name + ".",false);
      html += cell("pad-reset-",2,"Reset","Choose which default binding to restore for " + name + ".",false) + "</div>";
    }
    return html;
  }
  std::string padControlsHtml() {
    std::string rows;
    if (padPage == PadPage::settings) {
      rows = padOptions();
      if (modernInvalid[player]) rows += padRow("pad-repair","Restore Modern profile",
        "Back up the unreadable profile before restoring the Modern controls defaults.", "Review");
    } else if (padPage == PadPage::bindings) rows = padBindingsHtml();
    else if (padPage == PadPage::reset) {
      const int i=padResetRow;
      const bool modernStyle=modernMode();
      const std::string name=modernStyle ? std::string(jfg::kModernActions[i].label) : mappingNames[i];
      rows=padRow("pad-back",name,"Return to the binding table without changing this action.","Back");
      if (modernStyle ? jfg::kModernActions[i].gamepad : i<int(mappings[player].bindings.size())) {
        const int def=modernStyle ? jfg::ModernControlsConfig{}.pad[i] : jfg::ControllerMapping{}.bindings[i];
        rows+=padRow("pad-default-gamepad","Restore gamepad binding","Use the default gamepad input for " + name + ".",jfg::modern_pad_name(def,modernGlyphs()));
      }
      const int key=modernStyle ? jfg::ModernControlsConfig{}.keys[i] : jfg::PcInputConfig{}.keys[i];
      rows+=padRow("pad-default-keyboard","Restore keyboard binding","Use the default keyboard or mouse input for " + name + ".",pcKeyName(key));
    }
    else {
      rows = padRow("pad-back","Input device","Return without changing the assignment.", "Back");
      const auto device = [&](int slot, const std::string& name) {
        if (deviceAvailable(slot)) rows += padRow("pad-device-" + std::to_string(slot),name,
          "Assign this input to Player " + std::to_string(player+1) + ".",
          slot==mappings[player].device || (slot>=0 && slot==devices[player]) ? "Selected" : "Assign");
      };
      device(-1,"Automatic"); device(-3,"Keyboard and mouse");
      for (int slot=0;slot<int(connected.size());++slot) if (connected[slot]) device(slot,deviceName(slot));
      device(-2,"Unassigned");
    }
    return settingsColumns(rows);
  }
  std::string settingsColumns(const std::string& rows) {
    padHelpId.clear();
    return "<div class=\"pad-layout\"><div id=\"pad-list\" class=\"pad-list\">" + rows +
      "</div><div class=\"pad-detail\"><div class=\"pad-help\"><div id=\"pad-help-title\" class=\"pad-help-title\"/>"
      "<div id=\"pad-help-text\"/></div></div></div>";
  }
  void padActivate(std::string id, int delta) {
    if (id=="pad-back") { openPadPage(padPage==PadPage::reset ? PadPage::bindings : PadPage::settings); return; }
    if (id=="pad-bindings") { openPadPage(PadPage::bindings); return; }
    if (id=="pad-devices") { discoverDevices(); openPadPage(PadPage::devices); return; }
    if (id=="pad-repair") { modernReturnFocus=id;modernPanel="repair";modernOverlay();return; }
    if (id.starts_with("pad-device-")) {
      if (assignDevice(std::stoi(id.substr(11)))) openPadPage(PadPage::settings);
      return;
    }
    if (id=="pad-preset") {
      const std::string old=layoutPresetName();
      const int index=old=="Default"?0:old=="Normal"?1:old=="Expert"?2:(delta>0?-1:0);
      const int next=(index+delta+3)%3;
      if (pcKeyboard()) {
        const auto previous=pcInput[player].keys;
        pcInput[player].keys=next==0 ? jfg::PcInputConfig{}.keys : jfg::pc_keyboard_preset(next==2).keys;
        if(!savePcInput()) { pcInput[player].keys=previous; return; }
      } else {
        auto previous=mappings[player].bindings;
        mappings[player].bindings=next==0 ? jfg::ControllerMapping{}.bindings : originalPadPreset(next==2);
        if(!saveController()) { mappings[player].bindings=previous; label("dialog-note","Could not save controller settings."); return; }
      }
      modal("controllers");revealPadFocus(el("pad-preset"));return;
    }
    if (id=="pad-default-gamepad" || id=="pad-default-keyboard") {
      const bool keyboard=id=="pad-default-keyboard";
      const int i=padResetRow;
      openPadPage(PadPage::bindings);
      padBindingKey=keyboard;
      modernReturnFocus="pad-reset-"+std::to_string(i);
      if (modernMode()) {
        const jfg::ModernControlsConfig defaults;
        modernBind(i,keyboard ? defaults.keys[i] : defaults.pad[i]);
      } else {
        if (keyboard) {
          const int old=pcInput[player].keys[i];
          pcInput[player].keys[i]=jfg::PcInputConfig{}.keys[i];
          if(!savePcInput()) { pcInput[player].keys[i]=old; return; }
        }
        else {
          const auto old=mappings[player].bindings[i];
          mappings[player].bindings[i]=jfg::ControllerMapping{}.bindings[i];
          if(!saveController()) { mappings[player].bindings[i]=old; label("dialog-note","Could not save controller settings."); return; }
        }
        modal("controllers");
      }
      return;
    }
    if (id.starts_with("pad-opt-")) {
      if (modernInvalid[player] && id=="pad-opt-style") { padActivate("pad-repair",1); return; }
      padOptions(id,delta);
      if (modernPanel.empty()) {
        modal("controllers");
        auto* row=el(id.c_str()); revealPadFocus(row); showPadHelp(row);
      }
      return;
    }
    auto* cell=el(id.c_str());
    if (!cell || !cell->HasAttribute("data-row") || cell->HasAttribute("disabled")) return;
    const int i=cell->GetAttribute<int>("data-row",-1);
    if (i<0 || i >= (modernMode() ? int(jfg::kModernActionCount) : int(std::size(mappingNames)))) return;
    const int column=cell->GetAttribute<int>("data-col",-1);
    if (column==2) { padResetRow=i; openPadPage(PadPage::reset); return; }
    captureBackSince.reset();
    padBindingKey=column==1;
    const bool keyboard=bindingKeyboard();
    modernReturnFocus=id;
    if (modernMode()) modernBeginCapture(i);
    else if (keyboard) {
      keyLearning=i; learning=-1; keyReleased=false;
      keyDeadline=Rml::GetSystemInterface()->GetElapsedTime()+12;
      modal("controllers");label("dialog-note","Release all keys, then press the new input. B or Esc cancels.");
    } else {
      learning=i;keyLearning=-1;learnReleased=false;
      learnDeadline=Rml::GetSystemInterface()->GetElapsedTime()+12;
      modal("controllers");label("dialog-note","Release all controls, then press the new button. Hold B or press Esc to cancel.");
    }
  }
  bool padKey(Rml::Element* focus, WPARAM key) {
    if (!focus || !focus->HasAttribute("data-help")) return false;
    const bool left=key==VK_LEFT, right=key==VK_RIGHT, up=key==VK_UP, down=key==VK_DOWN;
    const auto& id=focus->GetId();
    if ((left || right) && (id.starts_with("pad-opt-") || id=="pad-preset")) { padActivate(id,left?-1:1);return true; }
    if (padPage!=PadPage::bindings || !focus->HasAttribute("data-row") || !(left||right||up||down)) return false;
    const int row=focus->GetAttribute<int>("data-row",0), col=focus->GetAttribute<int>("data-col",0);
    constexpr const char* columns[]{"pad-pad-","pad-key-","pad-reset-"};
    const int count=modernMode()?int(jfg::kModernActionCount):int(std::size(mappingNames));
    for(int nextCol=col+(right?1:left?-1:0), nextRow=row+(down?1:up?-1:0);
        nextCol>=0 && nextCol<3 && nextRow>=0 && nextRow<count;
        nextCol+=(right?1:left?-1:0), nextRow+=(down?1:up?-1:0)) {
      auto* next=el((columns[nextCol]+std::to_string(nextRow)).c_str());
      if (next && !next->HasAttribute("disabled")) {
        if (nextCol!=2) padBindingKey=(nextCol==1);
        revealPadFocus(next); showPadHelp(next);return true;
      }
    }
    if (up) revealPadFocus(el(modernMode()?"pad-back":"pad-preset"));
    else if (down) revealPadFocus(el("overlay-return"));
    return true;
  }
