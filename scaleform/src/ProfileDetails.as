package
{
    import flash.display.Sprite;
    import flash.events.MouseEvent;
    import flash.text.TextField;
    import flash.text.TextFormat;

    // Right-hand detail card for the top-level Profiles page.
    public final class ProfileDetails extends Sprite
    {
        private static const WIDTH:Number = MenuStyle.DETAIL_WIDTH;
        private static const BOTTOM:Number = MenuStyle.LIST_BOTTOM;
        private static const PAD:Number = 22;
        private static const BADGE:Number = CONFIG::largeText ? 64 : 56;
        private static const BUTTON_HEIGHT:Number = CONFIG::largeText ? 54 : 46;
        private static const BUTTON_GAP:Number = 12;
        private var content:Sprite = new Sprite();
        private var signature:String = "";
        private var selected:Object;
        private var onSaveNew:Function;
        private var onLoad:Function;
        private var onUpdate:Function;
        private var onDelete:Function;
        public var editorTop:Number = MenuStyle.LIST_TOP;

        public function ProfileDetails(saveNew:Function, load:Function, update:Function, remove:Function)
        {
            onSaveNew = saveNew; onLoad = load; onUpdate = update; onDelete = remove;
            name = "profileDetails"; x = MenuStyle.DETAIL_X; addChild(content);
        }

        public function applyPalette():void { signature = null; }

        public function show(row:Object, top:Number, editing:Boolean, gameplayPublished:Boolean, liveMods:int, liveGameplay:int):void
        {
            var next:String = row ? [top, editing, gameplayPublished, liveMods, liveGameplay,
                row.type, row.id || "", row.name || "", row.updatedAt || "",
                row.modCount || 0, row.settingCount || 0, row.gameplayCount || 0].join("|") : "";
            if (next == signature) return;
            signature = next; selected = row;
            while (content.numChildren) content.removeChildAt(0);
            graphics.clear();
            if (!row) return;

            y = top;
            var height:Number = BOTTOM - top;
            graphics.lineStyle(1, MenuPalette.active.panelBorder); graphics.beginFill(MenuPalette.active.panel);
            graphics.drawRect(0, 0, WIDTH, height); graphics.endFill();
            MenuDecoration.corners(graphics, 4, 4, WIDTH - 8, height - 8);

            var isNew:Boolean = row.type == "profileNew";
            var badgeText:String = isNew ? "+" : Badge.initials(String(row.name || row.title || ""));
            var badgeTint:uint = isNew ? MenuPalette.active.accent : Badge.color("profile/" + String(row.id || ""));
            var badge:Badge = new Badge(badgeText, BADGE); badge.paint(badgeTint);
            badge.x = PAD; badge.y = PAD; content.addChild(badge);

            var titleText:String = isNew ? tr("profiles.newTitle") : String(row.name || row.title || "");
            var title:TextField = text(titleText, PAD + BADGE + 18, PAD, WIDTH - PAD * 2 - BADGE - 18,
                MenuStyle.DETAIL_TITLE_SIZE, MenuPalette.active.text, false, 2);
            title.y = PAD + Math.max(0, (BADGE - title.height) / 2);
            var cursor:Number = Math.max(PAD + BADGE, title.y + title.height) + 16;

            if (!isNew && row.updatedAt) {
                var formatted:String = formatTimestamp(String(row.updatedAt));
                cursor = text(tr("profiles.updated", {time:formatted}), PAD, cursor, WIDTH - PAD * 2,
                    MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true, 1).y + 28;
            }

            var chips:Array = [];
            if (isNew) {
                if (liveMods > 0) chips.push(liveMods == 1 ? tr("profiles.modCount") : tr("profiles.modCounts", {count:liveMods}));
                if (gameplayPublished && liveGameplay > 0) chips.push(liveGameplay == 1 ? tr("profiles.gameplayCount") : tr("profiles.gameplayCounts", {count:liveGameplay}));
            } else {
                var modsCount:int = int(row.modCount);
                var settingsCount:int = int(row.settingCount);
                var gameplayCount:int = int(row.gameplayCount);
                if (modsCount > 0) chips.push(modsCount == 1 ? tr("profiles.modCount") : tr("profiles.modCounts", {count:modsCount}));
                if (settingsCount > 0) chips.push(settingsCount == 1 ? tr("summary.setting") : tr("summary.settings", {count:settingsCount}));
                if (gameplayCount > 0) chips.push(gameplayCount == 1 ? tr("profiles.gameplayCount") : tr("profiles.gameplayCounts", {count:gameplayCount}));
            }

            var description:String = isNew ? tr("profiles.newDescription") : tr("profiles.description");
            var body:TextField = text(description, PAD, cursor, WIDTH - PAD * 2, MenuStyle.DETAIL_BODY_SIZE,
                MenuPalette.active.muted, false, 0, 140);
            cursor = body.y + body.height + 12;

            var note:String = isNew && !gameplayPublished ? tr("profiles.newMainMenuNote") :
                !isNew && !gameplayPublished && int(row.gameplayCount) > 0 ? tr("profiles.loadMainMenuNote") : "";
            if (note) {
                var noteField:TextField = text(note, PAD, cursor, WIDTH - PAD * 2, MenuStyle.SMALL_SIZE + 1,
                    MenuPalette.active.accent, false, 0, 100);
                cursor = noteField.y + noteField.height + 12;
            }

            if (chips.length) {
                var chipX:Number = PAD, chipY:Number = cursor;
                var measure:TextField = MenuStyle.field("", 0, 0, WIDTH - PAD * 2 - 20, 40,
                    MenuStyle.SMALL_SIZE - 1, MenuPalette.active.muted, true);
                for each (var chip:String in chips) {
                    MenuStyle.fit(measure, chip);
                    var chipWidth:Number = Math.min(WIDTH - PAD * 2, measure.textWidth + 28);
                    if (chipX > PAD && chipX + chipWidth > WIDTH - PAD) { chipX = PAD; chipY += 38; }
                    tag(chip, chipX, chipY, chipWidth);
                    chipX += chipWidth + 10;
                }
                cursor = chipY + 46;
            }

            editorTop = top + cursor + 6;
            if (editing) return;

            graphics.lineStyle(1, MenuPalette.active.panelBorder);
            graphics.moveTo(PAD, cursor); graphics.lineTo(WIDTH - PAD, cursor);
            graphics.lineStyle();
            cursor += 18;

            if (isNew) {
                actionButton("profileSaveNew", tr("profiles.newButton"), cursor, true, function():void { onSaveNew(); });
                cursor += BUTTON_HEIGHT + BUTTON_GAP;
            } else {
                var target:Object = row;
                actionButton("profileLoad", tr("profiles.loadButton"), cursor, true, function():void { onLoad(target); });
                cursor += BUTTON_HEIGHT + BUTTON_GAP;
                actionButton("profileUpdate", tr("profiles.updateButton"), cursor, false, function():void { onUpdate(target); });
                cursor += BUTTON_HEIGHT + BUTTON_GAP;
                actionButton("profileDelete", tr("profiles.deleteButton"), cursor, false, function():void { onDelete(target); });
                cursor += BUTTON_HEIGHT + BUTTON_GAP;
            }
            MenuDecoration.orbit(graphics, PAD, cursor + 16, WIDTH - PAD * 2, height - PAD);
        }

        private static function formatTimestamp(raw:String):String
        {
            // "2026-12-07T22:35:00Z" -> "2026-12-07 22:35 UTC"
            if (raw.length >= 16 && raw.charAt(10) == "T") {
                return raw.substr(0, 10) + " " + raw.substr(11, 5) + " UTC";
            }
            return raw;
        }

        private function actionButton(buttonName:String, labelText:String, top:Number, primary:Boolean, callback:Function):void
        {
            var button:Sprite = new Sprite();
            button.name = buttonName; button.x = PAD; button.y = top;
            button.buttonMode = true; button.mouseChildren = false;
            var width:Number = WIDTH - PAD * 2;
            var label:TextField = MenuStyle.field("", 16, 0, width - 32, BUTTON_HEIGHT, MenuStyle.VALUE_SIZE + 1,
                primary ? MenuPalette.active.selectionText : MenuPalette.active.text, true);
            MenuStyle.align(label, "center");
            MenuStyle.fit(label, labelText);
            label.y = (BUTTON_HEIGHT - (MenuStyle.VALUE_SIZE + 1)) / 2 - 3;
            button.addChild(label);
            var paint:Function = function(hovered:Boolean):void {
                button.graphics.clear();
                if (primary) {
                    button.graphics.beginFill(hovered ? MenuPalette.active.text : MenuPalette.active.selectionFill);
                    button.graphics.drawRect(0, 0, width, BUTTON_HEIGHT);
                    button.graphics.endFill();
                    label.textColor = MenuPalette.active.selectionText;
                } else {
                    button.graphics.beginFill(MenuPalette.active.text, hovered ? 0.14 : 0.04);
                    button.graphics.lineStyle(1, hovered ? MenuPalette.active.text : MenuPalette.active.line);
                    button.graphics.drawRect(0, 0, width, BUTTON_HEIGHT);
                    button.graphics.lineStyle(); button.graphics.endFill();
                    label.textColor = MenuPalette.active.text;
                }
                MenuStyle.setText(label, label.text);
            };
            paint(false);
            button.addEventListener(MouseEvent.ROLL_OVER, function(event:MouseEvent):void { paint(true); });
            button.addEventListener(MouseEvent.ROLL_OUT, function(event:MouseEvent):void { paint(false); });
            // Act on press: GFx can drop the final click.
            button.addEventListener(MouseEvent.MOUSE_DOWN, function(event:MouseEvent):void { event.stopPropagation(); callback(); });
            content.addChild(button);
        }

        private function text(value:String, left:Number, top:Number, width:Number, size:Number, color:uint,
                              label:Boolean, lines:int, maxHeight:Number = 0):TextField
        {
            var field:TextField = MenuStyle.field("", left, top, width, 40, size, color, label);
            field.multiline = field.wordWrap = lines != 1;
            var format:TextFormat = field.defaultTextFormat; format.leading = label ? 2 : 8;
            field.defaultTextFormat = format;
            var limit:Number = lines > 1 ? lines * (size * 1.2 + 8) : maxHeight;
            if (lines == 1 || limit) MenuStyle.fit(field, value, limit); else MenuStyle.setText(field, value);
            field.height = field.textHeight + 8; content.addChild(field);
            return field;
        }

        private function tag(value:String, left:Number, top:Number, width:Number):void
        {
            var label:TextField = text(value, left + 10, top + 3, width - 20, MenuStyle.SMALL_SIZE - 1, MenuPalette.active.muted, true, 1);
            label.width = Math.min(width - 20, label.textWidth + 8);
            graphics.lineStyle(1, MenuPalette.active.line); graphics.drawRect(left, top, label.width + 18, 28); graphics.lineStyle();
        }
    }
}
