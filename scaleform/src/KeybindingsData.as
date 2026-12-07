package
{
    // Numeric binding policy shared by the page and offline fixture checks.
    public final class KeybindingsData
    {
        // This menu's own hotkey, named here because the page, Home and the join all pin it.
        public static const SELF_MOD:String = "osfsettings";
        public static const OPEN_MENU:String = "openMenu";
        // The prefix cannot occur in a schema mod ID.
        public static const ALL_MODS:String = "@mods";
        public static function bound(code:uint):Boolean { return code != 255 && code != 0xFFFFFFFF && code != 0x7FFFFFFF; }
        public static function modified(code:uint):Boolean { return code != 0 && bound(code); }
        public static function identity(context:uint, action:String):String { return context + ":" + action; }
        public static function includes(record:Object, key:int, gamepad:Boolean = false):Boolean
        {
            if (!bound(record.key)) return false;
            if (gamepad) return record.device == 2 && (record.key == key || modified(record.modifier) && record.modifier == key);
            if (record.device == 2) return false;
            return record.device == 0 && matches(record.key, key) || modified(record.modifier) && matches(record.modifier, key);
        }
        public static function bindingText(binding:Object):String
        {
            return binding.aPCKeyName.length ? binding.aPCKeyName.join(" + ") : binding.aButtonName.map(buttonName).join(" + ");
        }
        private static function buttonName(value:*, index:int, array:Array):String { return ControllerButtons.tokenName(String(value)); }
        private static function matches(code:uint, key:int):Boolean
        {
            return code == key || code == 16 && (key == 160 || key == 161) ||
                code == 17 && (key == 162 || key == 163) || code == 18 && (key == 164 || key == 165);
        }
        public static function join(entries:Array, definitions:Array, records:Array, translate:Function, gamepad:Boolean = false):Array
        {
            var metadata:Object = {}, mappings:Object = {}, seen:Object = {}, result:Array = [];
            for each (var definition:Object in definitions) {
                if (definition.type == "hotkey" && definition.registered)
                    metadata[identity(0, definition.action)] = definition;
            }
            for each (var record:Object in records) {
                var id:String = identity(record.context, record.action) + (record.device == 2 ? ":gp" : ":pc");
                if (!mappings[id]) mappings[id] = [];
                // Native remapping can retain an old key in the unbound slot (2).
                // Its action still exists, but that key no longer owns the action.
                if (record.slot <= 1) mappings[id].push(record);
            }
            for each (var entry:Object in entries) {
                if (entry.bIsDivider || entry.uContextID != 0) continue;
                id = identity(entry.uContextID, entry.sInputName);
                var mappingID:String = id + (entry.bGamepadEntry ? ":gp" : ":pc");
                if (seen[mappingID]) continue;
                seen[mappingID] = true;
                var owner:Object = metadata[id];
                var native:Object = {};
                for (var property:String in entry) native[property] = entry[property];
                var row:Object = {type:"hotkey", action:entry.sInputName, context:entry.uContextID, identity:id,
                    title:owner ? owner.title : translate(entry), mod:owner ? owner.mod : "", key:owner ? owner.key : entry.sInputName,
                    source:owner ? owner.modTitle : tr("bindings.game"), binding:native, editable:!entry.bReadOnly,
                    value:bindingText(entry.MainBinding), alternate:bindingText(entry.AltBinding), gamepad:Boolean(entry.bGamepadEntry),
                    records:mappings[mappingID] || [], keybindings:true, defaultName:""};
                // Missing map records are unavailable, never an inferred unbound slot.
                row.available = mappings[mappingID] != null;
                row.editable = row.editable && row.available;
                row.hint = row.available ? "" : tr("bindings.numericUnavailable");
                result.push(row);
            }
            // Hidden, bound owners are rejected by the native remap validator but
            // never appear in its Controls rows. Expose them without an editor.
            var reserved:Object = {};
            for each (record in records) {
                if (record.context != 0 || (record.device == 2) != gamepad || record.visibleInControls !== false ||
                    !bound(record.key) || record.slot > 1) continue;
                id = identity(record.context, record.action);
                mappingID = id + (gamepad ? ":gp" : ":pc");
                if (seen[mappingID]) continue;
                row = reserved[mappingID];
                if (!row) {
                    native = {sInputName:record.action,uContextID:record.context,sContextName:"MainGameplay",
                        bReadOnly:true,bIsDivider:false,bRequired:false,bGamepadEntry:gamepad,
                        MainBinding:{aPCKeyName:[],aButtonName:[]},AltBinding:{aPCKeyName:[],aButtonName:[]}};
                    row = {type:"hotkey",action:record.action,context:record.context,identity:id,title:record.action,
                        mod:"",key:record.action,source:tr("bindings.reservedSource"),binding:native,editable:false,
                        value:"",alternate:"",gamepad:gamepad,records:[],keybindings:true,defaultName:"",
                        available:true,reserved:true,hint:tr("bindings.reservedHint")};
                    reserved[mappingID] = row; result.push(row);
                }
                row.records.push(record);
                var names:Array = [];
                if (modified(record.modifier)) names.push(KeyboardMap.keyName(record.modifier, gamepad ? 2 : 0));
                names.push(KeyboardMap.keyName(record.key, record.device));
                var binding:Object = record.slot == 0 ? row.binding.MainBinding : row.binding.AltBinding;
                var text:String = names.join(" + ");
                binding.aPCKeyName = [binding.aPCKeyName.length ? binding.aPCKeyName[0] + " / " + text : text];
                row.value = bindingText(row.binding.MainBinding); row.alternate = bindingText(row.binding.AltBinding);
            }
            var slots:Object = {}, labels:Object = {}, active:Object = {};
            for each (definition in definitions) {
                if (!definition.contextualAction) continue;
                id = "context/" + definition.mod + "/" + definition.contextualAction;
                if (!definition.gamepad && !definition.alternateSlot) labels[id] = definition;
                if (Boolean(definition.gamepad) != gamepad) continue;
                if (!slots[id]) slots[id] = [];
                slots[id][definition.alternateSlot ? 1 : 0] = definition;
            }
            for each (definition in definitions) {
                if (!definition.contextualAction || definition.alternateSlot || Boolean(definition.gamepad) != gamepad) continue;
                row = {};
                for (property in definition) row[property] = definition[property];
                row.identity = "context/" + row.mod + "/" + row.contextualAction;
                var label:Object = labels[row.identity] || definition;
                row.title = label.title;
                row.hint = label.hint;
                row.contextLabel = label.contextLabel || tr("bindings.contextual");
                row.source = row.modTitle;
                row.sourceLine = row.source + " · " + row.contextLabel;
                row.keybindings = true;
                row.available = true;
                row.slots = slots[row.identity];
                row.records = [];
                row.action = row.identity;
                row.binding = {sInputName:row.action, uContextID:0, sContextName:"", bReadOnly:!row.editable,
                    bIsDivider:false, bRequired:false, bGamepadEntry:gamepad,
                    MainBinding:{aPCKeyName:[],aButtonName:[]}, AltBinding:{aPCKeyName:[],aButtonName:[]}};
                for (var slot:int = 0; slot < row.slots.length; ++slot) {
                    var assignment:Object = row.slots[slot];
                    if (!assignment || !bound(assignment.value)) continue;
                    var mouseButton:int = !gamepad && assignment.allowMouse ? [1, 2, 4, 5, 6].indexOf(uint(assignment.value)) : -1;
                    row.records.push({device:gamepad ? 2 : (mouseButton >= 0 ? 1 : 0),
                        key:mouseButton >= 0 ? mouseButton : uint(assignment.value), modifier:0, slot:slot});
                    var cell:Object = slot == 0 ? row.binding.MainBinding : row.binding.AltBinding;
                    var glyph:String = gamepad ? ControllerButtons.glyphToken(uint(assignment.value)) : "";
                    if (glyph) cell.aButtonName = [glyph];
                    else cell.aPCKeyName = [NumericSetting.text(assignment, assignment.value)];
                    if (row.contextEnabled) {
                        var peers:Array = active[assignment.value] || [];
                        if (peers.indexOf(row) < 0) peers.push(row);
                        active[assignment.value] = peers;
                    }
                }
                row.alternate = bindingText(row.binding.AltBinding);
                result.push(row);
            }
            for each (peers in active) if (peers.length > 1)
                for each (row in peers) if (!row.contextConflict) {
                    row.contextConflict = true;
                    row.sourceLine += " · " + tr("bindings.contextConflict");
                }
            // The key that opens this menu leads the list; the rest keeps Controls order.
            for (var index:int = 0; index < result.length; ++index) {
                if (result[index].mod == SELF_MOD && result[index].key == OPEN_MENU) {
                    result.unshift(result.splice(index, 1)[0]); break;
                }
            }
            return result;
        }
        public static function filter(rows:Array, query:String, source:String, key:int):Array
        {
            var result:Array = [], terms:Array = query.toLowerCase().match(/\S+/g) || [];
            for each (var row:Object in rows) {
                if (source == ALL_MODS && !row.mod || source == "game" && row.mod) continue;
                if (source != "all" && source != "game" && source != ALL_MODS && row.mod != source) continue;
                var hit:Boolean = key < 0;
                if (!hit) for each (var record:Object in row.records) if (includes(record, key, Boolean(row.gamepad))) { hit = true; break; }
                if (!hit) continue;
                if (!terms.length) { result.push(row); continue; }
                // A binding publication replaces the joined rows and their search text together.
                var text:String = row.searchText;
                if (text == null) {
                    text = (row.title + " " + (row.sourceLine || row.source) + " " + row.value + " " + row.alternate).toLowerCase();
                    for each (record in row.records) text += " " + KeyboardMap.keyName(record.key, record.device).toLowerCase() +
                        (modified(record.modifier) ? " " + KeyboardMap.keyName(record.modifier, record.device == 2 ? 2 : 0).toLowerCase() : "");
                    row.searchText = text;
                }
                for each (var term:String in terms) if (term && text.indexOf(term) < 0) { hit = false; break; }
                if (hit) result.push(row);
            }
            return result;
        }
    }
}
