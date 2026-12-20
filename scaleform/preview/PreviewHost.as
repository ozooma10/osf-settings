package
{
    import flash.display.DisplayObject;
    import flash.display.DisplayObjectContainer;
    import flash.display.Loader;
    import flash.display.MovieClip;
    import flash.display.StageAlign;
    import flash.display.StageScaleMode;
    import flash.events.Event;
    import flash.events.IOErrorEvent;
    import flash.events.KeyboardEvent;
    import flash.events.UncaughtErrorEvent;
    import flash.net.URLLoader;
    import flash.net.URLRequest;
    import flash.system.ApplicationDomain;
    import flash.system.LoaderContext;
    import flash.text.Font;
    import flash.text.TextField;
    import flash.text.TextFormat;
    import flash.ui.Keyboard;
    import flash.utils.Dictionary;

    [SWF(width="1920", height="1080", frameRate="60", backgroundColor="#071219")]
    public final class PreviewHost extends MovieClip
    {
        private var libraries:Array = [];
        private var loaders:Array = [];
        private var rows:Array = [];
        private var visibilityRows:Array = [];
        private var issues:Array = [];
        private var profiles:Array = [];
        private var themeOptions:Array;
        private var themeColors:Dictionary;
        private var previewUrls:Dictionary = new Dictionary();
        private var selectedTheme:String = "default";
        private var fontNames:Array = [];
        private var domain:ApplicationDomain;
        private var menu:Object;
        private var message:TextField = new TextField();
        private var caption:TextField = new TextField();
        private var captureState:Object = {state:"idle", keyCode:255, name:"", released:false};
        private var captureMod:String;
        private var captureKey:String;
        private var held:Object = {};
        private var nativeBindings:PreviewBindings = new PreviewBindings();
        private var allowNativeCapture:Boolean = false;
        private var optionalHost:Boolean = true;
        private var controllerBindings:Boolean = false;

        public function PreviewHost()
        {
            stage.scaleMode = StageScaleMode.SHOW_ALL;
            stage.align = StageAlign.TOP_LEFT;
            stage.tabChildren = false;
            message.defaultTextFormat = new TextFormat("_sans", 24, 0xFFFFFF);
            message.x = 160; message.y = 20; message.width = 1600; message.height = 160;
            message.multiline = true; message.wordWrap = true; message.mouseEnabled = false;
            addChild(message); report("Loading preview assets...");
            loaderInfo.uncaughtErrorEvents.addEventListener(UncaughtErrorEvent.UNCAUGHT_ERROR, failed);
            stage.addEventListener(KeyboardEvent.KEY_DOWN, key, true, 100);
            stage.addEventListener(KeyboardEvent.KEY_UP, key, true, 100);
            // With no focused child (including a startup failure), Stage is the
            // event target and Flash does not invoke its capture listeners.
            stage.addEventListener(KeyboardEvent.KEY_DOWN, key, false, 100);
            stage.addEventListener(KeyboardEvent.KEY_UP, key, false, 100);
            caption.defaultTextFormat = new TextFormat("_sans", 18, 0x9EA9B0);
            caption.x = 160; caption.y = 1045; caption.width = 1600; caption.height = 30;
            caption.text = "RUFFLE PREVIEW    |    E / Enter: toggle / next choice    |    Arrows: adjust    |    Tab / Esc: back    |    F5: reset    |    Values stay in memory";
            caption.mouseEnabled = false; addChild(caption);
            addEventListener(Event.ENTER_FRAME, previewLabels);
            restart();
        }

        private function restart():void
        {
            if (menu) { removeChild(menu as MovieClip); menu = null; }
            for each (var loader:Loader in loaders) loader.unloadAndStop();
            loaders = []; libraries = []; fontNames = []; rows = []; visibilityRows = []; issues = [];
            profiles = [{id:"survival", name:"Survival Run", updatedAt:"2026-12-07T22:35:00Z",
                modCount:2, settingCount:8, gameplayCount:14, values:{}}];
            domain = new ApplicationDomain(ApplicationDomain.currentDomain);
            var config:URLLoader = new URLLoader();
            config.addEventListener(IOErrorEvent.IO_ERROR, ioFailed);
            config.addEventListener(Event.COMPLETE, configured);
            config.load(new URLRequest("preview.xml"));
        }

        private function configured(event:Event):void
        {
            var config:XML = new XML(URLLoader(event.target).data);
            themeOptions = config.themes.length() ? [] : null;
            themeColors = new Dictionary();
            for each (var theme:XML in config.themes.theme) {
                var id:String = String(theme.@id);
                var colors:Object = {};
                for each (var color:XML in theme.color) colors[String(color.@role)] = uint(color.@rgb);
                if (theme.badge.length()) {
                    colors.badges = [];
                    for each (var badge:XML in theme.badge) colors.badges.push(uint(badge.@rgb));
                }
                themeOptions.push({value:id, label:String(theme.@name)});
                themeColors[id] = colors;
            }
            for each (var issue:XML in config.issues.issue) {
                // Native sends the reporting mod when a report names no affected mods.
                var affected:Array = [];
                for each (var name:XML in issue.affected) affected.push(String(name));
                if (!affected.length) affected.push(String(issue.@modTitle));
                issues.push({type:"issue", mod:String(issue.@mod), id:String(issue.@id), modTitle:String(issue.@modTitle), affected:affected,
                    severity:String(issue.@severity), title:String(issue.title), reason:String(issue.reason), impact:String(issue.impact), nextSteps:String(issue.nextSteps),
                    note:String(issue.note), nexusModId:uint(issue.@nexusModId),
                    installedVersion:String(issue.@installedVersion), requiredVersion:String(issue.@requiredVersion)});
            }
            for each (var library:XML in config.libraries.library) libraries.push(String(library.@url));
            for each (var font:XML in config.fonts.font) fontNames.push(String(font.@name));
            previewUrls = new Dictionary();
            for each (var preview:XML in config.previews.preview) {
                previewUrls[String(preview.@path).split("\\").join("/").toLowerCase()] = String(preview.@url);
            }
            for each (var row:XML in config.rows.row) {
                // The visibility scenario installs its own bridge after the regular design checks.
                var destination:Array = String(row.@mod).indexOf("vis-") == 0 ? visibilityRows : rows;
                if (String(row.@type) == "action") {
                    var actionRow:Object = {modTitle:String(row.@modTitle), modDescription:String(row.@modDescription),
                        page:String(row.@page), pageTitle:String(row.@pageTitle), groupSource:String(row.@groupSource),
                        group:String(row.@group), groupTitle:String(row.@groupTitle), title:String(row.@title),
                        mod:String(row.@mod), key:String(row.@key), hint:String(row.@hint), type:"action",
                        editable:true, confirmation:String(row.@confirmation), actionState:String(row.@actionState),
                        actionStatus:String(row.@actionStatus) || "ready", button:String(row.@button) || "Run",
                        message:String(row.@message)};
                    parseRules(row, actionRow);
                    destination.push(actionRow);
                    continue;
                }
                var value:*;
                if (String(row.@type) == "float" || String(row.@type) == "key") value = Number(row.@value);
                else if (String(row.@type) == "int" || String(row.@type) == "enum" || String(row.@type) == "string") value = String(row.@value);
                else value = String(row.@value) == "true";
                var choices:Array = [];
                for each (var option:XML in row.option) {
                    var choice:Object = {value:String(option.@value), label:String(option.@label)};
                    if (option.@preview.length()) choice.preview = String(option.@preview);
                    choices.push(choice);
                }
                var settingRow:Object = {modTitle:String(row.@modTitle), modDescription:String(row.@modDescription),
                    page:String(row.@page), pageTitle:String(row.@pageTitle), groupSource:String(row.@groupSource),
                    group:String(row.@group), groupTitle:String(row.@groupTitle), title:String(row.@title),
                    mod:String(row.@mod), key:String(row.@key), hint:String(row.@hint),
                    requiresRestart:String(row.@requiresRestart) == "true", maxLength:int(row.@maxLength),
                    type:String(row.@type), editable:String(row.@editable) == "true", allowUnbound:String(row.@allowUnbound) == "true",
                    slider:row.@slider.length() ? String(row.@slider) == "true" : undefined,
                    allowMouse:String(row.@allowMouse) == "true",
                    minimum:String(row.@minimum), maximum:String(row.@maximum), value:value, defaultValue:value, options:choices,
                    preview:String(row.@preview), previewFalse:String(row.@previewFalse), previewTrue:String(row.@previewTrue),
                    valueName:String(row.@type) == "key" ? previewKeyName(uint(value)) : "",
                    defaultName:String(row.@type) == "key" ? previewKeyName(uint(value)) : "",
                    decimals:row.@decimals.length() ? int(row.@decimals) : -1, sliderMinimum:Number(row.@sliderMinimum), sliderMaximum:Number(row.@sliderMaximum),
                    sliderStep:Number(row.@sliderStep), sliderScale:Number(row.@sliderScale), sliderSteps:Number(row.@sliderSteps)};
                parseRules(row, settingRow);
                destination.push(settingRow);
            }
            loadNext();
        }

        private static function parseRules(row:XML, target:Object):void
        {
            if (row.@disabledHint.length()) target.disabledHint = String(row.@disabledHint);
            for each (var field:String in ["visibleWhen", "enabledWhen", "groupVisibleWhen"]) {
                if (row[field].length()) target[field] = parseConditions(row[field]);
            }
        }

        private static function parseConditions(conditions:XMLList):Array
        {
            var result:Array = [];
            for each (var when:XML in conditions) {
                var values:Array = [];
                for each (var v:XML in when.value) {
                    var kind:String = String(v.@type);
                    if (kind == "bool") values.push(String(v) == "true");
                    else if (kind == "number") values.push(Number(String(v)));
                    else values.push(String(v));
                }
                var entry:Object = {key:String(when.@key), values:values};
                if (String(when.@negate) == "true") entry.negate = true;
                if (when.@mod.length()) entry.mod = String(when.@mod);
                if (when.@branch.length()) entry.branch = int(when.@branch);
                if (when.@compare.length()) entry.compare = String(when.@compare);
                result.push(entry);
            }
            return result;
        }

        private function loadNext(event:Event = null):void
        {
            if (event && String(event.target.url).indexOf("fonts_en.swf") >= 0) {
                for each (var alias:String in fontNames) {
                    Font.registerFont(event.target.applicationDomain.getDefinition(alias) as Class);
                }
            }
            if (libraries.length == 0) { loadMenu(); return; }
            var url:String = libraries.shift();
            report("Loading " + url);
            var loader:Loader = new Loader(); loaders.push(loader);
            loader.contentLoaderInfo.addEventListener(IOErrorEvent.IO_ERROR, ioFailed);
            loader.contentLoaderInfo.addEventListener(Event.COMPLETE, loadNext);
            loader.contentLoaderInfo.uncaughtErrorEvents.addEventListener(UncaughtErrorEvent.UNCAUGHT_ERROR, failed);
            // Shared font resources need not expose their AS3 classes to menus.
            var libraryDomain:ApplicationDomain = url.indexOf("fonts_en.swf") >= 0 ? new ApplicationDomain(domain) : domain;
            loader.load(new URLRequest(url), new LoaderContext(false, libraryDomain));
        }

        private function loadMenu():void
        {
            if (domain.hasDefinition("$MAIN_Font_Bold") || domain.hasDefinition("$NB_Grotesk_Semibold")) {
                throw new Error("Preview font classes leaked into the menu domain");
            }
            var manager:Class = domain.getDefinition("Shared.AS3.Data.BSUIDataManager") as Class;
            var controls:Object = Object(manager).GetDataFromClient("ControlMapData");
            controls.data.uiController = 0;
            controls.data.vMappedEvents = [
                {strUserEventName:"Accept", strButtonName:"E", aButtonName:["E"], sContextName:"BasicMenuNav"},
                {strUserEventName:"Cancel", strButtonName:"Tab", aButtonName:["Tab"], sContextName:"BasicMenuNav"},
                {strUserEventName:"YButton", strButtonName:"B", aButtonName:["B"], sContextName:"BasicMenuNav"},
                {strUserEventName:"XButton", strButtonName:"X", aButtonName:["X"], sContextName:"BasicMenuNav"},
                {strUserEventName:"LShoulder", strButtonName:"[", aButtonName:["["], sContextName:"BasicMenuNav"},
                {strUserEventName:"RShoulder", strButtonName:"]", aButtonName:["]"], sContextName:"BasicMenuNav"}
            ];
            controls.SetReady(true);
            var bindings:Object = Object(manager).GetDataFromClient("ControlBindingsData");
            bindings.data.aInputSettingsList = nativeBindings.entries;
            bindings.data.bShowSecondaryBindings = true;
            bindings.data.bRemappingControl = false;
            bindings.SetReady(true);
            Object(manager).addEventListener("SettingsPanel_OpenCategory", function(event:Event):void {
                if (Object(event).params.categoryID == 4) publishGamepad(controllerBindings);
            });
            var loader:Loader = new Loader(); loaders.push(loader);
            loader.contentLoaderInfo.addEventListener(IOErrorEvent.IO_ERROR, ioFailed);
            loader.contentLoaderInfo.addEventListener(Event.COMPLETE, menuLoaded);
            loader.contentLoaderInfo.uncaughtErrorEvents.addEventListener(UncaughtErrorEvent.UNCAUGHT_ERROR, failed);
            loader.load(new URLRequest("menu.swf"), new LoaderContext(false, domain));
        }

        private function menuLoaded(event:Event):void
        {
            menu = event.target.content;
            menu.BGSCodeObj = {getRows:getRows, getIssues:getIssues, openIssueModPage:openIssueModPage,
                getProfiles:getProfiles, saveProfile:saveProfile, updateProfile:updateProfile,
                loadProfile:loadProfile, deleteProfile:deleteProfile,
                copyIssue:function(mod:String, id:String):Boolean { return true; }, setBool:setBool, setInt:setInt, setFloat:setFloat, setEnum:setEnum, setString:setString, close:closeMenu,
                revision:function():String { return String(optionalHost) + ":" + String(rows.length); }, invokeAction:invokeAction, reset:resetSetting,
                launch:function(mod:String, id:String):Boolean {
                    trace("[preview] launch " + mod + "/" + id);
                    return false; // The preview cannot open engine/provider menus.
                },
                startup:startup, startupFailed:report, setKey:setKey,
                beginKeyCapture:beginKeyCapture, pollKeyCapture:function():Object { return captureState; },
                commitKeyCapture:commitKeyCapture, cancelKeyCapture:function():void { captureState.state = "idle"; },
                previewKey:captureButton,
                previewImageUrl:function(path:String):String {
                    var normalized:String = String(path || "").split("\\").join("/").toLowerCase();
                    return previewUrls[normalized] || "previews/missing.png";
                },
                previewBindingTitle:function(entry:Object):String { return nativeBindings.labels[entry.sInputName] || entry.sInputName; },
                previewBindingCell:fitNativeBindingCell,
                previewGamepad:publishGamepad,
                previewSceneBindings:sceneBindings,
                previewOptionalHost:function(available:Boolean):void { optionalHost = available; },
                previewRebind:function(action:String, key:uint, label:String):void {
                    nativeBindings.rebind(action, key, label); publishGamepad(false);
                },
                previewAllowNativeCapture:function(enabled:Boolean):void { allowNativeCapture = enabled; },
                previewControlsSaved:function():uint {
                    var manager:Object = domain.getDefinition("Shared.AS3.Data.BSUIDataManager");
                    var data:Object = manager.GetDataFromClient("FireForgetEventData");
                    var requests:uint = 0;
                    var count:Function = function(event:Event):void { ++requests; };
                    manager.addEventListener("SettingsPanel_SaveControls", count);
                    var validated:Object = {sEventName:"SettingsDataModel_ControlsValidatedEvent"};
                    // Repeat validation, then deliver completion in the same batch.
                    for each (var batch:Array in [[validated], [validated],
                        [validated, {sEventName:"SettingsDataModel_ControlsSaved"}]]) {
                        data.data.aEvents = batch;
                        data.SetReady(true); data.DispatchChange();
                    }
                    manager.removeEventListener("SettingsPanel_SaveControls", count);
                    return requests;
                },
                previewConstruct:function(name:String, clip:Object):void {
                    // Ruffle rejects the game's class-only placement in this popup.
                    // Restore that authored child from its real game symbol.
                    if (name == "RemapConfirmation" && !clip.ButtonBar_mc.CancelButton_mc) {
                        var button:Class = domain.getDefinition("BasicButton") as Class;
                        clip.ButtonBar_mc.CancelButton_mc = new button();
                        clip.ButtonBar_mc.addChild(clip.ButtonBar_mc.CancelButton_mc);
                    }
                },
                requestBindings:function():uint { return ++nativeBindings.generation; },
                pollBindings:function():Object {
                    var snapshot:Object = nativeBindings.snapshot();
                    snapshot.records = visibleBindings(snapshot.records);
                    return snapshot;
                },
                textInput:function(enabled:Boolean):void {},
                beginNativeBinding:function():Boolean { return allowNativeCapture; },
                endNativeBinding:function(cancel:Boolean):void {}};
            var verify:Boolean = loaderInfo.parameters.verify == "true";
            var bindingsOnly:Boolean = loaderInfo.parameters.verifyBindings == "true";
            var screen:String = loaderInfo.parameters.verifyScreen || "";
            var theme:String = loaderInfo.parameters.verifyTheme || "";
            if (verify && theme) {
                if (!screen || screen.indexOf("appearance-") == 0 || !themeColors[theme]) {
                    trace("[verify] FAIL Invalid theme for the requested screen: " + theme);
                    return;
                }
                selectedTheme = theme;
            }
            var preferenceError:Boolean = verify && !themeOptions && !bindingsOnly;
            menu.BGSCodeObj.getAppearance = function():Object {
                return {selected:selectedTheme, preferred:selectedTheme, preferenceError:preferenceError, options:themeOptions || [],
                    colors:themeColors[selectedTheme] || {}};
            };
            menu.BGSCodeObj.selectTheme = function(id:String):Boolean {
                if (id != "default" && !themeColors[id]) return false;
                selectedTheme = id;
                preferenceError = false;
                return true;
            };
            addChild(menu as MovieClip);
            menu.onCodeObjCreate();
            // Fixtures enter through the same native data publication and schema join.
            // Keep ordinary design pages unchanged until Keybindings is selected.
            setChildIndex(message, numChildren - 1);
            setChildIndex(caption, numChildren - 1);
            if (verify) new PreviewChecks(menu as MovieClip, bindingsOnly, loaderInfo.parameters.verifyCaptures == "true",
                themeOptions != null, screen, visibilityRows);
        }

        private function getRows():Array
        {
            // Return new row objects like the native bridge. Changes are kept
            // in memory here; preview never reads or writes the player's values.
            var result:Array = [];
            for each (var row:Object in rows) {
                var copy:Object = {};
                for (var property:String in row) copy[property] = row[property];
                result.push(copy);
            }
            return result.concat(visibleBindings(nativeBindings.definitions), launcherRows());
        }

        private function sceneBindings(enabled:Boolean):void
        {
            rows = rows.filter(function(row:Object, index:int, source:Array):Boolean { return !row.contextualAction; });
            if (!enabled) return;
            for each (var item:Array in [["advance","Advance","Scene playback",32,"Space",255,""],
                                         ["speedUp","Speed up","Scene playback",107,"Numpad +",187,"="],
                                         ["align","Select participant","Scene alignment",101,"Numpad 5",255,""]]) {
                for each (var pad:Boolean in [false, true]) for each (var alt:Boolean in [false, true]) {
                    var code:uint = pad ? (alt ? 128 : 255) : item[alt ? 5 : 3];
                    rows.push({type:"key", mod:"design-preview", modTitle:"OSF Animation", title:item[1], group:"Controls",
                        groupTitle:"Controls", key:item[0] + (alt ? ".alternate" : "") + (pad ? ".gamepad" : ""),
                        contextualAction:item[0], contextLabel:item[2], contextEnabled:false,
                        hint:item[0] == "speedUp" ? "Available while the scene allows playback speed changes." : "",
                        value:code, defaultValue:code, valueName:item[alt ? 6 : 4], defaultName:item[alt ? 6 : 4],
                        editable:true, allowUnbound:true, alternateSlot:alt, gamepad:pad});
                }
            }
        }
        private function visibleBindings(source:Array):Array
        {
            if (optionalHost) return source;
            return source.filter(function(row:Object, index:int, entries:Array):Boolean {
                return (row.action || row.sInputName) != "preview/photo";
            });
        }

        private function publishGamepad(enabled:Boolean, remapping:Boolean = false):void
        {
            controllerBindings = enabled;
            var manager:Object = domain.getDefinition("Shared.AS3.Data.BSUIDataManager");
            var data:Object = manager.GetDataFromClient("ControlBindingsData");
            data.data.aInputSettingsList = visibleBindings(enabled ? nativeBindings.controllerEntries : nativeBindings.entries);
            data.data.bShowSecondaryBindings = !enabled;
            data.data.bRemappingControl = remapping;
            data.DispatchChange();
        }

        private function launcherRows():Array
        {
            // Launcher-only mods also exercise separation from the settings browser.
            var names:Array = ["Absolute Control", "Character Studio", "OSF Animation Browser", "DevilzDad's Shop + Explorer",
                "Starcade OS", "AISS Companion Log", "Camera Tools", "An interface with a deliberately long display title", "Ship Planner", "Unavailable Interface"];
            var result:Array = [];
            for (var i:int = 0; i < names.length; ++i) result.push({type:"launcher", mod:"launcher-preview-" + i,
                modTitle:names[i], group:"@launcher", groupTitle:"Launcher", key:"open", title:names[i],
                hint:"Open this mod's interface.", recentOrder:i < 4 ? 4 - i : 0,
                editable:i != names.length - 1, message:i == names.length - 1 ? "This interface is unavailable in the current context." : ""});
            return result;
        }

        private function fitNativeBindingCell(cell:Object):void
        {
            // ControlBinding requests Scaleform TextFieldEx.TEXTAUTOSZ_SHRINK.
            // Ruffle does not implement that native sizing. Approximate it only
            // in preview; production keeps the game's field/glyph implementation.
            for each (var field:TextField in [cell.PCKey_mc.PCKey_tf,cell.Icon_mc.Icon_tf]) {
                var format:TextFormat = field.defaultTextFormat;
                field.setTextFormat(format);
                while (Number(format.size) > 10 && field.textWidth > field.width - 4) {
                    format.size = Number(format.size) - 1; field.setTextFormat(format);
                }
            }
        }

        private function openIssueModPage(mod:String, id:String):Boolean
        {
            trace("Preview: open mod page for " + mod + "/" + id);
            return true;
        }

        private function getIssues():Array
        {
            var result:Array = [];
            for each (var issue:Object in issues) {
                var copy:Object = {};
                for (var key:String in issue) copy[key] = issue[key];
                result.push(copy);
            }
            return result;
        }

        private function getProfiles():Array
        {
            var result:Array = [];
            for each (var p:Object in profiles) {
                result.push({id:p.id, name:p.name, updatedAt:p.updatedAt, modCount:p.modCount, settingCount:p.settingCount, gameplayCount:p.gameplayCount});
            }
            return result;
        }

        private function snapshotPreviewValues():Object
        {
            var saved:Object = {};
            for each (var row:Object in rows) {
                if (row.mod == "osfsettings" || row.type == "action" || row.type == "hotkey" || row.type == "launcher") continue;
                if (!saved[row.mod]) saved[row.mod] = {};
                saved[row.mod][row.key] = row.value;
            }
            return saved;
        }

        private function saveProfile(name:String, bytes:Number, gameplayJson:String):Object
        {
            var trimmed:String = name.replace(/^\s+|\s+$/g, "");
            if (!trimmed.length) return {ok:false, error:"Enter a valid single-line profile name."};
            for each (var existing:Object in profiles) {
                if (existing.name.toLowerCase() == trimmed.toLowerCase()) return {ok:false, error:"A profile with that name already exists."};
            }
            var id:String = trimmed.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-+|-+$/g, "") || "profile";
            var values:Object = snapshotPreviewValues();
            var modsCount:int = 0, settingsCount:int = 0;
            for (var mod:String in values) {
                ++modsCount;
                for (var key:String in values[mod]) ++settingsCount;
            }
            profiles.push({id:id, name:trimmed, updatedAt:"2026-12-07T22:45:00Z", modCount:modsCount, settingCount:settingsCount, gameplayCount:0, values:values});
            profiles.sortOn("name", Array.CASEINSENSITIVE);
            return {ok:true, id:id, name:trimmed, error:"", modCount:modsCount, settingCount:settingsCount, gameplayCount:0, preservedGameplay:false};
        }

        private function updateProfile(id:String, gameplayJson:String):Object
        {
            for each (var p:Object in profiles) {
                if (p.id != id) continue;
                p.values = snapshotPreviewValues();
                var modsCount:int = 0, settingsCount:int = 0;
                for (var mod:String in p.values) {
                    ++modsCount;
                    for (var key:String in p.values[mod]) ++settingsCount;
                }
                p.modCount = modsCount; p.settingCount = settingsCount;
                p.updatedAt = "2026-12-07T22:50:00Z";
                var preserved:Boolean = !gameplayJson && p.gameplayCount > 0;
                return {ok:true, id:p.id, name:p.name, error:"", modCount:modsCount, settingCount:settingsCount, gameplayCount:p.gameplayCount, preservedGameplay:preserved};
            }
            return {ok:false, error:"This profile could not be found."};
        }

        private function loadProfile(id:String):Object
        {
            for each (var p:Object in profiles) {
                if (p.id != id) continue;
                var applied:int = 0, unchanged:int = 0;
                for each (var row:Object in rows) {
                    if (!p.values[row.mod] || !(row.key in p.values[row.mod])) continue;
                    if (row.value == p.values[row.mod][row.key]) ++unchanged;
                    else { row.value = p.values[row.mod][row.key]; ++applied; }
                }
                var gp:Array = [];
                for (var i:int = 0; i < p.gameplayCount; ++i) gp.push({plugin:"starfield.esm", localId:String(i + 1), index:0});
                return {ok:true, id:p.id, name:p.name, error:"", appliedSettings:applied, unchangedSettings:unchanged, skippedSettings:0, failedMods:0, gameplayOptions:gp};
            }
            return {ok:false, error:"This profile could not be found."};
        }

        private function deleteProfile(id:String):Object
        {
            for (var i:int = 0; i < profiles.length; ++i) {
                if (profiles[i].id != id) continue;
                var removed:Object = profiles.splice(i, 1)[0];
                return {ok:true, name:removed.name, error:""};
            }
            return {ok:false, error:"This profile could not be found."};
        }

        private function invokeAction(mod:String, key:String):Object
        {
            for each (var row:Object in rows) {
                if (row.mod == mod && row.key == key && row.type == "action") {
                    row.actionState = "Completed"; row.actionStatus = "succeeded";
                    row.message = "Preview action completed.";
                    return {ok:true};
                }
            }
            return {ok:false, error:"Unknown preview action."};
        }

        private function resetSetting(mod:String, key:String):Object
        {
            for each (var row:Object in rows) {
                if (row.mod == mod && row.key == key && row.hasOwnProperty("defaultValue")) {
                    row.value = row.defaultValue;
                    if (row.type == "key") row.valueName = previewKeyName(uint(row.value));
                    return {ok:true, error:""};
                }
            }
            return {ok:false, error:"Unknown preview setting."};
        }

        private function setBool(mod:String, key:String, value:Boolean):Object
        {
            for each (var row:Object in rows) {
                if (row.mod == mod && row.key == key && row.type == "bool") {
                    row.value = value; trace("[preview] " + mod + "/" + key + " = " + value);
                    return {ok:true, error:""};
                }
            }
            return {ok:false, error:"Unknown preview setting."};
        }

        private function setInt(mod:String, key:String, value:String):Object
        {
            var numeric:Class = domain.getDefinition("NumericSetting") as Class;
            for each (var row:Object in rows) {
                if (row.mod == mod && row.key == key && row.type == "int" && row.editable) {
                    var parsed:Object = Object(numeric).parse(row, value);
                    if (parsed.ok && parsed.value === value) {
                        row.value = value; trace("[preview] " + mod + "/" + key + " = " + row.value);
                        return {ok:true, error:""};
                    }
                }
            }
            return {ok:false, error:"Invalid preview integer setting."};
        }

        private function setFloat(mod:String, key:String, value:Number):Object
        {
            for each (var row:Object in rows) {
                if (row.mod == mod && row.key == key && row.type == "float" && row.editable && isFinite(value) &&
                    (row.minimum === "" || value >= Number(row.minimum)) && (row.maximum === "" || value <= Number(row.maximum))) {
                    row.value = value; trace("[preview] " + mod + "/" + key + " = " + value);
                    return {ok:true, error:""};
                }
            }
            return {ok:false, error:"Invalid preview float setting."};
        }

        private function setEnum(mod:String, key:String, value:String):Object
        {
            for each (var row:Object in rows) {
                if (row.mod == mod && row.key == key && row.type == "enum") {
                    for each (var option:Object in row.options) {
                        if (option.value === value) {
                            row.value = value; trace("[preview] " + mod + "/" + key + " = " + value);
                            return {ok:true, error:""};
                        }
                    }
                }
            }
            return {ok:false, error:"Invalid preview enum setting."};
        }

        private function setKey(mod:String, key:String, value:Number):Object
        {
            for each (var row:Object in rows) {
                if (row.mod == mod && row.key == key && row.type == "key" && isFinite(value) && value == Math.floor(value) &&
                    (value == 255 ? row.allowUnbound : bindableKey(value) || row.allowMouse && mouseKey(value))) {
                    row.value = value; row.valueName = previewKeyName(uint(value)); return {ok:true};
                }
            }
            return {ok:false, error:"Invalid preview key setting."};
        }
        private function setString(mod:String, key:String, value:String, bytes:int):Object
        {
            // The loaded menu owns the same text validation as the in-game editor.
            var strings:Class = domain.getDefinition("StringSetting") as Class;
            var actual:int = Object(strings).byteLength(value);
            for each (var row:Object in rows) {
                if (row.mod == mod && row.key == key && row.type == "string" && actual >= 0 && actual == bytes && actual <= row.maxLength) {
                    row.value = value; return {ok:true};
                }
            }
            return {ok:false, error:"Invalid preview string setting."};
        }
        private function beginKeyCapture(mod:String, key:String):Object
        {
            captureMod = mod; captureKey = key;
            captureState = {state:"waiting", setting:key, keyCode:255, name:"", released:false};
            return {ok:true};
        }
        private function commitKeyCapture():Object
        {
            if (!captureState.released || (captureState.state != "candidate" && captureState.state != "confirmed")) return {ok:false};
            var result:Object = menu.BGSCodeObj.setKey(captureMod, captureKey, captureState.keyCode);
            captureState.state = result.ok ? "idle" : "candidate";
            return result;
        }
        private function bindableKey(code:Number):Boolean
        {
            return code > 0 && code < 255 && !mouseKey(code) && code != 27;
        }
        private function mouseKey(code:Number):Boolean
        {
            return code == 1 || code == 2 || code == 4 || code == 5 || code == 6;
        }
        private function captureButton(code:uint, down:Boolean):void
        {
            var repeat:Boolean = Boolean(held[code]); held[code] = down;
            if (captureState.state == "idle") return;
            if (!down) { if (code == captureState.keyCode) captureState.released = true; return; }
            if (repeat) return;
            if (code == 27) captureState.state = "cancelled";
            else if (captureState.state == "waiting" && bindableKey(code)) {
                captureState.keyCode = code; captureState.name = previewKeyName(code); captureState.state = "candidate";
            }
            else if (captureState.state == "candidate" && captureState.released && code == 13) captureState.state = "confirmed";
        }
        // Adapt Flash modifier locations to Starfield's Win32 virtual-key identities.
        private function previewKeyCode(event:KeyboardEvent):uint
        {
            if (event.keyCode == 16) return event.keyLocation == 2 ? 161 : 160;
            if (event.keyCode == 17) return event.keyLocation == 2 ? 163 : 162;
            if (event.keyCode == 18) return event.keyLocation == 2 ? 165 : 164;
            return event.keyCode;
        }
        // Preview labels only; native labels come from the game. This never gates capture.
        private function previewKeyName(code:uint):String
        {
            if (code >= 65 && code <= 90 || code >= 48 && code <= 57) return String.fromCharCode(code);
            if (code >= 112 && code <= 135) return "F" + (code - 111);
            if (code >= 96 && code <= 105) return "Numpad" + (code - 96);
            var names:Object = {1:"Mouse 1",2:"Mouse 2",4:"Mouse 3",5:"Mouse 4",6:"Mouse 5",
                8:"Backspace",9:"Tab",13:"Enter",19:"Pause",20:"CapsLock",27:"Escape",32:"Space",
                160:"Left Shift",161:"Right Shift",162:"Left Ctrl",163:"Right Ctrl",164:"Left Alt",165:"Right Alt",255:"UNBOUND"};
            return names[code] || "Key 0x" + code.toString(16).toUpperCase();
        }
        private function startup(phase:String):void
        {
            trace("[preview] " + phase);
            if (phase == "ready") message.visible = false;
        }

        private function closeMenu():void
        {
            removeChild(menu as MovieClip); menu = null;
            report("Menu closed. Press F5 to reopen with schema defaults.");
        }

        private function key(event:KeyboardEvent):void
        {
            if (stage.focus is TextField && TextField(stage.focus).type == "input") return;
            var binding:uint = previewKeyCode(event);
            if (captureState.state != "idle" || held[binding]) {
                captureButton(binding, event.type == KeyboardEvent.KEY_DOWN);
                event.stopImmediatePropagation(); event.preventDefault(); return;
            }
            if (event.keyCode == Keyboard.F5) {
                event.stopImmediatePropagation(); event.preventDefault();
                if (event.type == KeyboardEvent.KEY_UP) restart();
                return;
            }
            var name:String = event.keyCode == Keyboard.ENTER || event.keyCode == Keyboard.E ? "Accept" :
                event.keyCode == Keyboard.TAB || event.keyCode == Keyboard.ESCAPE ? "Cancel" : "";
            if (name && menu) {
                event.stopImmediatePropagation(); event.preventDefault();
                menu.ProcessUserEvent(name, event.type == KeyboardEvent.KEY_DOWN);
                // Opening Accept has already been delivered. Ignore its repeats until release.
                if (captureState.state == "waiting" && event.type == KeyboardEvent.KEY_DOWN) held[binding] = true;
            }
        }

        private function previewLabels(event:Event):void
        {
            if (menu) translate(menu as DisplayObject);
        }
        private function translate(child:DisplayObject):void
        {
            // The game translates these English labels; Flash has no translator.
            var text:TextField = child as TextField;
            if (text && text.text.indexOf("$MainGameplay_") >= 0) {
                var token:String = text.text.replace(/^\$+MainGameplay_/,"").replace(/_KBM$/,"").replace(/ \*$/,"");
                if (nativeBindings.labels[token]) text.text = nativeBindings.labels[token];
            }
            if (text && (text.text == "$BACK" || text.text == "$ON" || text.text == "$OFF")) {
                var format:TextFormat = text.getTextFormat();
                text.text = text.text.substr(1); text.setTextFormat(format);
            }
            var container:DisplayObjectContainer = child as DisplayObjectContainer;
            if (container) {
                for (var i:int = 0; i < container.numChildren; ++i) translate(container.getChildAt(i));
            }
        }

        private function report(text:String):void
        {
            trace("[preview] " + text); message.text = text; message.visible = true;
        }
        private function ioFailed(event:IOErrorEvent):void { report(event.text); }
        private function failed(event:UncaughtErrorEvent):void
        {
            event.preventDefault(); report("Preview error: " + event.error);
        }
    }
}
