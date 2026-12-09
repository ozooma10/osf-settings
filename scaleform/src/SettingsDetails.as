package
{
    import flash.display.Sprite;
    import flash.events.MouseEvent;
    import flash.text.TextField;
    import flash.text.TextFormat;
    import flash.ui.Keyboard;

    // Owns the selected setting's layout and scroll position.
    public final class SettingsDetails extends Sprite
    {
        private var detailTitle:TextField;
        private var detailLabel:TextField;
        private var detailDivider:Sprite = new Sprite();
        private var detailDecoration:Sprite = new Sprite();
        private var changedLegend:Sprite = new Sprite();
        private var detailHint:TextField;
        private var defaultLabel:TextField;
        private var defaultValue:TextField;
        private var rangeLabel:TextField;
        private var rangeValue:TextField;
        private var sourceLabel:TextField;
        private var sourceValue:TextField;
        private var detailOptions:Sprite = new Sprite();
        private var previewFrame:Sprite = new Sprite();
        private var previewImage:SettingPreview;
        private var previewBarLabel:TextField;
        private var previewBarAction:TextField;
        private var previewHovered:Boolean = false;
        private var previewHeight:Number = 0;
        private var enlargeCallback:Function;
        private var legend:TextField;
        private var selected:Object;
        private var selectedValue:*;
        private var wasEditing:Boolean;
        private var previousTop:Number = NaN;
        public var editorTop:Number;
        private static const PREVIEW_BAR_HEIGHT:Number = CONFIG::largeText ? 34 : 30;
        public function SettingsDetails(code:Object = null, onEnlarge:Function = null)
        {
            enlargeCallback = onEnlarge;
            name = "settingsDetails";
            detailDecoration.mouseEnabled = detailDecoration.mouseChildren = false; addChild(detailDecoration);
            detailDivider.mouseEnabled = false; addChild(detailDivider);
            var detailWidth:Number = MenuStyle.DETAIL_WIDTH;
            detailLabel = label(tr("menu.selectedSetting"), MenuStyle.DETAIL_X, 0, detailWidth, MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true);
            detailTitle = label("", MenuStyle.DETAIL_X, 0, detailWidth, 80, MenuStyle.DETAIL_TITLE_SIZE);
            detailTitle.multiline = true; detailTitle.wordWrap = true;
            detailHint = label("", MenuStyle.DETAIL_X, 0, detailWidth, 120, MenuStyle.DETAIL_BODY_SIZE, MenuPalette.active.muted);
            detailHint.multiline = true; detailHint.wordWrap = true; detailHint.mouseEnabled = true;
            var descriptionFormat:TextFormat = detailHint.defaultTextFormat;
            descriptionFormat.leading = CONFIG::largeText ? 8 : 6; detailHint.defaultTextFormat = descriptionFormat;
            detailHint.addEventListener(MouseEvent.MOUSE_WHEEL, scrollDescription);
            defaultLabel = label(tr("menu.default"), MenuStyle.DETAIL_X, 0, 240, MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true);
            defaultValue = label("", MenuStyle.RIGHT - 300, 0, 300, MenuStyle.VALUE_SIZE + 12, MenuStyle.VALUE_SIZE, MenuPalette.active.text, true); MenuStyle.align(defaultValue, "right");
            rangeLabel = label(tr("menu.range"), MenuStyle.DETAIL_X, 0, 240, MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true);
            rangeValue = label("", MenuStyle.RIGHT - 300, 0, 300, MenuStyle.VALUE_SIZE + 12, MenuStyle.VALUE_SIZE, MenuPalette.active.text, true); MenuStyle.align(rangeValue, "right");
            sourceLabel = label(tr("menu.providedBy"), MenuStyle.DETAIL_X, 0, 240, MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true);
            sourceValue = label("", MenuStyle.RIGHT - 300, 0, 300, MenuStyle.VALUE_SIZE + 12, MenuStyle.VALUE_SIZE, MenuPalette.active.text, true); MenuStyle.align(sourceValue, "right");
            detailOptions.x = MenuStyle.DETAIL_X; detailOptions.mouseEnabled = detailOptions.mouseChildren = false; addChild(detailOptions);
            previewFrame.name = "settingPreviewFrame";
            previewFrame.x = MenuStyle.DETAIL_X;
            previewFrame.buttonMode = true;
            previewFrame.mouseChildren = false;
            previewFrame.visible = false;
            previewImage = new SettingPreview(code);
            previewImage.name = "settingSettingPreview";
            previewImage.x = 1; previewImage.y = 1;
            previewFrame.addChild(previewImage);
            previewBarLabel = MenuStyle.field(tr("preview.label"), 10, 0, detailWidth - 205, PREVIEW_BAR_HEIGHT, MenuStyle.SMALL_SIZE - 1, MenuPalette.active.muted, true);
            previewFrame.addChild(previewBarLabel);
            previewBarAction = MenuStyle.field("", detailWidth - 190, 0, 180, PREVIEW_BAR_HEIGHT, MenuStyle.SMALL_SIZE - 1, MenuPalette.active.accent, true);
            MenuStyle.align(previewBarAction, "right");
            MenuStyle.fit(previewBarAction, tr("preview.enlarge"));
            previewFrame.addChild(previewBarAction);
            previewFrame.addEventListener(MouseEvent.ROLL_OVER, previewHover);
            previewFrame.addEventListener(MouseEvent.ROLL_OUT, previewHover);
            // Act on press: GFx can drop the final click on custom sprites.
            previewFrame.addEventListener(MouseEvent.MOUSE_DOWN, previewPressed);
            addChild(previewFrame);
            // The changed marker only means something beside settings, so it closes the detail column.
            legend = label(tr("menu.changed"), MenuStyle.DETAIL_X, MenuStyle.LIST_BOTTOM - MenuStyle.SMALL_SIZE - 14, detailWidth,
                MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true);
            changedLegend.mouseEnabled = false; changedLegend.mouseChildren = false;
            addChild(changedLegend); changedLegend.addChild(legend);
            MenuStyle.align(legend, "right");
            applyPalette();
        }
        public function applyPalette():void
        {
            detailLabel.textColor = detailHint.textColor = defaultLabel.textColor = rangeLabel.textColor =
                sourceLabel.textColor = legend.textColor = previewBarLabel.textColor = MenuPalette.active.muted;
            detailTitle.textColor = defaultValue.textColor = rangeValue.textColor = sourceValue.textColor = MenuPalette.active.text;
            previewBarAction.textColor = previewHovered ? MenuPalette.active.text : MenuPalette.active.accent;
            previewImage.applyPalette();
            paintPreviewFrame();
            detailDivider.graphics.clear();
            detailDivider.graphics.lineStyle(1, MenuPalette.active.line);
            detailDivider.graphics.moveTo(MenuStyle.DETAIL_X, 0); detailDivider.graphics.lineTo(MenuStyle.RIGHT, 0);
            changedLegend.graphics.clear();
            MenuStyle.diamond(changedLegend.graphics, MenuStyle.RIGHT - legend.textWidth - 22, legend.y + legend.height / 2 - 1, MenuPalette.active.accent);
            previousTop = NaN; // Repaint the current selection while keeping the description scroll.
        }
        public function get activeRow():Object { return selected; }
        public function get previewVisible():Boolean { return previewFrame.visible; }
        public function get previewPath():String { return previewFrame.visible ? previewImage.path : ""; }
        public function get previewState():String { return previewFrame.visible ? previewImage.state : "empty"; }
        public function dispose():void { previewImage.dispose(); }
        CONFIG::testHarness {
            public function get hintText():String { return visible ? detailHint.text : ""; }
            public function get previewWidth():Number { return previewFrame.visible ? previewImage.imageWidth : 0; }
            public function get previewHeightPx():Number { return previewFrame.visible ? previewImage.imageHeight : 0; }
            public function get previewClip():Sprite { return previewFrame; }
        }
        private function label(text:String, x:Number, y:Number, width:Number, height:Number,
                               size:Number, color:int = -1, isLabel:Boolean = false):TextField
        {
            var field:TextField = MenuStyle.field(text, x, y, width, height, size, color, isLabel);
            addChild(field); return field;
        }
        public function show(row:Object, top:Number, editing:Boolean):void
        {
            // The bridge updates these fields in place between schema publications.
            var value:* = row && (row.type == "enum" || row.type == "bool" || row.type == "key") ? row.value : row && row.type == "action" ? row.message :
                row && row.type == "hotkey" ? row.hint : undefined;
            if (selected == row && selectedValue === value && wasEditing == editing && previousTop == top) return;
            var sameSetting:Boolean = Boolean(selected && row && selected.mod == row.mod && selected.key == row.key);
            var scroll:int = sameSetting ? detailHint.scrollV : 1;
            selected = row; selectedValue = value; wasEditing = editing; previousTop = top;
            var previewUrlPath:String = !editing ? SettingPreview.pathFor(row) : "";
            var hasPreview:Boolean = Boolean(previewUrlPath);
            MenuStyle.setText(detailLabel, row && row.type == "action" ? tr("menu.selectedAction") : tr("menu.selectedSetting"));
            defaultLabel.visible = defaultValue.visible = detailDivider.visible = changedLegend.visible = true;
            // The column flows top-down from the list top: title, hint, then the value facts.
            detailLabel.y = top - 4;
            detailTitle.y = detailLabel.y + MenuStyle.SMALL_SIZE + 12;
            MenuStyle.setText(detailTitle, row ? row.title : tr("menu.nothingSelected"));
            detailTitle.height = detailTitle.textHeight + 8;
            var hint:String = row ? String(row.hint || "") : "";
            if (row && row.type == "key" && !row.contextualAction && !row.gamepad && value == Keyboard.F9) {
                hint = tr("bindings.quickloadConflict") + (hint ? "\n\n" + hint : "");
            }
            if (row && row.type == "action" && row.message) hint += (hint ? "\n\n" : "") + row.message;
            hint = (row && row.requiresRestart ? tr("menu.restart") + (hint ? "\n\n" : "") : "") + hint;
            detailHint.y = detailTitle.y + detailTitle.height + 4;
            MenuStyle.setText(detailHint, hint);
            // Long hints scroll with the wheel rather than pushing the facts or preview off the column.
            var maxHint:Number = hasPreview ? (CONFIG::largeText ? 150 : 140) : (CONFIG::largeText ? 300 : 260);
            detailHint.height = hint ? Math.min(detailHint.textHeight + 10, maxHint) : 0;
            detailHint.scrollV = scroll;
            var cursor:Number = detailHint.y + detailHint.height + (hint ? 16 : 8);
            detailDivider.y = cursor; cursor += 14;
            // Enum defaults are marked in the option list instead.
            var enumRow:Boolean = Boolean(row && row.type == "enum");
            if (row && row.type == "action" || enumRow) defaultLabel.visible = defaultValue.visible = false;
            if (row && (row.type == "action" || row.defaultKnown === false)) { detailDivider.visible = false; changedLegend.visible = false; }
            defaultLabel.y = cursor; defaultValue.y = cursor - 1;
            MenuStyle.fit(defaultValue, row && row.type == "hotkey" ? row.defaultName : row ? NumericSetting.text(row, row.defaultValue) : "");
            if (defaultLabel.visible) cursor += MenuStyle.VALUE_SIZE + 16;
            var range:String = row ? NumericSetting.range(row) : "";
            rangeLabel.visible = rangeValue.visible = Boolean(range);
            rangeLabel.y = cursor; rangeValue.y = cursor - 1; MenuStyle.fit(rangeValue, range);
            if (range) cursor += MenuStyle.VALUE_SIZE + 16;
            // Rows another mod contributed to this page say so, whatever group they landed in.
            var source:String = row && row.page && row.page != row.mod ? String(row.modTitle || row.mod) : "";
            sourceLabel.visible = sourceValue.visible = Boolean(source);
            sourceLabel.y = cursor; sourceValue.y = cursor - 1; MenuStyle.fit(sourceValue, source);
            if (source) cursor += MenuStyle.VALUE_SIZE + 16;
            var decorationBottom:Number = MenuStyle.LIST_BOTTOM - MenuStyle.SMALL_SIZE - 26;
            var previewReserve:Number = hasPreview ? (CONFIG::largeText ? 250 : 276) : 0;
            showOptions(enumRow ? row : null, cursor, previewReserve);
            editorTop = cursor + 6;
            detailDecoration.graphics.clear();
            MenuDecoration.corners(detailDecoration.graphics, MenuStyle.DETAIL_X - 10, detailLabel.y - 2,
                MenuStyle.DETAIL_WIDTH + 20, decorationBottom - detailLabel.y + 2);
            var contentBottom:Number = Math.max(cursor, detailOptions.visible ? detailOptions.y + detailOptions.height : cursor);
            var previewTop:Number = contentBottom + 14;
            var availableHeight:Number = decorationBottom - previewTop - 6;
            var idealHeight:Number = Math.round((MenuStyle.DETAIL_WIDTH - 2) * 9 / 16) + PREVIEW_BAR_HEIGHT + 2;
            var boxHeight:Number = Math.min(idealHeight, availableHeight);
            if (hasPreview && boxHeight >= 110) {
                previewFrame.visible = true;
                previewFrame.y = previewTop;
                previewHeight = boxHeight;
                var imageHeight:Number = Math.max(60, boxHeight - PREVIEW_BAR_HEIGHT - 2);
                previewImage.resize(MenuStyle.DETAIL_WIDTH - 2, imageHeight);
                var barTextY:Number = imageHeight + 1 + Math.round((PREVIEW_BAR_HEIGHT - (MenuStyle.SMALL_SIZE + 8)) / 2);
                previewBarLabel.y = barTextY;
                previewBarAction.y = barTextY;
                MenuStyle.fit(previewBarLabel, previewCaption(row));
                paintPreviewFrame();
                previewImage.load(previewUrlPath, sameSetting);
            } else {
                previewFrame.visible = false;
                previewHovered = false;
                previewHeight = 0;
                previewImage.clear();
            }
            // Text editing or a preview image occupies the lower detail column.
            if (!editing && !previewFrame.visible) MenuDecoration.orbit(detailDecoration.graphics, MenuStyle.DETAIL_X,
                contentBottom + 24, MenuStyle.DETAIL_WIDTH, decorationBottom - 16);
        }
        private function previewCaption(row:Object):String
        {
            if (!row) return tr("preview.label");
            if (row.type == "bool" && (row.previewTrue || row.previewFalse)) {
                return tr("preview.label") + "  |  " + tr(row.value ? "values.on" : "values.off");
            }
            if (row.type == "enum" && row.options) {
                for each (var option:Object in row.options) {
                    if (option.value === row.value && option.preview) return tr("preview.label") + "  |  " + EnumSetting.text(row, row.value);
                }
            }
            return tr("preview.label");
        }
        private function paintPreviewFrame():void
        {
            previewFrame.graphics.clear();
            if (!previewFrame.visible || previewHeight <= 0) return;
            var w:Number = MenuStyle.DETAIL_WIDTH;
            var barTop:Number = previewHeight - PREVIEW_BAR_HEIGHT - 1;
            previewFrame.graphics.beginFill(previewHovered ? MenuPalette.active.panelHover : MenuPalette.active.panel);
            previewFrame.graphics.lineStyle(1, previewHovered ? MenuPalette.active.text : MenuPalette.active.panelBorder);
            previewFrame.graphics.drawRect(0, 0, w, previewHeight);
            previewFrame.graphics.endFill();
            previewFrame.graphics.lineStyle(1, MenuPalette.active.panelBorder);
            previewFrame.graphics.moveTo(1, barTop); previewFrame.graphics.lineTo(w - 1, barTop);
            previewFrame.graphics.lineStyle();
        }
        private function previewHover(event:MouseEvent):void
        {
            previewHovered = event.type == MouseEvent.ROLL_OVER;
            previewBarAction.textColor = previewHovered ? MenuPalette.active.text : MenuPalette.active.accent;
            paintPreviewFrame();
        }
        private function previewPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            if (previewFrame.visible && enlargeCallback != null) enlargeCallback();
        }
        // The selected enum's choices, with the current one filled and the default tagged.
        private function showOptions(row:Object, top:Number, reserveBottom:Number = 0):void
        {
            var labels:Array = row ? EnumSetting.labels(row) : [];
            while (detailOptions.numChildren) detailOptions.removeChildAt(0);
            detailOptions.graphics.clear();
            detailOptions.visible = Boolean(row);
            if (!row) return;
            detailOptions.y = top;
            var columnWidth:Number = MenuStyle.DETAIL_WIDTH;
            detailOptions.addChild(MenuStyle.field(tr("menu.options"), 0, 0, columnWidth, MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true));
            var pitch:Number = MenuStyle.VALUE_SIZE + 14; var first:Number = MenuStyle.SMALL_SIZE + 16;
            // Stop above the preview image (when present) and the changed-from-default legend.
            var room:int = Math.max(1, Math.floor((MenuStyle.LIST_BOTTOM - MenuStyle.SMALL_SIZE - 30 - reserveBottom - top - first) / pitch));
            var shown:int = labels.length > room ? room - 1 : labels.length;
            for (var i:int = 0; i < shown; ++i) {
                var line:Number = first + i * pitch;
                var selected:Boolean = row.options[i].value === row.value;
                detailOptions.graphics.lineStyle(2, selected ? MenuPalette.active.selectionFill : MenuPalette.active.line);
                if (selected) detailOptions.graphics.beginFill(MenuPalette.active.selectionFill);
                detailOptions.graphics.drawCircle(7, line + pitch / 2 - 3, 5);
                if (selected) detailOptions.graphics.endFill();
                var option:TextField = MenuStyle.field("", 26, line, columnWidth - 170, pitch, MenuStyle.VALUE_SIZE, selected ? MenuPalette.active.selectionFill : MenuPalette.active.muted, true);
                detailOptions.addChild(option); MenuStyle.fit(option, String(labels[i]));
                if (row.options[i].value === row.defaultValue) {
                    var tag:TextField = MenuStyle.field(tr("menu.default"), columnWidth - 160, line + 2, 160, pitch, MenuStyle.SMALL_SIZE - 1, MenuPalette.active.muted, true);
                    MenuStyle.align(tag, "right"); detailOptions.addChild(tag);
                }
            }
            if (shown < labels.length)
                detailOptions.addChild(MenuStyle.field(tr("menu.moreOptions", {count:labels.length - shown}), 26, first + shown * pitch,
                    columnWidth - 26, pitch, MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true));
        }
        private function scrollDescription(event:MouseEvent):void
        {
            detailHint.scrollV -= event.delta; event.stopPropagation();
        }
    }
}
