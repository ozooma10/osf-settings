package
{
    // Review fixtures in the host only. All three run against the same menu SWF.
    public final class PreviewPalettes
    {
        public static function make(type:Class, name:String):Object
        {
            return Object(type).fromColors(colors(name));
        }
        public static function colors(name:String):Object
        {
            var p:Object = {};
            if (name == "default") return p;
            if (name == "solar") {
                p.background = 0x10180F;
                p.ink = 0x12190F;
                p.text = 0xF9EECF;
                p.muted = 0xBDCA9E;
                p.selectionFill = 0xFFD258;
                p.selectionText = 0x211B0A;
                p.selectionMuted = 0x494020;
                p.row = 0x293523;
                p.rowHover = 0x39472C;
                p.sidebar = 0x182117;
                p.sidebarBorder = 0x34442C;
                p.panel = 0x1C281B;
                p.panelHover = 0x2D3C26;
                p.panelBorder = 0x566247;
                p.line = 0x798367;
                p.sectionRule = 0x4C5C43;
                p.keycapBorder = 0x9BA884;
                p.orbitLine = 0x505F3F;
                p.arrow = 0xC1D09B;
                p.selectionArrow = 0x50441F;
                p.accent = 0xF5A14B;
                p.selectionAccent = 0x824414;
                p.reserved = 0x849172;
                p.issueError = 0xFF9774;
                p.issueWarning = 0xFFD064;
                p.warningPressed = 0xE4A63F;
                p.ornamentGold = 0xF4C54E;
                p.ornamentBlue = 0xA5C875;
                p.ornamentRed = 0xF09340;
                p.moreBadge = 0xB1D783;
                p.badges = [0xFFD767, 0xAECE79, 0xF8A15D, 0xE5B675, 0xC9DC88, 0xE79979];
            } else if (name == "light") {
                p.background = 0xF5F4EB;
                p.nativeBacking = 0x263B44;
                p.ink = 0xF7F5EB;
                p.text = 0x182D35;
                p.muted = 0x425F69;
                p.selectionFill = 0x214F60;
                p.selectionText = 0xFFFFF5;
                p.selectionMuted = 0xD2E5EC;
                p.row = 0xDDE6E4;
                p.rowHover = 0xC5DAD9;
                p.sidebar = 0xE3EAE4;
                p.sidebarBorder = 0xB4C7C5;
                p.panel = 0xFCFBF6;
                p.panelHover = 0xD2E1DD;
                p.panelBorder = 0x9DB3B5;
                p.line = 0x79939A;
                p.sectionRule = 0xA4B9B8;
                p.keycapBorder = 0x657F86;
                p.orbitLine = 0x95ABA9;
                p.arrow = 0x3F606B;
                p.selectionArrow = 0xD0E6ED;
                p.accent = 0x874911;
                p.selectionAccent = 0xFFD594;
                p.reserved = 0x566F75;
                p.issueError = 0xA12B39;
                p.issueWarning = 0x805200;
                p.warningPressed = 0x6F4700;
                p.ornamentGold = 0x926434;
                p.ornamentBlue = 0x547D92;
                p.ornamentRed = 0x99585B;
                p.moreBadge = 0x316A71;
                p.modalShade = 0x1B3036;
                p.badges = [0x654B7E, 0x285B79, 0x44632D, 0x82445C, 0x85501E, 0x474F81];
            } else throw new ArgumentError("Unknown preview palette: " + name);
            return p;
        }
    }
}
