package
{
    import flash.display.DisplayObject;
    import flash.display.InteractiveObject;
    import flash.display.MovieClip;
    import flash.display.Sprite;
    import flash.display.Stage;
    import flash.events.Event;
    import flash.events.FocusEvent;
    import flash.events.KeyboardEvent;
    import flash.events.MouseEvent;
    import flash.geom.Point;
    import flash.geom.Rectangle;
    import flash.text.TextField;
    import flash.ui.Keyboard;
    import flash.utils.Dictionary;
    import flash.utils.getDefinitionByName;
    import flash.utils.getTimer;

    [SWF(width="1920", height="1080", frameRate="60", backgroundColor="#08151C")]
    public final class OSFSettingsMenu extends MovieClip
    {
        private static const LEFT_BRACKET:uint = 219;
        private static const RIGHT_BRACKET:uint = 221;
        // Other row types have their own editor or action.
        private static const ACCEPT_TYPES:Object = {bool:true, "enum":true, key:true, hotkey:true, string:true, action:true, "int":true, float:true};
        public var BGSCodeObj:Object = {};
        public var startupPhase:String = "document constructed";
        private var bridgeReady:Boolean = false;
        private var initialized:Boolean = false;
        private var starting:Boolean = false;
        private var closing:Boolean = false;
        private var refreshing:Boolean = false;
        private var decorating:Boolean = false;
        private var requestedRefresh:Boolean = false;
        private var frame:int = 0;
        private var activationFrame:int = -1;
        private var allRows:Array = [];
        private var nativeRows:Array = [];
        private var launcherRows:Array = [];
        private var valueRows:Dictionary = new Dictionary();
        private var actionRows:Dictionary = new Dictionary();
        private var pageDataChanged:Boolean;
        private var controlsChanged:Boolean;
        private var issues:Array = [];
        private var profiles:Array = [];
        private var profilesDirty:Boolean = true;
        private var saveableModCount:int = 0;
        private var pendingProfileStatus:String = "";
        private var pendingProfileError:Boolean = false;
        private var pendingProfileSelectId:String = "";
        private var rootPage:String = "mods";
        private var pendingPage:Object;
        private var mods:Array = [];
        private var homePages:Array = [];
        private var groups:Array = [];
        private var modID:String = "";
        // The open sidebar section's ID; empty while the whole mod is open.
        private var groupID:String = "";
        private var options:Object;
        private var settingsList:SettingsList;
        private var nativeHotkeys:NativeHotkeysList;
        private var gameplayOptions:NativeGameplayOptions;
        private var keybindings:KeybindingsPage;
        private var stringEditor:StringSetting;
        private var actionConfirmation:ActionConfirmation;
        private var previewOverlay:PreviewOverlay;
        private var actionAcceptHeld:Boolean = false;
        private var revision:String = "";
        private var launcher:LauncherPage;
        private var homeFocusKey:String = "";
        private var nextRevisionPoll:int = 0;
        // Suppress the input that closed a text editor, search or confirmation.
        private var inputBlockedThroughFrame:int = -9;
        private var navigationFrame:int = -1;
        private var bar:Object;
        private var background:MovieClip;
        private var appearance:Object;
        private var paletteBackground:Sprite = new Sprite();
        private var playerWindow:Sprite = new Sprite();
        private var playerHint:TextField;
        private var playerPanel:PlayerViewPanel;
        private var hiddenForPanel:Array = [];
        private var playerRequested:Boolean;
        private var orbit:Number = 0;
        private var zoom:Number = 1;
        private var dragStart:Number = NaN;
        private var chrome:Sprite = new Sprite();
        private var footerBacking:Sprite = new Sprite();
        private var statusError:Boolean;
        private var menuStage:Stage;
        // Game classes resolved once at startup and used by later input and layout.
        private var global:Object;
        private var userEventClass:Class;
        private var buttonDataClass:Class;
        private var nav:NavigationPane;
        // The sidebar entry that is open, as NavigationPane.key() spells it.
        private var navSelection:String = "page/mods";
        private var navAcceptHeld:Boolean = false;
        // Group ID to the sidebar section (tab) that holds it, for the open mod.
        private var groupTabs:Dictionary = new Dictionary();
        private var heading:TextField;
        private var headerSummary:TextField;
        private var section:TextField;
        private var homeMods:TextField;
        private var homeCount:TextField;
        private var headerCount:TextField;
        private var homeDetails:HomeDetails;
        private var homeEmpty:HomeEmpty;
        private var profileDetails:ProfileDetails;
        private var settingsDetails:SettingsDetails;
        private var issueDetails:IssueDetails;
        private var issueSummary:IssueSummary;
        private var status:TextField;
        private var empty:TextField;
        private var buttons:Object = {};
        private var footerText:String;
        private var hintBarWidth:Number = NaN;
        private var footerWidth:Number = NaN;
        private var footerDirty:Boolean = false;
        // Keyboard and gamepad moves carry their direction past section headers.
        private var moveDirection:int = 0;
        private var moveFrame:int = -10;
        // The list entry under the pointer, lit whichever side has focus.
        private var hoverIndex:int = -1;
        private var editingIndex:int = -1;
        // Confirm or a pointer press on an inline setting starts editing across rows.
        private var editingPanel:Boolean = false;
        private var sliderRow:Object;
        private var sliderControl:Object;
        private var sliderHeld:Boolean;
        private var sliderOriginal:*;
        private var readoutPressRow:Object;
        private var mouseSelectOnly:Boolean = false;
        private var captureRow:Object;
        private var captureBinding:MovieClip;
        private var captureReady:Boolean = false;
        CONFIG::testHarness {
            include "../../tests/harness/MenuObservations.as";
        }

        public function OSFSettingsMenu()
        {
            addEventListener(Event.ADDED_TO_STAGE, added);
            addEventListener(Event.REMOVED_FROM_STAGE, removed);
        }
        private function definition(name:String):Class
        {
            if (!initialized) startupPhase = "resolve " + name;
            var result:Class;
            try { result = getDefinitionByName(name) as Class; }
            catch (error:Error) { throw new Error("Missing game class: " + name + ": " + error.toString()); }
            if (!result) throw new Error("Missing game class: " + name);
            return result;
        }
        private function create(name:String):Object
        {
            var c:Class = definition(name); var result:Object = new c();
            CONFIG::preview { BGSCodeObj.previewConstruct(name,result); }
            return result;
        }
        public function onCodeObjCreate():void
        {
            bridgeReady = true; BGSCodeObj.startup("native bridge ready"); initializeWhenReady();
        }
        private function added(event:Event):void { if (event.target == this) initializeWhenReady(); }
        private function initializeWhenReady():void
        {
            if (!bridgeReady || !stage || initialized || starting) return;
            starting = true;
            try {
                Localization.initialize(BGSCodeObj.getLocalization ? BGSCodeObj.getLocalization() : null);
                if (BGSCodeObj.getAppearance) readAppearance();
                menuStage = stage; buildMenu(); initialized = true;
                if (BGSCodeObj.getLastPage) pendingPage = BGSCodeObj.getLastPage();
                startupPhase = "populate settings"; refresh(false); focusNav(true);
                startupPhase = "ready"; BGSCodeObj.startup(startupPhase);
            } catch (error:Error) {
                initialized = false; closing = true;
                BGSCodeObj.startupFailed(startupPhase + ": " + error.toString());
            }
        }
        private function label(text:String, x:Number, y:Number, width:Number, height:Number,
                               size:Number, color:int = -1, condensed:Boolean = false):TextField
        {
            var result:TextField = MenuStyle.field(text, x, y, width, height, size, color, condensed);
            addChild(result); return result;
        }
        private function buildMenu():void
        {
            background = create("FullBackground") as MovieClip;
            background.mouseEnabled = false; background.mouseChildren = false; addChild(background);
            startupPhase = "build authored menu text";
            paletteBackground.mouseEnabled = false; addChild(paletteBackground);
            chrome.mouseEnabled = false; addChild(chrome);
            paintChrome();
            // The sidebar replaces tabs: pages, mods and the open mod's sections.
            nav = new NavigationPane(navClicked); addChild(nav);
            // One header line: the open page's title, with a mod's summary at the right.
            heading = label("", MenuStyle.LEFT, MenuStyle.TITLE_TOP, MenuStyle.RIGHT - MenuStyle.LEFT - 460, MenuStyle.TITLE_SIZE + 16, MenuStyle.TITLE_SIZE, MenuPalette.active.text, true);
            headerSummary = label("", MenuStyle.RIGHT - 440, MenuStyle.TITLE_TOP + MenuStyle.TITLE_SIZE - MenuStyle.SECTION_SIZE - 2, 440,
                MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true);
            MenuStyle.align(headerSummary, "right");
            section = label("", MenuStyle.LEFT, MenuStyle.SECTION_TOP, 750, MenuStyle.SECTION_SIZE + 14, MenuStyle.SECTION_SIZE, MenuPalette.active.text, true);
            // Home headings carry their count right after the title: INTERFACES 10, MODS 3.
            headerCount = label("", MenuStyle.LEFT, MenuStyle.SECTION_TOP + 3, 200, MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true);
            homeMods = label(tr("home.mods"), MenuStyle.LEFT, 0, 750, MenuStyle.SECTION_SIZE + 14, MenuStyle.SECTION_SIZE, MenuPalette.active.text, true);
            homeCount = label("", MenuStyle.LEFT, 0, 200, MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true);
            homeMods.visible = homeCount.visible = headerCount.visible = false;
            options = create("Shared.Components.SystemPanels.SettingsOptionList");
            settingsList = new SettingsList(options, definition("Shared.Components.SystemPanels.SettingsOptionListEntry"));
            configureList(options, "OptionListEntry");
            options.addEventListener("SettingsOptionEntry_ValueChanged", valueChanged);
            // Restore Home's list before vanilla handles a row's hover. Selection
            // events cannot do this while the interface shelf has disabled the list.
            options.addEventListener(MouseEvent.MOUSE_OVER, mouseFocus, true);
            options.addEventListener(MouseEvent.MOUSE_OVER, hoverEntry);
            options.addEventListener(MouseEvent.MOUSE_OUT, hoverEntry);
            options.addEventListener(MouseEvent.MOUSE_WHEEL, wheelList);
            options.addEventListener(MouseEvent.CLICK, clickSetting, true);
            settingsDetails = new SettingsDetails(BGSCodeObj, enlargePreview); addChild(settingsDetails);
            playerWindow.visible = false;
            playerWindow.buttonMode = true;
            playerWindow.mouseChildren = false;
            playerWindow.x = MenuStyle.DETAIL_X;
            playerWindow.y = 354;
            playerWindow.graphics.beginFill(0, 0);
            playerWindow.graphics.drawRect(0, 0, MenuStyle.DETAIL_WIDTH, 578);
            playerWindow.graphics.endFill();
            playerWindow.graphics.beginFill(0x08151C, 0.88);
            playerWindow.graphics.drawRect(0, 536, MenuStyle.DETAIL_WIDTH, 42);
            playerWindow.graphics.endFill();
            playerHint = MenuStyle.field(tr("preview.playerControls"), 8, 543,
                MenuStyle.DETAIL_WIDTH - 16, 34, MenuStyle.SMALL_SIZE, 0xFFFFFF);
            MenuStyle.align(playerHint, "center");
            playerWindow.addChild(playerHint);
            playerWindow.addEventListener(MouseEvent.MOUSE_DOWN, beginOrbit);
            playerWindow.addEventListener(MouseEvent.MOUSE_WHEEL, zoomPlayer);
            addChild(playerWindow);
            issueDetails = new IssueDetails(function():void { if (!closing && issuesPage()) openIssueModPage(current()); }, issueConfirmHint,
                function():void { footerDirty = true; }, function():void { if (!closing && issuesPage()) copyIssue(current()); });
            issueDetails.visible = false; addChild(issueDetails);
            issueSummary = new IssueSummary(); issueSummary.visible = false; addChild(issueSummary);
            homeDetails = new HomeDetails(); homeDetails.visible = false; addChild(homeDetails);
            profileDetails = new ProfileDetails(
                function():void { if (!closing && !modalBusy() && profilesPage()) beginNewProfile(); },
                function(row:Object):void { if (!closing && !modalBusy() && profilesPage()) requestLoadProfile(row); },
                function(row:Object):void { if (!closing && !modalBusy() && profilesPage()) requestUpdateProfile(row); },
                function(row:Object):void { if (!closing && !modalBusy() && profilesPage()) requestDeleteProfile(row); }
            );
            profileDetails.visible = false; addChild(profileDetails);
            homeEmpty = new HomeEmpty(function():void {
                if (!captureRow && !bindingBusy() && !requestedRefresh) openEntry({kind:"page", id:"bindings"});
            });
            addChild(homeEmpty);
            // Large text reserves a status line above the wider native button hints.
            status = label(tr("menu.autoSave"), MenuStyle.LEFT, 0, 900, 52, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true);
            status.multiline = true; status.wordWrap = true;
            empty = label("", MenuStyle.LEFT + 16, MenuStyle.LIST_TOP + 16, MenuStyle.LIST_WIDTH - 40, 130, MenuStyle.BODY_SIZE, MenuPalette.active.muted);
            empty.multiline = true; empty.wordWrap = true;
            global = definition("Shared.GlobalFunc");
            userEventClass = definition("Shared.Components.ButtonControls.ButtonData.UserEventData");
            buttonDataClass = definition("Shared.Components.ButtonControls.ButtonData.ButtonBaseData");
            bar = create("Shared.Components.ButtonControls.ButtonBar.ButtonBar");
            // Native button scale; the _LRG movie's vanilla buttons are already larger.
            footerBacking.mouseEnabled = false; addChild(footerBacking);
            bar.x = MenuStyle.RIGHT; bar.y = MenuStyle.FOOTER_Y; addChild(bar as MovieClip); bar.Initialize(1, 30);
            button(tr("buttons.previousPage"), "LShoulder", function():void { changePage(-1); });
            button(tr("buttons.nextPage"), "RShoulder", function():void { changePage(1); });
            button(tr("buttons.toggle"), "Accept", accept);
            button(tr("buttons.reset"), "YButton", reset);
            button(tr("buttons.clearBinding"), "XButton", clearBinding);
            button(tr("menu.home"), "Cancel", back); bar.RefreshButtons();
            captureBinding = create("Binding") as MovieClip;
            captureBinding.mouseEnabled = false; captureBinding.mouseChildren = false;
            captureBinding.visible = false;
            nativeHotkeys = new NativeHotkeysList(options, create, definition, BGSCodeObj, nativeBindingsChanged, accept);
            if (!CONFIG::preview) {
                gameplayOptions = new NativeGameplayOptions(definition, BGSCodeObj, gameplayChanged);
            }
            startupPhase = "build keybindings";
            keybindings = new KeybindingsPage(BGSCodeObj, nativeHotkeys, function():void { if (!refreshing) populate(true); }, focusResults);
            addChild(keybindings);
            keybindings.search.addEventListener(FocusEvent.FOCUS_IN, searchFocusChanged);
            keybindings.search.addEventListener(FocusEvent.FOCUS_OUT, searchFocusChanged);
            startupPhase = "build Home launchers";
            // Hovering the shelf moves focus between it and the list, but never out of the sidebar.
            launcher = new LauncherPage(BGSCodeObj,
                function():void { if (!refreshing && !nav.focused && !modalBusy() && !closing && !launcher.launching) focusLauncher(true); }, accept,
                function():void { populate(true); focusLauncher(true); }, setStatus, lockForClose);
            launcher.visible = false; addChild(launcher);
            startupPhase = "build string editor";
            stringEditor = new StringSetting(BGSCodeObj, stringFinished); addChild(stringEditor);
            options.addEventListener("SettingsControlListEnty_ActiveBindingChanged", activeBindingChanged);
            var popup:MovieClip = nativeHotkeys.popup as MovieClip;
            addChild(popup);
            var bounds:Rectangle = popup.getBounds(popup);
            popup.x = (1920 - bounds.width) / 2 - bounds.x;
            popup.y = (1080 - bounds.height) / 2 - bounds.y;
            startupPhase = "build action confirmation";
            actionConfirmation = new ActionConfirmation(finishActionConfirmation); addChild(actionConfirmation);
            startupPhase = "build preview overlay";
            previewOverlay = new PreviewOverlay(BGSCodeObj, finishPreviewOverlay, applyPreviewChoice); addChild(previewOverlay);
            playerPanel = new PlayerViewPanel(BGSCodeObj, finishPlayerPanel); addChild(playerPanel);
            menuStage.stageFocusRect = false;
            menuStage.addEventListener(Event.RESIZE, resizeBackground); resizeBackground();
            menuStage.addEventListener(Event.DEACTIVATE, focusLost);
            menuStage.addEventListener(KeyboardEvent.KEY_DOWN, keyboardInput, true, 50);
            menuStage.addEventListener(KeyboardEvent.KEY_UP, keyboardInput, true, 50);
            menuStage.addEventListener(MouseEvent.MOUSE_DOWN, mouseFocus, true);
            menuStage.addEventListener(MouseEvent.MOUSE_UP, sliderReleased, false, -100);
            CONFIG::testHarness { menuStage.addEventListener(MouseEvent.CLICK, testClick, true); }
            addEventListener(Event.ENTER_FRAME, advance);
        }
        // Repaint in place: input owners, list selection, drafts and scroll positions survive.
        public function applyPalette(next:MenuPalette):void
        {
            if (closing || !next) return;
            // Before the menu is built this only selects the palette it is built with.
            MenuPalette.active = next;
            if (!initialized) return;
            paintChrome(); resizeBackground();
            heading.textColor = section.textColor = homeMods.textColor = next.text;
            headerSummary.textColor = headerCount.textColor = homeCount.textColor = empty.textColor = next.muted;
            status.textColor = statusError ? next.accent : next.muted;
            nav.applyPalette(); settingsList.applyPalette(); settingsDetails.applyPalette();
            homeEmpty.applyPalette(); homeDetails.applyPalette(); profileDetails.applyPalette(); launcher.applyPalette();
            issueDetails.applyPalette(); issueSummary.update(issues);
            keybindings.applyPalette(); stringEditor.applyPalette(); actionConfirmation.applyPalette(); previewOverlay.applyPalette();
            if (options.ScrollBar) options.ScrollBar.transform.colorTransform = next.scrollTint();
            footerWidth = NaN;
            decorate(); updateSelection();
        }
        private function paintChrome():void
        {
            chrome.graphics.clear();
            MenuDecoration.rule(chrome.graphics, MenuStyle.LEFT, MenuStyle.RIGHT, MenuStyle.HEADER_LINE);
            MenuDecoration.rule(chrome.graphics, MenuStyle.LEFT, MenuStyle.RIGHT, MenuStyle.FOOTER_LINE);
        }
        private function readAppearance():void
        {
            appearance = BGSCodeObj.getAppearance();
            applyPalette(MenuPalette.fromColors(appearance.colors));
        }
        private function appearanceRow():Object
        {
            var stock:String = tr("appearance.default");
            var choices:Array = [{value:"default", label:stock}];
            var names:Dictionary = new Dictionary();
            names[stock.toLowerCase()] = 1;
            for each (var option:Object in appearance.options) {
                var name:String = String(option.label).toLowerCase();
                names[name] = int(names[name]) + 1;
            }
            for each (option in appearance.options) {
                var label:String = option.label;
                if (names[label.toLowerCase()] > 1) label += " (" + option.value + ")";
                choices.push({value:option.value, label:label});
            }
            var missing:Boolean = appearance.preferred != appearance.selected;
            return {type:"enum", appearance:true, mod:KeybindingsData.SELF_MOD, modTitle:"OSF Settings",
                group:"Appearance", groupTitle:tr("appearance.group"), key:"@theme", title:tr("appearance.theme"),
                hint:missing ? tr("appearance.missing", {id:appearance.preferred}) : tr("appearance.hint"),
                value:appearance.selected, defaultValue:"default", options:choices,
                editable:choices.length > 1 || missing || Boolean(appearance.preferenceError)};
        }
        private function selectTheme(id:String):void
        {
            pageDataChanged = true;
            requestedRefresh = true;
            if (BGSCodeObj.selectTheme(id)) {
                readAppearance();
                setStatus(tr("menu.autoSave"));
            } else setStatus(tr("errors.save"), true);
        }
        private function configureList(list:Object, entryClass:String):void
        {
            list.x = MenuStyle.LEFT; list.y = MenuStyle.LIST_TOP; addChild(list as MovieClip);
            var config:Object = create("Shared.AS3.BSScrollingConfigParams");
            config.EntryClassName = entryClass; config.VerticalSpacing = MenuStyle.ROW_GAP;
            config.TruncateToFit = true; config.RestoreIndex = true; config.WrapAround = false;
            list.Configure(config);
            list.Border_mc.x = 0; list.Border_mc.y = 0;
            list.Border_mc.width = MenuStyle.LIST_WIDTH; list.borderHeight = MenuStyle.LIST_HEIGHT;
            list.scrollBarHeight = MenuStyle.LIST_HEIGHT;
            var entries:DisplayObject = MovieClip(list).getChildByName("EntryHolder_mc");
            entries.x = 0; entries.y = 0;
            entries.scrollRect = new Rectangle(0, 0, MenuStyle.LIST_WIDTH, MenuStyle.LIST_HEIGHT);
            if (list.ScrollBar) {
                list.ScrollBar.x = MenuStyle.LIST_WIDTH + 14;
                // Default keeps the scrollbar's authored colours.
                if (MenuPalette.active.background >= 0) list.ScrollBar.transform.colorTransform = MenuPalette.active.scrollTint();
            }
            list.addEventListener("ScrollingEvent::selectionChange", selectionChanged);
            list.addEventListener("ScrollingEvent::itemPress", itemPressed);
            list.addEventListener("ScrollingEvent::playFocusSound", focusSound);
        }
        private function nativeBindingsChanged(message:String, refreshRows:Boolean):void
        {
            if (!initialized || closing) return;
            if (message) MenuStyle.setText(status, message);
            // The bindings page publishes its rows when the numeric snapshot is ready.
            if (refreshRows && !bindingsPage()) { controlsChanged = true; requestedRefresh = true; }
            updateSelection();
        }
        private function bindingBusy():Boolean { return nativeHotkeys && (nativeHotkeys.busy || nativeHotkeys.saving); }
        private function gameplayChanged(message:String, error:Boolean):void
        {
            pageDataChanged = true;
            requestedRefresh = true;
            if (initialized && !closing && message) setStatus(tr(message), error);
        }
        private function bindingsPage():Boolean { return !modID && rootPage == "bindings"; }
        private function homePage():Boolean { return !modID && rootPage == "mods"; }
        // Home and a mod's full page show interface cards above their list.
        private function shelfPage():Boolean { return homePage() || Boolean(modID) && !groupID; }
        private function launcherPage():Boolean { return shelfPage() && launcher && launcher.hasEntries && launcher.focused; }
        private function homeEmptyState():Boolean { return homePage() && !homePages.length && launcher && !launcher.hasEntries; }
        private function expandedLauncher():Boolean { return shelfPage() && launcher && launcher.expanded; }
        private function focusLauncher(value:Boolean):void
        {
            if (value) clearValueEditing();
            launcher.focused = value;
            if (value) { nav.focused = false; navAcceptHeld = false; }
            launcher.releaseAccept();
            syncInput();
            menuStage.focus = value ? launcher : options as MovieClip;
            if (homePage()) {
                var row:Object = current();
                var identity:String = row ? String(row.mod) + "/" + String(row.key || "") : "";
                // Loading redraws cards and can emit a new hover on the same
                // destination. Preserve its result until selection changes.
                if (identity != homeFocusKey) { homeFocusKey = identity; setStatus(""); }
            }
            decorate(); updateSelection();
        }
        private function searching():Boolean { return keybindings && keybindings.searching; }
        private function editingString():Boolean { return stringEditor && stringEditor.visible; }
        private function confirmingAction():Boolean { return actionConfirmation && actionConfirmation.visible; }
        private function previewing():Boolean { return previewOverlay && previewOverlay.visible; }
        // A key capture, native rebind, text editor, confirmation or enlarged preview owns input until it finishes.
        private function inPlayerPanel():Boolean { return playerPanel && playerPanel.visible; }
        private function modalBusy():Boolean { return Boolean(captureRow) || bindingBusy() || editingString() || confirmingAction() || previewing() || inPlayerPanel(); }
        // Changing page also waits for search, a pending refresh and any drag.
        private function pageLocked():Boolean { return modalBusy() || searching() || requestedRefresh || settingsList.dragging; }
        private function inputCoolingDown():Boolean { return frame <= inputBlockedThroughFrame; }
        private function deferInput():void { inputBlockedThroughFrame = frame + 1; }
        private function focusResults():void
        {
            // Leaving the search field lands in the results, never back in the sidebar.
            nav.focused = false;
            deferInput();
            menuStage.focus = options as MovieClip;
            syncInput();
        }
        private function searchFocusChanged(event:FocusEvent):void
        {
            footerDirty = true; // Apply after the focus transition has finished.
        }
        private function issuesPage():Boolean { return !modID && rootPage == "issues"; }
        private function profilesPage():Boolean { return !modID && rootPage == "profiles"; }
        private function gameplayPublished():Boolean { return Boolean(gameplayOptions && gameplayOptions.published); }
        private function profileSummary(profile:Object):String
        {
            var parts:Array = [];
            var modsCount:int = int(profile.modCount);
            var gameplayCount:int = int(profile.gameplayCount);
            if (modsCount > 0) parts.push(modsCount == 1 ? tr("profiles.modCount") : tr("profiles.modCounts", {count:modsCount}));
            if (gameplayCount > 0) parts.push(gameplayCount == 1 ? tr("profiles.gameplayCount") : tr("profiles.gameplayCounts", {count:gameplayCount}));
            return parts.length ? parts.join("  |  ") : tr("profiles.emptySummary");
        }
        private function loadProfilesList():void
        {
            profilesDirty = false;
            var raw:Array = BGSCodeObj.getProfiles ? BGSCodeObj.getProfiles() as Array || [] : [];
            profiles = [];
            for each (var item:Object in raw) {
                profiles.push({type:"profile", id:String(item.id), name:String(item.name), title:String(item.name),
                    updatedAt:String(item.updatedAt || ""), modCount:int(item.modCount), settingCount:int(item.settingCount),
                    gameplayCount:int(item.gameplayCount), summary:profileSummary(item), editable:true});
            }
        }
        private function profileRows():Array
        {
            var rows:Array = [{type:"profileNew", id:"@new", title:tr("profiles.new"),
                button:tr("profiles.newButton"), actionState:tr("profiles.newButton"), actionStatus:"ready", editable:true}];
            return rows.concat(profiles);
        }
        // Sidebar entries: pinned pages, a heading, every mod, and the open mod's sections.
        private function navItems():Array
        {
            // Pinned pages keep their old tab names.
            var items:Array = [{kind:"page", id:"mods", name:"mods", title:tr("menu.home")}, {kind:"page", id:"bindings", name:"bindings", title:tr("menu.keybindings")},
                {kind:"page", id:"profiles", name:"profiles", title:tr("menu.profiles"), count:profiles.length || ""},
                {kind:"page", id:"issues", name:"issues", title:tr("menu.issues"), count:issues.length || "", accent:issues.length > 0}];
            if (mods.length) items.push({kind:"heading", id:"mods", title:tr("home.mods"), count:mods.length});
            for each (var mod:Object in mods) {
                items.push({kind:"mod", id:mod.mod, name:"mod/" + mod.mod, title:mod.title, count:mod.count});
                if (mod.mod == modID && showSections())
                    for each (var tab:Object in groups)
                        items.push({kind:"section", id:mod.mod + "/" + tab.id, name:tab.id, mod:mod.mod, tab:tab.id, title:tab.title, count:tab.size});
            }
            return items;
        }
        private function updateNav():void
        {
            nav.update(navItems(), navSelection);
            // A page that disappeared (an uninstalled mod) falls back to whatever the cursor landed on.
            if (NavigationPane.key(nav.selected) != navSelection && nav.selected && nav.selected.kind != "section") {
                navSelection = NavigationPane.key(nav.selected);
            }
            if (BGSCodeObj.setCurrentPage) BGSCodeObj.setCurrentPage(modID ? "mod/" + modID : rootPage, groupID);
        }
        // Opening an entry changes the page at once; focus stays where it is.
        private function openEntry(item:Object):void
        {
            if (!item || item.kind == "heading") return;
            pendingPage = null;
            clearValueEditing();
            launcher.releaseAccept();
            var mod:String = item.kind == "page" ? "" : item.kind == "mod" ? item.id : item.mod;
            // A mod lists all its settings; one of its sections lists only its own.
            var tab:String = item.kind == "section" ? item.tab : "";
            // Pages reload whenever they are chosen, as their tabs did.
            var reload:Boolean = mod != modID || tab != groupID || item.kind == "page";
            if (item.kind == "page") {
                if (item.id == "profiles" && !profilesPage()) profilesDirty = true;
                rootPage = item.id;
            }
            if (mod != modID) { modID = mod; groupID = ""; buildTabs(); }
            groupID = tab;
            if (bindingsPage()) { if (reload) keybindings.open(item.bindingSource); }
            else keybindings.close();
            navSelection = NavigationPane.key(item);
            updateNav();
            if (reload) populate();
            else { decorate(); updateSelection(); }
        }
        private function navClicked(item:Object):void
        {
            if (pageLocked()) return;
            openEntry(item); focusNav(true);
        }
        // The sidebar and the page share input: one of them has focus.
        private function focusNav(value:Boolean):void
        {
            // Repaint only when focus actually moves; a press on the sidebar must not redraw it.
            if (value == nav.focused) { if (value) menuStage.focus = nav; return; }
            clearValueEditing();
            nav.focused = value; navAcceptHeld = false;
            if (value) { launcher.focused = false; launcher.releaseAccept(); }
            else if (shelfPage() && launcher.hasEntries && (!options.entryCount || expandedLauncher())) launcher.focused = true;
            syncInput();
            menuStage.focus = focusTarget();
            decorate(); updateSelection();
        }
        // Whichever of the sidebar, the interface shelf or the list owns keyboard focus.
        private function focusTarget():InteractiveObject
        {
            return nav.focused ? nav : launcherPage() ? launcher : options as MovieClip;
        }
        private function tabOf(row:Object):String { return groupTabs[row.group] ? groupTabs[row.group].id : row.group; }
        // The page a row is shown on. Contributed rows keep their own mod for reads and writes.
        private static function pageOf(row:Object):String { return row.page ? String(row.page) : String(row.mod); }
        // Whether a row belongs on the open mod's page, narrowed to the open section if there is one.
        private function inPage(row:Object):Boolean
        {
            return modID != "" && pageOf(row) == modID && row.type != "launcher" && (!groupID || tabOf(row) == groupID);
        }
        // Directional input only moves focus; Accept explicitly starts editing.
        private function navigate(name:String, pressed:Boolean):Boolean
        {
            if (name == "Up" || name == "Down") {
                if (pressed && navigationFrame != frame) { navigationFrame = frame; openEntry(nav.move(name == "Up" ? -1 : 1)); }
                return true;
            }
            if (name == "Right") { if (pressed) enterPage(false); return true; }
            if (name == "Accept") {
                // Enter on release, like the interface shelf, so the press cannot also act on the page.
                if (pressed) navAcceptHeld = true;
                else if (navAcceptHeld) { navAcceptHeld = false; enterPage(true); }
                return true;
            }
            if (name == "Cancel") { if (!pressed) back(); return true; }
            // Anything else stays unhandled: a mouse button arrives as a disabled named event, and
            // only when the movie declines it does the engine forward the real Scaleform click.
            return false;
        }
        private function enterPage(editing:Boolean):void
        {
            if (homeEmptyState()) { openEntry({kind:"page", id:"bindings"}); return; }
            if (options.entryCount || shelfPage() && launcher.hasEntries) focusNav(false);
            if (modID && !nav.focused) {
                if (editing) beginValueEditing();
                // The input that entered the panel must not also change its first value.
                activationFrame = frame;
                deferInput();
            }
        }
        // Keybinding and issue rows show a second line; everything else is one line.
        private function rowHeight():Number { return issuesPage() ? IssueStyle.ROW_HEIGHT : bindingsPage() ? MenuStyle.TALL_ROW_HEIGHT : MenuStyle.ROW_HEIGHT; }
        // The nearest non-header entry from index, trying step first and then fallback.
        private function settingFrom(index:int, step:int, fallback:int):int
        {
            var found:int = settingToward(index, step);
            return found >= 0 ? found : settingToward(index, fallback);
        }
        private function settingToward(index:int, direction:int):int
        {
            for (var i:int = index + direction; direction && i >= 0 && i < options.entryCount; i += direction)
                if (options.GetDataForEntry(i).row.type != "section") return i;
            return -1;
        }
        private function noteMove(name:String):void
        {
            var direction:int = name == "Up" || name == "PageUp" ? -1 : name == "Down" || name == "PageDown" ? 1 : 0;
            if (initialized && hoverIndex >= 0 && (direction || name == "Left" || name == "Right" || name == "Accept")) {
                hoverIndex = -1; decorate(); updateSelection();
            }
            if (direction) { moveDirection = direction; moveFrame = frame; }
        }
        // Vanilla selection can land on a header; carry keyboard and gamepad moves past it.
        private function skipSection():Boolean
        {
            var index:int = options.selectedIndex;
            if (index < 0 || index >= options.entryCount || options.GetDataForEntry(index).row.type != "section") return false;
            var step:int = frame - moveFrame <= 1 && moveDirection ? moveDirection : 1;
            var target:int = settingFrom(index, step, -step);
            if (target >= 0 && target != index) options.selectedIndex = target;
            return true;
        }
        private function button(text:String, eventName:String, callback:Function):void
        {
            var factory:Class = definition("Shared.Components.ButtonControls.ButtonFactory.ButtonFactory");
            var data:Object = new buttonDataClass(text, new userEventClass(eventName, callback));
            buttons[eventName] = {data:data, clip:Object(factory).AddToButtonBar("BasicButton", data, bar)};
        }
        private function issueConfirmHint():MovieClip
        {
            var hint:MovieClip = create("BasicButton") as MovieClip;
            // Display only: the existing footer owns Accept, so it can fire only once.
            hint.mouseEnabled = hint.mouseChildren = false;
            Object(hint).SetButtonData(new buttonDataClass("", new userEventClass("Accept")));
            return hint; // IssueDetails keeps this one clip and applies the theme's ink.
        }
        private function updateButton(name:String, text:String, visible:Boolean):Boolean
        {
            var button:Object = buttons[name];
            var changed:Boolean = button.clip.Visible != visible || button.data.sButtonText != text;
            if (button.data.sButtonText != text) {
                button.data.sButtonText = text; button.clip.SetButtonData(button.data);
            }
            if (button.clip.Visible != visible) button.clip.Visible = visible;
            return changed;
        }
        // Errors draw in the accent color; everything else is muted.
        private function setStatus(text:String, error:Boolean = false):void
        {
            statusError = error;
            MenuStyle.setText(status, text);
            status.textColor = error ? MenuPalette.active.accent : MenuPalette.active.muted;
        }
        private function refresh(preserve:Boolean = true, observedRevision:String = null):void
        {
            // Read the revision first so a concurrent completion triggers another refresh.
            refreshing = true;
            var previous:Array = revision.split(":");
            revision = observedRevision == null ? String(BGSCodeObj.revision()) : observedRevision;
            var next:Array = revision.split(":");
            // Keep counters as strings: the native revisions are 64-bit integers.
            var full:Boolean = previous.length != 6 || next.length != 6 || !BGSCodeObj.getValueUpdates || previous[5] != next[5];
            var diagnostics:Boolean = full || previous[4] != next[4];
            if (diagnostics) issues = BGSCodeObj.getIssues() as Array || [];
            var changes:Array;
            if (!full && previous[0] == next[0] && previous[1] != next[1]) {
                changes = BGSCodeObj.getValueUpdates(previous[1]) as Array;
                if (!changes) full = true;
            }
            var structure:Boolean = pageDataChanged;
            pageDataChanged = false;
            var controls:Boolean = controlsChanged;
            controlsChanged = false;
            var bindingsChanged:Boolean = false;
            if (full || previous[0] != next[0]) {
                if (profilesDirty) loadProfilesList();
                nativeRows = []; launcherRows = [];
                valueRows = new Dictionary(); actionRows = new Dictionary();
                saveableModCount = 0;
                for each (var item:Object in BGSCodeObj.getRows()) {
                    if (item.type == "launcher") { launcherRows.push(item); continue; }
                    nativeRows.push(item);
                    if (item.type == "hotkey") continue;
                    var owners:Dictionary = item.type == "action" ? actionRows : valueRows;
                    if (!owners[item.mod]) {
                        owners[item.mod] = new Dictionary();
                        if (item.type != "action" && item.mod != KeybindingsData.SELF_MOD) ++saveableModCount;
                    }
                    owners[item.mod][item.key] = item;
                }
                structure = bindingsChanged = true;
            } else {
                if (changes) for each (var update:Object in changes) {
                    item = valueRows[update.mod] && valueRows[update.mod][update.key];
                    if (!item) continue; // Hidden owners have no movie rows.
                    item.value = update.value;
                    if ("valueName" in update) item.valueName = update.valueName;
                    if (item.contextualAction) bindingsChanged = true;
                    else if (modID) settingsList.updateEntry(item);
                }
                if (previous[2] != next[2]) for each (var action:Object in (BGSCodeObj.getActionStates ? BGSCodeObj.getActionStates() : BGSCodeObj.getRows("actions"))) {
                    item = actionRows[action.mod] && actionRows[action.mod][action.key];
                    if (!item || item.playerView) continue;
                    for (var field:String in action) item[field] = action[field];
                    if (modID) settingsList.updateEntry(item);
                }
                if (previous[3] != next[3]) {
                    launcherRows = BGSCodeObj.getRows("launchers") as Array || [];
                    structure = true;
                }
            }
            if (bindingsChanged) keybindings.updateDefinitions(nativeRows);
            if (!structure) {
                requestedRefresh = false;
                refreshing = false;
                if (controls || diagnostics && issuesPage() || bindingsChanged && bindingsPage()) populate(preserve);
                else {
                    decorate(); updateSelection();
                    // Captures and editors release stage focus. A lightweight refresh must restore it too.
                    if (!modalBusy() && !searching() && menuStage.focus != focusTarget()) menuStage.focus = focusTarget();
                }
                if (diagnostics) updateNav();
                return;
            }
            var definitions:Array = nativeRows.concat(launcherRows);
            if (appearance) definitions.push(appearanceRow());
            if (gameplayOptions) definitions = definitions.concat(gameplayOptions.rows);
            allRows = []; mods = [];
            var builtInSettings:int = 0;
            var seen:Dictionary = new Dictionary(), bindingOwners:Dictionary = new Dictionary();
            // Each Keybindings link names how many contextual hotkeys it leads to; device slots repeat an action.
            var contextActions:Dictionary = new Dictionary();
            for each (var row:Object in definitions) if (row.contextualAction) {
                if (!contextActions[row.mod]) contextActions[row.mod] = [];
                if (contextActions[row.mod].indexOf(row.contextualAction) < 0) contextActions[row.mod].push(row.contextualAction);
            }
            for each (row in definitions) {
                if (row.contextualAction) {
                    // Keybindings owns both device slots. Each owner gets one link on its mod page.
                    if (bindingOwners[row.mod]) continue;
                    bindingOwners[row.mod] = true;
                } else {
                    allRows.push(row);
                }
                if (row.type == "launcher") continue;
                var page:String = pageOf(row);
                if (!seen[page]) {
                    var mod:Object = {mod:page, title:row.pageTitle || row.modTitle, hint:"", count:0,
                        settings:0, actions:0, interfaces:0, hotkeys:[], contributors:[], bindingLinks:[]};
                    seen[page] = mod; mods.push(mod);
                }
                mod = seen[page]; mod.count++;
                // The page's own description, never a contributor's.
                if (row.mod == page) { if (!mod.hint) mod.hint = row.modDescription; }
                else if (mod.contributors.indexOf(row.modTitle) < 0) mod.contributors.push(row.modTitle);
                if (row.contextualAction) {
                    // A contributor's card names its mod in the caption, like its interface cards.
                    var count:int = contextActions[row.mod].length;
                    var caption:String = count == 1 ? tr("summary.hotkey") : tr("summary.hotkeys", {count:count});
                    if (row.mod != page) caption = row.modTitle + "  |  " + caption;
                    mod.bindingLinks.push({type:"action", bindingSource:row.mod, mod:row.mod, modTitle:row.modTitle,
                        page:page, key:"@keybindings", title:tr("menu.keybindingsLink"), editable:true, caption:caption});
                    mod.interfaces++;
                } else if (row.type == "hotkey") mod.hotkeys.push(row);
                else if (row.type == "action") mod.actions++;
                else {
                    mod.settings++;
                    if (row.mod == KeybindingsData.SELF_MOD && (row.appearance || row.key == "rememberLastPage")) builtInSettings++;
                }
            }
            for each (row in allRows) if (row.type == "launcher" && seen[pageOf(row)]) seen[pageOf(row)].interfaces++;
            // Keep framework preferences in the sidebar even when Home has no other mods.
            var hasContent:Function = function(builtIn:int):Function {
                return function(item:Object, index:int, source:Array):Boolean {
                    return item.mod != KeybindingsData.SELF_MOD || item.settings > builtIn || item.actions > 0 || item.contributors.length > 0;
                };
            };
            mods = mods.filter(hasContent(0));
            homePages = mods.filter(hasContent(builtInSettings));
            for each (mod in mods) { mod.summary = summaryParts(mod).join("  |  "); mod.chips = summaryParts(mod, false); }
            if (modID && !seen[modID]) {
                rootPage = "mods"; modID = groupID = ""; navSelection = "page/mods";
            }
            if (pendingPage) restorePage(seen);
            buildTabs();
            populate(preserve); updateNav();
        }
        private function restorePage(seen:Dictionary):void
        {
            var page:String = String(pendingPage.page);
            if (page.indexOf("mod/") == 0) {
                var owner:String = page.substr(4);
                if (seen[owner]) {
                    modID = owner; groupID = String(pendingPage.section || "");
                    navSelection = groupID ? "section/" + owner + "/" + groupID : page;
                } else if (owner.indexOf("gameplay/") == 0 && gameplayOptions && !gameplayOptions.published) {
                    // The engine can publish gameplay rows after the first menu frame.
                    return;
                }
            } else if (page == "bindings" || page == "profiles" || page == "issues") {
                rootPage = page; navSelection = "page/" + page;
                if (bindingsPage()) keybindings.open();
            }
            pendingPage = null;
        }
        private function showSections():Boolean
        {
            return groups.length > 1 || (appearance && modID == KeybindingsData.SELF_MOD);
        }
        // Group IDs beginning "Tab - " share a sidebar section, regardless of their
        // translated labels. A section keeps its first group's ID.
        private function buildTabs():void
        {
            groups = []; groupTabs = new Dictionary(); var folded:Dictionary = new Dictionary();
            for each (var row:Object in allRows) {
                if (row.type == "launcher" || pageOf(row) != modID) continue;
                if (groupTabs[row.group]) { ++groupTabs[row.group].size; continue; }
                var id:String = String(row.group), split:int = id.indexOf(" - ");
                var name:String = split > 0 ? id.substr(0, split) : id;
                var tab:Object = folded[name];
                if (!tab) {
                    var title:String = String(row.groupTitle);
                    // Abbreviate labels only for groups whose IDs use the convention.
                    if (split > 0) {
                        split = title.indexOf(" - ");
                        if (split > 0) title = title.substr(0, split);
                    }
                    tab = folded[name] = {id:id, title:title, size:0}; groups.push(tab);
                }
                groupTabs[row.group] = tab; ++tab.size;
            }
            // A section that is gone (or no longer has siblings) falls back to the whole mod.
            var found:Boolean = false;
            for each (tab in groups) if (tab.id == groupID && showSections()) found = true;
            if (!found) {
                groupID = "";
                if (modID && navSelection.indexOf("section/") == 0) navSelection = "mod/" + modID;
            }
        }
        // A mod's full page leads with cards for its Keybindings and interfaces, launched like Home's.
        // Captions name a contributed interface's mod; the details column labels them as actions.
        private function shelfRows():Array
        {
            var rows:Array = [];
            if (!modID || groupID) return rows;
            for each (var mod:Object in mods) if (mod.mod == modID) rows = mod.bindingLinks.concat();
            for each (var row:Object in allRows) if (row.type == "launcher" && pageOf(row) == modID) {
                rows.push({type:"action", mod:row.mod, modTitle:row.modTitle, page:pageOf(row), key:row.key, title:row.title,
                    hint:row.hint, message:row.message, editable:row.editable, caption:row.mod != modID ? row.modTitle : ""});
            }
            return rows;
        }
        // The detail card lists hotkeys themselves, so its chips leave out their count.
        private function summaryParts(mod:Object, hotkeys:Boolean = true):Array
        {
            var parts:Array = [];
            if (mod.settings) parts.push(mod.settings == 1 ? tr("summary.setting") : tr("summary.settings", {count:mod.settings}));
            if (hotkeys && mod.hotkeys.length) parts.push(mod.hotkeys.length == 1 ? tr("summary.hotkey") : tr("summary.hotkeys", {count:mod.hotkeys.length}));
            if (mod.actions) parts.push(mod.actions == 1 ? tr("summary.action") : tr("summary.actions", {count:mod.actions}));
            if (mod.interfaces) parts.push(mod.interfaces == 1 ? tr("summary.interface") : tr("summary.interfaces", {count:mod.interfaces}));
            if (mod.contributors && mod.contributors.length) parts.push(mod.contributors.length == 1 ?
                tr("summary.extension") : tr("summary.extensions", {count:mod.contributors.length}));
            return parts;
        }
        private function populate(preserve:Boolean = false):void
        {
            refreshing = true; requestedRefresh = false;
            nativeHotkeys.populate(allRows);
            keybindings.visible = bindingsPage();
            // With no mod settings, interfaces fill Home as a grid that cannot collapse.
            if (homePage()) launcher.populate(allRows, preserve, !homePages.length);
            else launcher.show(shelfRows(), preserve);
            launcher.visible = shelfPage() && launcher.hasEntries;
            launcher.mouseEnabled = launcher.mouseChildren = launcher.visible;
            launcher.y = expandedLauncher() ? LauncherPage.GRID_TOP : homePage() ? MenuStyle.LIST_TOP : MenuStyle.SECTION_TOP;
            MovieClip(options).visible = !expandedLauncher() && !homeEmptyState();
            homeEmpty.visible = homeEmptyState();
            homeMods.visible = homeCount.visible = homePage() && launcher.visible && !expandedLauncher();
            homeMods.y = launcher.y + launcher.shelfHeight + 18;
            homeCount.y = homeMods.y + 3;
            syncInput();
            // Mod pages start the list under the header; section headers name its parts.
            options.y = issuesPage() ? IssueStyle.TOP : bindingsPage() ? keybindings.listTop : homeMods.visible ? homeMods.y + MenuStyle.SECTION_SIZE + 20 :
                modID ? (launcher.visible ? launcher.y + launcher.shelfHeight + 14 : MenuStyle.SECTION_TOP) : MenuStyle.LIST_TOP;
            var listWidth:Number = issuesPage() ? IssueStyle.LIST_WIDTH : MenuStyle.LIST_WIDTH;
            settingsList.resize(listWidth, rowHeight());
            empty.width = listWidth - 40;
            section.visible = !bindingsPage() && !issuesPage() && !homeEmptyState() && !modID;
            issueSummary.visible = issuesPage();
            if (issueSummary.visible) issueSummary.update(issues);
            if (profilesPage() && profilesDirty) loadProfilesList();
            headerCount.visible = section.visible && (homePage() || profilesPage());
            empty.y = options.y + 16;
            var hasHotkeys:Boolean = false;
            var selected:int = preserve ? options.selectedIndex : 0;
            var scroll:int = preserve ? options.scrollPosition : 0;
            var selectedRow:Object = preserve && (issuesPage() || bindingsPage() || profilesPage() || editingPanel || previewing()) ? current() : null;
            var rows:Array = [], source:Array = bindingsPage() ? keybindings.filtered() : issuesPage() ? issues : profilesPage() ? profileRows() : modID ? allRows : homePages;
            for each (var row:Object in source) {
                if (row.type == "launcher") continue;
                if (modID && !inPage(row)) continue;
                rows.push(row);
                if (row.type == "hotkey") hasHotkeys = true;
            }
            var data:Array = settingsList.entries(rows, Boolean(modID), Boolean(groupID));
            var keptSelection:Boolean = false;
            for (var i:int = 0; selectedRow && i < data.length; ++i) {
                row = data[i].row;
                if (bindingsPage() ? row.identity == selectedRow.identity : profilesPage() ? row.type == selectedRow.type && row.id == selectedRow.id : row.mod == selectedRow.mod &&
                    (editingPanel || previewing() ? row.type == selectedRow.type && row.key == selectedRow.key : row.id == selectedRow.id)) {
                    selected = i;
                    scroll = Math.max(0, selected - (options.selectedIndex - options.scrollPosition));
                    keptSelection = true;
                    break;
                }
            }
            if (profilesPage() && pendingProfileSelectId) {
                for (i = 0; i < data.length; ++i) {
                    if (data[i].row.type == "profile" && data[i].row.id == pendingProfileSelectId) {
                        selected = i;
                        scroll = Math.max(0, selected - 2);
                        break;
                    }
                }
                pendingProfileSelectId = "";
            }
            // Saves replace row objects. Retain the session only
            // while its selected option still exists, even if list order changed.
            if (editingPanel && !keptSelection) clearValueEditing();
            var rebuilt:Boolean = settingsList.setEntries(data, preserve);
            if (rebuilt) { hoverIndex = -1; editingIndex = -1; }
            // Home's header, detail card and empty state all show current keys, which come from vanilla Controls.
            if (hasHotkeys || homePage()) nativeHotkeys.open();
            var openKey:String = "";
            for each (row in allRows) if (row.mod == KeybindingsData.SELF_MOD && row.key == KeybindingsData.OPEN_MENU && row.type == "hotkey") openKey = String(row.value || "");
            homeEmpty.show(openKey);
            selected = data.length ? Math.max(0, Math.min(selected, data.length - 1)) : -1;
            if (selected >= 0 && data[selected].row.type == "section") selected = settingFrom(selected, 1, -1);
            if (rebuilt) {
                options.selectedIndex = selected;
                options.scrollPosition = Math.min(scroll, options.maxScrollPosition);
            }
            syncValueEditing();
            if (shelfPage() && launcher.hasEntries && !data.length && !nav.focused) launcher.focused = true;
            syncInput();
            if (!searching() && !modalBusy()) menuStage.focus = focusTarget();
            empty.visible = !expandedLauncher() && !homeEmptyState();
            MenuStyle.setText(empty, data.length ? "" : bindingsPage() ? keybindings.emptyText : issuesPage() ? tr("menu.noIssues") : tr("menu.noSettings"));
            var title:String = bindingsPage() ? tr("menu.keybindings") : profilesPage() ? tr("menu.profiles") : issuesPage() ? tr("menu.issues") : tr("menu.home"); var summary:String = "";
            for each (var mod:Object in mods) if (mod.mod == modID) { title = mod.title; summary = mod.summary; }
            // Home names the key that opens this menu; its empty state already shows that key in full.
            if (homePage() && !homeEmptyState() && openKey) summary = tr("home.opensMenuHint", {key:openKey});
            MenuStyle.fit(heading, title.toUpperCase());
            MenuStyle.fit(headerSummary, summary);
            MenuStyle.setText(section, homePage() && launcher.visible ? tr("home.interfaces") : profilesPage() ? tr("profiles.section") : issuesPage() ? tr("menu.reportedIssues") : homePage() ? tr("home.mods") : "");
            MenuStyle.setText(headerCount, String(profilesPage() ? profiles.length : launcher.visible ? launcher.count : data.length));
            headerCount.x = section.x + section.textWidth + 18;
            MenuStyle.setText(homeCount, String(data.length));
            homeCount.x = homeMods.x + homeMods.textWidth + 18;
            if (!modID && (!bindingsPage() || !preserve) && (!profilesPage() || !preserve)) setStatus(issuesPage() ? tr("menu.issuesHint") : profilesPage() && !profiles.length ? tr("profiles.empty") : "");
            else if (modID && !preserve) setStatus(tr("menu.autoSave"));
            decorate();
            refreshing = false; updateSelection();
        }
        // Previous and next walk the sidebar: the open mod's sections, then the next page or mod.
        private function changePage(direction:int):void
        {
            if (pageLocked()) return;
            var item:Object = nav.move(direction);
            if (!item) return;
            var inPage:Boolean = !nav.focused;
            openEntry(item);
            if (inPage) { nav.focused = true; focusNav(false); }
        }
        private function current():Object { return launcherPage() ? launcher.current : options && options.selectedEntry ? options.selectedEntry.row : null; }
        private function inlineSetting(row:Object):Boolean
        {
            return Boolean(modID && row && (row.type == "bool" || row.type == "enum" || NumericSetting.isSlider(row)));
        }
        private function editingValue():Boolean { return editingIndex >= 0 && editingIndex == options.selectedIndex && !nav.focused; }
        private function beginValueEditing():void
        {
            if (!modID || nav.focused || launcherPage() || !current()) return;
            editingPanel = true;
            syncValueEditing();
            decorate(); updateSelection();
        }
        private function clearValueEditing():void
        {
            editingIndex = -1;
            editingPanel = false;
        }
        private function syncValueEditing():void
        {
            var row:Object = current();
            if (nav.focused || !modID || !row) editingPanel = false;
            // Text, bindings and actions still need explicit activation. Passing
            // them or a disabled row does not end the panel's edit session.
            editingIndex = editingPanel && inlineSetting(row) && row.editable ? options.selectedIndex : -1;
        }
        private function finishValue():void
        {
            commitSlider();
            clearValueEditing();
            decorate(); updateSelection();
        }
        private function syncInput():void
        {
            var modal:Boolean = Boolean(captureRow) || editingString() || confirmingAction() || previewing() || inPlayerPanel();
            var disabled:Boolean = closing || modal || bindingBusy() || nav.focused || launcherPage();
            options.disableInput = disabled || searching();
            options.disableSelection = disabled;
            MovieClip(options).mouseEnabled = MovieClip(options).mouseChildren = !modal;
            if (launcher) launcher.mouseEnabled = launcher.mouseChildren = launcher.visible && !closing && !launcher.launching && !modal && !bindingBusy();
            nav.mouseChildren = !editingString() && !confirmingAction() && !previewing() && !inPlayerPanel();
            MovieClip(bar).visible = !confirmingAction() && !previewing() && !inPlayerPanel();
            footerBacking.visible = MovieClip(bar).visible && !bindingBusy();
        }
        private function updateSelection():void
        {
            // Late list rollouts must not restore the detail pane behind the transparent viewport.
            if (inPlayerPanel()) return;
            syncInput();
            var row:Object = current();
            settingsDetails.visible = Boolean(modID);
            if (settingsDetails.visible) {
                var hovered:Object = hoverIndex >= 0 ? options.GetDataForEntry(hoverIndex) : null;
                var detailRow:Object = !(row && row.playerView) && !modalBusy() && !editingValue() && hovered && hovered.row.type != "section" ? hovered.row : row;
                settingsDetails.show(detailRow, launcher.visible ? launcher.y : options.y, editingString());
                stringEditor.y = settingsDetails.editorTop;
            }
            if (previewing()) {
                var previewRow:Object = previewOverlay.activeRow;
                var liveRow:Object = previewRow && valueRows[previewRow.mod] ? valueRows[previewRow.mod][previewRow.key] : null;
                if (!liveRow && row && previewRow && row.mod == previewRow.mod && row.key == previewRow.key) liveRow = row;
                if (liveRow && SettingPreview.hasPreview(liveRow)) previewOverlay.syncRow(liveRow);
                else previewOverlay.close();
            }
            homeDetails.visible = homePage() && !homeEmptyState();
            if (homeDetails.visible) homeDetails.show(row, launcher.visible ? launcher.y : MenuStyle.LIST_TOP);
            profileDetails.visible = profilesPage();
            if (profileDetails.visible) {
                profileDetails.show(row, MenuStyle.LIST_TOP, editingString(), gameplayPublished(), saveableModCount,
                    gameplayOptions ? gameplayOptions.rows.length : 0);
                if (editingString()) stringEditor.y = profileDetails.editorTop;
            }
            issueDetails.visible = issuesPage();
            issueDetails.show(issueDetails.visible ? row : null);
            issueDetails.updateInteraction(issuesPage() && !nav.focused && !modalBusy(), actionAcceptHeld);
            if (bindingsPage()) keybindings.showSelection(row);
            updateFooter(row);
        }
        private function acceptLabel(row:Object):String
        {
            if (editingString()) return tr("buttons.save");
            if (captureRow) return tr("buttons.confirmBinding");
            if (bindingsPage()) return tr("buttons.changeBinding");
            if (homeEmptyState()) return tr("menu.keybindings");
            if (!modID) return tr("buttons.open");
            if (inlineSetting(row) && !editingValue()) return tr("buttons.editSetting");
            if (inlineSetting(row) && NumericSetting.isSlider(row)) return tr("buttons.done");
            if (row) switch (row.type) {
                case "action": return tr("buttons.runAction");
                case "string": return tr("buttons.editText");
                case "int":
                case "float": return tr("buttons.enterValue");
                case "key":
                case "hotkey": return tr("buttons.changeBinding");
                case "enum": return tr("buttons.nextChoice");
            }
            return tr("buttons.toggle");
        }
        private function updateFooter(row:Object):void
        {
            footerDirty = false;
            var busy:Boolean = bindingBusy(), editing:Boolean = editingString(), reporting:Boolean = issuesPage(), profiling:Boolean = profilesPage();
            var resetVisible:Boolean = Boolean(!captureRow && !busy && !searching() && canResetSetting(row));
            var slot:Object = selectedAssignment(row);
            var numericInput:Boolean = Boolean(!captureRow && !busy && !searching() && !editing && modID && !nav.focused && !launcherPage() && NumericSetting.isSlider(row));
            var clearBindingVisible:Boolean = Boolean(!captureRow && !busy && (modID || bindingsPage()) && row &&
                (row.type == "key" && slot.allowUnbound && Number(slot.value) != 255 || row.type == "hotkey" && nativeHotkeys.canClear));
            var previewEnlarge:Boolean = Boolean(!captureRow && !busy && !searching() && !editing && modID && !nav.focused && !launcherPage() &&
                !numericInput && !clearBindingVisible && SettingPreview.hasPreview(row));
            var clearVisible:Boolean = Boolean(numericInput || clearBindingVisible || previewEnlarge);
            var acceptText:String = acceptLabel(row);
            var backText:String = editing || captureRow || nativeHotkeys.busy ? tr("buttons.cancel") : editingPanel ? tr("buttons.done") : expandedLauncher() && !launcher.locked ? tr("home.showLess") : tr("buttons.back");
            var acceptVisible:Boolean = !busy && (captureRow ? captureReady : Boolean(row && (!modID || row.editable && (ACCEPT_TYPES[row.type] || inlineSetting(row)))));
            if (reporting) {
                acceptVisible = Boolean(row && row.nexusModId);
                acceptText = tr("buttons.openModPage");
                resetVisible = issueDetails.hasDetails;
                // Controllers have one button for both: it scrolls open details to their end, then copies them.
                clearVisible = Boolean(row) && (issueDetails.detailsExpanded || issueDetails.scrollable);
            }
            if (profiling && !editing) {
                var savedProfile:Boolean = Boolean(row && row.type == "profile");
                acceptVisible = Boolean(!busy && row && (savedProfile || row.type == "profileNew"));
                acceptText = savedProfile ? tr("profiles.loadButton") : tr("profiles.newButton");
                resetVisible = !busy && savedProfile;
                clearVisible = !busy && savedProfile;
            }
            if (bindingsPage()) {
                acceptVisible = Boolean(!busy && !searching() && row && row.editable);
                clearVisible = clearVisible && !searching();
            }
            if (launcherPage()) {
                acceptText = row && row.more ? tr("home.expand") : tr("buttons.open");
                acceptVisible = Boolean(row && row.editable);
                resetVisible = clearVisible = false;
            }
            if (homeEmptyState()) acceptVisible = !busy;
            if (editing) resetVisible = clearVisible = false;
            if (nav.focused && !captureRow && !busy) {
                acceptText = tr("buttons.open"); backText = tr("buttons.back");
                acceptVisible = homeEmptyState() || options.entryCount > 0 || shelfPage() && launcher.hasEntries;
                resetVisible = clearVisible = false;
            }
            // Compute final states first; each native button is updated at most once.
            var changed:Boolean = updateButton("Accept", acceptText, acceptVisible);
            changed = updateButton("Cancel", backText, !busy) || changed;
            changed = updateButton("YButton", reporting ?
                tr(issueDetails.detailsExpanded ? "buttons.hideDetails" : "buttons.showDetails") :
                profiling ? tr("profiles.updateButton") : tr("buttons.reset"), resetVisible) || changed;
            changed = updateButton("XButton", reporting ?
                tr(issueDetails.detailsExpanded && issueDetails.atEnd ? "buttons.copyDetails" : "buttons.scroll") :
                profiling ? tr("profiles.deleteButton") :
                numericInput ? tr("buttons.enterValue") :
                previewEnlarge ? tr("buttons.enlargePreview") : tr("buttons.clearBinding"), clearVisible) || changed;
            var pages:Boolean = !captureRow && !busy && !searching() && !editing;
            changed = updateButton("LShoulder", tr("buttons.previousPage"), pages) || changed;
            changed = updateButton("RShoulder", tr("buttons.nextPage"), pages) || changed;
            if (changed) bar.RefreshButtons();
            layoutFooter();
        }
        private function layoutFooter():void
        {
            // Native button widths can settle on a later frame.
            var barWidth:Number = MovieClip(bar).width;
            var width:Number = CONFIG::largeText ? MenuStyle.RIGHT - MenuStyle.LEFT :
                Math.max(320, MenuStyle.RIGHT - barWidth - MenuStyle.LEFT - 48);
            if (footerWidth == width && footerText == status.text && hintBarWidth == barWidth) return;
            hintBarWidth = barWidth;
            footerWidth = width; footerText = status.text;
            footerBacking.graphics.clear();
            if (MenuPalette.active.nativeBacking >= 0) {
                var bounds:Rectangle = MovieClip(bar).getBounds(this);
                footerBacking.graphics.beginFill(MenuPalette.active.nativeBacking);
                footerBacking.graphics.drawRect(bounds.x - 8, bounds.y - 4, bounds.width + 16, bounds.height + 8);
                footerBacking.graphics.endFill();
            }
            status.width = width;
            status.height = Math.ceil(status.textHeight) + 8;
            status.y = CONFIG::largeText ? MenuStyle.FOOTER_LINE + 8 : MenuStyle.FOOTER_Y - status.height / 2;
        }
        private function selectionChanged(event:Event):void
        {
            if (refreshing || inPlayerPanel() || skipSection()) return;
            if (sliderRow && sliderRow != current()) commitSlider();
            launcher.releaseAccept();
            syncValueEditing();
            // Mod page and copy feedback last until the next report; then the restart reminder returns.
            if (issuesPage()) setStatus(tr("menu.issuesHint"));
            // focusLauncher decorates and updates the selection itself.
            if (!nav.focused && shelfPage() && !expandedLauncher()) focusLauncher(false);
            else { decorate(); updateSelection(); }
        }
        // Native hotkey cells dispatch this on rollover, rollout and slot navigation.
        // Never steal focus from the sidebar or launcher shelf when a list row rolls out.
        private function activeBindingChanged(event:Event):void
        {
            if (refreshing || decorating || inPlayerPanel()) return;
            decorate(); updateSelection();
        }
        private function focusSound(event:Event):void { global.PlayMenuSound("UIMenuGeneralFocus"); }
        private function itemPressed(event:Event):void { accept(); }
        private function openIssueModPage(row:Object):void
        {
            if (row && row.nexusModId) setStatus(BGSCodeObj.openIssueModPage(row.mod, row.id) ? tr("issues.modPageOpened") : tr("errors.openModPage"));
        }
        private function copyIssue(row:Object):void
        {
            if (!row) return;
            var copied:Boolean = Boolean(BGSCodeObj.copyIssue(row.mod, row.id));
            setStatus(copied ? tr("issues.copied") : tr("errors.copyIssue"), !copied);
        }
        private function accept():void
        {
            if (inPlayerPanel() || confirmingAction() || previewing() || launcherPage() && launcher.acceptHeld) return;
            if (editingString()) { stringEditor.save(frame); return; }
            if (bindingBusy() || searching() || inputCoolingDown()) return;
            if (captureRow) { confirmBinding(); return; }
            if (closing || launcher.launching || refreshing || requestedRefresh || activationFrame == frame || settingsList.dragging) return;
            activationFrame = frame;
            if (nav.focused) { enterPage(true); return; }
            if (homeEmptyState()) { openEntry({kind:"page", id:"bindings"}); return; }
            var row:Object = current(); if (!row) return;
            if (inlineSetting(row) && row.editable && !editingValue()) {
                beginValueEditing(); return;
            }
            if (inlineSetting(row) && NumericSetting.isSlider(row)) { finishValue(); return; }
            if (issuesPage()) { openIssueModPage(row); return; }
            if (profilesPage()) {
                if (row.type == "profileNew") beginNewProfile();
                else if (row.type == "profile") requestLoadProfile(row);
                return;
            }
            if (launcherPage()) {
                if (row.more) launcher.toggleExpanded();
                else if (row.bindingSource) openEntry({kind:"page", id:"bindings", bindingSource:row.bindingSource});
                else if (row.editable) launcher.launch(row);
            }
            else if (!modID && !bindingsPage()) { openEntry({kind:"mod", id:row.mod}); nav.focused = true; enterPage(true); }
            else if (row.type == "bool") options.OnEntryPressed();
            else if (row.type == "key" && row.editable) beginBinding(row);
            else if (row.type == "hotkey" && row.editable) nativeHotkeys.press();
            else if (row.type == "string" && row.editable) beginString(row);
            else if (NumericSetting.isTextNumeric(row)) beginNumber(row);
            else if (row.type == "action" && row.editable) beginAction(row);
            else if (row.type == "enum" && row.editable) {
                var clip:Object = options.FindClipForEntry(options.selectedIndex);
                if (clip) clip.LargeStepper_mc.PressHandler();
            }
        }
        private function canResetSetting(row:Object):Boolean
        {
            return Boolean(row && row.editable && row.defaultKnown !== false && row.type != "hotkey" && row.type != "action" &&
                (modID || bindingsPage() && row.contextualAction));
        }
        private function reset():void
        {
            var row:Object = current();
            if (searching() || editingString() || confirmingAction() || previewing() || row && row.type == "action") return;
            if (issuesPage()) { issueDetails.toggleDetails(); return; }
            if (profilesPage()) {
                if (row && row.type == "profile") requestUpdateProfile(row);
                return;
            }
            if (captureRow || bindingBusy() || closing || refreshing || requestedRefresh || settingsList.dragging || !canResetSetting(row)) return;
            activationFrame = frame;
            // Equal values can still have a saved override that reset must remove.
            if (row.appearance) { selectTheme("default"); return; }
            var assignment:Object = selectedAssignment(row);
            var result:Object = BGSCodeObj.reset(assignment.mod, assignment.key);
            if (result && result.ok) setStatus(tr("menu.autoSave"));
            else setStatus(result ? result.error : tr("errors.save"), true);
            requestedRefresh = true;
        }
        private function valueChanged(event:Event):void
        {
            event.stopPropagation();
            if (refreshing || modalBusy()) return;
            var data:Object = Object(event).params;
            var item:Object = options.GetDataForEntry(int(data.id));
            if (!modID || !item || !item.row.editable) return;
            var row:Object = item.row;
            if (inlineSetting(row) && (!editingValue() || int(data.id) != editingIndex)) return;
            if (row.type == "enum") {
                // The vanilla stepper reports a position; native storage owns the string value.
                var index:Number = Number(data.value);
                if (!requestedRefresh && isFinite(index) && index == Math.floor(index) && index >= 0 && index < row.options.length)
                    edit(row, row.options[int(index)].value);
            }
            else if (row.type == "bool") edit(row, Number(data.value) != 0);
            else if (NumericSetting.isSlider(row)) {
                // SettingsOptionListEntry reports BSSlider.value / 100.
                var value:* = NumericSetting.atPosition(row, Number(data.value) * 100);
                if (sliderRow == row) {
                    row.value = value;
                } else edit(row, value);
            }
        }
        private function edit(row:Object, value:*):void
        {
            if (row.type == "action" || confirmingAction() || previewing()) return;
            if (closing || refreshing || bindingBusy() || options.scrollbarScrolling || !row.editable) return;
            if (inlineSetting(row) && (!editingValue() || row != current())) return;
            activationFrame = frame;
            if (value == row.value) return;
            if (row.appearance) { selectTheme(String(value)); return; }
            if (row.gameplayID !== undefined) {
                if (!gameplayOptions.edit(row, value)) { settingsList.updateEntry(row); setStatus(tr("errors.save"), true); }
                return;
            }
            saveSetting(row, value);
        }
        private function saveSetting(row:Object, value:*):void
        {
            var result:Object;
            if (row.type == "float") result = BGSCodeObj.setFloat(row.mod, row.key, Number(value));
            else if (row.type == "int") result = BGSCodeObj.setInt(row.mod, row.key, String(value));
            else if (row.type == "enum") result = BGSCodeObj.setEnum(row.mod, row.key, String(value));
            else if (row.type == "string") result = BGSCodeObj.setString(row.mod, row.key, String(value), Number(StringSetting.byteLength(String(value))));
            else if (row.type == "key") result = BGSCodeObj.setKey(row.mod, row.key, Number(value));
            else result = BGSCodeObj.setBool(row.mod, row.key, Boolean(value));
            if (result && result.ok) {
                // Context slots belong to the published binding snapshot. Refresh both cells and their numeric records together.
                if (!row.contextualAction) {
                    if (row.type == "key") row.valueName = NumericSetting.text(row, value);
                    row.value = value; settingsList.updateEntry(row); updateSelection();
                }
                setStatus(tr("menu.autoSave"));
            } else {
                settingsList.updateEntry(row);
                setStatus(result ? result.error : tr("errors.save"), true);
            }
            requestedRefresh = true;
        }
        private function beginSliderHold(row:Object, control:Object = null, directional:Boolean = false):void
        {
            if (sliderRow && sliderRow != row) commitSlider();
            if (!sliderRow) {
                sliderRow = row;
                sliderOriginal = row.value;
            }
            if (control) sliderControl = control;
            if (directional) sliderHeld = true;
        }
        private function sliderReleased(event:MouseEvent):void {
            dragStart = NaN;
            if (inPlayerPanel()) playerPanel.release();
            if (sliderControl) commitSlider();
        }
        private function beginOrbit(event:MouseEvent):void { dragStart = mouseX; }
        private function zoomPlayer(event:MouseEvent):void {
            zoom = Math.max(0.5, Math.min(2, zoom * Math.pow(1.08, event.delta)));
            event.stopPropagation();
        }
        private function advancePlayerView():void {
            // Keep the same camera as the selection moves between related sliders.
            // Read the transient value while dragging, before commitSlider saves it.
            var row:Object = modID && !modalBusy() ? (sliderRow || current()) : null;
            var ready:Boolean = false;
            if (row && row.playerView && !row.panelOnly && (row.type == "float" || row.type == "action")) {
                playerRequested = true;
                if (!isNaN(dragStart)) {
                    orbit += (mouseX - dragStart) * 0.01;
                    dragStart = mouseX;
                }
                var viewState:int = int(BGSCodeObj.playerView(row.mod, row.key, row.type == "float" ? Number(row.value) : 0, orbit, zoom));
                ready = viewState != 0;
                var hint:String = viewState == 2 ? (row.type == "action" ? tr("preview.openGamepad") : "") : tr("preview.playerControls");
                if (playerHint.text != hint) MenuStyle.fit(playerHint,hint);
            } else if (playerRequested) {
                BGSCodeObj.playerView();
                playerRequested = false;
                dragStart = NaN;
                orbit = 0; zoom = 1;
            }
            if (ready == playerWindow.visible) return;
            playerWindow.visible = ready;
            settingsDetails.scrollRect = ready ? new Rectangle(0, 0, 1920, 348) : null;
            resizeBackground();
        }
        private function commitSlider():void
        {
            if (!sliderRow) return;
            var row:Object = sliderRow, value:* = row.value;
            sliderRow = sliderControl = null;
            sliderHeld = false;
            row.value = sliderOriginal;
            if (value != sliderOriginal && row.editable) saveSetting(row, value);
        }
        private function enlargePreview(targetRow:Object = null):void
        {
            if (closing || modalBusy() || searching() || refreshing || requestedRefresh || settingsList.dragging) return;
            var row:Object = targetRow || settingsDetails.activeRow || current();
            if (!row || !SettingPreview.hasPreview(row)) return;
            commitSlider();
            menuStage.focus = null;
            var initialScene:int = settingsDetails.activeRow == row ? settingsDetails.previewScene : 0;
            previewOverlay.open(row, actionAcceptHeld, initialScene);
            syncInput();
        }
        private function finishPreviewOverlay():void
        {
            deferInput(); activationFrame = frame;
            syncInput();
            updateSelection();
            if (settingsDetails.visible && previewOverlay.matchesClosedRow(settingsDetails.activeRow)) {
                settingsDetails.setPreviewScene(previewOverlay.lastSceneIndex);
            }
            if (!modalBusy() && !searching()) menuStage.focus = focusTarget();
        }
        private function applyPreviewChoice(row:Object, value:*):void
        {
            if (!row || closing || refreshing || bindingBusy() || !row.editable || row.type == "action") return;
            activationFrame = frame;
            if (value === row.value) { previewOverlay.syncRow(row); return; }
            if (row.appearance) { selectTheme(String(value)); previewOverlay.syncRow(row); return; }
            if (row.gameplayID !== undefined) {
                if (!gameplayOptions.edit(row, value)) { settingsList.updateEntry(row); setStatus(tr("errors.save"), true); }
                previewOverlay.syncRow(row);
                return;
            }
            saveSetting(row, value);
            previewOverlay.syncRow(row);
        }
        private function finishPlayerPanel(yaw:Number, magnification:Number):void
        {
            orbit = yaw; zoom = magnification;
            for each (var child:DisplayObject in hiddenForPanel) child.visible = true;
            hiddenForPanel = [];
            deferInput(); activationFrame = frame;
            updateSelection(); advancePlayerView(); resizeBackground();
            menuStage.focus = focusTarget();
        }
        private function beginAction(row:Object):void
        {
            if (row.playerView) {
                playerRequested = true;
                menuStage.focus = null; dragStart = NaN; hoverIndex = -1;
                playerPanel.open(row,orbit,zoom,actionAcceptHeld);
                setChildIndex(playerPanel,numChildren-1);
                for (var i:int = 0; i < numChildren-1; ++i) {
                    var child:DisplayObject = getChildAt(i);
                    if (child.visible) { hiddenForPanel.push(child); child.visible = false; }
                }
                syncInput(); playerPanel.advance(); return;
            }
            if (!row.confirmation) { invokeAction(row); return; }
            menuStage.focus = null;
            actionConfirmation.open(row, actionAcceptHeld); syncInput();
        }
        private function finishActionConfirmation(row:Object, run:Boolean):void
        {
            deferInput(); activationFrame = frame;
            if (row && row.profileOp) {
                if (!run) {
                    setStatus(tr("actions.cancelled"));
                    updateSelection();
                    if (!modalBusy() && !searching()) menuStage.focus = focusTarget();
                    return;
                }
                if (row.profileOp == "load") executeLoadProfile(row.profile);
                else if (row.profileOp == "update") executeUpdateProfile(row.profile);
                else if (row.profileOp == "delete") executeDeleteProfile(row.profile);
                if (!modalBusy() && !searching()) menuStage.focus = focusTarget();
                return;
            }
            if (run) invokeAction(row);
            else { refresh(); setStatus(tr("actions.cancelled")); }
        }
        private function beginNewProfile():void
        {
            if (nav.focused) focusNav(false);
            stringEditor.open({value:"", maxLength:64, requireNonEmpty:true, editorLabel:tr("profiles.nameLabel"),
                editorInset:22, emptyError:tr("profiles.invalidName"), onSave:saveNewProfile}, frame);
            updateSelection();
            setStatus(tr("profiles.nameHint"));
        }
        private function saveNewProfile(name:String, bytes:int):Object
        {
            var result:Object = BGSCodeObj.saveProfile ?
                BGSCodeObj.saveProfile(name, Number(bytes), gameplayPublished() ? gameplayOptions.snapshotJson() : "") : null;
            if (result && result.ok) {
                profilesDirty = true;
                pendingProfileSelectId = String(result.id || "");
                pendingProfileStatus = gameplayPublished() ? tr("profiles.saved", {name:String(result.name)}) :
                    tr("profiles.savedModOnly", {name:String(result.name)});
                pendingProfileError = false;
            }
            return result;
        }
        private function requestLoadProfile(profile:Object):void
        {
            if (!profile) return;
            menuStage.focus = null;
            actionConfirmation.open({profileOp:"load", profile:profile, title:String(profile.name),
                confirmLabel:tr("profiles.loadButton"), confirmation:tr("profiles.confirmLoad", {name:String(profile.name)})}, actionAcceptHeld);
            syncInput();
        }
        private function requestUpdateProfile(profile:Object):void
        {
            if (!profile) return;
            menuStage.focus = null;
            actionConfirmation.open({profileOp:"update", profile:profile, title:String(profile.name),
                confirmLabel:tr("profiles.updateButton"),
                confirmation:tr(gameplayPublished() ? "profiles.confirmUpdate" : "profiles.confirmUpdateMainMenu", {name:String(profile.name)})}, actionAcceptHeld);
            syncInput();
        }
        private function requestDeleteProfile(profile:Object):void
        {
            if (!profile) return;
            menuStage.focus = null;
            actionConfirmation.open({profileOp:"delete", profile:profile, title:String(profile.name),
                confirmLabel:tr("profiles.deleteButton"), confirmation:tr("profiles.confirmDelete", {name:String(profile.name)})}, actionAcceptHeld);
            syncInput();
        }
        private function executeLoadProfile(profile:Object):void
        {
            var result:Object = BGSCodeObj.loadProfile ? BGSCodeObj.loadProfile(profile.id) : null;
            if (!result || !result.ok) {
                setStatus(result && result.error ? String(result.error) : tr("profiles.loadFailed"), true);
                updateSelection();
                return;
            }
            var gpEntries:Array = result.gameplayOptions as Array || [];
            var gp:Object = {available:gameplayPublished(), applied:0, unchanged:0, skipped:0, failed:0};
            if (gpEntries.length > 0) {
                if (gameplayPublished()) gp = gameplayOptions.applyBatch(gpEntries);
                else { gp.available = false; gp.skipped = gpEntries.length; }
            }
            var name:String = String(result.name || profile.name);
            var appliedSettings:int = int(result.appliedSettings);
            var appliedGameplay:int = int(gp.applied);
            var skippedTotal:int = int(result.skippedSettings) + (gp.available ? int(gp.skipped) : 0);
            var failedTotal:int = int(result.failedMods) + int(gp.failed);
            var statusMessage:String;
            var isError:Boolean = false;
            if (failedTotal > 0) {
                statusMessage = tr("profiles.loadedPartialFailure", {name:name});
                isError = true;
            } else if (!gp.available && gpEntries.length > 0) {
                statusMessage = tr("profiles.loadedMainMenu", {name:name, settings:appliedSettings});
            } else if (appliedSettings == 0 && appliedGameplay == 0 && skippedTotal == 0) {
                statusMessage = tr("profiles.loadedNoChanges", {name:name});
            } else if (skippedTotal > 0) {
                statusMessage = tr("profiles.loadedWithSkipped", {name:name, settings:appliedSettings, gameplay:appliedGameplay, skipped:skippedTotal});
            } else {
                statusMessage = tr("profiles.loaded", {name:name, settings:appliedSettings, gameplay:appliedGameplay});
            }
            if (appliedSettings > 0 || appliedGameplay > 0) {
                pageDataChanged = true;
                refresh(true);
            } else {
                updateSelection();
            }
            setStatus(statusMessage, isError);
        }
        private function executeUpdateProfile(profile:Object):void
        {
            var result:Object = BGSCodeObj.updateProfile ?
                BGSCodeObj.updateProfile(profile.id, gameplayPublished() ? gameplayOptions.snapshotJson() : "") : null;
            if (!result || !result.ok) {
                setStatus(result && result.error ? String(result.error) : tr("profiles.saveFailed"), true);
                updateSelection();
                return;
            }
            var name:String = String(result.name || profile.name);
            profilesDirty = true;
            populate(true); updateNav();
            setStatus(result.preservedGameplay ? tr("profiles.updatedPreservedGameplay", {name:name}) : tr("profiles.updatedStatus", {name:name}));
        }
        private function executeDeleteProfile(profile:Object):void
        {
            var result:Object = BGSCodeObj.deleteProfile ? BGSCodeObj.deleteProfile(profile.id) : null;
            if (!result || !result.ok) {
                setStatus(result && result.error ? String(result.error) : tr("profiles.deleteFailed"), true);
                updateSelection();
                return;
            }
            var name:String = String(result.name || profile.name);
            profilesDirty = true;
            populate(true); updateNav();
            setStatus(tr("profiles.deleted", {name:name}));
        }
        private function invokeAction(row:Object):void
        {
            var result:Object = BGSCodeObj.invokeAction(row.mod, row.key);
            // Refresh from the service, including handlers which completed immediately.
            refresh();
            if (result && result.ok) setStatus(tr("actions.submitted"));
            else setStatus(result && result.error ? result.error : tr("errors.submitAction"), true);
        }
        private function beginString(row:Object):void
        {
            stringEditor.open(row, frame);
            updateSelection();
            setStatus(tr("strings.hint"));
        }
        private function beginNumber(row:Object):void
        {
            activationFrame = frame;
            commitSlider();
            stringEditor.open(row, frame);
            updateSelection();
            setStatus(tr("numbers.hint"));
        }
        private function stringFinished(cancel:Boolean, numeric:Boolean = false):void
        {
            deferInput(); activationFrame = frame;
            if (profilesPage()) {
                populate(true); updateNav();
                if (!cancel && pendingProfileStatus) {
                    setStatus(pendingProfileStatus, pendingProfileError);
                    pendingProfileStatus = ""; pendingProfileError = false;
                } else {
                    setStatus(cancel ? tr("actions.cancelled") : tr("menu.autoSave"));
                }
                return;
            }
            refresh();
            setStatus(cancel ? tr(numeric ? "numbers.unchanged" : "strings.unchanged") : tr("menu.autoSave"));
        }
        // Native is closing the menu (or handing off to a launched one); take no more input.
        private function lockForClose():void
        {
            commitSlider();
            closing = true; syncInput();
            launcher.mouseEnabled = launcher.mouseChildren = false;
        }
        private function back():void
        {
            if (inPlayerPanel()) { playerPanel.close(); return; }
            if (previewing()) { previewOverlay.close(); return; }
            if (confirmingAction()) { actionConfirmation.cancel(); return; }
            if (editingString()) { stringEditor.cancel(); return; }
            if (nativeHotkeys.busy) { nativeHotkeys.cancel(); return; }
            if (nativeHotkeys.saving) return;
            if (captureRow) { finishBinding(true); return; }
            if (inputCoolingDown()) return;
            if (launcher.launching) { // Leave both Settings and Pause; the provider keeps opening.
                lockForClose(); BGSCodeObj.close(); return;
            }
            if (closing || settingsList.dragging || requestedRefresh) return;
            if (editingPanel) { finishValue(); return; }
            if (expandedLauncher() && !launcher.locked) { launcher.toggleExpanded(); return; }
            // Back leaves the page for the sidebar; from the sidebar it closes the menu.
            if (!nav.focused) { focusNav(true); return; }
            lockForClose(); BGSCodeObj.close();
        }
        public function ProcessUserEvent(name:String, pressed:Boolean):Boolean
        {
            if (name == "Accept") actionAcceptHeld = pressed;
            if (name == "Accept" && !pressed && releaseLauncherAccept()) return true;
            if (!pressed && sliderHeld && (name == "Left" || name == "Right")) {
                var activeClip:Object = options.FindClipForEntry(options.selectedIndex);
                var handledRelease:Boolean = activeClip && activeClip.IsSlider() ? Boolean(activeClip.Slider_mc.ProcessUserEvent(name, false)) : false;
                commitSlider();
                return handledRelease;
            }
            if (!initialized || closing) return false;
            if (pressed) noteMove(name);
            if (modalBusy() || searching()) return modalInput(name, pressed);
            if (inputCoolingDown()) return true;
            if (routeNavigation(name, pressed)) return true;
            if (nav.focused) return false;
            if (bar.ProcessUserEvent(name, pressed)) return true;
            if (launcherPage() || !editingValue()) return false;
            var clip:Object = options.FindClipForEntry(options.selectedIndex);
            if (!clip || !clip.IsSlider()) return false;
            if (pressed && (name == "Left" || name == "Right")) {
                var row:Object = current();
                if (row && NumericSetting.isSlider(row)) beginSliderHold(row, null, true);
            }
            return Boolean(clip.Slider_mc.ProcessUserEvent(name, pressed));
        }
        // The list entry clip that holds target, or null outside the list's entries.
        private function entryOf(target:DisplayObject):DisplayObject
        {
            while (target && target != options && !("itemIndex" in target)) target = target.parent;
            return target && target != options ? target : null;
        }
        private function hoverEntry(event:MouseEvent):void
        {
            if (inPlayerPanel()) return;
            var hovered:DisplayObject = event.type == MouseEvent.MOUSE_OVER ? event.target as DisplayObject : event.relatedObject;
            var entry:DisplayObject = hovered && MovieClip(options).contains(hovered) ? entryOf(hovered) : null;
            var index:int = entry ? Object(entry).itemIndex : -1;
            if (index != hoverIndex) { hoverIndex = index; decorate(); updateSelection(); }
        }
        // Vanilla ignores the wheel while the list's input is off, which it is whenever the
        // sidebar has focus. Scroll the page anyway; focus and selection stay where they are.
        private function wheelList(event:MouseEvent):void
        {
            if (!nav.focused || !event.delta || !initialized || closing || refreshing) return;
            if (modalBusy() || settingsList.dragging) return;
            var next:int = Math.max(0, Math.min(options.scrollPosition + (event.delta < 0 ? 1 : -1), options.maxScrollPosition));
            if (next != options.scrollPosition) { options.scrollPosition = next; decorate(); }
            event.stopPropagation();
        }
        // The press selected the row. Only a click on its value control should change it.
        private function clickSetting(event:MouseEvent):void
        {
            if ((!modID && !profilesPage()) || !initialized || closing || refreshing || requestedRefresh || settingsList.dragging || modalBusy()) return;
            var entry:DisplayObject = entryOf(event.target as DisplayObject);
            if (!entry) return;
            var item:Object = options.GetDataForEntry(Object(entry).itemIndex);
            if (!item || item.row.type == "section") return;
            if (mouseSelectOnly) { event.stopImmediatePropagation(); return; }
            if (!inlineSetting(item.row)) return;
            if (!editingValue() || Object(entry).itemIndex != editingIndex) { event.stopImmediatePropagation(); return; }
            if (item.row.type == "bool") {
                event.stopImmediatePropagation();
                var x:Number = entry.globalToLocal(new Point(event.stageX, event.stageY)).x;
                if (x >= MenuStyle.CONTROL_X && x <= MenuStyle.CONTROL_X + MenuStyle.CONTROL_WIDTH) accept();
                return;
            }
            // Row labels only select. Clicking a slider drags it; clicking its readout opens numeric entry.
            if (NumericSetting.isSlider(item.row)) {
                var pressedReadout:Boolean = readoutPressRow == item.row;
                readoutPressRow = null;
                if (!MovieClip(Object(entry).Slider_mc).contains(event.target as DisplayObject)) {
                    event.stopImmediatePropagation();
                    if (pressedReadout) {
                        var valueX:Number = entry.globalToLocal(new Point(event.stageX, event.stageY)).x;
                        if (valueX >= MenuStyle.CONTROL_X + MenuStyle.SLIDER_WIDTH && valueX <= MenuStyle.CONTROL_X + MenuStyle.CONTROL_WIDTH) {
                            beginNumber(item.row);
                        }
                    }
                }
                return;
            }
            var stepper:Object = Object(entry).LargeStepper_mc;
            if (!stepper.visible) { event.stopImmediatePropagation(); return; }
            var left:Rectangle = DisplayObject(stepper.LeftCatcher_mc).getBounds(menuStage);
            var right:Rectangle = DisplayObject(stepper.RightCatcher_mc).getBounds(menuStage);
            var code:uint = event.stageX >= left.left && event.stageX <= left.right ? Keyboard.LEFT :
                event.stageX >= right.left && event.stageX <= right.right ? Keyboard.RIGHT : 0;
            event.stopImmediatePropagation();
            if (!code) return;
            // The keyboard path steps, wraps, plays the vanilla sound, and reports the change.
            Object(entry).onKeyDownHandler(new KeyboardEvent(KeyboardEvent.KEY_DOWN, true, true, 0, code));
        }
        private function mouseFocus(event:MouseEvent):void
        {
            if (event.type == MouseEvent.MOUSE_OVER && (!launcherPage() || expandedLauncher())) return;
            CONFIG::testHarness { if (event.type == MouseEvent.MOUSE_DOWN) testMouseDown = testMouseEvent(event, testMouseDown); }
            if (modalBusy() || !initialized || closing) return;
            var target:DisplayObject = event.target as DisplayObject;
            var entry:DisplayObject = entryOf(target);
            var inlinePress:Boolean = false;
            if (event.type == MouseEvent.MOUSE_DOWN && target) {
                readoutPressRow = null;
                var item:Object = (modID || profilesPage()) && entry ? options.GetDataForEntry(Object(entry).itemIndex) : null;
                inlinePress = modID && item && item.row.editable && inlineSetting(item.row);
                mouseSelectOnly = Boolean(item && !inlinePress && (nav.focused || options.selectedIndex != Object(entry).itemIndex));
                // Pressing anywhere on the page moves focus there; the footer buttons act on either.
                if (nav.contains(target)) { focusNav(true); return; }
                if (shelfPage() && launcher.contains(target)) { focusLauncher(true); return; }
                if (nav.focused && !MovieClip(bar).contains(target)) focusNav(false);
                // GFx can focus the input before this bubbling mouse-down arrives.
                // Entering the page must not replace that focus with the results list.
                if (bindingsPage() && target == keybindings.search) { menuStage.focus = keybindings.search; return; }
            }
            if (shelfPage() && target && launcher.contains(target)) { focusLauncher(true); return; }
            if (!target || !MovieClip(options).contains(target)) return;
            if (shelfPage()) focusLauncher(false);
            menuStage.focus = options as MovieClip; syncInput();
            if (entry) options.selectedIndex = Object(entry).itemIndex;
            // Start editing before the slider receives this same mouse-down.
            if (inlinePress && !editingValue()) beginValueEditing();
            if (inlinePress && editingValue() && NumericSetting.isSlider(item.row)) {
                if (MovieClip(Object(entry).Slider_mc).contains(target)) {
                    beginSliderHold(item.row, Object(entry).Slider_mc, false);
                } else {
                    var pressX:Number = entry.globalToLocal(new Point(event.stageX, event.stageY)).x;
                    if (pressX >= MenuStyle.CONTROL_X + MenuStyle.SLIDER_WIDTH && pressX <= MenuStyle.CONTROL_X + MenuStyle.CONTROL_WIDTH) {
                        readoutPressRow = item.row;
                    }
                }
            }
            if (event.type == MouseEvent.MOUSE_DOWN && mouseSelectOnly) event.stopImmediatePropagation();
        }
        // Named game events and raw keyboard events choose the same input owner.
        // A text owner may decline a named event so native forwards its characters.
        private function modalInput(name:String, pressed:Boolean, event:KeyboardEvent = null):Boolean
        {
            if (inPlayerPanel()) {
                if (event) {
                    event.stopImmediatePropagation(); event.preventDefault();
                    if (event.keyCode == Keyboard.TAB) name = "Cancel";
                }
                return playerPanel.userEvent(name,pressed);
            }
            if (previewing()) {
                if (event) {
                    event.stopImmediatePropagation(); event.preventDefault();
                    if (!name && (event.keyCode == Keyboard.V || event.keyCode == Keyboard.B)) name = "YButton";
                }
                return previewOverlay.userEvent(name, pressed);
            }
            if (confirmingAction()) {
                if (event) { event.stopImmediatePropagation(); event.preventDefault(); }
                return actionConfirmation.userEvent(name, pressed);
            }
            if (editingString()) return stringEditor.userEvent(name, pressed, frame, event);
            if (bindingBusy()) return nativeHotkeys.userEvent(name, pressed, event);
            if (captureRow) {
                if (event) { event.stopImmediatePropagation(); if (pressed) event.preventDefault(); }
                else if (pressed) {
                    if (name == "Cancel") finishBinding(true);
                    else if (name == "Accept") confirmBinding();
                }
                return true;
            }
            if (event) return keybindings.searchKey(event);
            if (name == "Cancel") { if (!pressed) back(); return true; }
            return false;
        }
        private function keyboardInput(event:KeyboardEvent):void
        {
            var pressed:Boolean = event.type == KeyboardEvent.KEY_DOWN;
            var input:String = keyboardName(event.keyCode);
            if (input == "Accept") actionAcceptHeld = pressed;
            if (input == "Accept" && !pressed && releaseLauncherAccept()) {
                event.stopImmediatePropagation(); event.preventDefault(); return;
            }
            if (modalBusy() || searching()) { modalInput(input, pressed, event); return; }
            if (!pressed) {
                if (input == "Accept" && (nav.focused || launcherPage())) {
                    routeNavigation(input, false); event.stopImmediatePropagation(); event.preventDefault(); return;
                }
                if (inputCoolingDown() || input == "Accept") event.stopImmediatePropagation();
                return;
            }
            noteMove(input);
            if (!initialized || closing || refreshing || requestedRefresh || settingsList.dragging) return;
            if (input && input != "Cancel" && routeNavigation(input, true)) {
                event.stopImmediatePropagation(); event.preventDefault(); return;
            }
            if (nav.focused) return;
            var row:Object = current();
            if (event.keyCode == Keyboard.B) reset();
            else if (event.keyCode == Keyboard.X && (issuesPage() || profilesPage() || row && (row.type == "key" || row.type == "hotkey" || NumericSetting.isSlider(row) || SettingPreview.hasPreview(row)))) clearBinding();
            else if (issuesPage() && (input == "PageUp" || input == "PageDown")) issueDetails.scroll(input == "PageUp" ? -360 : 360);
            else if (input == "Left" || input == "Right") {
                if (modID && row && row.editable) {
                    if (row.type == "hotkey") nativeHotkeys.navigate(event);
                    else if (NumericSetting.isSlider(row)) {
                        var next:Number = NumericSetting.position(row) + (event.keyCode == Keyboard.RIGHT ? 1 : -1);
                        edit(row, NumericSetting.atPosition(row, next));
                    } else if (row.type == "enum") {
                        var clip:Object = options.FindClipForEntry(options.selectedIndex);
                        if (clip) clip.onKeyDownHandler(event);
                    } else if (row.type == "bool") edit(row, event.keyCode == Keyboard.RIGHT);
                }
            } else return;
            event.stopImmediatePropagation(); event.preventDefault();
        }
        // Release belongs to the launcher that received the press, even if another input owner took over.
        private function releaseLauncherAccept():Boolean
        {
            if (!launcher || !launcher.acceptHeld) return false;
            if (initialized && !closing && !nav.focused && !modalBusy() && !searching() && !inputCoolingDown() &&
                launcherPage()) launcher.accept(false);
            else launcher.releaseAccept();
            return true;
        }
        private function routeNavigation(name:String, pressed:Boolean):Boolean
        {
            // Page navigation responds on press in either focus area. Consume the
            // release too so the footer's button handler cannot navigate again.
            if (name == "LShoulder" || name == "RShoulder") {
                if (pressed) changePage(name == "LShoulder" ? -1 : 1);
                return true;
            }
            if (nav.focused) return navigate(name, pressed);
            // Left from a mod page's first card column returns to the sidebar, like its rows.
            if (modID && launcherPage() && name == "Left" && launcher.selectedIndex % launcher.columns == 0) {
                if (pressed) focusNav(true);
                return true;
            }
            if (modID && !launcherPage() && (name == "Left" || name == "Right") && !editingPanel) {
                // Binding slots are navigation too; Left from the first slot leaves the page.
                var row:Object = current();
                if (row && row.type == "hotkey" && (name == "Right" || nativeHotkeys.selectedSlot == 1)) return false;
                if (pressed && name == "Left") focusNav(true);
                return true;
            }
            if (launcherPage() && name == "Accept") { launcher.accept(pressed); return true; }
            if (launcherPage() && navigateLauncher(name, pressed)) return true;
            // Up from the list's first row (past any section header) reaches the shelf.
            if (shelfPage() && launcher.hasEntries && name == "Up" && settingToward(options.selectedIndex, -1) < 0) {
                if (pressed && navigationFrame != frame) { navigationFrame = frame; focusLauncher(true); }
                return true;
            }
            if (bindingsPage() && navigateBindings(name, pressed)) return true;
            if (profilesPage() && name == "Left") { if (pressed) focusNav(true); return true; }
            return false;
        }
        private function keyboardName(code:uint):String
        {
            switch (code) {
                case Keyboard.UP: return "Up";
                case Keyboard.DOWN: return "Down";
                case Keyboard.LEFT: return "Left";
                case Keyboard.RIGHT: return "Right";
                case Keyboard.PAGE_UP: return "PageUp";
                case Keyboard.PAGE_DOWN: return "PageDown";
                case Keyboard.ENTER: return "Accept";
                case Keyboard.ESCAPE: return "Cancel";
                case LEFT_BRACKET: return "LShoulder";
                case RIGHT_BRACKET: return "RShoulder";
            }
            return "";
        }
        private function navigateBindings(name:String, pressed:Boolean):Boolean
        {
            if (name != "Up" && name != "Down" && name != "Left" && name != "Right") return false;
            if (pressed && navigationFrame != frame) {
                navigationFrame = frame;
                if (name == "Up" || name == "Down") options.MoveSelection(name == "Up" ? -1 : 1);
                else {
                    nativeHotkeys.navigate(new KeyboardEvent(KeyboardEvent.KEY_DOWN,true,true,0,name == "Left" ? Keyboard.LEFT : Keyboard.RIGHT));
                    updateFooter(current());
                }
            }
            return true;
        }
        private function navigateLauncher(name:String, pressed:Boolean):Boolean
        {
            if (name != "Up" && name != "Down" && name != "Left" && name != "Right" && name != "PageUp" && name != "PageDown") return false;
            if (pressed && !refreshing && !requestedRefresh && navigationFrame != frame) {
                navigationFrame = frame;
                if (name == "Down" && !launcher.expanded && options.entryCount &&
                    launcher.onLastRow) {
                    focusLauncher(false); options.selectedIndex = Math.max(0, settingToward(-1, 1));
                }
                else launcher.navigate(name);
            }
            return true;
        }
        private function advance(event:Event):void
        {
            ++frame;
            if (inPlayerPanel() && !closing) {
                playerPanel.advance();
                CONFIG::testHarness { advanceTestObservations(); }
                return;
            }
            if (initialized && !closing) {
                // The native slider can release outside the movie's mouse-up path.
                if (sliderRow && sliderControl && !sliderControl.dragging && !sliderHeld) commitSlider();
                launcher.advance();
                nativeHotkeys.advance();
                previewOverlay.advance();
                issueDetails.updateInteraction(issuesPage() && !nav.focused && !modalBusy(), actionAcceptHeld);
                keybindings.advance(bindingBusy() || Boolean(captureRow));
                syncInput();
                if (footerDirty) updateFooter(current());
                if (captureRow) pollBinding();
                else if (!editingString() && !confirmingAction()) {
                    var observed:String = null;
                    if (getTimer() >= nextRevisionPoll && !bindingBusy() && !settingsList.dragging && !sliderRow) {
                        nextRevisionPoll = getTimer() + 250;
                        observed = String(BGSCodeObj.revision());
                        if (observed != revision) requestedRefresh = true;
                    }
                    if (requestedRefresh && !bindingBusy() && !settingsList.dragging && !sliderRow) refresh(true, observed);
                    else decorate(!sliderRow);
                }
                // Captures and editors can change status without refreshing the list;
                // native button widths can also settle after RefreshButtons returns.
                layoutFooter();
                advancePlayerView();
            }
            CONFIG::testHarness { advanceTestObservations(); }
        }
        private function clearBinding():void
        {
            if (searching() || editingString() || confirmingAction() || previewing()) return;
            if (issuesPage()) {
                if (!issueDetails.detailsExpanded) issueDetails.scrollOn();
                else if (issueDetails.atEnd) copyIssue(current());
                else issueDetails.scroll(240);
                return;
            }
            if (profilesPage()) {
                var profile:Object = current();
                if (profile && profile.type == "profile") requestDeleteProfile(profile);
                return;
            }
            var row:Object = current();
            if (modID && !nav.focused && !launcherPage() && !captureRow && !bindingBusy() && !inputCoolingDown() &&
                activationFrame != frame && !closing && !refreshing && !requestedRefresh && !settingsList.dragging && NumericSetting.isSlider(row)) {
                beginNumber(row);
                return;
            }
            if (row && row.type == "hotkey" && nativeHotkeys.canClear) { nativeHotkeys.clearBinding(); return; }
            var assignment:Object = selectedAssignment(row);
            if (!captureRow && (modID || bindingsPage()) && assignment && assignment.type == "key" && assignment.allowUnbound && Number(assignment.value) != 255) {
                edit(assignment, 255);
                return;
            }
            if (modID && !nav.focused && !launcherPage() && !captureRow && !bindingBusy() && !inputCoolingDown() &&
                activationFrame != frame && !closing && !refreshing && !requestedRefresh && !settingsList.dragging && SettingPreview.hasPreview(row)) {
                enlargePreview(row);
            }
        }
        private function selectedAssignment(row:Object):Object
        {
            return row && row.slots ? row.slots[nativeHotkeys.selectedSlot == 1 ? 1 : 0] : row;
        }
        private function beginBinding(row:Object):void
        {
            var assignment:Object = selectedAssignment(row);
            var result:Object = BGSCodeObj.beginKeyCapture(assignment.mod, assignment.key);
            if (!result || !result.ok) { setStatus(tr("errors.capture"), true); return; }
            captureRow = row; captureRow.capturing = true; captureReady = false;
            CONFIG::testHarness { testCaptureState = "waiting"; }
            syncInput();
            menuStage.focus = null;
            decorate();
            var clip:MovieClip = options.FindClipForEntry(options.selectedIndex) as MovieClip;
            if (row.slots) {
                // Attach to the selected vanilla cell so the listening state follows its scale and position.
                nativeHotkeys.selectedCell.addChild(captureBinding);
                captureBinding.x = captureBinding.y = 0;
            } else {
                clip.addChild(captureBinding);
                captureBinding.x = MenuStyle.LIST_WIDTH - 296; captureBinding.y = (MenuStyle.ROW_HEIGHT - captureBinding.height) / 2;
            }
            Object(captureBinding).SetBinding({aButtonName:[], aPCKeyName:[]});
            Object(captureBinding).SetState("listening"); captureBinding.visible = true;
            setStatus(tr(row.gamepad ? "bindings.captureGamepad" : "bindings.capture"));
            updateSelection();
        }
        private function pollBinding():void
        {
            var state:Object = BGSCodeObj.pollKeyCapture();
            CONFIG::testHarness { testCaptureState = state ? state.state : "unavailable"; }
            if (!state || state.state == "cancelled" || state.state == "idle") { finishBinding(true); return; }
            if (state.state == "candidate" || state.state == "confirmed") {
                Object(captureBinding).SetBinding({aButtonName:[], aPCKeyName:[captureRow.gamepad ? ControllerButtons.keyName(uint(state.code)) : state.name]});
                if (!captureReady && state.released) {
                    captureReady = true; updateSelection(); confirmBinding();
                } else if (state.state == "confirmed") confirmBinding();
            }
        }
        private function confirmBinding():void
        {
            if (!captureRow || !captureReady) return;
            var result:Object = BGSCodeObj.commitKeyCapture();
            if (result && result.ok) { finishBinding(false); return; }
            setStatus(result && result.error ? result.error : tr("errors.save"), true);
        }
        private function focusLost(event:Event):void
        {
            if (inPlayerPanel()) { playerPanel.release(); actionAcceptHeld = false; return; }
            readoutPressRow = null;
            commitSlider();
            issueDetails.cancelInteraction();
            finishValue();
            actionAcceptHeld = false;
            launcher.releaseAccept();
            if (previewing()) previewOverlay.close();
            if (confirmingAction()) actionConfirmation.cancel();
            stringEditor.cancel();
            nativeHotkeys.cancel();
            if (searching()) focusResults();
            if (captureRow) finishBinding(true);
        }
        public function onNativeBindingCancelled():void
        {
            if (nativeHotkeys) nativeHotkeys.cancel();
        }
        private function finishBinding(cancel:Boolean):void
        {
            if (cancel) BGSCodeObj.cancelKeyCapture();
            if (captureRow) captureRow.capturing = false;
            captureRow = null; captureReady = false; captureBinding.visible = false;
            if (captureBinding.parent) captureBinding.parent.removeChild(captureBinding);
            CONFIG::testHarness { testCaptureState = "idle"; }
            activationFrame = frame;
            setStatus(cancel ? tr("bindings.unchanged") : tr("menu.autoSave"));
            refresh();
        }
        private function decorate(frameOnly:Boolean = false):void
        {
            if (decorating) return;
            decorating = true;
            try {
                settingsList.render(nativeHotkeys, rowHeight(), Boolean(modID), bindingsPage(), !launcherPage() && !nav.focused, hoverIndex, editingIndex, frameOnly);
            } finally {
                decorating = false;
            }
        }
        private function resizeBackground(event:Event = null):void
        {
            if (inPlayerPanel()) return;
            var extensions:Class = definition("scaleform.gfx.Extensions"); Object(extensions).enabled = true;
            var visible:Rectangle = Object(extensions).visibleRect as Rectangle;
            if (!visible || visible.width <= 0 || visible.height <= 0) visible = new Rectangle(0, 0, 1920, 1080);
            paletteBackground.graphics.clear();
            background.visible = MenuPalette.active.background < 0 && !playerWindow.visible;
            if (!background.visible) {
                paletteBackground.graphics.beginFill(MenuPalette.active.background < 0 ? 0x08151C : MenuPalette.active.background);
                if (playerWindow.visible) {
                    // Composite the native menu scene behind a transparent hole.
                    paletteBackground.graphics.drawRect(visible.x, visible.y, visible.width, playerWindow.y - visible.y);
                    paletteBackground.graphics.drawRect(visible.x, playerWindow.y, playerWindow.x - visible.x, 578);
                    paletteBackground.graphics.drawRect(MenuStyle.RIGHT, playerWindow.y, visible.right - MenuStyle.RIGHT, 578);
                    paletteBackground.graphics.drawRect(visible.x, 932, visible.width, visible.bottom - 932);
                } else paletteBackground.graphics.drawRect(visible.x, visible.y, visible.width, visible.height);
                paletteBackground.graphics.endFill();
            }
            background.x = visible.x; background.y = visible.y; background.width = visible.width; background.height = visible.height;
        }
        private function removed(event:Event):void
        {
            if (event.target != this) return;
            commitSlider();
            if (stringEditor) stringEditor.close();
            if (settingsDetails) settingsDetails.dispose();
            if (previewOverlay) previewOverlay.dispose();
            if (playerPanel) playerPanel.release();
            if (nativeHotkeys) nativeHotkeys.dispose();
            if (gameplayOptions) gameplayOptions.dispose();
            if (captureRow) BGSCodeObj.cancelKeyCapture();
            if (menuStage) {
                menuStage.removeEventListener(Event.RESIZE, resizeBackground);
                menuStage.removeEventListener(Event.DEACTIVATE, focusLost);
                menuStage.removeEventListener(KeyboardEvent.KEY_DOWN, keyboardInput, true);
                menuStage.removeEventListener(KeyboardEvent.KEY_UP, keyboardInput, true);
                menuStage.removeEventListener(MouseEvent.MOUSE_DOWN, mouseFocus, true);
                menuStage.removeEventListener(MouseEvent.MOUSE_UP, sliderReleased);
                CONFIG::testHarness { menuStage.removeEventListener(MouseEvent.CLICK, testClick, true); }
            }
            removeEventListener(Event.ENTER_FRAME, advance);
        }
    }
}
