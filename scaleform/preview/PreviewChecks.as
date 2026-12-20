package
{
    import flash.display.BitmapData;
    import flash.display.DisplayObject;
    import flash.display.DisplayObjectContainer;
    import flash.display.MovieClip;
    import flash.events.Event;
    import flash.events.KeyboardEvent;
    import flash.events.MouseEvent;
    import flash.geom.Matrix;
    import flash.geom.Rectangle;
    import flash.text.Font;
    import flash.text.TextField;
    import flash.ui.Keyboard;
    import flash.utils.ByteArray;
    import flash.utils.getTimer;

    // Opt-in checks against the real movie and vanilla list, using -Pverify=true
    // with the design fixture. No operating-system input or game files are used.
    public final class PreviewChecks
    {
        private var menu:MovieClip;
        private var list:Object;
        private var playbackTab:DisplayObject;
        private var tick:int = 0;
        private var step:int = -1;
        private var setter:Function;
        private var bindingsOnly:Boolean;
        private var captures:Boolean;
        private var requestedScreen:String;
        private var screenCaptured:Boolean;
        private var settleFrom:int;
        private var settleFrames:Boolean;
        private var waitingSince:int;
        private var readyFrames:int = 0;
        private var launcher:Object;
        private var originalRows:Function;
        private var launchState:String = "pending";
        private var originalIssueOpener:Function;
        private var issueOpenCount:int = 0;
        private var issueOpenResult:Boolean = true;
        private var openedIssue:String = "";
        private var copiedIssues:Array = [];
        private var originalIssueCopier:Function;
        private var originalControlMap:Object;
        private var countBeforeSceneBindings:String;
        private var issueButtonRestColor:uint;
        private var panelBridge:Object;
        private var panelRows:Array;
        private var panelGeneration:int = 0;
        private var panelDiagnostics:int = 0;
        private var panelActionRevision:int = 0;
        private var panelActionReads:int = 0;
        private var panelIssueReads:int = 0;
        private var panelDefinitionReads:int = 0;
        private var panelUpdates:Array;
        private var panelWrites:int = 0;
        private var panelActions:int = 0;
        private var panelBaseline:int = 0;
        private var modPageRows:Function;
        private var launchedInterface:String = "";
        private var launchCount:int = 0;
        private var previewBridge:Object;
        private var previewFixtureRows:Array;
        private var previewFixtureRev:int = 0;
        private var visBridge:Object;
        private var visRows:Array;
        private var visUpdates:Array;
        private var visMaster:VisibilityProbe;
        private var visUpdateReads:int = 0;
        private var visDefinitionReads:int = 0;
        private var visInput:int = 0;
        private var visActionRevision:int = 0;
        private var visActionAvailable:Boolean = true;
        private const visInputs:Array = [
            {key:"visLevel", blocked:"0", allowed:"9223372036854775807"},
            {key:"visScale", blocked:0, allowed:1},
            {key:"visTag", blocked:"locked", allowed:""},
            {key:"visBind", blocked:255, allowed:0x73}
        ];
        private var splitHoldStartedAt:int = 0;
        private var splitRatioAfterTap:Number = 0;
        private var splitRatioAfterRelease:Number = 0;

        public function PreviewChecks(movie:MovieClip, bindings:Boolean, screenshots:Boolean, looseThemes:Boolean, screen:String, visibilityRows:Array)
        {
            visRows = visibilityRows;
            bindingsOnly = bindings;
            captures = screenshots;
            requestedScreen = screen;
            waitingSince = getTimer();
            menu = movie;
            if (looseThemes && (!screen || screen.indexOf("appearance-") == 0)) step = -10;
            else if (!looseThemes && !bindingsOnly) step = -5;
            settleFrom = firstVisualStep(screen);
            for (var i:int = 0; i < menu.numChildren; ++i) {
                var child:Object = menu.getChildAt(i);
                if ("selectedIndex" in child && "InitializeEntries" in child) list = child;
            }
            menu.addEventListener(Event.ENTER_FRAME, advance);
        }
        // Seek through earlier pages at assertion speed. From entry to the requested
        // page onward, use the same twelve-frame visual cadence as the full gallery.
        // A new or unrecognized name conservatively uses that cadence from startup.
        private function firstVisualStep(screen:String):int
        {
            if (screen.indexOf("keybindings") == 0) return 34;
            if (screen == "rebind-confirmation") return 106;
            if (screen == "contextual-bindings") return 310;
            if (screen.indexOf("issue") == 0) return 53;
            if (screen.indexOf("profile") == 0) return 320;
            if (screen.indexOf("setting-preview") == 0) return 370;
            if (screen.indexOf("home") == 0) return 54;
            if (screen == "action-confirmation" || screen == "mixed-controls") return 71;
            if (screen == "native-controls" || screen == "numeric-input") return 200;
            if (screen == "mod-page-interfaces") return 222;
            if (screen.indexOf("key-") == 0) return 10;
            return step;
        }
        private function require(value:Boolean, message:String):void
        {
            if (!value) throw new Error(message);
            trace("[verify] OK " + message);
        }
        private function userEvent(name:String):void
        {
            Object(menu).ProcessUserEvent(name, true); Object(menu).ProcessUserEvent(name, false);
        }
        private function homeDetail():Object { return Object(findNamed(menu,"homeDetails")).detail; }
        private function navFocused():Boolean { return Object(findNamed(menu,"navigation")).focused; }
        // A mod's groups share one list under headers, so rows are found by key.
        private function indexOf(key:String):int
        {
            for (var i:int = 0; i < list.entryCount; ++i) if (list.GetDataForEntry(i).row.key == key) return i;
            return -1;
        }
        private function searchField():TextField { return DisplayObjectContainer(findNamed(menu,"bindingSearch")).getChildAt(0) as TextField; }
        private function key(code:uint):void
        {
            list.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, code));
        }
        private function advance(event:Event):void
        {
            // Ruffle can skip render broadcasts when its verification window is hidden.
            // Vanilla buttons apply their queued control-map and glyph changes on RENDER.
            menu.stage.dispatchEvent(new Event(Event.RENDER));
            if (captures && step == settleFrom) settleFrames = true;
            if (settleFrames && ++tick % 12) return;
            try {
                if (!readyForStep()) {
                    if (getTimer() - waitingSince > 2000) throw new Error("step " + step + " did not become ready");
                    readyFrames = 0; return;
                }
                // Allow the menu's activation-frame guard and list rendering to
                // finish before the next synthetic input event.
                if (!settleFrames && ++readyFrames < 2) return;
                readyFrames = 0;
                switch (step++) {
                case -10:
                    findNamed(menu,"mod/osfsettings").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    break;
                case -9:
                    var appearanceGroup:DisplayObject = findNamed(menu,"Appearance");
                    require(appearanceGroup != null, "OSF Settings exposes the Appearance group");
                    appearanceGroup.dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    list.selectedIndex = indexOf("@theme");
                    require(list.selectedEntry.row.value == "default" && list.selectedEntry.row.options[0].value == "default",
                        "loose theme installation leaves Default selected and first");
                    userEvent("Accept");
                    break;
                case -8:
                    require(!navFocused(), "Theme stepper owns focus");
                    key(Keyboard.RIGHT);
                    break;
                case -7:
                    var livePalette:Object = menu.loaderInfo.applicationDomain.getDefinition("MenuPalette").active;
                    if (list.selectedEntry.row.options[1].value == "osf.light") {
                        require(list.selectedEntry.row.value == "osf.light" && !navFocused() &&
                            livePalette.background == 0xF5F4EB && livePalette.selectionFill == 0x214F60 &&
                            livePalette.nativeBacking == 0x263B44, "choosing bundled Light repaints the menu and native hint backing");
                        capture("appearance-light");
                        key(Keyboard.RIGHT); step = 301; break;
                    }
                    // A standalone Solar install goes directly from Default to Solar.
                case 301:
                    livePalette = menu.loaderInfo.applicationDomain.getDefinition("MenuPalette").active;
                    require(list.selectedEntry.row.value == "osf.solar" && !navFocused() &&
                        livePalette.selectionFill == 0xFFD258 && livePalette.selectionAccent == 0x824414 &&
                        livePalette.badges[5] == 0xE79979 && livePalette.nativeBacking == -1,
                        "choosing Solar repaints from the loaded file and keeps focus");
                    capture("appearance-solar");
                    userEvent("YButton"); step = -6;
                    break;
                case -6:
                    livePalette = menu.loaderInfo.applicationDomain.getDefinition("MenuPalette").active;
                    require(list.selectedEntry.row.value == "default" && livePalette.background == -1 &&
                        livePalette.badges[5] == 0xA3A8DC, "reset restores the game gradient and original badges");
                    capture("appearance-default");
                    finish(); return;
                case -5:
                    findNamed(menu,"mod/osfsettings").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    findNamed(menu,"Appearance").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    break;
                case -4:
                    require(list.selectedEntry.row.key == "@theme" && list.selectedEntry.row.options.length == 1 &&
                        list.selectedEntry.row.editable && Object(menu).BGSCodeObj.getAppearance().preferenceError,
                        "the sidebar exposes Reset for corrupt preferences with zero installed themes");
                    userEvent("Right"); break;
                case -3:
                    userEvent("YButton"); break;
                case -2:
                    require(!Object(menu).BGSCodeObj.getAppearance().preferenceError && !list.selectedEntry.row.editable,
                        "Reset repairs preferences and returns the stock-only selector to read-only");
                    var paletteType:Class = menu.loaderInfo.applicationDomain.getDefinition("MenuPalette") as Class;
                    var expectedPalette:Object = new paletteType();
                    var resetPalette:Object = Object(paletteType).active;
                    require(resetPalette.background == expectedPalette.background && resetPalette.selectionFill == expectedPalette.selectionFill &&
                        resetPalette.nativeBacking == expectedPalette.nativeBacking, "repairing preferences keeps the stock palette");
                    findNamed(menu,"mods").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case -1:
                    require(Object(menu).startupPhase == "ready" && list != null, "menu ready at root");
                    require(list.entryCount == 3 && list.selectedEntry.row.mod == "design-preview", "Home opens with the settings list selected");
                    require(findNamed(menu, "mods") != null && findNamed(menu, "issues") != null, "both root tabs are reachable");
                    require(navFocused(), "menu opens in the sidebar");
                    if (bindingsOnly) { step = 34; break; }
                    checkLocalization();
                    PreviewGameplayChecks.run(menu, require);
                    capture("all-mods");
                    userEvent("Accept"); step = 233;
                    break;
                case 233:
                    require(!navFocused() && !list.disableInput && menu.stage.focus == list, "Accept enters Home from the sidebar");
                    userEvent("Accept"); step = 0; break;
                case 0:
                    require(Object(menu).startupPhase == "ready" && list != null, "menu ready");
                    requireGlyphs("SELECTED SETTING");
                    requireGlyphs("Auto-advance stages");
                    require(list.entryCount == 19 && list.GetDataForEntry(0).row.type == "section", "the mod's four groups share one list under headers");
                    var contributed:Object = list.GetDataForEntry(indexOf("restoreView")).row;
                    require(contributed.mod == "design-addon" && contributed.page == "design-preview" && contributed.pageTitle == "OSF Animation" &&
                        indexOf("restoreView") == indexOf("smoothTransitions") + 1 &&
                        list.GetDataForEntry(indexOf("restoreView") + 1).row.group == "Camera",
                        "the exported extension control joins its host group before the next heading");
                    var contributedAction:Object = list.GetDataForEntry(indexOf("rescan")).row;
                    require(contributedAction.mod == "design-addon" && contributedAction.page == "design-preview" &&
                        contributedAction.pageTitle == "OSF Animation" && contributedAction.groupSource == "Animation Extras" &&
                        list.GetDataForEntry(indexOf("debug") - 1).row.title == "Advanced (Animation Extras)",
                        "the exported extension action retains its host page and attributed section");
                    require(list.selectedEntry.row.key == "autoAdvance", "first setting selected");
                    require(findInput(menu) == null, "menu has no text input");
                    key(Keyboard.F);
                    require(menu.stage.focus == list && !list.disableInput, "F leaves list input active");
                    playbackTab = findNamed(menu, "Playback");
                    require(playbackTab != null, "playback tab present");
                    capture("default"); userEvent("Accept"); break;
                case 1:
                    require(list.selectedEntry.row.value == false, "toggle saved and reread");
                    require(findNamed(menu, "Playback") == playbackTab, "toggle reuses tabs");
                    capture("changed"); key(Keyboard.B); break;
                case 2:
                    require(list.selectedEntry.row.value == true, "reset restored schema default");
                    require(findNamed(menu, "Playback") == playbackTab, "reset reuses tabs");
                    findNamed(menu, "Camera").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 3:
                    require(list.selectedEntry.row.key == "freeCamera" && list.entryCount == 2 && navFocused(), "a sidebar section lists only its own settings");
                    checkShoulderNavigation(true);
                    userEvent("Right"); step = 114; break;
                case 114:
                    checkShoulderNavigation(false);
                    userEvent("Cancel");
                    require(navFocused(), "Back returns from a browsed section to the sidebar");
                    key(221); step = 4; break;
                case 4:
                    require(list.selectedEntry.row.key == "hotkeys" && list.entryCount == 3, "next page walks to the next section");
                    key(221); break;
                case 5:
                    require(list.selectedEntry.row.key == "debug", "the last section is reachable");
                    key(221); break;
                case 6:
                    require(list.selectedEntry.row.mod != "design-preview" && list.selectedEntry.row.type == "hotkey", "next page continues to the next mod");
                    key(219); break;
                case 7:
                    require(list.selectedEntry.row.key == "autoAdvance", "previous page reopens the mod at its top");
                    userEvent("Accept"); break;
                case 8:
                    require(!navFocused() && !list.disableInput, "Accept enters the page");
                    userEvent("Cancel"); break;
                case 9:
                    require(!navFocused() && list.selectedEntry.row.key == "autoAdvance", "Done ends panel editing without leaving the page");
                    userEvent("Cancel"); step = 115; break;
                case 115:
                    require(navFocused() && list.selectedEntry.row.key == "autoAdvance", "Back returns to the sidebar and keeps the page");
                    userEvent("Accept"); list.selectedIndex = indexOf("restoreView"); step = 10; break;
                case 10:
                    require(list.selectedEntry.row.key == "restoreView", "last row reachable");
                    checkPaletteSwitch();
                    capture("last-row");
                    setter = Object(menu).BGSCodeObj.setBool;
                    Object(menu).BGSCodeObj.setBool = function(mod:String, key:String, value:Boolean):Object {
                        return {ok:false, error:"Could not save this setting. Your previous value is unchanged."};
                    };
                    userEvent("Accept"); break;
                case 11:
                    require(list.selectedEntry.row.value == true, "save failure preserves previous value");
                    Object(menu).BGSCodeObj.setBool = setter;
                    findNamed(menu, "Controls").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 12:
                    userEvent("Right"); list.selectedIndex = indexOf("toggleKey"); step = 116; break;
                case 116:
                    require(!list.disableInput && Object(menu).BGSCodeObj.pollKeyCapture().state != "waiting",
                        "entering a panel with a binding selected does not start capture");
                    userEvent("Accept"); step = 13; break;
                case 13:
                    require(list.disableInput && Object(menu).BGSCodeObj.pollKeyCapture().state == "waiting", "key capture disables list input");
                    capture("key-waiting");
                    Object(menu).BGSCodeObj.previewKey(116, true); break;
                case 14:
                    userEvent("Accept");
                    require(list.selectedEntry.row.value == 115, "held candidate cannot be confirmed");
                    findNamed(menu, "Camera").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    require(list.selectedEntry.row.key == "toggleKey", "capture blocks tab changes");
                    userEvent("RShoulder"); userEvent("LShoulder");
                    require(list.selectedEntry.row.key == "toggleKey" && list.disableInput, "capture blocks shoulder page changes");
                    Object(menu).BGSCodeObj.previewKey(116, false); break;
                case 15:
                    capture("key-saved"); break;
                case 16:
                    require(list.selectedEntry.row.value == 116 && !list.disableInput, "confirmed key saved and list input restored");
                    userEvent("YButton"); break;
                case 17:
                    require(list.selectedEntry.row.value == 115, "key reset restores default");
                    userEvent("XButton"); break;
                case 18:
                    require(list.selectedEntry.row.value == 255, "optional key can be cleared");
                    capture("key-unbound"); userEvent("YButton"); break;
                case 19:
                    list.selectedIndex = indexOf("advanceKey"); userEvent("XButton");
                    require(list.selectedEntry.row.value == 13, "required key cannot be cleared");
                    userEvent("Accept"); break;
                case 20:
                    Object(menu).BGSCodeObj.previewKey(9, true); break;
                case 21:
                    require(Object(menu).BGSCodeObj.pollKeyCapture().name == "Tab" && list.disableInput, "Tab is captured instead of navigating back");
                    Object(menu).BGSCodeObj.previewKey(27, true);
                    Object(menu).BGSCodeObj.previewKey(27, false); break;
                case 22:
                    require(list.selectedEntry.row.value == 13 && !list.disableInput, "Escape preserves previous binding");
                    list.selectedIndex = indexOf("toggleKey"); userEvent("Accept"); break;
                case 23:
                    Object(menu).BGSCodeObj.previewKey(13, true);
                    Object(menu).BGSCodeObj.previewKey(13, true); break;
                case 24:
                    require(list.selectedEntry.row.value == 115 && list.disableInput, "held Enter does not save itself");
                    setter = Object(menu).BGSCodeObj.setKey;
                    Object(menu).BGSCodeObj.setKey = function(mod:String, key:String, value:Number):Object {
                        return {ok:false, error:"Could not save this setting. Your previous value is unchanged."};
                    };
                    Object(menu).BGSCodeObj.previewKey(13, false); break;
                case 25: break;
                case 26:
                    require(list.selectedEntry.row.value == 115 && list.disableInput, "failed key save preserves binding and candidate");
                    capture("key-save-failed");
                    Object(menu).BGSCodeObj.setKey = setter;
                    userEvent("Accept"); break;
                case 27:
                    require(list.selectedEntry.row.value == 13 && !list.disableInput, "failed key save can be retried");
                    userEvent("Accept"); break;
                case 28:
                    Object(menu).BGSCodeObj.previewKey(32, true);
                    Object(menu).BGSCodeObj.previewKey(32, false); break;
                case 29: break;
                case 30:
                    require(list.selectedEntry.row.value == 32 && list.selectedEntry.row.valueName == "Space",
                        "Space keeps its virtual-key identity and display label");
                    userEvent("Accept"); break;
                case 31:
                    Object(menu).BGSCodeObj.previewKey(179, true);
                    Object(menu).BGSCodeObj.previewKey(179, false); break;
                case 32: break;
                case 33:
                    require(list.selectedEntry.row.value == 179 && list.selectedEntry.row.valueName == "Key 0xB3",
                        "unlisted key stays bindable with a fallback display label");
                    capture("key-fallback");
                    userEvent("Cancel"); break;
                case 34:
                    findNamed(menu,"bindings").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    step = bindingsOnly ? 35 : 230; break;
                case 230:
                    require(indexOf("preview/photo") >= 0, "registered optional hotkey appears in Keybindings");
                    var optionalSearch:TextField = searchField();
                    menu.stage.focus = optionalSearch;
                    optionalSearch.text = "photo capture";
                    optionalSearch.dispatchEvent(new Event(Event.CHANGE));
                    require(list.entryCount == 1 && list.selectedEntry.row.action == "preview/photo", "search isolates the optional hotkey");
                    Object(menu).BGSCodeObj.previewOptionalHost(false); break;
                case 231:
                    require(list.entryCount == 0 && indexOf("preview/photo") < 0 && menu.stage.focus == searchField() &&
                        searchField().text == "photo capture", "removing the optional host clears search results without interrupting typing");
                    var joinedBindings:Array = Object(findNamed(menu,"keybindingsPage")).rows;
                    require(joinedBindings.length == 40 && !joinedBindings.some(function(row:Object, index:int, source:Array):Boolean {
                        return row.action == "preview/photo";
                    }), "an open Keybindings page drops the dormant hotkey from all sources");
                    Object(menu).BGSCodeObj.previewOptionalHost(true); break;
                case 232:
                    require(list.entryCount == 1 && list.GetDataForEntry(indexOf("preview/photo")).row.mod == "camera" &&
                        menu.stage.focus == searchField() && searchField().text == "photo capture",
                        "registering the optional host restores its search result and owner without losing the query or focus");
                    searchField().text = ""; searchField().dispatchEvent(new Event(Event.CHANGE));
                    searchField().dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER));
                    findNamed(menu,"bindings").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    step = 35; break;
                case 35:
                    require(list.entryCount == 41,"MainGameplay rows include both sources, unbound actions and hidden reservations");
                    require(list.selectedEntry.row.action == "Jump","binding results start at the first native action");
                    require(!findNamed(menu,"clearBindingFilters").visible && !findNamed(menu,"bindingKeyFilter").visible,"filter controls stay hidden without a filter");
                    capture("keybindings");
                    var keyboardStyle:Object = menu.loaderInfo.applicationDomain.getDefinition("MenuStyle");
                    var keyboardType:Object = menu.loaderInfo.applicationDomain.getDefinition("KeyboardMap");
                    capture("keybindings-keyboard",new Rectangle(keyboardStyle.LEFT,keyboardStyle.SECTION_TOP,23 * keyboardType.KEY_WIDTH,keyboardType.HEIGHT),1);
                    capture("keybindings-legend",new Rectangle(keyboardStyle.LEFT + 15.5 * keyboardType.KEY_WIDTH,
                        keyboardStyle.SECTION_TOP,7.5 * keyboardType.KEY_WIDTH,keyboardType.HEIGHT),2);
                    var firstSearch:TextField = searchField();
                    menu.stage.focus = firstSearch;
                    firstSearch.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN,true));
                    require(menu.stage.focus == firstSearch,"first search click retains input focus when leaving the sidebar");
                    if (bindingsOnly) { finish(); return; }
                    firstSearch.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP,true,true,0,Keyboard.ENTER));
                    findNamed(menu,"key_77").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 36:
                    require(list.entryCount == 3,"key filter includes plain and chord bindings");
                    require(findNamed(menu,"bindingKeyFilter").visible && findNamed(menu,"clearBindingFilters").visible,"key filter shows its chip and clear control");
                    findNamed(menu,"key_77").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 37:
                    require(list.entryCount == 41 && !findNamed(menu,"clearBindingFilters").visible,"clicking selected key clears the filter");
                    findNamed(menu,"key_162").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 38:
                    require(list.entryCount == 1 && list.selectedEntry.row.action == "preview/chord","modifier filter finds chord");
                    capture("keybindings-chord");
                    findNamed(menu,"bindingKeyFilter").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    require(list.entryCount == 41 && !findNamed(menu,"bindingKeyFilter").visible,"key chip clears the key filter");
                    var search:TextField = searchField();
                    menu.stage.focus = search;
                    search.text = "alternate"; search.dispatchEvent(new Event(Event.CHANGE)); break;
                case 39:
                    require(list.entryCount == 1,"two slots of one action appear once");
                    require(menu.stage.focus == searchField(),"filter refresh preserves search focus");
                    key(221); key(Keyboard.B); key(Keyboard.X); userEvent("Accept"); userEvent("RShoulder");
                    require(list.entryCount == 1 && list.selectedEntry.row.action == "preview/alternate","search suppresses native and raw shortcuts");
                    var input:TextField = searchField();
                    var originalTextInput:Function = Object(menu).BGSCodeObj.textInput;
                    var textInputEnabled:Boolean = true;
                    Object(menu).BGSCodeObj.textInput = function(enabled:Boolean):void {
                        textInputEnabled = enabled; originalTextInput(enabled);
                    };
                    try {
                        // This proves Flash cleanup when the event is delivered;
                        // Windows focus-event delivery needs separate game evidence.
                        menu.stage.dispatchEvent(new Event(Event.DEACTIVATE));
                        require(menu.stage.focus == list && !textInputEnabled,
                            "Flash deactivation leaves search and releases native text input");
                        require(searchField().text == "alternate" && list.entryCount == 1 && findNamed(menu,"bindings") != null,
                            "Flash deactivation preserves the search query and page");
                    } finally { Object(menu).BGSCodeObj.textInput = originalTextInput; }
                    menu.stage.focus = input;
                    input.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN,true,true,0,Keyboard.ENTER));
                    input.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP,true,true,0,Keyboard.ENTER));
                    require(menu.stage.focus == list,"Enter returns focus to results"); break;
                case 40:
                    userEvent("Right");
                    capture("keybindings-alternate");
                    var query:TextField = searchField();
                    menu.stage.focus = query; query.text = "zzzz-no-match"; query.dispatchEvent(new Event(Event.CHANGE)); break;
                case 41:
                    require(list.entryCount == 0,"combined search has explicit empty results");
                    capture("keybindings-empty");
                    var focused:TextField = searchField();
                    focused.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN,true,true,0,Keyboard.ENTER));
                    focused.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP,true,true,0,Keyboard.ENTER));
                    require(menu.stage.focus == list && findNamed(menu,"bindings") != null,"Enter leaves empty search without closing menu");
                    findNamed(menu,"clearBindingFilters").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 42:
                    findNamed(menu,"bindingSource").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 43:
                    require(list.entryCount == 8 && Object(findNamed(menu,"keybindingsPage")).filtered().every(
                        function(row:Object, index:int, rows:Array):Boolean { return Boolean(row.mod); }),
                        "All Mods includes bindings from every registered mod and excludes game and reserved rows");
                    findNamed(menu,"bindingSource").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    require(list.entryCount == 33,"Game source filter includes reserved bindings");
                    var mouse:TextField = searchField();
                    mouse.text = "mouse"; mouse.dispatchEvent(new Event(Event.CHANGE)); break;
                case 44:
                    require(list.entryCount == 1 && list.selectedEntry.row.action == "Attack","mouse button zero is bound and searchable");
                    capture("keybindings-mouse");
                    findNamed(menu,"clearBindingFilters").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 45:
                    list.selectedIndex = list.entryCount - 1;
                    list.scrollPosition = list.maxScrollPosition; break;
                case 46:
                    require(list.selectedEntry.row.action == "CameraPath" && list.selectedEntry.row.reserved &&
                        !list.selectedEntry.row.editable && list.selectedEntry.row.value == "F12","hidden F12 owner is reachable and read only");
                    capture("keybindings-scroll");
                    checkBindingPolicy();
                    setter = Object(menu).BGSCodeObj.pollBindings;
                    Object(menu).BGSCodeObj.pollBindings = function():Object {
                        var old:Object = setter(); return {generation:old.generation - 1,state:"ready",records:old.records};
                    };
                    findNamed(menu,"bindings").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 47:
                    require(list.entryCount == 0,"stale snapshot cannot populate a new request");
                    Object(menu).BGSCodeObj.pollBindings = setter; break;
                case 48:
                    require(list.entryCount == 41,"current snapshot replaces loading state");
                    searchField().text = "intentionally long"; searchField().dispatchEvent(new Event(Event.CHANGE)); break;
                case 49:
                    require(list.entryCount == 1 && list.selectedEntry.row.action == "preview/long","long labels remain selectable with both native slots");
                    capture("keybindings-long-label");
                    findNamed(menu,"bindingSource").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    require(list.entryCount == 1 && list.selectedEntry.row.mod == "navigation", "All Mods combines with search");
                    findNamed(menu,"bindingSource").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    findNamed(menu,"bindingSource").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 50:
                    require(list.entryCount == 1 && list.selectedEntry.row.mod == "navigation","individual mod filter combines with search");
                    findNamed(menu,"clearBindingFilters").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    searchField().text = "unbound action"; searchField().dispatchEvent(new Event(Event.CHANGE)); break;
                case 51:
                    var unbound:Object = null;
                    for (var index:int = 0; index < list.entryCount; ++index) {
                        if (list.GetDataForEntry(index).row.action == "preview/unbound") {
                            unbound = list.GetDataForEntry(index).row; list.selectedIndex = index; break;
                        }
                    }
                    require(unbound && unbound.editable && unbound.records[0].key == 255,"unbound native action remains editable");
                    capture("keybindings-unbound");
                    searchField().text = "media"; searchField().dispatchEvent(new Event(Event.CHANGE)); break;
                case 52:
                    require(list.entryCount == 1 && list.selectedEntry.row.records[0].key == 179,"unsupported diagram key remains searchable and editable");
                    capture("keybindings-unsupported");
                    findNamed(menu,"clearBindingFilters").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    list.selectedIndex = indexOf("Jump");
                    userEvent("Right");
                    Object(menu).BGSCodeObj.previewGamepad(true); step = 100; break;
                case 100:
                    require(list.entryCount == 40 && list.selectedEntry.row.action == "Jump", "controller publication preserves the selected action");
                    require(list.selectedEntry.row.records.length == 1 && list.selectedEntry.row.records[0].device == 2,
                        "controller rows exclude keyboard and mouse records from mixed snapshots");
                    require(!findNamed(menu,"key_77").parent.visible, "controller display hides the keyboard");
                    var nativeHost:DisplayObjectContainer = list.FindClipForEntry(list.selectedIndex) as DisplayObjectContainer;
                    var primary:DisplayObject = findNamed(nativeHost,"MainBinding_mc");
                    require(!findNamed(nativeHost,"AltBinding_mc").visible && Object(primary.parent).activePriority == 0,
                        "controller display hides Alternate and selects Primary");
                    require(Object(primary).Icon_mc.Icon_tf.text == "A" && Object(primary).Icon_mc.Icon_tf.visible,
                        "native controller row renders the A glyph");
                    capture("keybindings-controller");
                    list.selectedIndex = indexOf("preview/chord"); break;
                case 101:
                    capture("keybindings-controller-chord");
                    searchField().text = "shoulder"; searchField().dispatchEvent(new Event(Event.CHANGE));
                    Object(menu).BGSCodeObj.previewGamepad(false); step = 103; break;
                case 103:
                    require(searchField().text == "shoulder" && !findNamed(menu,"bindingKeyFilter").visible,
                        "device switch retains search and clears controller button filter");
                    findNamed(menu,"clearBindingFilters").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 104:
                    require(list.entryCount == 41 && findNamed(menu,"key_77").parent.visible,
                        "keyboard display and all rows return after switching devices");
                    require(findNamed(list.FindClipForEntry(list.selectedIndex),"AltBinding_mc").visible,
                        "keyboard publication restores Alternate");
                    Object(menu).BGSCodeObj.previewGamepad(true); break;
                case 105:
                    list.selectedIndex = indexOf("Jump");
                    Object(menu).BGSCodeObj.previewAllowNativeCapture(true);
                    userEvent("Accept");
                    Object(menu).BGSCodeObj.previewGamepad(false, true); break;
                case 106:
                    require(Object(findNamed(menu,"keybindingsPage")).gamepad && list.disableInput,
                        "device publication is deferred while native capture owns input");
                    // Publish a real confirmation payload while the native remap receiver owns input.
                    var manager:Object = menu.loaderInfo.applicationDomain.getDefinition("Shared.AS3.Data.BSUIDataManager");
                    var confirmation:Object = manager.GetDataFromClient("RemapConfirmationData");
                    confirmation.data.sContextName = "MainGameplay";
                    confirmation.data.sUserEvent = "Jump";
                    confirmation.data.InUseBinding = {aPCKeyName:["F10"], aButtonName:[]};
                    confirmation.SetReady(true); confirmation.DispatchChange();
                    step = 300; break;
                case 300:
                    var dialog:Object = null;
                    for (var i:int = 0; i < menu.numChildren; ++i) {
                        var child:Object = menu.getChildAt(i);
                        if ("ControlInfo_mc" in child && "PopulateButtonBar" in child) dialog = child;
                    }
                    require(dialog && dialog.visible && dialog.active, "native rebind confirmation is visible");
                    capture("rebind-confirmation");
                    Object(menu).BGSCodeObj.previewRebind("Jump", 121, "F10"); step = 107; break;
                case 107:
                    require(Object(findNamed(menu,"keybindingsPage")).gamepad && list.disableInput,
                        "device publication remains deferred until native save completes");
                    require(Object(menu).BGSCodeObj.previewControlsSaved() == 1,
                        "repeated validation and batched save completion issue only one save"); break;
                case 108:
                    require(!list.disableInput && !Object(findNamed(menu,"keybindingsPage")).gamepad,
                        "save completion applies the pending device publication");
                    require(list.selectedEntry.row.value == "F10" && list.selectedEntry.row.records.length == 1 &&
                        list.selectedEntry.row.records[0].key == 121,
                        "saved binding replaces its label and excludes the old unbound-slot key");
                    primary = findNamed(list.FindClipForEntry(list.selectedIndex),"MainBinding_mc");
                    require(Object(primary).PCKey_mc.PCKey_tf.text.indexOf("F10") >= 0,
                        "native binding cell redraws the saved key without reopening the page");
                    Object(menu).BGSCodeObj.previewAllowNativeCapture(false);
                    countBeforeSceneBindings = animationModCount();
                    require(countBeforeSceneBindings != "", "the Animation mod count is visible before contextual bindings are added");
                    Object(menu).BGSCodeObj.previewSceneBindings(true);
                    searchField().text = "OSF Animation"; searchField().dispatchEvent(new Event(Event.CHANGE));
                    step = 310; break;
                case 310:
                    require(list.entryCount == 3, "context actions use one row each");
                    findNamed(menu,"bindingSource").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    require(list.entryCount == 3, "All Mods includes contextual actions");
                    list.selectedIndex = indexOf("speedUp"); break;
                case 311:
                    var sceneRow:Object = list.selectedEntry.row;
                    require(sceneRow.records.length == 2 && sceneRow.sourceLine == "OSF Animation · Scene playback" &&
                        sceneRow.alternate == "=", "speed row pairs saved keys and names its context");
                    var sceneHost:DisplayObjectContainer = list.FindClipForEntry(list.selectedIndex) as DisplayObjectContainer;
                    var altCell:DisplayObject = findNamed(sceneHost,"AltBinding_mc");
                    require(altCell.visible, "context alternate is visible");
                    capture("contextual-bindings");
                    altCell.dispatchEvent(new MouseEvent(MouseEvent.CLICK, true)); break;
                case 312:
                    require(Object(menu).BGSCodeObj.pollKeyCapture().state == "waiting", "alternate click opens contextual capture");
                    Object(menu).BGSCodeObj.previewKey(78,true); Object(menu).BGSCodeObj.previewKey(78,false); break;
                case 313:
                    require(list.selectedEntry.row.slots[1].value == 78 && list.selectedEntry.row.slots[0].value == 107,
                        "captured alternate changes independently and keeps the selected action");
                    key(Keyboard.X); break;
                case 314:
                    require(list.selectedEntry.row.slots[1].value == 255 && list.selectedEntry.row.value == 107, "clear targets the selected slot");
                    key(Keyboard.B); break;
                case 315:
                    require(list.selectedEntry.row.slots[1].value == 187, "reset restores the alternate default");
                    Object(menu).BGSCodeObj.previewGamepad(true); break;
                case 316:
                    var padHost:DisplayObjectContainer = list.FindClipForEntry(list.selectedIndex) as DisplayObjectContainer;
                    require(list.selectedEntry.row.slots[1].value == 128 && findNamed(padHost,"AltBinding_mc").visible,
                        "controller contextual alternate remains available on a single-slot native page");
                    userEvent("Right"); userEvent("Accept"); break;
                case 317:
                    require(Object(menu).BGSCodeObj.pollKeyCapture().state == "waiting" &&
                        Object(menu).BGSCodeObj.pollKeyCapture().setting == "speedUp.alternate.gamepad",
                        "controller navigation can select and edit a contextual alternate");
                    Object(menu).BGSCodeObj.previewKey(27,true); Object(menu).BGSCodeObj.previewKey(27,false); break;
                case 318:
                    Object(menu).BGSCodeObj.previewSceneBindings(false);
                    Object(menu).BGSCodeObj.previewGamepad(false);
                    findNamed(menu,"issues").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); step = 53; break;
                case 53:
                    var issueCount:int = Object(menu).BGSCodeObj.getIssues().length;
                    require(issueCount > 0 && list.entryCount == issueCount, "all fixture reports appear on the issues page");
                    checkIssueVersions();
                    var errorCount:int = 0;
                    for each (var report:Object in Object(menu).BGSCodeObj.getIssues()) if (report.severity == "ERROR") ++errorCount;
                    requireGlyphs(menu.loaderInfo.applicationDomain.getDefinition("Localization").text("issues.error") + "  " + errorCount);
                    userEvent("Right");
                    capture("issues");
                    originalIssueOpener = Object(menu).BGSCodeObj.openIssueModPage;
                    Object(menu).BGSCodeObj.openIssueModPage = function(mod:String, id:String):Boolean {
                        ++issueOpenCount; openedIssue = mod + "/" + id; return issueOpenResult;
                    };
                    for (var issueIndex:int = 0; issueIndex < list.entryCount; ++issueIndex)
                        if (list.GetDataForEntry(issueIndex).row.id == "dependency:osfui") list.selectedIndex = issueIndex;
                    require(list.selectedEntry.row.nexusModId == 17711, "dependency warning retains its mod page destination");
                    step = 109; break;
                case 109:
                    require(issueOpenCount == 0, "selecting a dependency warning does not open the browser");
                    require(findNamed(menu,"issueModPage") != null &&
                        findText(menu, menu.loaderInfo.applicationDomain.getDefinition("Localization").text("issues.installedVersion") + "  2.0.0") != null &&
                        findText(menu, "OSF Animation, Navigation Tools") != null,
                        "a version gap with a mod page names the affected mods, the installed version and a prominent mod page button");
                    var issueButton:DisplayObject = findNamed(menu,"issueModPage");
                    var issueHint:Object = findNamed(menu,"issueConfirmHint");
                    require(issueHint.visible && issueHint.PCButton_mc.ButtonInstance_mc.PCButton_tf.text == "E",
                        "detail button shows the native keyboard Accept binding");
                    issueButtonRestColor = buttonFill(issueButton);
                    issueButton.dispatchEvent(new MouseEvent(MouseEvent.ROLL_OVER));
                    require(buttonFill(issueButton) != issueButtonRestColor, "detail button has visible hover feedback");
                    capture("issue-mod-page-hover");
                    issueButton.dispatchEvent(new MouseEvent(MouseEvent.ROLL_OUT));
                    require(buttonFill(issueButton) == issueButtonRestColor, "hover feedback clears when the pointer leaves");
                    userEvent("Cancel");
                    require(!issueHint.visible, "detail Accept hint hides while the sidebar owns confirmation");
                    userEvent("Right");
                    require(issueHint.visible && issueOpenCount == 0, "entering the issue shows its hint without opening a page");
                    issueControlMap(1,"Xenon_A"); step = 120; break;
                case 120:
                    issueHint = findNamed(menu,"issueConfirmHint");
                    var expectedGlyph:String = Object(menu.loaderInfo.applicationDomain.getDefinition("Shared.GlobalFunc")).NameToTextMap["Xenon_A"];
                    require(issueHint.ConsoleButton_mc.ButtonInstance_mc.visible &&
                        issueHint.ConsoleButton_mc.ButtonInstance_mc.ConsoleButton_tf.text == expectedGlyph &&
                        !issueHint.PCButton_mc.ButtonInstance_mc.visible,
                        "detail button follows the native controller Accept glyph on device switch");
                    capture("issue-mod-page-controller");
                    Object(menu).ProcessUserEvent("Accept",true); break;
                case 121:
                    require(issueOpenCount == 0 && buttonFill(findNamed(menu,"issueModPage")) != issueButtonRestColor,
                        "holding controller Accept shows pressed feedback without an early browser launch");
                    capture("issue-mod-page-pressed");
                    Object(menu).ProcessUserEvent("Accept",false);
                    issueControlMap(0,"F8"); break;
                case 122:
                    issueHint = findNamed(menu,"issueConfirmHint");
                    require(issueHint.PCButton_mc.ButtonInstance_mc.visible &&
                        issueHint.PCButton_mc.ButtonInstance_mc.PCButton_tf.text == "F8",
                        "detail button follows a rebound keyboard Accept key");
                    issueControlMap(-1,""); step = 110; break;
                case 110:
                    require(issueOpenCount == 1 && openedIssue == "osfsettings/dependency:osfui",
                        "Open mod page sends the selected issue identity exactly once");
                    require(findText(menu, menu.loaderInfo.applicationDomain.getDefinition("Localization").text("issues.modPageOpened")) != null,
                        "successful mod page opening displays feedback");
                    capture("issue-mod-page-opened");
                    issueOpenResult = false; userEvent("Accept"); break;
                case 111:
                    require(issueOpenCount == 2 && findText(menu, menu.loaderInfo.applicationDomain.getDefinition("Localization").text("errors.openModPage")) != null,
                        "failed mod page opening displays an error and permits retry");
                    capture("issue-mod-page-failed");
                    issueOpenResult = true;
                    var modPage:DisplayObject = findNamed(menu,"issueModPage");
                    modPage.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(issueOpenCount == 3 && openedIssue == "osfsettings/dependency:osfui",
                        "the detail mod page button opens on press even when GFx drops the click");
                    modPage.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true));
                    modPage.dispatchEvent(new MouseEvent(MouseEvent.CLICK, true));
                    require(issueOpenCount == 3, "a full detail button click does not open a second browser page");
                    modPage.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(issueOpenCount == 4, "a new detail button press can open the page again");
                    modPage.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true));
                    modPage.dispatchEvent(new MouseEvent(MouseEvent.CLICK, true));
                    require(issueOpenCount == 4, "the repeated detail button click opens only once");
                    for (issueIndex = 0; issueIndex < list.entryCount; ++issueIndex)
                        if (list.GetDataForEntry(issueIndex).row.id == "dependency:sample-pack") list.selectedIndex = issueIndex;
                    break;
                case 112:
                    require(!list.selectedEntry.row.nexusModId && findNamed(menu,"issueModPage") == null &&
                        findText(menu, menu.loaderInfo.applicationDomain.getDefinition("Localization").text("issues.notInstalled")) != null,
                        "a missing dependency without a mod page shows the gap but no button");
                    capture("issue-dependency-missing");
                    userEvent("Accept"); break;
                case 113:
                    require(issueOpenCount == 4, "accepting an issue without a mod page never opens the browser");
                    var issuePanel:Object = findNamed(menu,"issueDetails");
                    var reason:String = list.selectedEntry.row.reason;
                    require(!issuePanel.detailsExpanded && findNamed(menu,"issueDetailsToggle") != null && findText(menu, reason) == null,
                        "reference details start folded");
                    userEvent("YButton");
                    require(issuePanel.detailsExpanded && findText(menu, reason) != null && findText(menu, list.selectedEntry.row.note) != null,
                        "the Details control shows the reason and note");
                    step = 130; break;
                case 130:
                    // Native footer labels redraw on the frame after RefreshButtons.
                    require(findText(menu, menu.loaderInfo.applicationDomain.getDefinition("Localization").text("buttons.hideDetails")) != null,
                        "the footer offers to hide open details");
                    var strings:Object = menu.loaderInfo.applicationDomain.getDefinition("Localization");
                    require(footerShows(strings.text("buttons.copyDetails")) && findNamed(menu,"issueCopyDetails") != null,
                        "open details that fit offer Copy details in the footer and the pane");
                    var copied:Array = [];
                    var originalCopy:Function = Object(menu).BGSCodeObj.copyIssue;
                    Object(menu).BGSCodeObj.copyIssue = function(mod:String, id:String):Boolean { copied.push(mod + "/" + id); return true; };
                    userEvent("XButton");
                    findNamed(menu,"issueCopyDetails").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(copied.length == 2 && copied[0] == "osfsettings/dependency:sample-pack" && copied[1] == copied[0] &&
                        findText(menu, strings.text("issues.copied")) != null, "X and the Copy button copy the selected issue once each");
                    capture("issue-details");
                    Object(menu).BGSCodeObj.copyIssue = function(mod:String, id:String):Boolean { return false; };
                    userEvent("XButton");
                    require(findText(menu, strings.text("errors.copyIssue")) != null, "a refused copy reports the failure");
                    Object(menu).BGSCodeObj.copyIssue = originalCopy;
                    issuePanel = findNamed(menu,"issueDetails");
                    reason = list.selectedEntry.row.reason;
                    findNamed(menu,"issueDetailsToggle").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(!issuePanel.detailsExpanded && findText(menu, reason) == null, "pressing the Details heading folds them again");
                    for (issueIndex = 0; issueIndex < list.entryCount; ++issueIndex)
                        if (list.GetDataForEntry(issueIndex).row.id == "long-description") list.selectedIndex = issueIndex;
                    Object(menu).BGSCodeObj.openIssueModPage = originalIssueOpener;
                    step = 118; break;
                case 118:
                    // One more frame so the long report repaints before it is scrolled.
                    step = 78; break;
                case 78:
                    // Let the selected row repaint before capturing the scrolled report.
                    var issuePane:Object = findNamed(menu,"issueDetails");
                    require(issuePane.scrollable, "long reports scroll within the wider details pane");
                    issuePane.scroll(10000);
                    require(list.selectedEntry.row.id == "long-description", "scrolling report details preserves issue selection");
                    require(findText(menu, menu.loaderInfo.applicationDomain.getDefinition("Localization").text("menu.issuesHint")) != null,
                        "selecting another report restores the restart reminder");
                    capture("issues-long");
                    userEvent("YButton");
                    issuePane.scroll(-100000);
                    require(issuePane.detailsExpanded && !issuePane.atEnd, "open details on a long report start above the end");
                    copiedIssues = [];
                    originalIssueCopier = Object(menu).BGSCodeObj.copyIssue;
                    Object(menu).BGSCodeObj.copyIssue = function(mod:String, id:String):Boolean { copiedIssues.push(mod + "/" + id); return true; };
                    step = 131; break;
                case 131:
                    issuePane = findNamed(menu,"issueDetails");
                    strings = menu.loaderInfo.applicationDomain.getDefinition("Localization");
                    require(footerShows(strings.text("buttons.scroll")) && !footerShows(strings.text("buttons.copyDetails")),
                        "the footer offers Scroll while open details continue below the pane");
                    for (var press:int = 0; press < 50 && !issuePane.atEnd; ++press) userEvent("XButton");
                    require(issuePane.atEnd && copiedIssues.length == 0, "X scrolls open details to their end without copying");
                    step = 132; break;
                case 132:
                    issuePane = findNamed(menu,"issueDetails");
                    strings = menu.loaderInfo.applicationDomain.getDefinition("Localization");
                    require(footerShows(strings.text("buttons.copyDetails")) && !footerShows(strings.text("buttons.scroll")),
                        "the footer offers Copy details once open details reach their end");
                    capture("issues-long-details-end");
                    userEvent("XButton");
                    require(copiedIssues.length == 1 && copiedIssues[0] == "example-mod/long-description", "X copies at the end of open details");
                    userEvent("YButton");
                    require(!issuePane.detailsExpanded && !issuePane.atEnd, "closing details returns to the top of the report");
                    Object(menu).BGSCodeObj.copyIssue = originalIssueCopier;
                    step = 54;
                    findNamed(menu,"mods").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 54:
                    for (var childIndex:int = 0; childIndex < menu.numChildren; ++childIndex) {
                        var candidate:Object = menu.getChildAt(childIndex);
                        if ("shelfHeight" in candidate && "toggleExpanded" in candidate) launcher = candidate;
                    }
                    require(launcher && launcher.visible && !launcher.expanded && list.visible, "Home combines interfaces and mod settings");
                    require(findNamed(menu,"launcher") == null, "separate Launcher tab removed");
                    // Two columns of three cards; the sixth opens all ten interfaces.
                    var moreCard:String = "launcher_5";
                    require(launcher.columns == 2 && findNamed(menu,moreCard) != null && findNamed(menu,"launcher_6") == null &&
                        Object(findNamed(menu,moreCard)).row.more && Object(findNamed(menu,moreCard)).row.title == "SHOW ALL 10",
                        "Home fills three mission-card rows and adds Show All");
                    require(Object(findNamed(menu,"launcher_0")).row.title == "Absolute Control", "recent order overrides alphabetical order");
                    require(TextField(DisplayObjectContainer(findNamed(menu,"mods")).getChildAt(0)).text == "HOME", "Home tab label");
                    requireGlyphs("INTERFACES"); requireGlyphs("MODS");
                    list.selectedIndex = 0;
                    require(list.selectedEntry.row.mod == "design-preview", "select the first mod before navigating to the shelf");
                    require(list.selectedEntry.row.summary == "13 SETTINGS  |  2 ACTIONS  |  1 EXTENSION" && list.GetDataForEntry(1).row.summary == "4 HOTKEYS",
                        "mod rows summarize settings, actions and hotkeys");
                    require(homeDetail().title == "OSF Animation" && homeDetail().chips.join() == "13 SETTINGS,2 ACTIONS,1 EXTENSION", "detail card describes the selected mod");
                    userEvent("Right");
                    require(!navFocused(), "Right enters Home from the sidebar");
                    capture("home"); userEvent("Up"); break;
                case 55:
                    require(launcher.focused && list.disableInput, "Up from the first mod focuses the interface shelf");
                    require(launcher.current.title == "Absolute Control" && homeDetail().title == "Absolute Control", "detail card follows the focused interface");
                    capture("home-interface");
                    launcher.navigate("Down");
                    require(!launcher.onLastRow, "middle mission-card row keeps Down inside the shelf");
                    launcher.navigate("Down");
                    require(launcher.onLastRow, "third mission-card row can return to mod settings");
                    userEvent("Down"); break;
                case 56:
                    require(!launcher.focused && !list.disableInput, "Down from the shelf returns to mod settings");
                    findNamed(menu,"launcher_5").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 57:
                    require(launcher.expanded && !list.visible, "Show more expands interfaces inside Home");
                    require(launcher.current.type == "launcher" && launcher.focused, "expanded grid selects an actual interface");
                    require(findNamed(menu,"launcher_" + launcher.columns).y > findNamed(menu,"launcher_0").y &&
                        findNamed(menu,"launcher_" + (launcher.columns - 1)).y == findNamed(menu,"launcher_0").y,
                        "expanded grid keeps the shelf's columns");
                    capture("home-expanded"); userEvent("PageDown"); break;
                case 58:
                    require(launcher.scrollPosition == (launcher.capacity < 10 ? launcher.capacity : 0), "Page Down reaches the remaining interfaces");
                    require(launcher.current.title == "Unavailable Interface" && homeDetail().warning == "This interface is unavailable in the current context.",
                        "unavailable interfaces explain why");
                    capture("home-unavailable");
                    userEvent("Cancel"); break;
                case 59:
                    require(!launcher.expanded && list.visible, "Back collapses interfaces without leaving Home");
                    originalRows = Object(menu).BGSCodeObj.getRows;
                    Object(menu).BGSCodeObj.getRows = function():Array {
                        var rows:Array = originalRows();
                        for each (var item:Object in rows) if (item.type == "launcher" && item.mod == "launcher-preview-8") item.recentOrder = 100;
                        return rows;
                    };
                    Object(menu).BGSCodeObj.revision = function():String { return "promoted"; }; break;
                case 60: break;
                case 61:
                    require(Object(findNamed(menu,"launcher_0")).row.title == "Ship Planner", "new native history moves the last-opened interface first");
                    Object(menu).BGSCodeObj.getRows = function():Array {
                        return originalRows().filter(function(row:Object, index:int, source:Array):Boolean { return row.type != "launcher"; });
                    };
                    Object(menu).BGSCodeObj.revision = function():String { return "no-interfaces"; }; break;
                case 62: break;
                case 63:
                    require(!launcher.visible && list.visible && list.y == menu.loaderInfo.applicationDomain.getDefinition("MenuStyle").LIST_TOP && !list.disableInput, "no interfaces restores the full settings list");
                    capture("home-no-interfaces");
                    Object(menu).BGSCodeObj.getRows = function():Array {
                        // The framework's own controls stay accessible from the sidebar.
                        return [{type:"bool", mod:"osfsettings", modTitle:"OSF Settings", group:"General", groupTitle:"General",
                            key:"rememberLastPage", title:"Remember last page", value:false, defaultValue:false, editable:true},
                            {type:"hotkey", mod:"osfsettings", modTitle:"OSF Settings", modDescription:"", group:"General", groupTitle:"General",
                            key:"openMenu", action:"osfsettings/openMenu", registered:true, title:"Open mod settings", hint:"", defaultName:"Unbound"}];
                    };
                    Object(menu).BGSCodeObj.revision = function():String { return "empty"; }; break;
                case 64: break;
                case 65:
                    require(findNamed(menu,"homeEmpty").visible && !list.visible && !launcher.visible && findNamed(menu,"mod/osfsettings"),
                        "OSF Settings alone shows the empty state and keeps its Appearance page in the sidebar");
                    capture("home-empty");
                    findNamed(menu,"homeKeybindings").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 66:
                    require(findNamed(menu,"bindingSearch").parent.visible, "empty state links to Keybindings");
                    Object(menu).BGSCodeObj.getRows = function():Array {
                        return originalRows().filter(function(row:Object, index:int, source:Array):Boolean { return row.type == "launcher"; });
                    };
                    Object(menu).BGSCodeObj.revision = function():String { return "interfaces-only"; };
                    findNamed(menu,"mods").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 67: break;
                case 68:
                    userEvent("Right");
                    require(launcher.visible && launcher.expanded && launcher.locked && launcher.focused && !list.visible && !findNamed(menu,"homeEmpty").visible && findNamed(menu,"mod/osfsettings"),
                        "interfaces without mod settings fill Home");
                    require(TextField(DisplayObjectContainer(findNamed(menu,"mods")).getChildAt(0)).text == "HOME", "interfaces-only Home keeps its tab");
                    capture("home-interfaces-only");
                    Object(menu).BGSCodeObj.getRows = originalRows;
                    Object(menu).BGSCodeObj.revision = function():String { return "restored"; }; break;
                case 69: break;
                case 70:
                    require(launcher.visible && !launcher.expanded && list.visible && list.entryCount == 3, "mod settings bring back the shelf and list");
                    list.selectedIndex = 1;
                    require(homeDetail().hotkeys.length == 4 && homeDetail().chips.length == 0, "hotkey-only mods list their keys instead of a count");
                    capture("home-hotkeys");
                    list.selectedIndex = 0; userEvent("Accept"); break;
                case 71:
                    findNamed(menu,"Advanced").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 72:
                    var advanced:int = indexOf("debug");
                    require(advanced == 0 && list.entryCount == 4 &&
                        list.GetDataForEntry(advanced + 1).row.key == "rescan" && list.GetDataForEntry(advanced + 2).row.key == "resetIndex" &&
                        list.GetDataForEntry(advanced + 3).row.key == "language", "settings and actions preserve declaration order");
                    userEvent("Right"); list.selectedIndex = advanced + 1; step = 117; break;
                case 117:
                    require(list.selectedEntry.row.actionState == "Run", "entering a panel leaves its selected action untouched");
                    require(list.selectedEntry.row.button == "Rescan" && list.GetDataForEntry(indexOf("resetIndex")).row.button == "Run",
                        "actions show their authored verb or the default Run");
                    capture("action-ready");
                    userEvent("YButton");
                    require(list.selectedEntry.row.actionState == "Run", "reset leaves action controls unchanged");
                    userEvent("Accept"); step = 73; break;
                case 73:
                    require(list.selectedEntry.row.key == "rescan" && list.selectedEntry.row.actionState == "Completed", "inline action completes and preserves selection");
                    list.selectedIndex = indexOf("resetIndex"); userEvent("Accept"); break;
                case 74:
                    require(list.disableInput, "inline confirmation blocks the underlying list");
                    require(!Object(menu).ProcessUserEvent("", true) && !Object(menu).ProcessUserEvent("", false) &&
                        !Object(menu).ProcessUserEvent("RightAttack", true),
                        "inline confirmation declines unrecognized user events so mouse clicks reach Scaleform");
                    capture("action-confirmation");
                    userEvent("Accept"); break;
                case 75:
                    require(!list.disableInput && list.selectedEntry.row.actionState == "Run", "confirmation defaults to Cancel without invoking");
                    userEvent("Accept"); break;
                case 76:
                    userEvent("Right"); userEvent("Accept"); break;
                case 77:
                    require(!list.disableInput && list.selectedEntry.row.key == "resetIndex" && list.selectedEntry.row.actionState == "Completed", "confirmed inline action completes");
                    list.selectedIndex = indexOf("language");
                    require(list.selectedEntry.row.type == "string", "setting after actions remains reachable");
                    capture("mixed-controls");
                    startPanelFixture(); step = 200; break;
                case 200:
                    findNamed(menu,"Advanced").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    list.selectedIndex = indexOf("debug"); break;
                case 201:
                    require(navFocused() && list.selectedEntry.row.key == "debug" && list.selectedEntry.row.value == false,
                        "panel regression fixture begins in sidebar browse state");
                    userEvent("Accept"); userEvent("Accept");
                    require(!navFocused() && panelWrites == 0 && list.selectedEntry.row.value == false,
                        "Confirm enters editing without changing the first value or leaking a repeated activation"); break;
                case 202:
                    list.selectedIndex = indexOf("panelDisabled"); key(Keyboard.RIGHT);
                    require(panelWrites == 0 && list.selectedEntry.row.value == false, "disabled rows cannot save during a panel edit session");
                    list.selectedIndex = indexOf("language");
                    require(findInput(menu) == null, "passing a string row does not open its editor");
                    list.selectedIndex = indexOf("panelKey");
                    require(!list.disableInput && Object(menu).BGSCodeObj.pollKeyCapture().state != "waiting", "passing a key row does not capture input");
                    list.selectedIndex = indexOf("rescan");
                    require(list.selectedEntry.row.actionState == "Completed" && panelActions == 0, "passing an action does not invoke it again");
                    list.selectedIndex = indexOf("panelNumber"); key(Keyboard.RIGHT); break;
                case 203:
                    capture("native-controls");
                    require(list.selectedEntry.row.key == "panelNumber" && list.selectedEntry.row.value == "3" && panelWrites == 1,
                        "panel editing survives disabled, text, key and action rows and adjusts the next numeric row");
                    require(panelDefinitionReads == 1 && panelIssueReads == 1, "editing a value reads its delta without rebuilding definitions or issues");
                    ++panelDiagnostics; step = 345; break;
                case 345:
                    require(panelDefinitionReads == 1, "a diagnostic-only revision refreshes issues without fetching setting rows");
                    list.selectedIndex = indexOf("rescan");
                    for each (var panelAction:Object in panelRows) if (panelAction.key == "rescan") panelAction.message = "Scoped action update";
                    ++panelActionRevision; step = 347; break;
                case 347:
                    require(panelDefinitionReads == 1 && panelIssueReads == 2 && findText(menu,"Scoped action update",true) != null,
                        "an action-only revision updates the selected action message without reading definitions or diagnostics");
                    list.selectedIndex = indexOf("panelEnum"); step = 218; break;
                case 218:
                    key(Keyboard.RIGHT); step = 204; break;
                case 204:
                    require(list.selectedEntry.row.key == "panelEnum" && list.selectedEntry.row.value == "second" && panelWrites == 2,
                        "moving from a numeric row to an enum keeps editing active (key=" + list.selectedEntry.row.key +
                        ", value=" + list.selectedEntry.row.value + ", writes=" + panelWrites + ")");
                    clickAt(list.FindClipForEntry(list.selectedIndex), 24, 12);
                    require(panelWrites == 2 && list.selectedEntry.row.value == "second", "an active enum row label cannot change its value");
                    var previousEnum:MovieClip = list.FindClipForEntry(list.selectedIndex) as MovieClip;
                    Object(previousEnum).LargeStepper_mc.LeftCatcher_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_OVER, true));
                    key(Keyboard.DOWN);
                    require(list.selectedEntry.row.key == "panelKey", "Down leaves the enum while its arrow is hovered");
                    // GFx can retarget a stationary pointer when the old control loses focus.
                    previousEnum.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_OVER, true));
                    require(list.selectedEntry.row.key == "panelKey" && panelWrites == 2,
                        "a stationary pointer retarget cannot undo keyboard navigation or save a value");
                    list.selectedIndex = indexOf("debug"); key(Keyboard.RIGHT); break;
                case 205:
                    require(list.selectedEntry.row.key == "debug" && list.selectedEntry.row.value == true && panelWrites == 3,
                        "moving back to a boolean keeps editing active after saves refresh the rows");
                    userEvent("Cancel");
                    require(!navFocused(), "Done stays in the settings panel");
                    list.selectedIndex = indexOf("panelNumber"); key(Keyboard.RIGHT);
                    require(panelWrites == 3 && list.selectedEntry.row.value == "3", "Done stops edits while browsing other rows"); break;
                case 206:
                    userEvent("Cancel");
                    require(navFocused() && list.selectedEntry.row.key == "panelNumber", "a second Back returns to the sidebar and retains selection");
                    userEvent("Right");
                    require(!navFocused() && panelWrites == 3 && list.selectedEntry.row.value == "3", "Right enters navigation without stepping the selected numeric value"); break;
                case 207:
                    key(Keyboard.RIGHT);
                    require(!navFocused() && panelWrites == 3 && list.selectedEntry.row.value == "3", "repeated Right while browsing cannot change a setting");
                    userEvent("Left");
                    require(navFocused() && panelWrites == 3 && list.selectedEntry.row.value == "3", "Left after Right-entry returns to the sidebar without saving");
                    key(Keyboard.RIGHT); step = 219; break;
                case 219:
                    key(Keyboard.LEFT);
                    require(navFocused() && panelWrites == 3 && list.selectedEntry.row.value == "3", "raw arrow navigation also returns to the sidebar without saving");
                    userEvent("Right"); step = 220; break;
                case 220:
                    userEvent("Accept"); userEvent("Accept");
                    require(!navFocused() && panelWrites == 3 && list.selectedEntry.row.value == "3", "Confirm explicitly starts editing after Right-entry without changing the value");
                    step = 221; break;
                case 221:
                    key(Keyboard.RIGHT); step = 208; break;
                case 208:
                    require(list.selectedEntry.row.key == "panelNumber" && list.selectedEntry.row.value == "4" && panelWrites == 4,
                        "Confirm after Right-entry enables the next deliberate edit");
                    movePanelNumberFirst(); ++panelGeneration; step = 209; break;
                case 209:
                    require(list.selectedIndex == 0 && list.selectedEntry.row.key == "panelNumber" && list.selectedEntry.row.value == "4",
                        "reordered refresh retains selection by setting identity");
                    key(Keyboard.RIGHT); break;
                case 210:
                    require(list.selectedEntry.row.value == "5" && panelWrites == 5, "reordered refresh preserves the panel edit session");
                    userEvent("Cancel"); key(Keyboard.DOWN); userEvent("Left");
                    require(navFocused() && list.selectedEntry.row.key == "debug", "sidebar owns input before clicking a different row's slider label");
                    clickAt(list.FindClipForEntry(indexOf("panelNumber")), 24, 12);
                    require(!navFocused() && list.selectedEntry.row.key == "panelNumber" && panelWrites == 5 && list.selectedEntry.row.value == "5",
                        "clicking a slider label selects it without saving");
                    key(Keyboard.RIGHT); step = 237; break;
                case 237:
                    require(panelWrites == 6 && list.selectedEntry.row.value == "6", "Right adjusts the clicked slider immediately");
                    key(Keyboard.DOWN); key(Keyboard.LEFT); break;
                case 238:
                    require(list.selectedEntry.row.key == "debug" && !list.selectedEntry.row.value && panelWrites == 7,
                        "Down then Left edits the next setting in the same mouse-started session");
                    userEvent("Cancel");
                    clickAt(list.FindClipForEntry(list.selectedIndex), 24, 12);
                    require(!list.selectedEntry.row.value && panelWrites == 7, "clicking the selected toggle's label while browsing preserves its value");
                    var enumClip:MovieClip = list.FindClipForEntry(indexOf("panelEnum"));
                    var arrow:DisplayObject = Object(enumClip).LargeStepper_mc.LeftCatcher_mc;
                    var hit:Rectangle = arrow.getBounds(arrow);
                    clickAt(arrow, hit.x + hit.width / 2, hit.y + hit.height / 2); break;
                case 239:
                    require(list.selectedEntry.row.key == "panelEnum" && list.selectedEntry.row.value == "first" && panelWrites == 8,
                        "the first click on another row's choice arrow changes it once");
                    var toggleClip:MovieClip = list.FindClipForEntry(indexOf("debug"));
                    var style:Object = menu.loaderInfo.applicationDomain.getDefinition("MenuStyle");
                    clickAt(toggleClip, style.CONTROL_X + style.CONTROL_WIDTH / 2, 12); break;
                case 240:
                    require(list.selectedEntry.row.key == "debug" && list.selectedEntry.row.value && panelWrites == 9,
                        "the first click on another row's toggle changes it once");
                    var sliderClip:MovieClip = list.FindClipForEntry(indexOf("panelNumber"));
                    var slider:Object = Object(sliderClip).Slider_mc;
                    require(sliderClip.mouseChildren && !slider.sliderEnabled, "an unfocused slider allows a press but ignores wheel adjustments");
                    slider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(list.selectedEntry.row.key == "panelNumber" && slider.dragging && panelWrites == 9, "the first press on another slider starts its drag");
                    for (var dragTick:int = 0; dragTick < 64; ++dragTick) {
                        slider.value = dragTick % 10;
                        slider.dispatchEvent(new Event("Slider::InputChanged", true, true));
                    }
                    require(String(list.selectedEntry.row.value) == "3" && panelWrites == 9, "64 native slider ticks preview their value without writing");
                    // A second mouse-down during an active drag must not overwrite the pre-drag original value.
                    slider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    slider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true));
                    require(panelWrites == 10 && list.selectedEntry.row.value == String(slider.value),
                        "release persists only the final native slider position in one write");
                    // A held directional input on a slider previews without writing until released.
                    var holdStart:int = int(list.selectedEntry.row.value);
                    var holdWrites:int = panelWrites;
                    menu.ProcessUserEvent("Right", true);
                    for (var holdTick:int = 1; holdTick <= 3; ++holdTick) {
                        slider.value = (holdStart + holdTick) % 10;
                        slider.dispatchEvent(new Event("Slider::InputChanged", true, true));
                    }
                    require(panelWrites == holdWrites && String(list.selectedEntry.row.value) == String((holdStart + 3) % 10),
                        "held directional slider ticks preview without writing");
                    menu.ProcessUserEvent("Right", false);
                    require(panelWrites == holdWrites + 1 && String(list.selectedEntry.row.value) == String((holdStart + 3) % 10),
                        "releasing directional input persists the final slider position in one write");
                    step = 346; break;
                case 346:
                    var dragClip:MovieClip = list.FindClipForEntry(indexOf("panelNumber"));
                    var dragSlider:Object = Object(dragClip).Slider_mc;
                    var last:int = (int(list.selectedEntry.row.value) + 2) % 10;
                    var writesBefore:int = panelWrites;
                    dragSlider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    dragSlider.value = last;
                    dragSlider.dispatchEvent(new Event("Slider::InputChanged", true, true));
                    menu.stage.dispatchEvent(new Event(Event.DEACTIVATE));
                    require(panelWrites == writesBefore + 1 && list.selectedEntry.row.value == String(last), "deactivation commits the pending slider tick once");
                    dragSlider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true));
                    require(panelWrites == writesBefore + 1, "a late release after focus loss cannot save the drag again");
                    step = 348; break;
                case 348:
                    dragClip = list.FindClipForEntry(indexOf("panelNumber"));
                    dragSlider = Object(dragClip).Slider_mc;
                    var originalValue:String = String(list.selectedEntry.row.value);
                    var saveInt:Function = Object(menu).BGSCodeObj.setInt;
                    var failedSaves:int = 0;
                    Object(menu).BGSCodeObj.setInt = function(mod:String, id:String, value:String):Object {
                        ++failedSaves; return {ok:false, error:"Drag write rejected"};
                    };
                    dragSlider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    dragSlider.value = (int(originalValue) + 1) % 10;
                    dragSlider.dispatchEvent(new Event("Slider::InputChanged", true, true));
                    menu.stage.dispatchEvent(new Event(Event.DEACTIVATE));
                    require(failedSaves == 1 && list.selectedEntry.row.value == originalValue && findText(menu,"Drag write rejected") != null,
                        "a failed drag commit restores the published setting and reports the save error");
                    dragSlider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true));
                    Object(menu).BGSCodeObj.setInt = saveInt;
                    clickAt(dragClip, 24, 12);
                    step = 350;
                    break;
                case 350:
                    require(list.selectedEntry.row.key == "panelNumber" && footerShows("ENTER VALUE"),
                        "slider rows expose Enter Value in the footer");
                    userEvent("XButton"); step = 351; break;
                case 351:
                    var numberInput:TextField = findInput(menu);
                    require(numberInput != null && numberInput.text == String(list.selectedEntry.row.value),
                        "X opens numeric entry populated with the current slider value");
                    capture("numeric-input");
                    var writesBeforeInvalid:int = panelWrites;
                    numberInput.text = "abc"; numberInput.dispatchEvent(new Event(Event.CHANGE));
                    numberInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ENTER));
                    numberInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER));
                    require(findInput(menu) != null && panelWrites == writesBeforeInvalid,
                        "non-numeric text is rejected without saving");
                    numberInput.text = "12"; numberInput.dispatchEvent(new Event(Event.CHANGE));
                    numberInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ENTER));
                    numberInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER));
                    require(findInput(menu) != null && panelWrites == writesBeforeInvalid,
                        "out-of-range numeric text is rejected without saving");
                    numberInput.text = "7"; numberInput.dispatchEvent(new Event(Event.CHANGE));
                    step = 352; break;
                case 352:
                    var activeNumber:TextField = findInput(menu);
                    activeNumber.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ENTER));
                    activeNumber.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER));
                    step = 353; break;
                case 353:
                    var syncedClip:MovieClip = list.FindClipForEntry(indexOf("panelNumber"));
                    var syncedSlider:Object = Object(syncedClip).Slider_mc;
                    require(findInput(menu) == null && list.selectedEntry.row.value == "7" && syncedSlider.value == 7,
                        "saving numeric entry updates both the value and slider position");
                    var readoutStyle:Object = menu.loaderInfo.applicationDomain.getDefinition("MenuStyle");
                    var readoutX:Number = readoutStyle.CONTROL_X + readoutStyle.CONTROL_WIDTH - 24;
                    // Dragging from the slider track and releasing over the readout must not open numeric entry.
                    syncedSlider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    syncedSlider.SliderBackground_mc.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true));
                    syncedClip.dispatchEvent(new MouseEvent(MouseEvent.CLICK, true, false, readoutX, 12));
                    require(findInput(menu) == null, "releasing a slider drag over the readout does not open numeric entry");
                    step = 363; break;
                case 363:
                    var readoutStyle2:Object = menu.loaderInfo.applicationDomain.getDefinition("MenuStyle");
                    clickAt(list.FindClipForEntry(indexOf("panelNumber")),
                        readoutStyle2.CONTROL_X + readoutStyle2.CONTROL_WIDTH - 24, 12);
                    step = 354; break;
                case 354:
                    var clickedInput:TextField = findInput(menu);
                    require(clickedInput != null && clickedInput.text == String(list.selectedEntry.row.value),
                        "clicking a slider value readout opens numeric entry");
                    clickedInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ESCAPE));
                    clickedInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ESCAPE));
                    step = 355; break;
                case 355:
                    require(findInput(menu) == null && findText(menu, "Value unchanged.", true) != null,
                        "cancelling numeric entry preserves the value and reports status");
                    list.selectedIndex = indexOf("panelInt64");
                    step = 362; break;
                case 362:
                    require(!Object(list.FindClipForEntry(list.selectedIndex)).IsSlider() && footerShows("ENTER VALUE"),
                        "unbounded integers omit the slider and offer direct numeric entry");
                    userEvent("Accept"); step = 356; break;
                case 356:
                    var int64Input:TextField = findInput(menu);
                    require(int64Input != null && int64Input.text == "9223372036854775806",
                        "Accept opens numeric entry for unbounded 64-bit integers");
                    var writesBeforeOverflow:int = panelWrites;
                    int64Input.text = "9223372036854775808"; int64Input.dispatchEvent(new Event(Event.CHANGE));
                    int64Input.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ENTER));
                    int64Input.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER));
                    require(findInput(menu) != null && panelWrites == writesBeforeOverflow,
                        "values beyond int64 max are rejected");
                    int64Input.text = "+9223372036854775807"; int64Input.dispatchEvent(new Event(Event.CHANGE));
                    step = 357; break;
                case 357:
                    var activeInt64:TextField = findInput(menu);
                    activeInt64.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ENTER));
                    activeInt64.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER));
                    step = 358; break;
                case 358:
                    require(findInput(menu) == null && list.selectedEntry.row.value == "9223372036854775807",
                        "exact int64 values normalize leading + and save without precision loss");
                    list.selectedIndex = indexOf("panelFloat");
                    require(findText(menu, ">= 0", true) != null, "one-sided numeric bounds display in details");
                    userEvent("Accept"); step = 359; break;
                case 359:
                    var floatInput:TextField = findInput(menu);
                    require(floatInput != null && floatInput.text == "1.5",
                        "Accept opens numeric entry for non-slider floats");
                    var writesBeforeNeg:int = panelWrites;
                    floatInput.text = "-0.5"; floatInput.dispatchEvent(new Event(Event.CHANGE));
                    floatInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ENTER));
                    floatInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER));
                    require(findInput(menu) != null && panelWrites == writesBeforeNeg,
                        "one-sided minimum bound rejects lower floats");
                    floatInput.text = "0.125"; floatInput.dispatchEvent(new Event(Event.CHANGE));
                    step = 360; break;
                case 360:
                    var activeFloat:TextField = findInput(menu);
                    activeFloat.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ENTER));
                    activeFloat.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER));
                    step = 361; break;
                case 361:
                    require(findInput(menu) == null && list.selectedEntry.row.value == 0.125,
                        "non-slider float saves typed decimal values");
                    clickAt(list.FindClipForEntry(indexOf("panelNumber")), 24, 12);
                    step = 241;
                    break;
                case 241:
                    panelRows = panelRows.filter(function(row:Object, index:int, source:Array):Boolean { return row.key != "panelNumber"; });
                    ++panelGeneration; step = 211; break;
                case 211:
                    require(indexOf("panelNumber") < 0, "selected setting removal is reflected by the next refresh");
                    panelBaseline = panelWrites;
                    list.selectedIndex = indexOf("debug"); key(Keyboard.LEFT);
                    require(navFocused() && panelWrites == panelBaseline, "selected setting removal ends editing so Left returns to the sidebar without changing a value");
                    restorePanelFixture();
                    findNamed(menu,"mods").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 212:
                    require(list.entryCount == 3 && list.selectedEntry.row.mod == "design-preview" &&
                        list.selectedEntry.row.summary == "13 SETTINGS  |  2 ACTIONS  |  1 EXTENSION", "panel fixture restores the original Home rows");
                    userEvent("Right");
                    MovieClip(list.FindClipForEntry(1)).dispatchEvent(new MouseEvent(MouseEvent.MOUSE_OVER, true));
                    require(list.selectedIndex == 1, "pooled rows restore vanilla hover selection on Home");
                    list.selectedIndex = 0;
                    modPageRows = Object(menu).BGSCodeObj.getRows;
                    Object(menu).BGSCodeObj.getRows = function():Array {
                        return modPageRows().concat(
                            {type:"launcher", mod:"design-addon", page:"design-preview", modTitle:"Animation Extras", key:"studio",
                                title:"Open add-on studio", hint:"", recentOrder:0, editable:true, message:""},
                            {type:"launcher", mod:"design-preview", modTitle:"OSF Animation", key:"studio",
                                title:"Open studio", hint:"", recentOrder:0, editable:true, message:""},
                            {type:"launcher", mod:"navigation", modTitle:"Navigation Tools", key:"nav-browser",
                                title:"Navigation Browser", hint:"Open navigation browser", recentOrder:0, editable:true, message:""},
                            // One contributed contextual hotkey, published for both device slots.
                            {type:"key", mod:"design-addon", page:"design-preview", modTitle:"Animation Extras", title:"Pose",
                                group:"Controls", groupTitle:"Controls", key:"pose", contextualAction:"pose", contextLabel:"Scene playback",
                                contextEnabled:false, value:25, defaultValue:25, valueName:"P", defaultName:"P", editable:true, allowUnbound:true},
                            {type:"key", mod:"design-addon", page:"design-preview", modTitle:"Animation Extras", title:"Pose",
                                group:"Controls", groupTitle:"Controls", key:"pose.gamepad", contextualAction:"pose", contextLabel:"Scene playback",
                                contextEnabled:false, value:255, defaultValue:255, valueName:"", defaultName:"", editable:true, allowUnbound:true, gamepad:true});
                    };
                    Object(menu).BGSCodeObj.revision = function():String { return "mod-interface"; };
                    step = 222; break;
                case 222: break;
                case 223:
                    list.selectedIndex = 0; userEvent("Accept"); break;
                case 224:
                    var localization:Object = menu.loaderInfo.applicationDomain.getDefinition("Localization");
                    var bindingCard:Object = findNamed(menu,"launcher_0");
                    require(launcher.visible && launcher.count == 3 && bindingCard.row.key == "@keybindings" && bindingCard.row.bindingSource == "design-addon" &&
                        bindingCard.row.title == localization.text("menu.keybindingsLink") &&
                        bindingCard.row.caption == "Animation Extras  |  " + localization.text("summary.hotkey"),
                        "a contributed Keybindings card names its mod and counts each contextual hotkey once");
                    require(Object(findNamed(menu,"launcher_1")).row.mod == "design-addon" && Object(findNamed(menu,"launcher_1")).row.key == "studio" &&
                        Object(findNamed(menu,"launcher_2")).row.mod == "design-preview" && Object(findNamed(menu,"launcher_2")).row.key == "studio" &&
                        list.entryCount == 19 && list.GetDataForEntry(0).row.type == "section" && list.y >= launcher.y + launcher.shelfHeight,
                        "a mod page leads with interface cards above its settings");
                    capture("mod-page-interfaces");
                    Object(menu).BGSCodeObj.launch = function(mod:String, id:String):int { launchedInterface = mod + "/" + id; ++launchCount; return 0; };
                    list.selectedIndex = indexOf("autoAdvance");
                    userEvent("Up"); break;
                case 225:
                    require(launcher.focused && launcher.selectedIndex == 0, "Up from the first setting reaches the interface cards");
                    userEvent("Right"); step = 227; break;
                case 227:
                    require(launcher.selectedIndex == 1, "Right moves across the interface cards");
                    Object(menu).ProcessUserEvent("Accept", true);
                    require(launchedInterface == "", "a mod page interface waits for Accept release");
                    Object(menu).ProcessUserEvent("Accept", false); break;
                case 228:
                    require(launchedInterface == "design-addon/studio", "a contributed interface card dispatches to its owner");
                    launchedInterface = "";
                    userEvent("Down"); step = 229; break;
                case 229:
                    require(launcher.selectedIndex == 2, "Down moves to the next row of cards");
                    Object(menu).ProcessUserEvent("Accept", true);
                    userEvent("Down");
                    Object(menu).ProcessUserEvent("Accept", false);
                    require(!launcher.focused && list.selectedEntry.row.key == "autoAdvance" && !launcher.acceptHeld && launchedInterface == "",
                        "Down from the last cards reaches the first setting and cancels a held launch");
                    step = 234; break;
                case 234:
                    findNamed(menu,"launcher_2").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    require(launchedInterface == "design-preview/studio", "clicking a mod page card launches it");
                    launchedInterface = ""; break;
                case 235:
                    findNamed(menu,"launcher_0").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 236:
                    require(Object(findNamed(menu,"keybindingsPage")).filtered().every(
                        function(row:Object, index:int, rows:Array):Boolean { return row.mod == "design-addon"; }),
                        "the Keybindings card opens Keybindings for its mod");
                    findNamed(menu,"mod/navigation").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); step = 393; break;
                case 393:
                    require(launcher.visible && launcher.count == 1 && list.entryCount > 0 && list.GetDataForEntry(0).row.type == "hotkey" && navFocused(),
                        "a hotkey-only mod page with a launcher opens in the sidebar above its hotkeys");
                    launchedInterface = ""; launchCount = 0;
                    // A press alone must launch even when GFx drops the trailing click after repainting the card.
                    findNamed(menu,"launcher_0").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true, false, 40, 40));
                    require(launchedInterface == "navigation/nav-browser" && launchCount == 1 && launcher.focused && !navFocused(),
                        "pressing a mod page launcher card directly from the sidebar focuses and launches it");
                    step = 394; break;
                case 394:
                    userEvent("Down");
                    require(!launcher.focused && !navFocused() && list.selectedEntry.row.type == "hotkey",
                        "Down from the launcher focuses the first native hotkey row");
                    findNamed(menu,"launcher_0").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_MOVE, true, false, 40, 40));
                    require(launcher.focused, "hovering a launcher card above a selected native hotkey focuses the launcher");
                    step = 395; break;
                case 395:
                    userEvent("Down");
                    require(!launcher.focused && list.selectedEntry.row.type == "hotkey", "Down returns to the native hotkey row");
                    step = 396; break;
                case 396:
                    userEvent("Up");
                    require(launcher.focused, "Up from the first native hotkey row focuses the launcher card");
                    step = 397; break;
                case 397:
                    userEvent("Down");
                    require(!launcher.focused && list.selectedEntry.row.type == "hotkey", "Down returns to the hotkey row before clicking the card");
                    launchedInterface = ""; launchCount = 0;
                    clickAt(findNamed(menu,"launcher_0"), 40, 40);
                    require(launchedInterface == "navigation/nav-browser" && launchCount == 1 && launcher.focused,
                        "clicking a launcher card above a selected native hotkey launches once");
                    Object(menu).BGSCodeObj.getRows = modPageRows;
                    Object(menu).BGSCodeObj.revision = function():String { return "mod-interface-removed"; };
                    findNamed(menu,"mods").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); step = 226; break;
                case 226:
                    findNamed(menu,"profiles").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); step = 320; break;
                case 320:
                    require(list.entryCount == 2 && list.GetDataForEntry(0).row.type == "profileNew" &&
                        list.GetDataForEntry(1).row.type == "profile" && list.GetDataForEntry(1).row.id == "survival",
                        "Profiles page lists Save new profile and existing profiles");
                    userEvent("Right"); list.selectedIndex = 1; break;
                case 321:
                    require(findNamed(menu, "profileLoad") != null && findNamed(menu, "profileUpdate") != null &&
                        findNamed(menu, "profileDelete") != null,
                        "selected profile detail card shows Load, Update and Delete buttons");
                    capture("profiles");
                    list.selectedIndex = 0; break;
                case 322:
                    userEvent("Accept"); break;
                case 323:
                    var profileInput:TextField = findInput(menu);
                    require(profileInput != null, "Save new profile opens the profile name editor");
                    capture("profiles-new");
                    profileInput.text = "Chill Build";
                    profileInput.dispatchEvent(new Event(Event.CHANGE)); break;
                case 324:
                    var activeInput:TextField = findInput(menu);
                    activeInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.ENTER));
                    activeInput.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.ENTER)); break;
                case 325:
                    require(list.entryCount == 3 && list.selectedEntry.row.id == "chill-build",
                        "saving a new profile adds and selects it");
                    userEvent("Accept"); break;
                case 326:
                    userEvent("Right"); userEvent("Accept"); break;
                case 327:
                    require(findText(menu, "Loaded \"Chill Build\"", true) != null, "loading a profile confirms and reports status");
                    userEvent("YButton"); break;
                case 328:
                    userEvent("Right"); userEvent("Accept"); break;
                case 329:
                    require(findText(menu, "Updated profile", true) != null, "updating a profile confirms and saves");
                    userEvent("XButton"); break;
                case 330:
                    userEvent("Right"); userEvent("Accept"); break;
                case 331:
                    require(list.entryCount == 2 && findText(menu, "Deleted profile", true) != null,
                        "deleting a profile removes it from the list");
                    startPreviewFixture();
                    findNamed(menu,"mod/design-preview").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    step = 370; break;
                case 370:
                    var previewDetails:Object = findNamed(menu, "settingsDetails");
                    require(previewDetails.previewVisible && previewDetails.previewPath == "textures/preview/rt-off.dds" &&
                        previewDetails.previewState == "loaded" && previewDetails.previewSceneCount == 2 && previewDetails.previewScene == 0,
                        "bool setting with multi-scene previews loads its initial preview image");
                    findNamed(menu, "settingPreviewNextScene").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    step = 386; break;
                case 386:
                    previewDetails = findNamed(menu, "settingsDetails");
                    require(previewDetails.previewScene == 1 && previewDetails.previewPath == "textures/preview/rt-off-neon.dds",
                        "clicking the details scene arrow switches the thumbnail to the next place");
                    userEvent("Right");
                    step = 371; break;
                case 371:
                    require(footerShows("ENLARGE PREVIEW"), "XButton exposes Enlarge Preview on bool settings with previews");
                    userEvent("Accept"); break;
                case 372:
                    userEvent("Accept"); break;
                case 373:
                    previewDetails = findNamed(menu, "settingsDetails");
                    require(list.selectedEntry.row.value === true && previewDetails.previewScene == 1 &&
                        previewDetails.previewPath == "textures/preview/rt-on-neon.dds",
                        "toggling a bool setting swaps its preview image while keeping the active place");
                    list.selectedIndex = indexOf("rtQuality"); break;
                case 374:
                    previewDetails = findNamed(menu, "settingsDetails");
                    require(previewDetails.previewVisible && previewDetails.previewPath == "textures/preview/gi-medium.dds" &&
                        previewDetails.previewScene == 0 && previewDetails.previewSceneCount == 2 &&
                        footerShows("ENLARGE PREVIEW"),
                        "enum setting loads its active choice preview and resets to the first place");
                    capture("setting-preview");
                    userEvent("XButton"); break;
                case 375:
                    var overlay:Object = findNamed(menu, "previewOverlay");
                    require(overlay.visible && overlay.choiceCount == 3 && overlay.selectedIndex == 1 &&
                        overlay.sceneCount == 2 && overlay.sceneIndex == 0 && overlay.sceneLabel == "New Atlantis" &&
                        !overlay.splitView && overlay.previewPath == "textures/preview/gi-medium.dds" && list.disableInput,
                        "XButton opens the enlarged preview overlay at the active choice and blocks background input");
                    require(!Object(menu).ProcessUserEvent("", true) && !Object(menu).ProcessUserEvent("", false) &&
                        !Object(menu).ProcessUserEvent("RightAttack", true),
                        "enlarged preview declines unrecognized user events so mouse clicks reach Scaleform");
                    userEvent("Right"); break;
                case 376:
                    overlay = findNamed(menu, "previewOverlay");
                    require(overlay.selectedIndex == 2 && overlay.previewPath == "textures/preview/gi-maximum.dds" &&
                        list.selectedEntry.row.value == "medium",
                        "Right in enlarged preview compares the next choice without changing the saved value");
                    capture("setting-preview-enlarged");
                    userEvent("Accept"); break;
                case 377:
                    overlay = findNamed(menu, "previewOverlay");
                    require(list.selectedEntry.row.value == "maximum" && overlay.visible,
                        "Accept in enlarged preview applies the previewed choice and keeps the overlay open");
                    userEvent("XButton");
                    require(overlay.visible && overlay.selectedIndex == 2 && list.selectedEntry.row.value == "maximum",
                        "XButton in enlarged preview neither closes it nor changes the setting");
                    var firstChoice:DisplayObject = findNamed(menu, "previewChoice_0");
                    require(firstChoice != null, "enlarged preview exposes clickable choice pills");
                    firstChoice.dispatchEvent(new MouseEvent(MouseEvent.ROLL_OVER));
                    require(findNamed(menu, "previewChoice_0") == firstChoice,
                        "hovering a preview choice repaints it in place without replacing its sprite");
                    firstChoice.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    step = 383; break;
                case 383:
                    overlay = findNamed(menu, "previewOverlay");
                    require(overlay.selectedIndex == 0 && overlay.previewPath == "textures/preview/gi-low.dds" &&
                        list.selectedEntry.row.value == "maximum",
                        "clicking a choice pill switches the preview image without saving immediately");
                    findNamed(menu, "previewOverlayApply").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(list.selectedEntry.row.value == "less" && overlay.visible,
                        "clicking Apply Choice saves the previewed option and keeps the overlay open");
                    findNamed(menu, "previewOverlayClose").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    step = 384; break;
                case 384:
                    overlay = findNamed(menu, "previewOverlay");
                    require(!overlay.visible && !list.disableInput && menu.stage.focus == list &&
                        Object(findNamed(menu, "settingsDetails")).previewPath == "textures/preview/gi-low.dds",
                        "clicking Close dismisses the enlarged preview and restores menu focus");
                    userEvent("XButton");
                    step = 385; break;
                case 385:
                    overlay = findNamed(menu, "previewOverlay");
                    var secondScene:DisplayObject = findNamed(menu, "previewScene_1");
                    require(secondScene != null, "multi-scene preview exposes clickable scene pills");
                    secondScene.dispatchEvent(new MouseEvent(MouseEvent.ROLL_OVER));
                    require(findNamed(menu, "previewScene_1") == secondScene,
                        "hovering a scene pill repaints it in place without replacing its sprite");
                    secondScene.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    step = 387; break;
                case 387:
                    overlay = findNamed(menu, "previewOverlay");
                    require(overlay.sceneIndex == 1 && overlay.sceneLabel == "Neon" &&
                        overlay.previewPath == "textures/preview/gi-low-neon.dds",
                        "clicking a scene pill switches to that place");
                    findNamed(menu, "previewOverlaySplit").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    step = 388; break;
                case 388:
                    overlay = findNamed(menu, "previewOverlay");
                    require(overlay.splitView && overlay.leftChoiceIndex == 0 && overlay.rightChoiceIndex == 1 &&
                        overlay.activeSplitSide == 1 && Math.abs(overlay.splitRatioValue - 0.5) < 0.001 &&
                        overlay.leftPreviewPath == "textures/preview/gi-low-neon.dds" &&
                        overlay.rightPreviewPath == "textures/preview/gi-medium-neon.dds",
                        "clicking Split View compares two choices side-by-side at the active place");
                    capture("setting-preview-split");
                    var splitArea:DisplayObject = findNamed(menu, "previewOverlaySplitArea");
                    splitArea.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true, false, 900, 200));
                    require(overlay.splitRatioValue > 0.6 && overlay.splitRatioValue < 0.72,
                        "pressing the split viewport jumps the comparison divider to the cursor");
                    menu.stage.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_MOVE, true, false, 500, 200));
                    var ratioAfterDrag:Number = overlay.splitRatioValue;
                    require(ratioAfterDrag > 0.1 && ratioAfterDrag < 0.25,
                        "dragging the mouse across the split viewport slides the divider continuously");
                    menu.stage.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true));
                    menu.stage.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_MOVE, true, false, 1200, 200));
                    require(Math.abs(overlay.splitRatioValue - ratioAfterDrag) < 0.001,
                        "releasing the mouse button stops split-slider dragging");
                    var ratioBeforeHold:Number = overlay.splitRatioValue;
                    Object(menu).ProcessUserEvent("Right", true);
                    splitRatioAfterTap = overlay.splitRatioValue;
                    require(splitRatioAfterTap > ratioBeforeHold + 0.02,
                        "Right in split view nudges the comparison slider right");
                    Object(menu).ProcessUserEvent("Right", true);
                    require(Math.abs(overlay.splitRatioValue - splitRatioAfterTap) < 0.001,
                        "repeated Right press while held does not double-step the split slider");
                    splitHoldStartedAt = getTimer();
                    step = 391; break;
                case 391:
                    overlay = findNamed(menu, "previewOverlay");
                    require(overlay.splitRatioValue > splitRatioAfterTap + 0.02,
                        "holding Right in split view slides the comparison divider continuously");
                    Object(menu).ProcessUserEvent("Right", false);
                    splitRatioAfterRelease = overlay.splitRatioValue;
                    step = 392; break;
                case 392:
                    overlay = findNamed(menu, "previewOverlay");
                    require(Math.abs(overlay.splitRatioValue - splitRatioAfterRelease) < 0.001,
                        "releasing Right stops continuous split-slider motion");
                    userEvent("RShoulder");
                    step = 389; break;
                case 389:
                    overlay = findNamed(menu, "previewOverlay");
                    require(overlay.splitView && overlay.leftChoiceIndex == 0 && overlay.rightChoiceIndex == 2 &&
                        overlay.rightPreviewPath == "textures/preview/gi-maximum-neon.dds",
                        "RShoulder in split view cycles the right comparison choice");
                    userEvent("Up");
                    step = 390; break;
                case 390:
                    overlay = findNamed(menu, "previewOverlay");
                    require(overlay.splitView && overlay.sceneIndex == 0 && overlay.sceneLabel == "New Atlantis" &&
                        overlay.leftPreviewPath == "textures/preview/gi-low.dds" &&
                        overlay.rightPreviewPath == "textures/preview/gi-maximum.dds",
                        "Up in split view switches both sides to the same place");
                    findNamed(menu, "previewOverlaySplitLeft").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(overlay.activeSplitSide == 0 && overlay.selectedIndex == 0,
                        "clicking the left corner tag focuses the left choice");
                    findNamed(menu, "previewOverlaySplitRight").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(overlay.activeSplitSide == 1 && overlay.selectedIndex == 2,
                        "clicking the right corner tag focuses the right choice");
                    findNamed(menu, "previewOverlayApply").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true));
                    require(list.selectedEntry.row.value == "maximum" && overlay.splitView,
                        "Apply Choice in split view saves the focused side and stays in split view");
                    userEvent("YButton");
                    require(!overlay.splitView && overlay.selectedIndex == 2,
                        "YButton exits split view back to single view on the focused choice");
                    list.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.V));
                    list.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.V));
                    require(overlay.splitView,
                        "holding V enters split view once without repeat-toggling");
                    list.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.V));
                    list.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, Keyboard.V));
                    list.dispatchEvent(new KeyboardEvent(KeyboardEvent.KEY_UP, true, true, 0, Keyboard.V));
                    require(!overlay.splitView && overlay.selectedIndex == 0,
                        "pressing V again exits split view onto the focused side");
                    userEvent("Down");
                    require(overlay.sceneIndex == 1 && overlay.sceneLabel == "Neon",
                        "Down in single view switches to the next place before closing");
                    userEvent("Cancel");
                    step = 378; break;
                case 378:
                    overlay = findNamed(menu, "previewOverlay");
                    previewDetails = findNamed(menu, "settingsDetails");
                    require(!overlay.visible && !list.disableInput && menu.stage.focus == list &&
                        previewDetails.previewScene == 1 &&
                        previewDetails.previewPath == "textures/preview/gi-maximum-neon.dds",
                        "Cancel closes the preview overlay, restores focus, and syncs the active place to SettingsDetails");
                    list.selectedIndex = indexOf("rtExposure"); break;
                case 379:
                    previewDetails = findNamed(menu, "settingsDetails");
                    require(previewDetails.previewVisible && previewDetails.previewPath == "interface/preview/static.dds" &&
                        previewDetails.previewSceneCount == 1 && footerShows("ENTER VALUE"),
                        "slider settings keep XButton for Enter Value while displaying a static preview");
                    findNamed(menu, "settingPreviewFrame").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true)); break;
                case 380:
                    overlay = findNamed(menu, "previewOverlay");
                    require(overlay.visible && overlay.choiceCount == 1 && overlay.sceneCount == 1 &&
                        !findNamed(menu, "previewOverlaySplit").visible && !findNamed(menu, "previewOverlayScenes").visible &&
                        overlay.previewPath == "interface/preview/static.dds",
                        "clicking the details preview enlarges a slider static preview without split or scene controls");
                    findNamed(menu, "previewOverlayBackdrop").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true)); break;
                case 381:
                    require(!Object(findNamed(menu, "previewOverlay")).visible,
                        "clicking the dimmed backdrop closes the preview overlay");
                    list.selectedIndex = indexOf("rtMissing"); break;
                case 382:
                    previewDetails = findNamed(menu, "settingsDetails");
                    require(previewDetails.previewVisible && previewDetails.previewState == "error" &&
                        findText(DisplayObjectContainer(previewDetails), "Preview unavailable") != null,
                        "missing preview files show Preview unavailable cleanly");
                    restorePreviewFixture();
                    startVisibilityFixture();
                    step = 399; break;
                case 399:
                    findNamed(menu,"mod/vis-fixture").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    break;
                case 400:
                    require(list.entryCount == 3 && indexOf("visEnabled") == 0 && indexOf("visMode") == 1 &&
                        indexOf("visNotVanilla") == 2 && indexOf("visWalk") < 0 && indexOf("visApply") < 0 &&
                        indexOf("visExtra") < 0 && findNamed(menu, "Speeds") == null && findNamed(menu, "Extras") == null,
                        "visibleWhen hides unmet settings, actions, and empty sections on initial load");
                    require(visMaster.reads == 1, "forward and shared dependencies evaluate the master condition once on load");
                    pushVisibilityExternalUpdate("visMode", "advanced");
                    break;
                case 401:
                    require(list.entryCount == 5 && indexOf("visForward") == 1 && indexOf("visNotMany") >= 0 &&
                        indexOf("visWalk") < 0 && indexOf("visApply") < 0 &&
                        list.GetDataForEntry(indexOf("visEnabled")).row.value === true,
                        "a sparse mode update inherits the enabled default and matches the second forward choice and negated list");
                    pushVisibilityExternalUpdate("visMode", "matched");
                    break;
                case 402:
                    userEvent("Accept");
                    break;
                case 403:
                    list.selectedIndex = indexOf("visMode");
                    break;
                case 404:
                    require(!navFocused() && list.selectedEntry.row.key == "visMode", "editing visMode before switching to vanilla");
                    key(Keyboard.RIGHT);
                    break;
                case 405:
                    require(list.selectedEntry.row.key == "visMode" && list.selectedEntry.row.value == "vanilla" &&
                        indexOf("visNotVanilla") < 0 && indexOf("visNotMany") < 0 && indexOf("visExtra") >= 0 &&
                        indexOf("visWalk") < 0 && list.entryCount == 5 && findNamed(menu, "Extras") != null && findNamed(menu, "Speeds") == null,
                        "live enum change hides both negated children, reveals an array-matched section, and preserves selection");
                    key(Keyboard.RIGHT);
                    break;
                case 406:
                    require(list.selectedEntry.row.key == "visMode" && list.selectedEntry.row.value == "custom" &&
                        indexOf("visForward") >= 0 && indexOf("visNotVanilla") >= 0 && indexOf("visNotMany") >= 0 &&
                        indexOf("visWalk") >= 0 && indexOf("visApply") >= 0 && indexOf("visExtra") >= 0 &&
                        list.entryCount == 16 && findNamed(menu, "Speeds") != null && findNamed(menu, "Extras") != null,
                        "custom matches all five prerequisites, the first forward choice, and the action while retaining edit mode");
                    list.selectedIndex = indexOf("visEnabled");
                    key(Keyboard.LEFT);
                    break;
                case 407:
                    require(list.entryCount == 1 && list.selectedIndex == 0 && list.selectedEntry.row.key == "visEnabled" &&
                        list.selectedEntry.row.value === false && findNamed(menu, "Speeds") == null &&
                        findNamed(menu, "Extras") == null && findNamed(menu, "General") == null,
                        "disabling the master transitively hides settings, negated children and actions, keeping selection on the master");
                    key(Keyboard.RIGHT);
                    break;
                case 408:
                    require(list.entryCount == 16 && list.selectedIndex == 1 && list.scrollPosition == 0 &&
                        list.selectedEntry.row.key == "visEnabled" && list.selectedEntry.row.value === true &&
                        indexOf("visWalk") >= 0 && visDefinitionReads == 1,
                        "re-enabling master restores saved descendants with header visible and no full definition reload");
                    userEvent("Cancel");
                    findNamed(menu, "Speeds").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    break;
                case 409:
                    require(list.entryCount == 4 && indexOf("visWalk") == 1 && indexOf("visApply") == 3,
                        "the Speeds sidebar section contains both groups and their headings");
                    pushVisibilityExternalUpdate(visInputs[visInput].key, visInputs[visInput].blocked);
                    break;
                case 410:
                    require(list.entryCount == 1 && indexOf("visApply") == 0 && indexOf("visWalk") < 0 &&
                        Object(findNamed(menu, "navigation")).selected.tab == "Speeds",
                        visInputs[visInput].key + " hides the first group while the folded Speeds section stays open");
                    pushVisibilityExternalUpdate(visInputs[visInput].key, visInputs[visInput].allowed);
                    break;
                case 411:
                    require(list.entryCount == 4 && indexOf("visWalk") == 1 && indexOf("visApply") == 3 &&
                        Object(findNamed(menu, "navigation")).selected.tab == "Speeds",
                        "restoring " + visInputs[visInput].key + " reveals the first group in the same section");
                    if (++visInput < visInputs.length) {
                        pushVisibilityExternalUpdate(visInputs[visInput].key, visInputs[visInput].blocked);
                        step = 410;
                    } else pushVisibilityExternalUpdate("visMode", "matched");
                    break;
                case 412:
                    require(list.entryCount == 3 && indexOf("visEnabled") == 0 && findNamed(menu, "Speeds") == null,
                        "external change hiding the entire open sidebar section falls back to the mod page");
                    require(visDefinitionReads == 1 && visMaster.reads == visDefinitionReads + visUpdateReads,
                        "shared prerequisite evaluated once per snapshot across hidden, visible and rebuilt rows");
                    findNamed(menu, "mod/vis-rules").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
                    break;
                case 413:
                    require(list.entryCount == 3 && indexOf("visMissing") < 0 && indexOf("visChild") < 0 &&
                        !ruleRow("visGated").editable && !ruleRow("visRun").editable && findNamed(menu, "Limits") == null,
                        "missing negated reference fails closed and an external group rule hides its descendants");
                    userEvent("Accept");
                    break;
                case 414:
                    list.selectedIndex = indexOf("visGated");
                    break;
                case 415:
                    require(list.selectedEntry.row.key == "visGated" && ruleRow("visGated").value === true &&
                        findText(menu, "Choose Custom in Visibility Fixture.", true) != null,
                        "a disabled setting stays selectable and explains its prerequisite");
                    userEvent("Accept"); key(Keyboard.LEFT); key(Keyboard.B);
                    break;
                case 416:
                    require(ruleRow("visGated").value === true && list.selectedEntry.row.key == "visGated",
                        "disabled setting refuses activation, edits and reset");
                    list.selectedIndex = indexOf("visRun");
                    break;
                case 417:
                    require(!ruleRow("visRun").editable && findText(menu, "Enable local mode or choose Custom.", true) != null,
                        "the disabled action displays its own hint");
                    userEvent("Accept");
                    pushVisibilityExternalUpdate("visLocal", true);
                    break;
                case 418:
                    require(ruleRow("visRun").editable && !ruleRow("visGated").editable && indexOf("visEither") >= 0,
                        "a local anyOf branch can succeed while a referenced foreign setting is hidden");
                    pushVisibilityExternalUpdate("visLocal", false);
                    pushVisibilityExternalUpdate("visMode", "custom");
                    break;
                case 419:
                    require(ruleRow("visGated").editable && ruleRow("visRun").editable && indexOf("visEither") >= 0 &&
                        indexOf("visChild") >= 0 && indexOf("visRange") >= 0 && !ruleRow("visLimit").editable &&
                        !ruleRow("visFixed").editable && !ruleRow("visFixed").conditionDisabled && findNamed(menu, "Limits") != null,
                        "foreign edits restore eligibility, the second OR branch and inclusive float bounds without unlocking a fixed enum");
                    list.selectedIndex = indexOf("visGated");
                    pushVisibilityExternalUpdate("visLevel", "9223372036854775806");
                    pushVisibilityExternalUpdate("visRatio", 0.5);
                    break;
                case 420:
                    require(indexOf("visEither") < 0 && indexOf("visChild") < 0 && indexOf("visLimit") < 0 &&
                        indexOf("visRange") < 0 && indexOf("visRatio") >= 0 && ruleRow("visFixed").conditionDisabled &&
                        findText(menu, "Choose Custom in Visibility Fixture.", true) == null,
                        "strict gt distinguishes adjacent int64 values and strict lt excludes its float boundary");
                    pushVisibilityExternalUpdate("visRatio", -0.26);
                    pushVisibilityExternalUpdate("visLocal", true);
                    pushVisibilityExternalUpdate("visGated", false);
                    break;
                case 421:
                    require(indexOf("visEither") < 0 && indexOf("visRange") < 0 && ruleRow("visLimit").editable &&
                        ruleRow("visRun").editable, "mandatory terms constrain anyOf, gte excludes a smaller float and lte includes it");
                    pushVisibilityExternalUpdate("visLocal", false);
                    pushVisibilityExternalUpdate("visEnabled", false);
                    break;
                case 422:
                    require(!ruleRow("visGated").editable && !ruleRow("visRun").editable &&
                        indexOf("visRatio") < 0 && findNamed(menu, "Limits") == null &&
                        findText(menu, "Choose Custom in Visibility Fixture.", true) != null,
                        "hiding the foreign parent overrides negation and refreshes the selected disabled hint");
                    visActionAvailable = false; ++visActionRevision;
                    break;
                case 423:
                    pushVisibilityExternalUpdate("visEnabled", true);
                    break;
                case 424:
                    require(!ruleRow("visRun").editable && !ruleRow("visRun").conditionDisabled,
                        "satisfying enabledWhen preserves an unavailable action handler");
                    pushVisibilityExternalUpdate("visEnabled", false);
                    visActionAvailable = true; ++visActionRevision;
                    break;
                case 425:
                    require(!ruleRow("visRun").editable && ruleRow("visRun").conditionDisabled && visDefinitionReads == 1,
                        "action refresh cannot bypass enabledWhen and all changes use incremental updates");
                    restoreVisibilityFixture();
                    findNamed(menu,"mods").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); step = 332; break;
                case 332:
                    userEvent("Right"); list.selectedIndex = 0; step = 79; break;
                case 79:
                    Object(menu).BGSCodeObj.launch = function(mod:String, id:String):int { return 2; };
                    Object(menu).BGSCodeObj.pollLaunch = function():Object { return {state:launchState, message:"Preview launch failed"}; };
                    findNamed(menu,"launcher_0").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 80:
                    require(loadingCaptionVisible() && !launcher.mouseChildren, "pending launch shows Loading and blocks card input");
                    launchState = "failed"; break;
                case 81:
                    require(!loadingCaptionVisible() && launcher.mouseChildren, "failed launch restores the caption and card input");
                    findNamed(menu,"launcher_0").dispatchEvent(new MouseEvent(MouseEvent.ROLL_OVER));
                    findNamed(menu,"launcher_0").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_OVER,true));
                    require(findText(menu,"Preview launch failed") != null, "launcher rejection survives hover after the loading card redraws");
                    findNamed(menu,"launcher_1").dispatchEvent(new MouseEvent(MouseEvent.ROLL_OVER));
                    require(findText(menu,"Preview launch failed") != null, "a redraw under a stationary pointer preserves the keyboard launch result");
                    findNamed(menu,"launcher_1").dispatchEvent(new MouseEvent(MouseEvent.MOUSE_MOVE,true));
                    require(findText(menu,"Preview launch failed") == null, "selecting a different launcher clears the previous rejection");
                    launchState = "pending";
                    findNamed(menu,"launcher_0").dispatchEvent(new MouseEvent(MouseEvent.CLICK)); break;
                case 82:
                    require(loadingCaptionVisible(), "failed launch can be retried");
                    launchState = "closing"; break;
                case 83:
                    require(loadingCaptionVisible() && !launcher.mouseChildren, "successful handoff keeps Loading while hide is queued");
                    break;
                case 84:
                    require(loadingCaptionVisible() && !launcher.mouseChildren, "Loading remains visible across closing frames");
                    checkPageHistory();
                    finish(); return;
                }
                if (screenCaptured) { finish(); return; }
                // PNG encoding in this step does not consume the next step's readiness budget.
                waitingSince = getTimer();
            } catch (error:Error) {
                menu.removeEventListener(Event.ENTER_FRAME, advance); trace("[verify] FAIL " + error);
            }
        }
        private function finish():void
        {
            if (requestedScreen && !screenCaptured) throw new Error("Screen was not reached: " + requestedScreen);
            menu.removeEventListener(Event.ENTER_FRAME, advance);
            trace("[verify] PASS" + (requestedScreen ? " screen " + requestedScreen : ""));
        }
        private function checkPageHistory():void
        {
            var movie:Class = menu.loaderInfo.applicationDomain.getDefinition("OSFSettingsMenu") as Class;
            var bridge:Object = {};
            for (var name:String in Object(menu).BGSCodeObj) bridge[name] = Object(menu).BGSCodeObj[name];
            var saved:Object, current:Object;
            bridge.getLastPage = function():Object { return saved; };
            bridge.setCurrentPage = function(page:String, section:String):void { current = {page:page, section:section}; };
            var reopen:Function = function():MovieClip {
                var instance:MovieClip = new movie();
                Object(instance).BGSCodeObj = bridge;
                menu.parent.addChild(instance);
                Object(instance).onCodeObjCreate();
                return instance;
            };
            var instance:MovieClip = reopen();
            require(current.page == "mods", "a fresh menu opens on Home by default");
            instance.dispatchEvent(new Event(Event.ENTER_FRAME));
            var modEntry:DisplayObject = findNamed(instance,"mod/design-preview");
            require(modEntry != null, "the new menu lists the installed mod");
            modEntry.dispatchEvent(new MouseEvent(MouseEvent.CLICK));
            require(findNamed(instance,"Camera") != null, "opening the mod exposes its Camera section");
            findNamed(instance,"Camera").dispatchEvent(new MouseEvent(MouseEvent.CLICK));
            saved = current;
            instance.parent.removeChild(instance);
            instance = reopen();
            require(saved.page == "mod/design-preview" && saved.section == "Camera" && current.page == saved.page &&
                current.section == saved.section && Object(findNamed(instance,"navigation")).selected.tab == "Camera",
                "reopening restores the visited mod section in the sidebar");
            instance.parent.removeChild(instance);
            saved = {page:"mod/design-preview", section:"removed"};
            instance = reopen();
            require(current.page == saved.page && current.section == "", "a removed section opens its mod page");
            instance.parent.removeChild(instance);
            saved = {page:"mod/removed", section:"Camera"};
            instance = reopen();
            require(current.page == "mods", "a removed mod opens Home");
            instance.parent.removeChild(instance);
            saved = {page:"bindings", section:""};
            instance = reopen();
            require(current.page == "bindings" && findNamed(instance,"keybindingsPage").visible, "reopening Keybindings starts its page");
            instance.parent.removeChild(instance);
            // Older builds stored the first group's ID. Only the second Speeds group is now visible.
            for each (var row:Object in visRows) {
                if (row.key == "visEnabled") row.value = true;
                if (row.key == "visMode") row.value = "custom";
                if (row.key == "visLevel") row.value = "0";
            }
            bridge.getRows = function():Array { return visRows; };
            saved = {page:"mod/vis-fixture", section:"Speeds - Custom"};
            instance = reopen();
            require(current.page == saved.page && current.section == "Speeds" &&
                Object(findNamed(instance, "navigation")).selected.tab == "Speeds",
                "reopening a saved group restores its folded section when the first group is hidden");
            instance.parent.removeChild(instance);
            saved = {page:"mod/dense", section:""};
            checkDenseVisibility(bridge, reopen);
        }
        private function checkDenseVisibility(bridge:Object, reopen:Function):void
        {
            // Each enabled setting requires every earlier setting. Count predicate reads instead of timing Ruffle.
            var rows:Array = [], probes:Array = [];
            for (var i:int = 0; i < 24; ++i) {
                var row:Object = {mod:"dense", modTitle:"Dense", group:"Flags", groupTitle:"Flags",
                    key:"flag" + i, title:"Flag " + i, type:"bool", value:true, defaultValue:true, editable:true};
                if (i) row.visibleWhen = [];
                for each (var parent:Object in rows) {
                    var probe:VisibilityProbe = new VisibilityProbe({key:parent.key, values:[true]});
                    probes.push(probe);
                    row.visibleWhen.push(probe);
                }
                rows.push(row);
            }
            bridge.getRows = function():Array { return rows; };
            var instance:MovieClip = reopen();
            var once:Boolean = true;
            for each (probe in probes) if (probe.reads != 1) once = false;
            require(Object(findNamed(instance, "navigation")).selected.count == 24 && probes.length == 276 && once,
                "24 mutually overlapping settings display with exactly one read of each of 276 conditions");
            instance.parent.removeChild(instance);
        }
        private function animationModCount():String
        {
            var row:DisplayObjectContainer = findNamed(menu, "mod/design-preview") as DisplayObjectContainer;
            if (row && row.visible) {
                for (var i:int = 0; i < row.numChildren; ++i) {
                    var field:TextField = row.getChildAt(i) as TextField;
                    if (field && field.visible && /^\d+$/.test(field.text)) return field.text;
                }
            }
            return "";
        }
        private function readyForStep():Boolean
        {
            // Removing the fixture and opening Issues happen together. The sidebar
            // updates after the menu's next revision poll, separately from the list.
            if (step == 53) return list.selectedEntry && list.selectedEntry.row.type == "issue" &&
                animationModCount() == countBeforeSceneBindings;
            if (step == 310) return list.entryCount == 3;
            if (step == 313) return list.selectedEntry && list.selectedEntry.row.slots && list.selectedEntry.row.slots[1].value == 78;
            if (step == 316) return Object(findNamed(menu,"keybindingsPage")).gamepad;
            if (step == -10 || step == -5 || step == -1) return Object(menu).startupPhase == "ready" && list != null;
            if (step == -2) return list.selectedEntry && !list.selectedEntry.row.editable;
            // Enter Home, open its first mod and type only after the new page owns keyboard focus.
            if (step == 233 || step == 0) return !navFocused() && menu.stage.focus == list && !list.disableInput &&
                list.selectedEntry && (step == 233 ? list.entryCount == 3 : list.selectedEntry.row.key == "autoAdvance");
            if (step == 230 || step == 35 || step == 48) return list.entryCount == 41;
            if (step == 231 || step == 232) return Object(findNamed(menu,"keybindingsPage")).state == "ready" &&
                list.entryCount == (step == 231 ? 0 : 1);
            if (step == 100 || step == 105) return Object(findNamed(menu,"keybindingsPage")).gamepad;
            if (step == 103) return !Object(findNamed(menu,"keybindingsPage")).gamepad;
            // The device switch can publish before the refreshed binding snapshot arrives.
            if (step == 108) return !Object(findNamed(menu,"keybindingsPage")).gamepad &&
                list.selectedEntry && list.selectedEntry.row.value == "F10";
            if (step == 61) {
                var first:Object = findNamed(menu,"launcher_0");
                return first && first.row.title == "Ship Planner";
            }
            if (step == 63) return !launcher.visible;
            if (step == 65) return findNamed(menu,"homeEmpty").visible;
            // Locked alone is left over from the empty state; wait for the interfaces to arrive.
            if (step == 68) return launcher.locked && launcher.visible;
            if (step == 70) return launcher.visible && !launcher.locked;
            if (step == 200) return indexOf("panelNumber") >= 0;
            if (step == 345) return panelIssueReads >= 2;
            if (step == 347) return panelActionReads > 0;
            if (step == 209) return list.entryCount && list.GetDataForEntry(0).row.previewGeneration == 2;
            if (step == 211) return list.entryCount && list.GetDataForEntry(0).row.previewGeneration == 3;
            if (step == 223) return launcher.count == 13;
            if (step == 224) return launcher.visible && launcher.count == 3 && list.entryCount == 19;
            if (step == 236) return findNamed(menu,"keybindingsPage").visible && Object(findNamed(menu,"keybindingsPage")).filtered().length > 0;
            if (step == 393) return launcher.visible && launcher.count == 1 && list.entryCount > 0;
            if (step == 226) return launcher.visible && launcher.count == 10;
            if (step == 212) return list.entryCount == 3 && list.selectedEntry.row.mod == "design-preview" &&
                list.selectedEntry.row.summary == "13 SETTINGS  |  2 ACTIONS  |  1 EXTENSION";
            if (step == 370) return indexOf("rtReflections") >= 0 && Object(findNamed(menu, "settingsDetails")).previewState == "loaded";
            if (step == 386) return Object(findNamed(menu, "settingsDetails")).previewPath == "textures/preview/rt-off-neon.dds" &&
                Object(findNamed(menu, "settingsDetails")).previewState == "loaded";
            if (step == 371) return !navFocused() && !list.disableInput;
            if (step == 373) return list.selectedEntry && list.selectedEntry.row.value === true &&
                Object(findNamed(menu, "settingsDetails")).previewPath == "textures/preview/rt-on-neon.dds" &&
                Object(findNamed(menu, "settingsDetails")).previewState == "loaded";
            if (step == 374) return list.selectedEntry && list.selectedEntry.row.key == "rtQuality" &&
                Object(findNamed(menu, "settingsDetails")).previewPath == "textures/preview/gi-medium.dds" &&
                Object(findNamed(menu, "settingsDetails")).previewState == "loaded";
            if (step == 375) return Object(findNamed(menu, "previewOverlay")).visible &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 376) return Object(findNamed(menu, "previewOverlay")).previewPath == "textures/preview/gi-maximum.dds" &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 383) return Object(findNamed(menu, "previewOverlay")).previewPath == "textures/preview/gi-low.dds" &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 384) return !Object(findNamed(menu, "previewOverlay")).visible &&
                Object(findNamed(menu, "settingsDetails")).previewPath == "textures/preview/gi-low.dds" &&
                Object(findNamed(menu, "settingsDetails")).previewState == "loaded";
            if (step == 385) return Object(findNamed(menu, "previewOverlay")).visible &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 387) return Object(findNamed(menu, "previewOverlay")).previewPath == "textures/preview/gi-low-neon.dds" &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 388) return Object(findNamed(menu, "previewOverlay")).splitView &&
                Object(findNamed(menu, "previewOverlay")).leftPreviewPath == "textures/preview/gi-low-neon.dds" &&
                Object(findNamed(menu, "previewOverlay")).rightPreviewPath == "textures/preview/gi-medium-neon.dds" &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 391) return getTimer() - splitHoldStartedAt >= 260 &&
                Object(findNamed(menu, "previewOverlay")).splitRatioValue > splitRatioAfterTap + 0.02;
            if (step == 389) return Object(findNamed(menu, "previewOverlay")).rightPreviewPath == "textures/preview/gi-maximum-neon.dds" &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 390) return Object(findNamed(menu, "previewOverlay")).leftPreviewPath == "textures/preview/gi-low.dds" &&
                Object(findNamed(menu, "previewOverlay")).rightPreviewPath == "textures/preview/gi-maximum.dds" &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 378) return !Object(findNamed(menu, "previewOverlay")).visible &&
                Object(findNamed(menu, "settingsDetails")).previewPath == "textures/preview/gi-maximum-neon.dds" &&
                Object(findNamed(menu, "settingsDetails")).previewState == "loaded";
            if (step == 379) return list.selectedEntry && list.selectedEntry.row.key == "rtExposure" &&
                Object(findNamed(menu, "settingsDetails")).previewPath == "interface/preview/static.dds" &&
                Object(findNamed(menu, "settingsDetails")).previewState == "loaded";
            if (step == 380) return Object(findNamed(menu, "previewOverlay")).visible &&
                Object(findNamed(menu, "previewOverlay")).previewState == "loaded";
            if (step == 382) return list.selectedEntry && list.selectedEntry.row.key == "rtMissing" &&
                Object(findNamed(menu, "settingsDetails")).previewState == "error";
            if (step == 399) return findNamed(menu, "mod/vis-fixture") != null;
            if (step == 400) return indexOf("visEnabled") >= 0 && indexOf("visWalk") < 0;
            if (step == 401) return indexOf("visForward") >= 0;
            if (step == 402 || step == 412) return list.entryCount == 3 && indexOf("visEnabled") == 0;
            if (step == 403) return !navFocused() && !list.disableInput;
            if (step == 404) return !navFocused() && list.selectedEntry && list.selectedEntry.row.key == "visMode";
            if (step == 405) return indexOf("visExtra") >= 0 && indexOf("visNotVanilla") < 0;
            if (step == 406) return indexOf("visWalk") >= 0 && indexOf("visApply") >= 0;
            if (step == 407) return list.entryCount == 1 && list.selectedEntry && list.selectedEntry.row.value === false;
            if (step == 408) return list.entryCount == 16 && list.selectedEntry && list.selectedEntry.row.value === true;
            if (step == 409 || step == 411) return indexOf("visWalk") >= 0 && indexOf("visEnabled") < 0;
            if (step == 410) return indexOf("visWalk") < 0;
            if (step == 413) return indexOf("visGated") >= 0;
            if (step == 414) return !navFocused() && !list.disableInput;
            if (step == 418) return indexOf("visEither") >= 0;
            if (step == 419) return indexOf("visRatio") >= 0;
            if (step == 420) return indexOf("visEither") < 0;
            if (step == 421) return ruleRow("visRatio").value == -0.26;
            if (step == 422) return indexOf("visRatio") < 0;
            if (step == 423) return ruleRow("visRun").baseEditable === false;
            if (step == 424) return indexOf("visRatio") >= 0;
            if (step == 425) return indexOf("visRatio") < 0 && ruleRow("visRun").baseEditable === true;
            if (step == 332) return list.entryCount == 3 && list.selectedEntry && list.selectedEntry.row.mod == "design-preview" &&
                list.selectedEntry.row.summary == "13 SETTINGS  |  2 ACTIONS  |  1 EXTENSION";
            return true;
        }
        private function loadingCaptionVisible():Boolean
        {
            var localization:Object = menu.loaderInfo.applicationDomain.getDefinition("Localization");
            return findText(DisplayObjectContainer(findNamed(menu,"launcher_0")), localization.text("home.loading")) != null;
        }
        private function checkShoulderNavigation(sidebar:Boolean):void
        {
            // Entry settles in a previous verification step. The shoulder taps
            // themselves stay back-to-back to catch duplicate release handling.
            for (var i:int = 0; i < 4; ++i) {
                var name:String = i % 2 == 0 ? "RShoulder" : "LShoulder";
                var expected:String = i % 2 == 0 ? "hotkeys" : "freeCamera";
                var context:String = sidebar ? "sidebar" : "page";
                Object(menu).ProcessUserEvent(name, true);
                require(list.selectedEntry.row.key == expected, context + " shoulder tap " + i + " changes page on press");
                Object(menu).ProcessUserEvent(name, false);
                require(list.selectedEntry.row.key == expected && navFocused() == sidebar,
                    context + " shoulder release keeps the page and focus");
            }
        }
        private function startPanelFixture():void
        {
            var bridge:Object = Object(menu).BGSCodeObj;
            panelBridge = {getRows:bridge.getRows, getActionStates:bridge.getActionStates, getIssues:bridge.getIssues, revision:bridge.revision, getValueUpdates:bridge.getValueUpdates,
                setBool:bridge.setBool, setInt:bridge.setInt, setFloat:bridge.setFloat, setEnum:bridge.setEnum, invokeAction:bridge.invokeAction};
            panelRows = panelBridge.getRows();
            var advanced:Array = panelRows.filter(function(row:Object, index:int, source:Array):Boolean {
                return row.page == "design-preview" && row.group == "Advanced";
            });
            panelRows = panelRows.filter(function(row:Object, index:int, source:Array):Boolean {
                return row.page != "design-preview" || row.group != "Advanced";
            });
            var debug:Object = advanced.shift();
            debug.value = false;
            var disabled:Object = panelRow("panelDisabled", "bool", false); disabled.editable = false;
            var number:Object = panelRow("panelNumber", "int", "2"); number.minimum = "0"; number.maximum = "9";
            var choice:Object = panelRow("panelEnum", "enum", "first");
            choice.options = [{value:"first", label:"First"}, {value:"second", label:"Second"}];
            var binding:Object = panelRow("panelKey", "key", 115); binding.allowUnbound = true; binding.valueName = "F4";
            disabled.title = "Use scene overrides";
            number.title = "Transition steps"; number.hint = "Choose how many steps to use between stages.";
            number.defaultKnown = true; number.defaultValue = "2";
            choice.title = "Transition order"; binding.title = "Preview shortcut";
            var int64Row:Object = panelRow("panelInt64", "int", "9223372036854775806");
            int64Row.slider = false; int64Row.defaultKnown = true; int64Row.defaultValue = "9223372036854775806";
            int64Row.title = "World seed"; int64Row.hint = "An unbounded 64-bit integer edited by direct entry.";
            var floatRow:Object = panelRow("panelFloat", "float", 1.5);
            floatRow.slider = false; floatRow.minimum = "0"; floatRow.decimals = -1;
            floatRow.defaultKnown = true; floatRow.defaultValue = 1.5;
            floatRow.title = "Gravity scale"; floatRow.hint = "A non-slider float with a lower bound.";
            panelRows = panelRows.concat([debug, disabled, number, choice, binding], advanced, [int64Row, floatRow]);
            panelGeneration = 1; panelWrites = 0; panelActions = 0;
            panelUpdates = []; panelDiagnostics = panelIssueReads = panelDefinitionReads = panelActionRevision = panelActionReads = 0;
            bridge.getRows = function(scope:String = ""):Array {
                ++panelDefinitionReads;
                var copies:Array = [];
                for each (var row:Object in panelRows) {
                    var copy:Object = {};
                    for (var field:String in row) copy[field] = row[field];
                    copy.previewGeneration = panelGeneration;
                    copies.push(copy);
                }
                return copies;
            };
            bridge.getActionStates = function():Array {
                ++panelActionReads;
                var states:Array = [];
                for each (var row:Object in panelRows) {
                    if (row.type != "action") continue;
                    states.push({mod:row.mod, key:row.key, message:row.message, actionState:row.actionState,
                        actionStatus:row.actionStatus, editable:row.editable});
                }
                return states;
            };
            bridge.revision = function():String { return "0:" + panelUpdates.length + ":" + panelActionRevision + ":0:" + panelDiagnostics + ":" + panelGeneration; };
            bridge.getIssues = function():Array { ++panelIssueReads; return panelBridge.getIssues(); };
            bridge.getValueUpdates = function(since:String):Array { return panelUpdates.slice(int(since)); };
            bridge.setBool = function(mod:String, key:String, value:Boolean):Object { return savePanelValue(mod, key, value); };
            bridge.setInt = function(mod:String, key:String, value:String):Object { return savePanelValue(mod, key, value); };
            bridge.setFloat = function(mod:String, key:String, value:Number):Object { return savePanelValue(mod, key, value); };
            bridge.setEnum = function(mod:String, key:String, value:String):Object { return savePanelValue(mod, key, value); };
            bridge.invokeAction = function(mod:String, key:String):Object { ++panelActions; return panelBridge.invokeAction(mod, key); };
        }
        private function panelRow(key:String, type:String, value:*):Object
        {
            return {mod:"design-addon", modTitle:"Animation Extras", page:"design-preview", pageTitle:"OSF Animation", groupSource:"Animation Extras",
                modDescription:"Panel regression fixture", group:"Advanced",
                groupTitle:"Advanced", key:key, type:type, title:key, hint:"Panel edit-session regression", value:value, editable:true,
                defaultKnown:false};
        }
        private function savePanelValue(mod:String, key:String, value:*):Object
        {
            for each (var row:Object in panelRows) if (row.mod == mod && row.key == key) {
                require(row.editable, "disabled panel settings never reach the save bridge");
                ++panelWrites; row.value = value;
                panelUpdates.push({mod:mod, key:key, value:value});
                return {ok:true};
            }
            throw new Error("unexpected panel setting save: " + mod + "/" + key);
        }
        private function movePanelNumberFirst():void
        {
            var number:Object;
            for each (var row:Object in panelRows) if (row.key == "panelNumber") number = row;
            panelRows = panelRows.filter(function(item:Object, index:int, source:Array):Boolean { return item.key != "panelNumber"; });
            panelRows.unshift(number);
        }
        private function clickAt(clip:DisplayObject, x:Number, y:Number):void
        {
            clip.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true, false, x, y));
            clip.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true, false, x, y));
            clip.dispatchEvent(new MouseEvent(MouseEvent.CLICK, true, false, x, y));
        }
        private function restorePanelFixture():void
        {
            var bridge:Object = Object(menu).BGSCodeObj;
            for (var field:String in panelBridge) bridge[field] = panelBridge[field];
            panelRows = null; panelBridge = null;
        }
        private function startPreviewFixture():void
        {
            var bridge:Object = Object(menu).BGSCodeObj;
            previewBridge = {getRows:bridge.getRows, revision:bridge.revision,
                setBool:bridge.setBool, setEnum:bridge.setEnum, setInt:bridge.setInt};
            var baseRows:Array = previewBridge.getRows();
            var rtRows:Array = [
                {mod:"design-preview", modTitle:"OSF Animation", page:"design-preview", pageTitle:"OSF Animation",
                    groupSource:"", modDescription:"Preview image fixture", group:"Ray Tracing", groupTitle:"Ray Tracing",
                    key:"rtReflections", type:"bool", title:"Ray-traced reflections",
                    hint:"Render real-time ray-traced reflections on metallic and glass surfaces.",
                    value:false, defaultValue:false, editable:true, defaultKnown:true,
                    previewFalse:[
                        {path:"textures/preview/rt-off.dds", label:"New Atlantis"},
                        {path:"textures/preview/rt-off-neon.dds", label:"Neon"}
                    ],
                    previewTrue:[
                        {path:"textures/preview/rt-on.dds", label:"New Atlantis"},
                        {path:"textures/preview/rt-on-neon.dds", label:"Neon"}
                    ]},
                {mod:"design-preview", modTitle:"OSF Animation", page:"design-preview", pageTitle:"OSF Animation",
                    groupSource:"", modDescription:"Preview image fixture", group:"Ray Tracing", groupTitle:"Ray Tracing",
                    key:"rtQuality", type:"enum", title:"Global illumination quality",
                    hint:"Choose how many indirect light bounces are computed each frame.",
                    value:"medium", defaultValue:"medium", editable:true, defaultKnown:true,
                    options:[
                        {value:"less", label:"Less", preview:[
                            {path:"textures/preview/gi-low.dds", label:"New Atlantis"},
                            {path:"textures/preview/gi-low-neon.dds", label:"Neon"}
                        ]},
                        {value:"medium", label:"Medium", preview:[
                            {path:"textures/preview/gi-medium.dds", label:"New Atlantis"},
                            {path:"textures/preview/gi-medium-neon.dds", label:"Neon"}
                        ]},
                        {value:"maximum", label:"Maximum", preview:[
                            {path:"textures/preview/gi-maximum.dds", label:"New Atlantis"},
                            {path:"textures/preview/gi-maximum-neon.dds", label:"Neon"}
                        ]}
                    ]},
                {mod:"design-preview", modTitle:"OSF Animation", page:"design-preview", pageTitle:"OSF Animation",
                    groupSource:"", modDescription:"Preview image fixture", group:"Ray Tracing", groupTitle:"Ray Tracing",
                    key:"rtExposure", type:"int", title:"Exposure bias",
                    hint:"Fine-tune highlight brightness. Click the preview image to inspect it full size.",
                    value:"0", defaultValue:"0", minimum:"-5", maximum:"5", editable:true, defaultKnown:true,
                    slider:true, sliderMinimum:-5, sliderMaximum:5, sliderStep:1, sliderScale:1, sliderSteps:11,
                    preview:"interface/preview/static.dds"},
                {mod:"design-preview", modTitle:"OSF Animation", page:"design-preview", pageTitle:"OSF Animation",
                    groupSource:"", modDescription:"Preview image fixture", group:"Ray Tracing", groupTitle:"Ray Tracing",
                    key:"rtMissing", type:"bool", title:"Missing preview fallback",
                    hint:"Verifies graceful fallback when a preview asset is absent.",
                    value:true, defaultValue:true, editable:true, defaultKnown:true,
                    preview:"textures/preview/missing.dds"}
            ];
            previewFixtureRows = rtRows.concat(baseRows);
            previewFixtureRev = 1;
            bridge.getRows = function(scope:String = ""):Array {
                var copies:Array = [];
                for each (var row:Object in previewFixtureRows) {
                    var copy:Object = {};
                    for (var key:String in row) copy[key] = row[key];
                    copies.push(copy);
                }
                return copies;
            };
            bridge.revision = function():String { return "preview-fixture:" + previewFixtureRev; };
            var saveFixture:Function = function(mod:String, key:String, value:*):Object {
                for each (var row:Object in previewFixtureRows) {
                    if (row.mod == mod && row.key == key) {
                        row.value = value;
                        ++previewFixtureRev;
                        return {ok:true, error:""};
                    }
                }
                return {ok:false, error:"Unknown preview fixture setting."};
            };
            bridge.setBool = function(mod:String, key:String, value:Boolean):Object { return saveFixture(mod, key, value); };
            bridge.setEnum = function(mod:String, key:String, value:String):Object { return saveFixture(mod, key, value); };
            bridge.setInt = function(mod:String, key:String, value:String):Object { return saveFixture(mod, key, value); };
        }
        private function restorePreviewFixture():void
        {
            var bridge:Object = Object(menu).BGSCodeObj;
            for (var field:String in previewBridge) bridge[field] = previewBridge[field];
            previewFixtureRows = null; previewBridge = null;
        }
        private function ruleRow(key:String):Object
        {
            var index:int = indexOf(key);
            if (index < 0) throw new Error("Missing condition row " + key);
            return list.GetDataForEntry(index).row;
        }
        private function startVisibilityFixture():void
        {
            var bridge:Object = Object(menu).BGSCodeObj;
            visBridge = {getRows:bridge.getRows, revision:bridge.revision, getValueUpdates:bridge.getValueUpdates,
                setBool:bridge.setBool, setEnum:bridge.setEnum, getActionStates:bridge.getActionStates,
                invokeAction:bridge.invokeAction, reset:bridge.reset};
            // Count reads of the actual exported prerequisite shared by the forward reference and its siblings.
            for each (var row:Object in visRows) {
                if (row.key == "visMode") {
                    visMaster = new VisibilityProbe(row.visibleWhen[0]);
                    row.visibleWhen[0] = visMaster;
                }
            }
            require(visMaster != null, "native visibility fixture reached the menu preview");
            visUpdates = [];
            bridge.getRows = function(scope:String = ""):Array {
                ++visDefinitionReads;
                var copies:Array = visBridge.getRows();
                for each (var source:Object in visRows) {
                    var copy:Object = {};
                    for (var field:String in source) copy[field] = source[field];
                    copies.push(copy);
                }
                return copies;
            };
            bridge.revision = function():String { return "0:" + visUpdates.length + ":" + visActionRevision + ":0:0:1"; };
            bridge.getActionStates = function():Array {
                return [{mod:"vis-rules", key:"visRun", editable:visActionAvailable}];
            };
            bridge.invokeAction = bridge.reset = function(mod:String, key:String):Object {
                throw new Error("Disabled control received input: " + mod + "/" + key);
            };
            bridge.getValueUpdates = function(since:String):Array {
                ++visUpdateReads;
                return visUpdates.slice(int(since));
            };
            bridge.setBool = bridge.setEnum = function(mod:String, key:String, value:*):Object {
                if (mod != "vis-fixture") throw new Error("Unexpected write to " + mod);
                pushVisibilityExternalUpdate(key, value);
                return {ok:true, error:""};
            };
        }
        private function pushVisibilityExternalUpdate(key:String, value:*):void
        {
            for each (var row:Object in visRows) {
                if (row.key == key) {
                    row.value = value;
                    visUpdates.push({mod:row.mod, key:key, value:value});
                    return;
                }
            }
            throw new Error("Unknown visibility fixture setting: " + key);
        }
        private function restoreVisibilityFixture():void
        {
            var bridge:Object = Object(menu).BGSCodeObj;
            for (var field:String in visBridge) bridge[field] = visBridge[field];
            visUpdates = null; visBridge = null;
        }
        private function checkLocalization():void
        {
            var localization:Object = menu.loaderInfo.applicationDomain.getDefinition("Localization");
            require(localization.text("counts.issues", {count:4}) == "Issues: 4", "issue count substitutes a number");
            require(localization.text("counts.issues", {count:0}) == "Issues: 0", "zero count is preserved");
            require(localization.text("counts.issues") == "Issues: {count}", "omitted parameters leave tokens intact");
            try {
                localization.initialize({probe:"{name}: {count}/{count}; {missing}; {empty}.", "counts.issues":"報告: {count}"});
                require(localization.text("counts.issues", {count:4}) == "報告: 4", "translated count substitutes a number");
                require(localization.text("probe", {name:"$& $1 {count} 日本語", count:0, empty:""}) ==
                    "$& $1 {count} 日本語: 0/0; {missing}; .", "repeated tokens, literal values, empty values and unknown tokens are preserved");
                require(localization.text("counts.mods", {count:3}) == "Mods: 3", "missing translation uses English with parameters");
                localization.initialize({probe:"設定{count}件 / 拡張{count}件 / {unknown}", braces:"{{count}} {} {bad-name} {count"});
                require(localization.text("probe", {count:3}) == "設定3件 / 拡張3件 / {unknown}", "multibyte labels preserve text around repeated counts");
                require(localization.text("braces", {count:3}) == "{3} {} {bad-name} {count", "invalid and incomplete tokens remain literal");
            } finally { localization.initialize(null); }
            var detailClass:Class = menu.loaderInfo.applicationDomain.getDefinition("HomeDetails") as Class;
            var details:Object = new detailClass();
            details.show({type:"mod", mod:"layout-test", title:"Badge layout", hint:"",
                chips:["ALPHA SETTINGS 12345", "BETA ACTIONS 67890", "GAMMA INTERFACES 12345"], hotkeys:[]}, 100);
            var firstChip:TextField = findText(details as DisplayObjectContainer, "ALPHA SETTINGS 12345");
            var lastChip:TextField = findText(details as DisplayObjectContainer, "GAMMA INTERFACES 12345");
            require(firstChip != null && lastChip != null && lastChip.y > firstChip.y,
                "wide Home badges wrap without shortening labels that fit individually");
            var style:Object = menu.loaderInfo.applicationDomain.getDefinition("MenuStyle");
            require(details.getBounds(details).right <= style.DETAIL_WIDTH + 1,
                "wrapped Home badges remain inside the detail panel");
        }
        // The detail pane repeats some footer labels, so footer checks search only the button bar.
        private function checkPaletteSwitch():void
        {
            var type:Class = menu.loaderInfo.applicationDomain.getDefinition("MenuPalette") as Class;
            var original:Object = Object(type).active;
            var next:Object = Object(type).fromColors({selectionFill:original.selectionFill == 0xFFD258 ? 0x2F6F9F : 0xFFD258});
            var selection:int = list.selectedIndex, scroll:int = list.scrollPosition;
            var focused:Boolean = navFocused();
            var pixel:BitmapData = new BitmapData(1, 1, false);
            var selected:DisplayObject = list.FindClipForEntry(selection) as DisplayObject;
            var bounds:Rectangle = selected.getBounds(menu);
            var sample:Matrix = new Matrix(1, 0, 0, 1, -bounds.x - 5, -bounds.y - 5);
            Object(menu).applyPalette(next);
            pixel.draw(menu, sample);
            require(pixel.getPixel(0, 0) == next.selectionFill, "live palette repaints the selected pooled row");
            require(list.selectedIndex == selection && list.scrollPosition == scroll && navFocused() == focused,
                "changing a palette keeps page focus, selection and scroll");
            Object(menu).applyPalette(original);
            pixel.draw(menu, sample);
            require(pixel.getPixel(0, 0) == original.selectionFill, "restoring the palette repaints the same row");
            pixel.dispose();
        }
        private function footerShows(text:String):Boolean
        {
            for (var i:int = 0; i < menu.numChildren; ++i) {
                var child:Object = menu.getChildAt(i);
                if ("RefreshButtons" in child) return findText(child as DisplayObjectContainer, text) != null;
            }
            return false;
        }
        private function findText(container:DisplayObjectContainer, text:String, substring:Boolean = false):TextField
        {
            if (!container.visible) return null;
            for (var i:int = 0; i < container.numChildren; ++i) {
                var child:DisplayObject = container.getChildAt(i);
                if (!child.visible) continue;
                if (child is TextField && (substring ? TextField(child).text.indexOf(text) >= 0 : TextField(child).text == text)) return child as TextField;
                if (child is DisplayObjectContainer) {
                    var result:TextField = findText(child as DisplayObjectContainer, text, substring);
                    if (result) return result;
                }
            }
            return null;
        }
        private function requireGlyphs(text:String):void
        {
            var field:TextField = findText(menu, text);
            require(field != null, "custom text present: " + text);
            var embedded:Boolean = false;
            for each (var font:Font in Font.enumerateFonts(false)) {
                if (font.fontName == field.defaultTextFormat.font) embedded = true;
            }
            require(embedded, "custom text uses an embedded game font: " + text);
            // Right-aligned labels can render outside a fixed 96px sample.
            var first:BitmapData = new BitmapData(Math.ceil(field.width), Math.ceil(field.height), true, 0);
            var second:BitmapData = new BitmapData(first.width, first.height, true, 0);
            field.text = "M"; first.draw(field);
            field.text = "I"; second.draw(field);
            field.text = text;
            var visible:Boolean = !first.getColorBoundsRect(0xFF000000, 0, false).isEmpty() &&
                                  !second.getColorBoundsRect(0xFF000000, 0, false).isEmpty();
            var difference:Object = first.compare(second);
            var distinct:Boolean = difference is BitmapData;
            if (distinct) BitmapData(difference).dispose();
            first.dispose(); second.dispose();
            require(visible && distinct, "custom font renders distinct glyphs: " + text);
        }
        private function checkBindingPolicy():void
        {
            var policy:Object = menu.loaderInfo.applicationDomain.getDefinition("KeybindingsData");
            var native:Object = {sInputName:"same",uContextID:0,bGamepadEntry:false,bIsDivider:false,bReadOnly:false,bRequired:true,
                MainBinding:{aPCKeyName:["Localized key"],aButtonName:["glyph"]},AltBinding:{aPCKeyName:[],aButtonName:[]}};
            var joined:Array = policy.join([native], [{type:"hotkey",action:"same",registered:false,title:"Wrong owner"}],
                [{action:"same",context:1,device:0,slot:0,key:77,modifier:255},
                 {action:"same",context:0,device:1,slot:1,key:0,modifier:162}],function(row:Object):String { return "Native translated label"; });
            require(joined.length == 1 && joined[0].title == "Native translated label" && joined[0].source == "Game","only explicitly registered metadata changes native ownership and labels");
            require(joined[0].records.length == 1 && joined[0].records[0].slot == 1 && joined[0].records[0].device == 1,"action matching includes context, device and alternate slot");
            require(joined[0].binding.bRequired && joined[0].binding.MainBinding.aButtonName[0] == "glyph","native required flag and glyph data preserved");
            require(policy.filter(joined,"", "all",162).length == 1 && policy.filter(joined,"", "all",77).length == 0,"modifier identity is numeric, never inferred from localized strings");
            joined = policy.join([native],[],[],function(row:Object):String { return "Missing"; });
            require(!joined[0].available && !joined[0].editable,"missing numeric data is unavailable, not editable unbound");
            native.bGamepadEntry = true;
            native.MainBinding = {aPCKeyName:[],aButtonName:["Xenon_L1","Xenon_Y"]};
            joined = policy.join([native],[],[
                {action:"same",context:0,device:0,slot:0,key:256,modifier:255},
                {action:"same",context:0,device:2,slot:0,key:32768,modifier:256}],function(row:Object):String { return "Controller"; });
            require(joined[0].records.length == 1 && joined[0].gamepad && joined[0].editable, "controller action joins only its own device family");
            require(policy.filter(joined,"shoulder", "all",256).length == 1 && policy.filter(joined,"triangle", "all",32768).length == 1,
                "controller names and both chord members are searchable");
            require(!policy.includes(joined[0].records[0],256), "controller modifier cannot match a keyboard filter");
            // This menu's own key leads the list however Controls orders it.
            var pinned:Array = policy.join(
                [{sInputName:"vanilla",uContextID:0,bGamepadEntry:false,bIsDivider:false,bReadOnly:false,bRequired:false,
                    MainBinding:{aPCKeyName:["E"],aButtonName:[]},AltBinding:{aPCKeyName:[],aButtonName:[]}},
                 {sInputName:"osfsettings/openMenu",uContextID:0,bGamepadEntry:false,bIsDivider:false,bReadOnly:false,bRequired:false,
                    MainBinding:{aPCKeyName:["F10"],aButtonName:[]},AltBinding:{aPCKeyName:[],aButtonName:[]}}],
                [{type:"hotkey",action:"osfsettings/openMenu",registered:true,mod:policy.SELF_MOD,key:policy.OPEN_MENU,
                    title:"Open mod settings",modTitle:"OSF Settings"}],
                [{action:"vanilla",context:0,device:0,slot:0,key:69,modifier:255},
                 {action:"osfsettings/openMenu",context:0,device:0,slot:0,key:121,modifier:255}],
                function(row:Object):String { return "Native"; });
            require(pinned.length == 2 && pinned[0].mod == policy.SELF_MOD && pinned[0].key == policy.OPEN_MENU &&
                pinned[1].source == "Game", "the key that opens this menu leads the bindings list");
        }
        private function findInput(container:DisplayObjectContainer):TextField
        {
            if (!container.visible) return null;
            for (var i:int = 0; i < container.numChildren; ++i) {
                var child:DisplayObject = container.getChildAt(i);
                if (child is TextField && TextField(child).type == "input") return child as TextField;
                if (child is DisplayObjectContainer) {
                    var result:TextField = findInput(child as DisplayObjectContainer); if (result) return result;
                }
            }
            return null;
        }
        private function findNamed(container:DisplayObjectContainer, name:String):DisplayObject
        {
            for (var i:int = 0; i < container.numChildren; ++i) {
                var child:DisplayObject = container.getChildAt(i);
                if (child.name == name) return child;
                if (child is DisplayObjectContainer) {
                    var result:DisplayObject = findNamed(child as DisplayObjectContainer, name); if (result) return result;
                }
            }
            return null;
        }
        private function checkIssueVersions():void
        {
            var panel:Object = findNamed(menu,"issueDetails");
            var localization:Object = menu.loaderInfo.applicationDomain.getDefinition("Localization");
            var cases:Array = [
                {name:"short", installed:"2.0.0", required:"2.1.0"},
                {name:"missing", installed:"", required:"1.2.0"},
                {name:"maximum", installed:"65534.65535.65535", required:"65535.65535.65535"},
                {name:"translated", installed:"1.16.244", required:"1.16.255"}
            ];
            try {
                for each (var sample:Object in cases) {
                    if (sample.name == "translated") localization.initialize({
                        "issues.installedVersion":"Installed version on this computer",
                        "issues.notInstalled":"This dependency has not been installed on this computer"
                    });
                    panel.show({mod:"osfsettings", id:"version-" + sample.name, modTitle:"OSF Settings", severity:"WARNING",
                        title:"Dependency version comparison", nextSteps:"Update the dependency to " + sample.required + " or later.",
                        installedVersion:sample.installed, requiredVersion:sample.required});
                    var viewport:DisplayObjectContainer = DisplayObjectContainer(panel).getChildAt(0) as DisplayObjectContainer;
                    var content:DisplayObjectContainer = viewport.getChildAt(0) as DisplayObjectContainer;
                    var chip:TextField = findText(content, sample.installed ?
                        localization.text("issues.installedVersion") + "  " + sample.installed : localization.text("issues.notInstalled"));
                    require(chip != null, "version chip preserves complete text: " + sample.name);
                    var bounds:Rectangle = chip.getBounds(content);
                    require(bounds.left >= 0 && bounds.right <= viewport.scrollRect.width &&
                        chip.textWidth <= chip.width && chip.textHeight <= chip.height - 4,
                        "version chip fits its viewport and field: " + sample.name);
                    if (sample.name != "translated") require(chip.numLines == 1, "version chip stays on one line: " + sample.name);
                    if (sample.name == "maximum" || sample.name == "translated") capture("issue-version-" + sample.name);
                }
            } finally {
                localization.initialize(null);
                panel.show(list.selectedEntry.row);
            }
        }
        private function buttonFill(button:DisplayObject):uint
        {
            var pixel:BitmapData = new BitmapData(1,1,false,0);
            pixel.draw(button,new Matrix(1,0,0,1,-8,-8));
            var color:uint = pixel.getPixel(0,0); pixel.dispose(); return color;
        }
        private function issueControlMap(controller:int, accept:String):void
        {
            var manager:Object = menu.loaderInfo.applicationDomain.getDefinition("Shared.AS3.Data.BSUIDataManager");
            var control:Object = manager.GetDataFromClient("ControlMapData");
            if (!originalControlMap) originalControlMap = {controller:control.data.uiController, events:control.data.vMappedEvents};
            var mappings:Array = [];
            for each (var mapping:Object in originalControlMap.events) mappings.push(mapping.strUserEventName == "Accept" ?
                {strUserEventName:"Accept",strButtonName:accept,aButtonName:[accept],sContextName:"BasicMenuNav"} : mapping);
            control.data.uiController = controller < 0 ? originalControlMap.controller : controller;
            control.data.vMappedEvents = controller < 0 ? originalControlMap.events : mappings;
            control.DispatchChange();
        }
        private function capture(name:String, area:Rectangle = null, scale:Number = 2 / 3):void
        {
            var style:Object = menu.loaderInfo.applicationDomain.getDefinition("MenuStyle");
            var status:TextField;
            var buttons:DisplayObject;
            for (var childIndex:int = 0; childIndex < menu.numChildren; ++childIndex) {
                var child:DisplayObject = menu.getChildAt(childIndex);
                if (child is TextField && child.x == style.LEFT && child.y > style.LIST_BOTTOM) status = child as TextField;
                if ("RefreshButtons" in child) buttons = child;
            }
            require(status != null && buttons != null, "footer present: " + name);
            if (status && status.text.length) {
                var bounds:Rectangle = status.getBounds(menu);
                require(status.textHeight + 4 <= status.height && bounds.bottom <= 1080,
                    "footer status fits on screen: " + name);
                require(!bounds.intersects(buttons.getBounds(menu)),
                    "footer status does not overlap button hints: " + name);
            }
            if (!captures || (requestedScreen && (requestedScreen != name || screenCaptured))) return;
            if (!area) area = new Rectangle(0,0,1920,1080);
            var width:int = Math.ceil(area.width * scale), height:int = Math.ceil(area.height * scale);
            var bitmap:BitmapData = new BitmapData(width, height, false, 0x08151C);
            bitmap.draw(menu, new Matrix(scale, 0, 0, scale,-area.x * scale,-area.y * scale));
            var pixels:ByteArray = new ByteArray();
            for (var y:int = 0; y < height; ++y) {
                pixels.writeByte(0);
                for (var x:int = 0; x < width; ++x) pixels.writeUnsignedInt((bitmap.getPixel(x, y) << 8) | 255);
            }
            bitmap.dispose(); pixels.compress();
            var png:ByteArray = new ByteArray(); png.writeUnsignedInt(0x89504E47); png.writeUnsignedInt(0x0D0A1A0A);
            var header:ByteArray = new ByteArray(); header.writeUnsignedInt(width); header.writeUnsignedInt(height);
            header.writeByte(8); header.writeByte(6); header.writeByte(0); header.writeByte(0); header.writeByte(0);
            chunk(png, "IHDR", header); chunk(png, "IDAT", pixels); chunk(png, "IEND", new ByteArray());
            var alphabet:String = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            var encoded:String = "";
            for (var i:int = 0; i < png.length; i += 3) {
                var bits:uint = (png[i] << 16) | ((i + 1 < png.length ? png[i + 1] : 0) << 8) | (i + 2 < png.length ? png[i + 2] : 0);
                encoded += alphabet.charAt((bits >> 18) & 63) + alphabet.charAt((bits >> 12) & 63) +
                    (i + 1 < png.length ? alphabet.charAt((bits >> 6) & 63) : "=") + (i + 2 < png.length ? alphabet.charAt(bits & 63) : "=");
            }
            trace("[preview-png:" + name + "] " + encoded);
            if (requestedScreen) screenCaptured = true;
        }
        private function chunk(png:ByteArray, type:String, data:ByteArray):void
        {
            png.writeUnsignedInt(data.length);
            var start:uint = png.position; png.writeUTFBytes(type); png.writeBytes(data);
            var crc:uint = 0xFFFFFFFF;
            for (var i:uint = start; i < png.position; ++i) {
                crc ^= png[i];
                for (var bit:int = 0; bit < 8; ++bit) crc = (crc >>> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
            }
            png.writeUnsignedInt(crc ^ 0xFFFFFFFF);
        }
    }
}

// Preview-only observation of a condition read by the production movie.
final class VisibilityProbe
{
    public var reads:int;
    public var key:String;
    public var negate:Boolean;
    public var branch:int;
    public var mod:String;
    public var compare:String;
    private var expected:Array;

    public function VisibilityProbe(condition:Object)
    {
        key = condition.key;
        negate = Boolean(condition.negate);
        mod = condition.mod;
        branch = int(condition.branch);
        compare = condition.compare;
        expected = condition.values;
    }
    public function get values():Array { ++reads; return expected; }
}
