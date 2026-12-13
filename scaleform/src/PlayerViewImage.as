package
{
    import flash.display.Sprite;
    import flash.utils.getTimer;

    // A tile keeps its loader across unrelated panel updates and hover changes.
    public final class PlayerViewImage extends Sprite
    {
        private var image:SettingPreview = new SettingPreview(null,null,true);
        private var source:String = "";
        private var command:int;
        private var started:int;

        public function PlayerViewImage(parentClip:Sprite, left:Number, top:Number, size:Number)
        {
            mouseEnabled = mouseChildren = false;
            x = left; y = top;
            image.resize(size,size);
            addChild(image);
            parentClip.addChild(this);
        }

        public function show(item:Object):void
        {
            var path:String = item && item.image ? String(item.image) : "";
            command = item ? item.command : 0;
            if (path == source) return;
            source = path;
            started = getTimer();
            image.load(path);
        }

        public function get loaded():Boolean { return !source || image.state == "loaded"; }
        public function get failed():int
        {
            return !loaded && (image.state == "error" || getTimer()-started > 3000) ? command : 0;
        }
    }
}
