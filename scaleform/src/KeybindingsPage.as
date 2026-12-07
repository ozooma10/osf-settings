package
{
    import flash.display.Sprite;
    import flash.events.Event;
    import flash.events.FocusEvent;
    import flash.events.KeyboardEvent;
    import flash.events.MouseEvent;
    import flash.text.TextField;
    import flash.ui.Keyboard;
    import flash.utils.getTimer;

    public final class KeybindingsPage extends Sprite
    {
        public static const KEYBOARD_TOP:Number = MenuStyle.SECTION_TOP;
        // Column labels sit under the keyboard; the results list starts under them.
        private static const COLUMNS_TOP:Number = KEYBOARD_TOP + KeyboardMap.HEIGHT + 14;
        public static const LIST_TOP:Number = COLUMNS_TOP + MenuStyle.SMALL_SIZE + 14;
        private static const BOX:Number = MenuStyle.VALUE_SIZE + 22;
        public var rows:Array = [];
        public var state:String = "loading";
        public var selectedKey:int = -1;
        public var source:String = "all";
        public var search:TextField;
        private var keyboard:KeyboardMap;
        private var content:Sprite = new Sprite();
        private var headings:Array = [];
        public var gamepad:Boolean = false;
        public function get listTop():Number { return LIST_TOP + content.y; }
        private var sourceLabel:TextField;
        private var placeholder:TextField;
        private var keyChip:Sprite;
        private var keyLabel:TextField;
        private var clear:Sprite;
        private var clearLabel:TextField;
        private var notice:TextField;
        private var selection:Object;
        private var bridge:Object;
        private var editor:NativeHotkeysList;
        private var changed:Function;
        private var leaveSearch:Function;
        private var definitions:Array = [];
        private var definitionSignature:String = "";
        private var nativeSignature:String = "";
        private var publishedRecords:Array;
        private var waitingRecords:Array;
        private var sources:Array = defaultSources();
        private var generation:uint;
        private var revision:uint;
        private var requestedAt:int;
        private var nextPoll:int;
        private var frozen:Boolean;
        private var filteredSource:Array;
        private var filteredRows:Array;
        private var filteredQuery:String;
        private var filteredOwner:String;
        private var filteredKey:int;

        public function KeybindingsPage(code:Object, nativeEditor:NativeHotkeysList, notify:Function, resultsFocus:Function)
        {
            name = "keybindingsPage";
            bridge = code; editor = nativeEditor; changed = notify; leaveSearch = resultsFocus;
            keyboard = new KeyboardMap(selectKey); keyboard.x = MenuStyle.LEFT; keyboard.y = KEYBOARD_TOP; addChild(keyboard);
            content.name = "bindingContent"; addChild(content);
            // Filters share the right column so the results list can start under the keyboard.
            var left:Number = MenuStyle.DETAIL_X, column:Number = MenuStyle.DETAIL_WIDTH, top:Number = LIST_TOP;
            var size:Number = MenuStyle.VALUE_SIZE + 2, line:Number = size + 12, inset:Number = (BOX - line) / 2 + 2;
            placeholder = field(tr("bindings.searchHint"),left + 12,top + inset,column - 24,line,size);
            search = field("",left + 12,top + inset,column - 24,line,size);
            nameField(search,"bindingSearch"); search.type = "input"; search.selectable = true; search.mouseEnabled = true;
            search.maxChars = 128;
            search.addEventListener(Event.CHANGE,filtersChanged);
            search.addEventListener(FocusEvent.FOCUS_IN,focusChanged);
            search.addEventListener(FocusEvent.FOCUS_OUT,focusChanged);
            sourceLabel = field("",left + 12,top + BOX + 12 + inset,column - 24,line,MenuStyle.VALUE_SIZE);
            nameField(sourceLabel,"bindingSource").addEventListener(MouseEvent.CLICK,nextSource); sourceLabel.mouseEnabled = true;
            keyLabel = field("",left + 12,top + (BOX + 12) * 2 + inset,400,line,MenuStyle.VALUE_SIZE);
            keyChip = nameField(keyLabel,"bindingKeyFilter"); keyChip.addEventListener(MouseEvent.CLICK,clearKey);
            keyLabel.mouseEnabled = true;
            clearLabel = field(tr("bindings.clearFilters"),MenuStyle.RIGHT - 300,top + (BOX + 12) * 2 + inset,300,line,MenuStyle.VALUE_SIZE);
            clearLabel.width = Math.min(364,clearLabel.textWidth + 8); clearLabel.x = MenuStyle.RIGHT - clearLabel.width;
            clear = nameField(clearLabel,"clearBindingFilters"); clear.addEventListener(MouseEvent.CLICK,clearFilters);
            clearLabel.mouseEnabled = true;
            notice = field("",left,0,column,150,MenuStyle.SMALL_SIZE);
            notice.multiline = true; notice.wordWrap = true;
            // Headings and native cells share the same two centered columns.
            var bindingX:Number = MenuStyle.LEFT + MenuStyle.CONTROL_X;
            for each (var label:String in [tr("bindings.primary"), tr("bindings.alternate")]) {
                var heading:TextField = field(label,bindingX,COLUMNS_TOP,MenuStyle.BINDING_WIDTH,MenuStyle.SMALL_SIZE + 12,MenuStyle.SMALL_SIZE);
                MenuStyle.align(heading,"center"); MenuStyle.fit(heading,label);
                headings.push(heading);
                bindingX += MenuStyle.BINDING_WIDTH + MenuStyle.BINDING_GAP;
            }
            applyPalette();
            visible = false;
        }
        private function paintFilters():void
        {
            var left:Number = MenuStyle.DETAIL_X, column:Number = MenuStyle.DETAIL_WIDTH, top:Number = LIST_TOP;
            content.graphics.clear();
            content.graphics.lineStyle(1,MenuPalette.active.line); content.graphics.drawRect(left,top,column,BOX);
            content.graphics.drawRect(left,top + BOX + 12,column,BOX);
        }
        public function applyPalette():void
        {
            paintFilters();
            search.textColor = sourceLabel.textColor = keyLabel.textColor = MenuPalette.active.text;
            placeholder.textColor = clearLabel.textColor = notice.textColor = MenuPalette.active.muted;
            for each (var heading:TextField in headings) heading.textColor = MenuPalette.active.muted;
            keyboard.applyPalette();
        }
        private function field(text:String,x:Number,y:Number,w:Number,h:Number,size:Number,color:int = -1):TextField
        {
            var result:TextField = MenuStyle.field(text,x,y,w,h,size,color,true); content.addChild(result); return result;
        }
        private function nameField(field:TextField,name:String):Sprite
        {
            var wrapper:Sprite = new Sprite(); wrapper.name = name;
            content.addChild(wrapper); wrapper.addChild(field); return wrapper;
        }
        public function get searching():Boolean { return visible && stage && stage.focus == search; }
        // Filters wait while a refresh or native rebind owns the page.
        private function get locked():Boolean { return frozen || editor.busy || editor.saving; }
        private static function defaultSources():Array
        {
            return [{id:"all",title:tr("bindings.allSources")}, {id:KeybindingsData.ALL_MODS,title:tr("bindings.allMods")},
                    {id:"game",title:tr("bindings.game")}];
        }
        public function updateDefinitions(metadata:Array):void
        {
            var current:Array = metadata.filter(function(row:Object, index:int, source:Array):Boolean {
                return row.contextualAction || row.type == "hotkey" && row.registered;
            });
            var combined:String = signature(current, true);
            definitions = current;
            if (combined == definitionSignature) return;
            definitionSignature = combined;
            var nativeOnly:String = signature(current, false);
            var sameNative:Boolean = nativeSignature == nativeOnly;
            nativeSignature = nativeOnly;
            // Only contextual rows changed: rejoin the last Controls publication instead of requesting a new one.
            if (visible && state == "ready" && publishedRecords && sameNative) {
                publish(publishedRecords);
                return;
            }
            // A removed extension may still be in the last Controls publication.
            // Clear its joined rows and wait for both fresh Controls and numeric maps.
            rows = [];
            editor.refreshDefinitions();
            if (visible) request();
        }
        // The fields that change a definition's joined row; contextual rows also carry their binding and state.
        private static function signature(rows:Array, contextual:Boolean):String
        {
            var parts:Array = [];
            for each (var row:Object in rows) {
                if (row.contextualAction && !contextual) continue;
                var fields:Array = [row.action, row.mod, row.key, row.title, row.modTitle];
                if (row.contextualAction) fields.push(row.contextualAction, row.value, row.contextEnabled, row.contextLabel, row.hint, row.alternateSlot);
                parts.push(fields.join("\u0001"));
            }
            return parts.join("\n");
        }
        public function open(bindingSource:String = null):void
        {
            if (bindingSource) {
                source = bindingSource;
                search.text = "";
                selectedKey = -1;
            }
            visible = true; rows = []; editor.open(); request();
        }
        public function close():void
        {
            if (searching) leaveSearch();
            visible = false; ++generation;
        }
        private function request():void
        {
            // Keep the published rows visible until their replacement is ready.
            revision = editor.revision; state = "loading";
            waitingRecords = null;
            generation = bridge.requestBindings(); requestedAt = getTimer(); nextPoll = 0;
        }
        public function advance(busy:Boolean):void
        {
            if (!visible) return;
            frozen = busy; mouseChildren = !busy;
            if (busy) return;
            if (revision != editor.revision) request();
            if (state != "loading" || getTimer() < nextPoll) return;
            nextPoll = getTimer() + 100;
            // A ready numeric map can arrive before Controls. Keep it through this
            // generation so each ready payload crosses the bridge at most once.
            var snapshot:Object = waitingRecords ? null : bridge.pollBindings();
            if (snapshot && snapshot.generation == generation && snapshot.state != "loading") {
                if (snapshot.state == "ready") waitingRecords = snapshot.records;
                if (snapshot.state == "unavailable") { rows = []; state = "unavailable"; changed(); return; }
            }
            if (waitingRecords && editor.ready) {
                if (gamepad != editor.gamepad) selectedKey = -1;
                gamepad = editor.gamepad;
                keyboard.visible = !gamepad;
                content.y = gamepad ? KEYBOARD_TOP - COLUMNS_TOP : 0;
                state = "ready"; publish(waitingRecords); waitingRecords = null; changed(); return;
            }
            if (getTimer() - requestedAt > 5000) { rows = []; state = "unavailable"; changed(); }
        }
        private function publish(records:Array):void
        {
            publishedRecords = records;
            rows = KeybindingsData.join(editor.bindings,definitions,records,editor.title,editor.gamepad);
            editor.pairedColumns = editor.secondary || rows.some(function(row:Object, index:int, source:Array):Boolean {
                return row.slots && row.slots.length > 1;
            });
            headings[0].width = editor.pairedColumns ? MenuStyle.BINDING_WIDTH : MenuStyle.CONTROL_WIDTH;
            headings[1].visible = editor.pairedColumns;
            updateSources();
        }
        private function updateSources():void
        {
            sources = defaultSources();
            var seen:Object = {};
            for each (var row:Object in rows) if (row.mod && !seen[row.mod]) {
                sources.push({id:row.mod,title:row.source}); seen[row.mod] = true;
            }
            if (source != "all" && source != "game" && source != KeybindingsData.ALL_MODS && !seen[source]) source = "all";
        }
        public function filtered():Array
        {
            // Published snapshots replace rows; selection changes do not invalidate a filter.
            if (filteredSource != rows || filteredQuery != search.text || filteredOwner != source || filteredKey != selectedKey) {
                filteredSource = rows; filteredQuery = search.text; filteredOwner = source; filteredKey = selectedKey;
                filteredRows = KeybindingsData.filter(rows, filteredQuery, source, selectedKey);
            }
            return filteredRows;
        }
        public function get emptyText():String
        {
            return state == "loading" ? tr("bindings.loading") : state == "unavailable" ?
                tr("bindings.retry") : tr("bindings.noMatches");
        }
        public function showSelection(row:Object):void
        {
            selection = row;
            if (!gamepad) keyboard.update(rows,filtered(),row,selectedKey);
            var title:String = tr("bindings.allSources");
            for each (var choice:Object in sources) if (choice.id == source) title = choice.title;
            MenuStyle.fit(sourceLabel,tr("bindings.source", {source:title}));
            placeholder.visible = !search.text && !searching;
            keyChip.visible = selectedKey >= 0;
            if (keyChip.visible) {
                var chipWidth:Number = Math.min(400, clearLabel.x - MenuStyle.DETAIL_X - 36);
                keyLabel.width = chipWidth; MenuStyle.fit(keyLabel,tr("bindings.keyFilter", {key:KeyboardMap.keyName(selectedKey,gamepad ? 2 : 0)}));
                keyLabel.width = Math.min(chipWidth,keyLabel.textWidth + 8);
                keyChip.graphics.clear(); keyChip.graphics.lineStyle(2,MenuPalette.active.text); keyChip.graphics.beginFill(MenuPalette.active.ink,0);
                keyChip.graphics.drawRect(MenuStyle.DETAIL_X,LIST_TOP + (BOX + 12) * 2,keyLabel.width + 24,BOX); keyChip.graphics.endFill();
            }
            clear.visible = Boolean(search.text) || source != "all" || selectedKey >= 0;
            notice.y = LIST_TOP + (BOX + 12) * (keyChip.visible || clear.visible ? 3 : 2) + 6;
            showNotice();
        }
        private function showNotice():void
        {
            if (selection && selection.contextualAction) {
                var details:Array = [selection.contextLabel, tr(selection.contextEnabled ? "bindings.contextActive" : "bindings.contextInactive", {mod:selection.modTitle})];
                if (selection.contextConflict) details.push(tr("bindings.contextConflict"));
                if (selection.hint) details.push(selection.hint);
                MenuStyle.setText(notice, details.join("\n"));
                return;
            }
            if (selection && selection.reserved) {
                MenuStyle.setText(notice,selection.title + "\n" + tr("bindings.reservedHint"));
                return;
            }
            // Only flags the list row cannot show; everything else is already on the row.
            var flags:Array = [];
            if (selection && !selection.available) flags.push(tr("bindings.unavailable"));
            if (selection && selection.binding.bRequired) flags.push(tr("bindings.required"));
            if (selection && selection.binding.bReadOnly) flags.push(tr("bindings.readOnly"));
            MenuStyle.setText(notice,flags.length ? selection.title + "  |  " + flags.join("  |  ") : "");
        }
        private function selectKey(key:int):void
        {
            if (locked) return;
            selectedKey = selectedKey == key ? -1 : key; changed();
        }
        private function clearKey(event:MouseEvent):void
        {
            if (locked) return;
            selectedKey = -1; changed();
        }
        private function nextSource(event:MouseEvent):void
        {
            if (locked) return;
            for (var i:int = 0; i < sources.length; ++i) if (sources[i].id == source) {
                source = sources[(i + 1) % sources.length].id; changed(); return;
            }
        }
        private function clearFilters(event:MouseEvent = null):void
        {
            if (locked) return;
            search.text = ""; source = "all"; selectedKey = -1; changed();
        }
        private function filtersChanged(event:Event):void { if (!locked) changed(); }
        private function focusChanged(event:FocusEvent):void
        {
            var active:Boolean = searching;
            bridge.textInput(active);
            placeholder.visible = !search.text && !active;
        }
        public function searchKey(event:KeyboardEvent):Boolean
        {
            if (!searching) return false;
            if (event.keyCode == Keyboard.ENTER) {
                event.preventDefault();
                // Finish on release, like vanilla text entry.
                if (event.type == KeyboardEvent.KEY_UP) leaveSearch();
            }
            // Text input still needs its default keyboard handling.
            return true;
        }
    }
}
