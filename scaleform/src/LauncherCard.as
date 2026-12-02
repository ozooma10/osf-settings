package
{
    import flash.display.Sprite;
    import flash.events.MouseEvent;
    import flash.text.TextField;

    // Cards show only what identifies an interface; Home's detail card describes the selection.
    public final class LauncherCard extends Sprite
    {
        public var row:Object;
        public var index:int;
        private var cardWidth:Number;
        private var cardHeight:Number;
        private var badge:Badge;
        private var diameter:Number;
        private var tint:uint;
        private var title:TextField;
        private var tag:TextField;
        private var isSelected:Boolean;
        private var isHovered:Boolean;
        private var painted:Boolean;
        private var paintedHover:Boolean;
        private var wasLoading:Boolean;

        public function LauncherCard(data:Object, position:int, width:Number, height:Number)
        {
            row = data; index = position; cardWidth = width; cardHeight = height;
            wasLoading = Boolean(row.loading);
            addEventListener(MouseEvent.ROLL_OVER, hover); addEventListener(MouseEvent.ROLL_OUT, hover);
            name = "launcher_" + position; mouseChildren = false; buttonMode = Boolean(row.editable);
            // Compact cards keep the badge inside their height.
            diameter = Math.min(CONFIG::largeText ? 82 : 70, height - 24);

            badge = new Badge(row.more ? "" : Badge.initials(String(row.title)), diameter);
            badge.x = 20; badge.y = (height - diameter) / 2; addChild(badge);
            var size:Number = MenuStyle.BODY_SIZE;
            var left:Number = badge.x + diameter + 18;
            // Status takes the caption's place without changing the card's layout.
            // A mod page names what an entry leads to; Home names the mod.
            var caption:String = row.more ? "" : !row.editable ? tr("home.unavailable") :
                row.loading ? tr("home.loading") : String(row.caption !== undefined ? row.caption : row.modTitle || "");
            var tagHeight:Number = caption ? MenuStyle.SMALL_SIZE + 13 : 0;
            title = field(String(row.title), left, 0, Math.min(size * 2 + 12, height - 28 - tagHeight), size);
            title.height = title.textHeight + 4;
            title.y = (height - title.height - (caption ? tagHeight + 4 : 0)) / 2;
            if (caption) tag = field(caption, left, title.y + title.height + 4, tagHeight, MenuStyle.SMALL_SIZE + 1);
            applyPalette();
        }
        // Keep clips and listeners when only the backing snapshot changed.
        public function reuse(data:Object, position:int, width:Number, height:Number):Boolean
        {
            if (cardWidth != width || cardHeight != height || row.mod != data.mod || row.key != data.key ||
                row.title != data.title || row.modTitle != data.modTitle || row.caption != data.caption || row.editable != data.editable ||
                row.more != data.more || wasLoading != Boolean(data.loading)) return false;
            row = data; index = position; name = "launcher_" + position;
            return true;
        }
        private function field(value:String, left:Number, y:Number, height:Number, size:Number):TextField
        {
            var text:TextField = MenuStyle.field(value, left, y, cardWidth - left - 46, height, size);
            text.wordWrap = text.multiline = true;
            // Truncate at a fixed readable size; the detail card shows the full title.
            MenuStyle.fit(text, value, height - 4);
            addChild(text); return text;
        }
        public function applyPalette():void
        {
            tint = row.more ? MenuPalette.active.accent : Badge.color(row.mod + "/" + row.key);
            painted = false; select(isSelected);
        }
        private function hover(event:MouseEvent):void { isHovered = event.type == MouseEvent.ROLL_OVER; select(isSelected); }
        public function select(selected:Boolean):void
        {
            if (painted && isSelected == selected && paintedHover == isHovered) return;
            painted = true; paintedHover = isHovered;
            isSelected = selected;
            graphics.clear();
            graphics.lineStyle(1, selected ? MenuPalette.active.selectionFill : isHovered ? MenuPalette.active.line : MenuPalette.active.panelBorder);
            graphics.beginFill(selected ? MenuPalette.active.selectionFill : isHovered ? MenuPalette.active.panelHover : MenuPalette.active.panel);
            graphics.drawRect(0, 0, cardWidth, cardHeight); graphics.endFill();
            var accent:uint = selected ? MenuPalette.active.selectionText : row.editable ? tint : MenuPalette.active.line;
            graphics.lineStyle(2, accent, 0.65);
            graphics.moveTo(24, 1); graphics.lineTo(1, 1); graphics.lineTo(1, 24);
            graphics.lineStyle(2, selected ? MenuPalette.active.selectionText : row.editable ? MenuPalette.active.text : MenuPalette.active.line);
            graphics.moveTo(cardWidth - 30, cardHeight / 2 - 8);
            graphics.lineTo(cardWidth - 22, cardHeight / 2); graphics.lineTo(cardWidth - 30, cardHeight / 2 + 8);
            graphics.lineStyle();
            badge.paint(accent);
            if (row.more) {
                graphics.beginFill(accent);
                for (var i:int = 0; i < 4; ++i)
                    graphics.drawRect(badge.x + diameter / 2 - 10 + i % 2 * 12, cardHeight / 2 - 10 + int(i / 2) * 12, 8, 8);
                graphics.endFill();
            }
            title.textColor = selected ? MenuPalette.active.selectionText : row.editable ? MenuPalette.active.text : MenuPalette.active.muted;
            if (tag) tag.textColor = selected ? MenuPalette.active.selectionMuted : row.loading && row.editable ? MenuPalette.active.accent : MenuPalette.active.muted;
        }
    }
}
