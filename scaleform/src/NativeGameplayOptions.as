package
{
    import flash.events.Event;
    import flash.text.TextField;
    import flash.utils.Dictionary;

    // The engine owns these values, their persistence and Papyrus notifications.
    public final class NativeGameplayOptions
    {
        private static const STARFIELD:String = "gameplay/starfield";
        private var manager:Object;
        private var global:Object;
        private var sourceMasks:Array = [];
        private var sourcesByMask:Dictionary = new Dictionary();
        private var bridge:Object;
        private var changed:Function;
        private var text:TextField = new TextField();
        private var entries:Array = [];
        public var rows:Array = [];
        public var published:Boolean = false;

        public function NativeGameplayOptions(definition:Function, bridge:Object, notify:Function)
        {
            // HTML line breaks are discarded when SetText uses a single-line field.
            text.multiline = true;
            manager = definition("Shared.AS3.Data.BSUIDataManager");
            global = definition("Shared.GlobalFunc");
            this.bridge = bridge;
            for each (var source:Object in bridge.getGameplaySources()) {
                var mask:uint = uint(source.mask);
                if (!sourcesByMask[mask]) { sourceMasks.push(mask); sourcesByMask[mask] = new Dictionary(); }
                if (!sourcesByMask[mask][uint(source.prefix)]) sourcesByMask[mask][uint(source.prefix)] = source;
            }
            changed = notify;
            manager.Subscribe("PEOData", updated);
            manager.dispatchEvent(new Event("SettingsPanel_OpenSettings", true));
            manager.dispatchCustomEvent("SettingsPanel_OpenCategory", {categoryID:0});
        }

        private function translated(value:*, substitutions:Array = null):String
        {
            global.SetText(text, value == null ? "" : String(value), true, false, 0, false, 0, substitutions);
            return text.text;
        }

        private function sourceFor(id:uint):Object
        {
            for each (var mask:uint in sourceMasks) {
                var source:Object = sourcesByMask[mask][uint(id & mask)];
                if (source) return source;
            }
            return null;
        }

        private function index(entry:Object):uint
        {
            return entry.uType == 3 ? (entry.checkBoxData.bChecked ? 1 : 0) : uint(entry.stepperData.uIndex);
        }

        private function updated(event:Event):void
        {
            var data:Object = Object(event).data;
            entries = data && data.aGeneralSettingsList is Array ? data.aGeneralSettingsList : [];
            if (entries.length) published = true;
            rows = [];
            var seen:Dictionary = new Dictionary(), groups:Dictionary = new Dictionary();
            var section:String = "", sectionKeys:Dictionary = new Dictionary();
            for each (var entry:Object in entries) {
                if (entry.uType == 5) {
                    // Separator-only groups can contain spaces or invisible padding.
                    // Normalize those names so the source filename fallback also covers them.
                    section = translated(entry.sText).replace(/^[\s\u00A0\u200B\uFEFF]+|[\s\u00A0\u200B\uFEFF]+$/g, "");
                    sectionKeys = new Dictionary();
                    continue;
                }
                if (!entry.bIsPEO || (entry.uType != 1 && entry.uType != 2 && entry.uType != 3)) continue;
                var id:uint = uint(entry.uID), source:Object = sourceFor(id);
                if (!source || seen[id]) continue;
                seen[id] = true;
                var official:Boolean = source.official === true;
                var file:String = String(source.file), mod:String = official ? STARFIELD : "gameplay/" + file.toLowerCase();
                var localId:String = uint(id & ~uint(source.mask)).toString(16);
                var key:String = localId;
                // Official plugins share one page, but may reuse local form IDs.
                if (official) key = file.toLowerCase() + "/" + key;
                // Headers need not carry form IDs. Anchor each section to its first option.
                if (!sectionKeys[mod]) sectionKeys[mod] = "option-" + key;
                var group:String = sectionKeys[mod];
                if (!groups[mod]) groups[mod] = [];
                if (groups[mod].indexOf(group) < 0) groups[mod].push(group);
                var labels:Array = entry.uType == 3 ? [
                    entry.checkBoxData.bOffCustomText || "$OFF", entry.checkBoxData.bOnCustomText || "$ON"
                ] : entry.stepperData.aStepperOptions as Array;
                if (!labels || !labels.length || index(entry) >= labels.length) continue;
                var choices:Array = [], substitutions:Array = [];
                var rewards:Array = entry.peoData ? entry.peoData.aRewards as Array : null;
                var descriptions:Array = entry.peoData ? entry.peoData.aDescriptions as Array : null;
                for (var i:int = 0; i < labels.length; ++i) {
                    var label:String = translated(labels[i]);
                    var reward:Number = rewards && i < rewards.length ? Number(rewards[i]) : 0;
                    var xp:String = (reward >= 0 ? "+" : "") + reward + "% " + translated("$XP");
                    choices.push({value:String(i), label:label + (reward ? " (" + xp + ")" : "")});
                    if (descriptions && i < descriptions.length)
                        substitutions.push(global.DoSubstitutions(descriptions[i], [label, "(" + xp + ")"]));
                }
                var row:Object = {mod:mod, modTitle:official ? tr("gameplay.starfield") : file,
                    modDescription:official ? tr("gameplay.starfieldDescription") : file, group:group,
                    groupTitle:section || (official ? tr("gameplay.options") : file), key:key, title:translated(entry.sText),
                    hint:translated(entry.sDescription, substitutions), type:"enum", options:choices,
                    value:String(index(entry)), defaultKnown:false,
                    editable:entry.bEnabled !== false && source.editable === true,
                    gameplayID:id, gameplayType:uint(entry.uType),
                    gameplayPlugin:file.toLowerCase(), gameplayLocalID:localId};
                rows.push(row);
            }
            for each (row in rows) if (row.mod != STARFIELD && groups[row.mod].length == 1) row.modTitle = row.groupTitle;
            changed("", false);
        }

        public function edit(row:Object, value:*):Boolean
        {
            if (!row.editable || rows.indexOf(row) < 0) return false;
            var selected:Number = Number(value);
            if (!isFinite(selected) || selected != uint(selected) || selected >= row.options.length) return false;
            if (!bridge.commitGameplayChange(uint(row.gameplayID), uint(row.gameplayType), uint(selected))) return false;
            // The native value and save dispatch have completed; PEOData remains the live feed.
            row.value = String(uint(selected));
            changed("gameplay.saved", false);
            return true;
        }

        private static function jsonString(text:String):String
        {
            var out:String = "";
            var start:int = 0;
            for (var i:int = 0; i < text.length; ++i) {
                var code:uint = text.charCodeAt(i);
                var escaped:String = null;
                if (code == 34) escaped = "\\\"";
                else if (code == 92) escaped = "\\\\";
                else if (code == 8) escaped = "\\b";
                else if (code == 12) escaped = "\\f";
                else if (code == 10) escaped = "\\n";
                else if (code == 13) escaped = "\\r";
                else if (code == 9) escaped = "\\t";
                else if (code < 0x20) escaped = "\\u" + ("0000" + code.toString(16)).substr(-4);
                if (escaped) {
                    if (i > start) out += text.substring(start, i);
                    out += escaped;
                    start = i + 1;
                }
            }
            if (start == 0) return "\"" + text + "\"";
            if (start < text.length) out += text.substring(start);
            return "\"" + out + "\"";
        }

        public function snapshotJson():String
        {
            if (!published) return "";
            var parts:Array = [];
            for each (var row:Object in rows) {
                var idx:uint = uint(row.value);
                var choice:String = idx < row.options.length ? String(row.options[idx].label || "") : "";
                parts.push("{\"plugin\":" + jsonString(String(row.gameplayPlugin)) +
                    ",\"localId\":" + jsonString(String(row.gameplayLocalID)) +
                    ",\"index\":" + idx +
                    ",\"title\":" + jsonString(String(row.title || "")) +
                    ",\"choice\":" + jsonString(choice) + "}");
            }
            return "[" + parts.join(",") + "]";
        }

        public function applyBatch(entries:Array):Object
        {
            var result:Object = {available:published, applied:0, unchanged:0, skipped:0, failed:0};
            if (!entries || !entries.length) return result;
            if (!published) { result.skipped = entries.length; return result; }
            var byKey:Dictionary = new Dictionary();
            var byId:Dictionary = new Dictionary();
            for each (var row:Object in rows) {
                byKey[String(row.gameplayPlugin) + "/" + String(row.gameplayLocalID)] = row;
                byId[uint(row.gameplayID)] = row;
            }
            var pending:Array = [];
            var pendingIndex:Dictionary = new Dictionary();
            var pendingPos:Dictionary = new Dictionary();
            for each (var entry:Object in entries) {
                var key:String = String(entry.plugin || "").toLowerCase() + "/" + String(entry.localId || "").toLowerCase();
                var target:Object = byKey[key];
                var selected:Number = Number(entry.index);
                if (!target || !target.editable || !isFinite(selected) || selected != uint(selected) || selected >= target.options.length) {
                    result.skipped++;
                    continue;
                }
                var formId:uint = uint(target.gameplayID);
                if (uint(target.value) == uint(selected) && pendingPos[formId] === undefined) {
                    result.unchanged++;
                    continue;
                }
                var payload:String = "{\"id\":" + formId + ",\"type\":" + uint(target.gameplayType) + ",\"value\":" + uint(selected) + "}";
                if (pendingPos[formId] !== undefined) pending[int(pendingPos[formId])] = payload;
                else { pendingPos[formId] = pending.length; pending.push(payload); }
                pendingIndex[formId] = uint(selected);
            }
            if (!pending.length) return result;
            var committed:Object = bridge.commitGameplayBatch("[" + pending.join(",") + "]");
            if (!committed || !committed.available) {
                result.available = false;
                result.skipped += pending.length;
                return result;
            }
            result.applied = int(committed.applied);
            result.unchanged += int(committed.unchanged);
            result.skipped += int(committed.skipped);
            result.failed = int(committed.failed);
            for each (var appliedId:* in committed.appliedIds) {
                var id:uint = uint(appliedId);
                if (byId[id] && pendingIndex[id] !== undefined) {
                    byId[id].value = String(pendingIndex[id]);
                }
            }
            if (result.applied > 0) changed("", false);
            return result;
        }

        public function dispose():void
        {
            manager.Unsubscribe("PEOData", updated);
        }
    }
}
