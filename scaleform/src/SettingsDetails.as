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
        private var previewScenePrev:Sprite = new Sprite();
        private var previewSceneNext:Sprite = new Sprite();
        private var previewScenePrevLabel:TextField;
        private var previewSceneNextLabel:TextField;
        private var previewSceneHovered:Sprite;
        private var previewImages:Array = [];
        private var previewSceneIndex:int = 0;
        private var previewHovered:Boolean = false;
        private var previewHeight:Number = 0;
        private var enlargeCallback:Function;
        private var legend:TextField;
        private var selected:Object;
        private var selectedValue:*;
        private var wasDisabled:Boolean;
        private var wasEditing:Boolean;
        private var previousTop:Number = NaN;
        public var editorTop:Number;
        private static const PREVIEW_BAR_HEIGHT:Number = CONFIG::largeText ? 34 : 30;
        private static const SCENE_ARROW_WIDTH:Number = 24;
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
            previewFrame.visible = false;
            previewImage = new SettingPreview(code);
            previewImage.name = "settingSettingPreview";
            previewImage.x = 1; previewImage.y = 1;
            previewImage.mouseEnabled = previewImage.mouseChildren = false;
            previewFrame.addChild(previewImage);
            previewBarLabel = MenuStyle.field(tr("preview.label"), 10, 0, detailWidth - 205, PREVIEW_BAR_HEIGHT, MenuStyle.SMALL_SIZE - 1, MenuPalette.active.muted, true);
            previewFrame.addChild(previewBarLabel);
            previewScenePrev.name = "settingPreviewPrevScene";
            previewScenePrev.buttonMode = true; previewScenePrev.mouseChildren = false; previewScenePrev.visible = false;
            previewScenePrevLabel = MenuStyle.field("<", 0, 0, SCENE_ARROW_WIDTH, PREVIEW_BAR_HEIGHT, MenuStyle.SMALL_SIZE, MenuPalette.active.text, true);
            MenuStyle.align(previewScenePrevLabel, "center");
            previewScenePrev.addChild(previewScenePrevLabel);
            previewScenePrev.addEventListener(MouseEvent.MOUSE_DOWN, prevScenePressed);
            previewScenePrev.addEventListener(MouseEvent.ROLL_OVER, sceneArrowHover);
            previewScenePrev.addEventListener(MouseEvent.ROLL_OUT, sceneArrowHover);
            previewFrame.addChild(previewScenePrev);
            previewSceneNext.name = "settingPreviewNextScene";
            previewSceneNext.buttonMode = true; previewSceneNext.mouseChildren = false; previewSceneNext.visible = false;
            previewSceneNextLabel = MenuStyle.field(">", 0, 0, SCENE_ARROW_WIDTH, PREVIEW_BAR_HEIGHT, MenuStyle.SMALL_SIZE, MenuPalette.active.text, true);
            MenuStyle.align(previewSceneNextLabel, "center");
            previewSceneNext.addChild(previewSceneNextLabel);
            previewSceneNext.addEventListener(MouseEvent.MOUSE_DOWN, nextScenePressed);
            previewSceneNext.addEventListener(MouseEvent.ROLL_OVER, sceneArrowHover);
            previewSceneNext.addEventListener(MouseEvent.ROLL_OUT, sceneArrowHover);
            previewFrame.addChild(previewSceneNext);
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
            paintSceneArrows();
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
        public function get previewScene():int { return previewSceneIndex; }
        public function get previewSceneCount():int { return previewImages.length; }
        public function setPreviewScene(index:int):void
        {
            if (!previewFrame.visible || previewImages.length <= 1) return;
            var next:int = Math.max(0, Math.min(index, previewImages.length - 1));
            if (next == previewSceneIndex) return;
            previewSceneIndex = next;
            MenuStyle.fit(previewBarLabel, previewCaption(selected));
            previewImage.load(previewImages[previewSceneIndex].path, true);
        }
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
            var disabled:Boolean = Boolean(row && row.conditionDisabled);
            if (selected == row && selectedValue === value && wasDisabled == disabled && wasEditing == editing && previousTop == top) return;
            var sameSetting:Boolean = Boolean(selected && row && selected.mod == row.mod && selected.key == row.key);
            var scroll:int = sameSetting && wasDisabled == disabled ? detailHint.scrollV : 1;
            wasDisabled = disabled;
            if (!sameSetting) previewSceneIndex = 0;
            selected = row; selectedValue = value; wasEditing = editing; previousTop = top;
            previewImages = !editing ? SettingPreview.imagesFor(row) : [];
            if (previewImages.length) {
                previewSceneIndex = Math.max(0, Math.min(previewSceneIndex, previewImages.length - 1));
            } else {
                previewSceneIndex = 0;
            }
            var previewUrlPath:String = previewImages.length ? String(previewImages[previewSceneIndex].path) : "";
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
            if (row && row.type == "action" && row.message && !disabled) hint += (hint ? "\n\n" : "") + row.message;
            hint = (row && row.requiresRestart ? tr("menu.restart") + (hint ? "\n\n" : "") : "") + hint;
            if (disabled) hint = (row.disabledHint || tr("home.unavailable")) + (hint ? "\n\n" + hint : "");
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
                var barTop:Number = imageHeight + 1;
                var barTextY:Number = barTop + Math.round((PREVIEW_BAR_HEIGHT - (MenuStyle.SMALL_SIZE + 8)) / 2);
                var multiScene:Boolean = previewImages.length > 1;
                var actionWidth:Number = multiScene ? (CONFIG::largeText ? 104 : 86) : 180;
                previewBarAction.x = MenuStyle.DETAIL_WIDTH - actionWidth - 10;
                previewBarAction.width = actionWidth;
                previewBarAction.y = barTextY;
                MenuStyle.fit(previewBarAction, tr("preview.enlarge"));
                previewScenePrev.visible = previewSceneNext.visible = multiScene;
                if (multiScene) {
                    var arrowTextY:Number = Math.round((PREVIEW_BAR_HEIGHT - (MenuStyle.SMALL_SIZE + 8)) / 2) - 1;
                    previewSceneNext.x = previewBarAction.x - SCENE_ARROW_WIDTH - 8;
                    previewSceneNext.y = barTop + 1;
                    previewSceneNextLabel.y = arrowTextY;
                    previewScenePrev.x = previewSceneNext.x - SCENE_ARROW_WIDTH - 4;
                    previewScenePrev.y = barTop + 1;
                    previewScenePrevLabel.y = arrowTextY;
                    previewBarLabel.width = Math.max(80, previewScenePrev.x - 16);
                    paintSceneArrows();
                } else {
                    previewSceneHovered = null;
                    previewBarLabel.width = MenuStyle.DETAIL_WIDTH - 205;
                }
                previewBarLabel.y = barTextY;
                MenuStyle.fit(previewBarLabel, previewCaption(row));
                paintPreviewFrame();
                previewImage.load(previewUrlPath, sameSetting);
            } else {
                previewFrame.visible = false;
                previewScenePrev.visible = previewSceneNext.visible = false;
                previewSceneHovered = null;
                previewHovered = false;
                previewHeight = 0;
                previewImages = [];
                previewImage.clear();
            }
            // Text editing or a preview image occupies the lower detail column.
            if (!editing && !previewFrame.visible) MenuDecoration.orbit(detailDecoration.graphics, MenuStyle.DETAIL_X,
                contentBottom + 24, MenuStyle.DETAIL_WIDTH, decorationBottom - 16);
        }
        private function previewCaption(row:Object):String
        {
            if (!row) return tr("preview.label");
            var base:String = tr("preview.label");
            if (row.type == "bool" && (row.previewTrue || row.previewFalse)) {
                base = tr(row.value ? "values.on" : "values.off");
            } else if (row.type == "enum" && row.options) {
                for each (var option:Object in row.options) {
                    if (option.value === row.value && option.preview) {
                        base = EnumSetting.text(row, row.value);
                        break;
                    }
                }
            }
            var activeImage:Object = previewImages.length ? previewImages[Math.min(previewSceneIndex, previewImages.length - 1)] : null;
            var sceneLabel:String = activeImage && activeImage.label ? String(activeImage.label) : "";
            if (previewImages.length > 1) {
                var counter:String = (previewSceneIndex + 1) + "/" + previewImages.length;
                if (sceneLabel) return base == tr("preview.label") ? sceneLabel + " (" + counter + ")" : base + "  |  " + sceneLabel + " (" + counter + ")";
                return base + "  |  " + counter;
            }
            if (sceneLabel) return base + "  |  " + sceneLabel;
            return base == tr("preview.label") ? base : tr("preview.label") + "  |  " + base;
        }
        private function paintSceneArrows():void
        {
            if (!previewScenePrev.visible) return;
            var h:Number = PREVIEW_BAR_HEIGHT - 2;
            for each (var pair:Array in [[previewScenePrev, previewScenePrevLabel], [previewSceneNext, previewSceneNextLabel]]) {
                var button:Sprite = pair[0] as Sprite;
                var text:TextField = pair[1] as TextField;
                var hovered:Boolean = previewSceneHovered == button;
                button.graphics.clear();
                button.graphics.beginFill(hovered ? MenuPalette.active.rowHover : MenuPalette.active.row);
                button.graphics.lineStyle(1, hovered ? MenuPalette.active.text : MenuPalette.active.line);
                button.graphics.drawRect(0, 0, SCENE_ARROW_WIDTH, h);
                button.graphics.endFill();
                text.textColor = MenuPalette.active.text;
                MenuStyle.setText(text, text.text);
            }
        }
        private function sceneArrowHover(event:MouseEvent):void
        {
            var next:Sprite = event.type == MouseEvent.ROLL_OVER ? event.currentTarget as Sprite :
                (previewSceneHovered == event.currentTarget ? null : previewSceneHovered);
            if (previewSceneHovered == next) return;
            previewSceneHovered = next;
            paintSceneArrows();
        }
        private function stepPreviewScene(delta:int):void
        {
            if (!previewFrame.visible || previewImages.length <= 1) return;
            previewSceneIndex = (previewSceneIndex + delta + previewImages.length) % previewImages.length;
            MenuStyle.fit(previewBarLabel, previewCaption(selected));
            previewImage.load(previewImages[previewSceneIndex].path, true);
        }
        private function prevScenePressed(event:MouseEvent):void { event.stopPropagation(); stepPreviewScene(-1); }
        private function nextScenePressed(event:MouseEvent):void { event.stopPropagation(); stepPreviewScene(1); }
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
            MenuStyle.setText(previewBarAction, previewBarAction.text);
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
