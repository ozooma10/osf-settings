package
{
    import flash.display.Shape;
    import flash.display.Sprite;
    import flash.text.TextField;
    import flash.text.TextFormat;
    import flash.utils.getTimer;

    // Selection, scrolling and activation belong to the vanilla scrolling list.
    // This clip only presents its entry in the menu's two-column layout.
    public final class SettingsRow extends Sprite
    {
        private var title:TextField;
        private var value:TextField;
        private var source:TextField;
        private var heading:TextField;
        // A running action sweeps a segment along this track; animate() redraws only the segment.
        private var progress:Shape;
        private var running:Boolean;
        private var trackX:Number, trackY:Number, trackWidth:Number, sweepColor:uint;

        public function SettingsRow()
        {
            mouseEnabled = false; mouseChildren = false;
            title = MenuStyle.field("", 16, 0, 650, MenuStyle.BODY_SIZE + 14, MenuStyle.BODY_SIZE);
            value = MenuStyle.field("", 0, 0, 150, MenuStyle.BODY_SIZE + 14, MenuStyle.VALUE_SIZE, MenuPalette.active.text, true);
            MenuStyle.align(value, "center"); addChild(title); addChild(value);
            source = MenuStyle.field("", 16, 0, 510, MenuStyle.SMALL_SIZE + 10, MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true); addChild(source);
            heading = MenuStyle.field("", 16, 0, 600, MenuStyle.SMALL_SIZE + 12, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.muted, true); addChild(heading);
            progress = new Shape(); addChild(progress);
        }
        CONFIG::testHarness { public function get testValueText():String { return visible && value.visible ? value.text : ""; } }
        // Columns are anchored to the list's right edge so they follow LIST_WIDTH.
        public function update(row:Object, selected:Boolean, modList:Boolean, rowHeight:Number, hovered:Boolean = false):void
        {
            var rowWidth:Number = MenuStyle.LIST_WIDTH;
            var section:Boolean = row.type == "section";
            var changed:Boolean = !modList && !section && row.defaultKnown !== false && row.type != "hotkey" && row.type != "action" && row.value != row.defaultValue;
            var slider:Boolean = !modList && NumericSetting.isSlider(row);
            var action:Boolean = (!modList && row.type == "action") || row.type == "profileNew";
            var profile:Boolean = row.type == "profile";
            var displayValue:String = section ? "" : action ? actionText(row) : (modList || profile) ? String(row.summary) : row.type == "enum" ? EnumSetting.text(row, row.value) : NumericSetting.text(row, row.value);
            heading.textColor = MenuPalette.active.muted;
            graphics.clear();
            progress.graphics.clear(); running = false;
            heading.visible = section;
            title.visible = value.visible = !section;
            if (section) {
                // Headers split a folded tab; the menu keeps selection off them.
                source.visible = false;
                heading.width = rowWidth - heading.x; MenuStyle.fit(heading, String(row.title).toUpperCase());
                heading.width = Math.min(rowWidth - heading.x, heading.textWidth + 8);
                heading.y = rowHeight - heading.height - 2;
                var rule:Number = heading.y + heading.height / 2 + 1;
                graphics.lineStyle(1, MenuPalette.active.panelBorder); graphics.moveTo(heading.x + heading.width + 12, rule); graphics.lineTo(rowWidth, rule);
                graphics.lineStyle(); return;
            }
            var lineTop:Number = (rowHeight - MenuStyle.BODY_SIZE) / 2 - 3;
            source.visible = Boolean(row.keybindings);
            title.y = row.keybindings ? 4 : lineTop;
            if (row.keybindings) {
                // Orange matches the keyboard's mod-owned key marker.
                source.y = rowHeight - MenuStyle.SMALL_SIZE - 13;
                source.textColor = selected ? MenuPalette.active.selectionText : row.reserved ? MenuPalette.active.reserved : row.mod ? MenuPalette.active.accent : MenuPalette.active.muted;
                source.width = MenuStyle.CONTROL_X - 70;
                MenuStyle.fit(source,row.sourceLine || row.source);
            }
            value.visible = !row.capturing && row.type != "hotkey" && !row.slots;
            var color:uint = row.conditionDisabled ? (selected ? MenuPalette.active.selectionMuted : MenuPalette.active.muted) :
                selected ? MenuPalette.active.selectionText : MenuPalette.active.text;
            graphics.beginFill(selected ? MenuPalette.active.selectionFill : hovered ? MenuPalette.active.rowHover : MenuPalette.active.row);
            graphics.drawRect(0, 0, rowWidth, rowHeight); graphics.endFill();
            title.textColor = color; value.textColor = modList ? (selected ? MenuPalette.active.selectionMuted : MenuPalette.active.muted) : color;
            title.width = action ? MenuStyle.CONTROL_X - 70 : modList ? rowWidth - 576 : MenuStyle.CONTROL_X - 70;
            // Mod rows summarize what each mod adds, right-aligned before the chevron.
            var format:TextFormat = value.defaultTextFormat; format.align = action ? "left" : modList ? "right" : "center";
            format.size = action ? MenuStyle.VALUE_SIZE : modList ? MenuStyle.SMALL_SIZE + 1 : MenuStyle.VALUE_SIZE; value.defaultTextFormat = format;
            value.x = action ? MenuStyle.CONTROL_X + MenuStyle.VALUE_INSET : modList ? rowWidth - (profile ? 526 : 546) : MenuStyle.CONTROL_X +
                (slider ? MenuStyle.CONTROL_WIDTH - MenuStyle.SLIDER_VALUE_WIDTH : MenuStyle.VALUE_INSET);
            value.y = (rowHeight - Number(format.size)) / 2 - 3;
            value.width = action ? MenuStyle.VALUE_WIDTH : modList ? 500 : slider ? MenuStyle.SLIDER_VALUE_WIDTH : MenuStyle.VALUE_WIDTH;
            MenuStyle.fit(title, String(row.title));
            var center:Number = rowHeight / 2;
            if (action) { drawAction(row, displayValue, selected, hovered, rowHeight); return; }
            MenuStyle.fit(value, displayValue);
            graphics.lineStyle(2, selected ? MenuPalette.active.selectionMuted : MenuPalette.active.muted);
            if (!modList && row.type == "bool" && !row.conditionDisabled) {
                var leftArrow:Number = MenuStyle.CONTROL_X + 22;
                var rightArrow:Number = MenuStyle.CONTROL_X + MenuStyle.CONTROL_WIDTH - 22;
                graphics.moveTo(leftArrow + 2, center - 5); graphics.lineTo(leftArrow - 2, center); graphics.lineTo(leftArrow + 2, center + 5);
                graphics.moveTo(rightArrow - 2, center - 5); graphics.lineTo(rightArrow + 2, center); graphics.lineTo(rightArrow - 2, center + 5);
            }
            if (modList && !profile) { graphics.moveTo(rowWidth - 27, center - 5); graphics.lineTo(rowWidth - 23, center); graphics.lineTo(rowWidth - 27, center + 5); }
            graphics.lineStyle();
            if (changed && !row.slots) MenuStyle.diamond(graphics, Math.min(title.x + title.textWidth + 18, MenuStyle.CONTROL_X - 32),
                center, selected ? MenuPalette.active.selectionAccent : MenuPalette.active.accent);
        }
        // Advances a running action's sweep; the list calls this every frame.
        public function animate():void
        {
            if (!running) return;
            var segment:Number = trackWidth * 0.3;
            var start:Number = trackX - segment + (getTimer() % 1400) / 1400 * (trackWidth + segment);
            var left:Number = Math.max(trackX, start), right:Number = Math.min(trackX + trackWidth, start + segment);
            progress.graphics.clear();
            if (right <= left) return;
            progress.graphics.beginFill(sweepColor); progress.graphics.drawRect(left, trackY, right - left, 3); progress.graphics.endFill();
        }
        // The button names what pressing does; status words replace it only while it can't be pressed.
        private static function actionText(row:Object):String
        {
            var status:String = row.actionStatus || "ready";
            return status == "running" || status == "unavailable" ? String(row.actionState) : String(row.button || row.actionState);
        }
        private function drawAction(row:Object, label:String, selected:Boolean, hovered:Boolean, rowHeight:Number):void
        {
            var palette:MenuPalette = MenuPalette.active;
            var status:String = row.actionStatus || "ready";
            var pressable:Boolean = !row.conditionDisabled && status != "running" && status != "unavailable";
            var center:Number = rowHeight / 2;
            var padding:Number = 20;
            var iconHeight:Number = Math.round(MenuStyle.VALUE_SIZE * 0.65);
            var iconSpace:Number = pressable ? Math.round(iconHeight * 0.85) + 10 : 0;
            value.width = MenuStyle.ACTION_BUTTON_MAX - 2 * padding - iconSpace;
            MenuStyle.fit(value, label);
            var content:Number = iconSpace + value.textWidth + 4;
            var width:Number = Math.max(MenuStyle.ACTION_BUTTON_MIN, Math.min(MenuStyle.ACTION_BUTTON_MAX, content + 2 * padding));
            var height:Number = Math.round(rowHeight * 0.7);
            var left:Number = MenuStyle.CONTROL_X + Math.round((MenuStyle.CONTROL_WIDTH - width) / 2);
            var top:Number = Math.round((rowHeight - height) / 2);
            // Selection inverts a pressable button so the accept key's target is unmistakable.
            var filled:Boolean = selected && pressable;
            var frame:uint = !pressable ? (selected ? palette.selectionMuted : palette.line) :
                selected ? palette.selectionText : hovered ? palette.text : palette.muted;
            var ink:uint = filled ? palette.selectionFill : !pressable ? (selected ? palette.selectionMuted : palette.muted) :
                selected ? palette.selectionText : palette.text;
            if (filled) {
                graphics.beginFill(palette.selectionText); graphics.drawRect(left, top, width, height); graphics.endFill();
            } else {
                graphics.lineStyle(2, frame, 1, true); graphics.drawRect(left + 1, top + 1, width - 2, height - 2); graphics.lineStyle();
            }
            value.textColor = ink;
            MenuStyle.setText(value, value.text);
            var x:Number = left + Math.round((width - content) / 2);
            if (pressable) {
                var half:Number = iconHeight / 2;
                graphics.beginFill(ink);
                graphics.moveTo(x, center - half); graphics.lineTo(x + iconHeight * 0.85, center); graphics.lineTo(x, center + half); graphics.lineTo(x, center - half);
                graphics.endFill();
            }
            value.x = x + iconSpace - 2;
            if (status == "running") {
                trackX = left + 10; trackWidth = width - 20; trackY = top + height - 8;
                sweepColor = selected ? palette.selectionText : palette.text;
                graphics.beginFill(sweepColor, 0.2); graphics.drawRect(trackX, trackY, trackWidth, 3); graphics.endFill();
                running = true; animate();
            }
            // The last result sits beside the button, which still offers to run again.
            var mark:Number = left + width + 18, size:Number = iconHeight / 2;
            if (status == "succeeded") {
                graphics.lineStyle(2, selected ? palette.selectionText : palette.text);
                graphics.moveTo(mark - size, center); graphics.lineTo(mark - size * 0.3, center + size * 0.7); graphics.lineTo(mark + size, center - size * 0.7);
                graphics.lineStyle();
            } else if (status == "failed") {
                graphics.lineStyle(2, palette.issueError);
                graphics.moveTo(mark - size * 0.8, center - size * 0.8); graphics.lineTo(mark + size * 0.8, center + size * 0.8);
                graphics.moveTo(mark + size * 0.8, center - size * 0.8); graphics.lineTo(mark - size * 0.8, center + size * 0.8);
                graphics.lineStyle();
            }
        }
    }
}
