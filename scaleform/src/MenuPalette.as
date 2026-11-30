package
{
    import flash.geom.ColorTransform;

    // Renderer colors. A fresh instance reproduces the original authored menu.
    // These fields are internal drawing roles, not a theme-file schema.
    public final class MenuPalette
    {
        public static var active:MenuPalette = new MenuPalette();

        public function MenuPalette() {}

        public static function fromColors(colors:Object):MenuPalette
        {
            var result:MenuPalette = new MenuPalette();
            for (var role:String in colors) {
                if (role == "selectionAccent") result.selectionAccentOverride = colors[role];
                else result[role] = colors[role];
            }
            return result;
        }

        // -1 preserves the game's gradient. Black is a valid explicit replacement.
        public var background:int = -1;
        public var nativeBacking:int = -1;
        public var ink:uint = 0x08151C;
        public var text:uint = 0xF1F2EC;
        public var muted:uint = 0xAABCC6;
        public var selectionFill:uint = 0xF1F2EC;
        public var selectionText:uint = 0x08151C;
        public var selectionMuted:uint = 0x3D4F58;
        public var row:uint = 0x24363F;
        public var rowHover:uint = 0x344B56;
        public var sidebar:uint = 0x0A1920;
        public var sidebarBorder:uint = 0x1F323B;
        public var panel:uint = 0x0E1B23;
        public var panelHover:uint = 0x182A33;
        public var panelBorder:uint = 0x34424B;
        public var line:uint = 0x52646D;
        public var sectionRule:uint = 0x33454E;
        public var keycapBorder:uint = 0x7D8F98;
        public var orbitLine:uint = 0x2F424B;
        public var arrow:uint = 0xA0B0B8;
        public var selectionArrow:uint = 0x52636C;
        public var accent:uint = 0xDE9D65;
        public var selectionAccentOverride:int = -1;
        public function get selectionAccent():uint { return selectionAccentOverride < 0 ? accent : uint(selectionAccentOverride); }
        public var reserved:uint = 0x52646D;
        public var issueError:uint = 0xF07865;
        public var issueWarning:uint = 0xE7B566;
        public var warningPressed:uint = 0xC49145;
        public var ornamentGold:uint = 0xD6B77D;
        public var ornamentBlue:uint = 0x719EB5;
        public var ornamentRed:uint = 0xC65C45;
        public var moreBadge:uint = 0x9DC4D6;
        public var modalShade:uint = 0x000000;
        public var badges:Array = [0xB39BCF, 0x8DB8CD, 0xA1BD7D, 0xCE99B2, 0xD4AB72, 0xA3A8DC];
        public var feedbackOverride:int = -1;
        public function get feedbackError():uint { return feedbackOverride < 0 ? accent : uint(feedbackOverride); }

        // Map the scrollbar's dark/light artwork to the theme endpoints without flattening its thumb.
        public function scrollTint():ColorTransform
        {
            if (background < 0) return new ColorTransform();
            var r:int = row >> 16, g:int = (row >> 8) & 255, b:int = row & 255;
            return new ColorTransform(((text >> 16) - r) / 255, (((text >> 8) & 255) - g) / 255,
                ((text & 255) - b) / 255, 1, r, g, b);
        }

        public function controlTint(selected:Boolean):ColorTransform
        {
            if (!selected && text == 0xF1F2EC) return new ColorTransform();
            var color:uint = selected ? selectionText : text;
            return new ColorTransform(0, 0, 0, 1, color >> 16, (color >> 8) & 255, color & 255);
        }
    }
}
