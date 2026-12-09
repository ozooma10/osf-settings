package
{
    import flash.display.Bitmap;
    import flash.display.Loader;
    import flash.display.Sprite;
    import flash.events.Event;
    import flash.events.IOErrorEvent;
    import flash.events.SecurityErrorEvent;
    import flash.geom.Rectangle;
    import flash.net.URLRequest;
    import flash.text.TextField;

    // Loads validated Data-relative .dds textures via Scaleform's direct file path
    // (BSScaleformFileOpener + DDS::FileReader) and renders them letterboxed.
    public final class SettingPreview extends Sprite
    {
        private var bridge:Object;
        private var boxWidth:Number = 0;
        private var boxHeight:Number = 0;
        private var currentPath:String = "";
        private var loadState:String = "empty";
        private var activeLoader:Loader;
        private var activeBitmap:Bitmap;
        private var pendingLoader:Loader;
        private var pendingPath:String = "";
        private var viewport:Sprite = new Sprite();
        private var message:TextField;
        private var stateChanged:Function;

        public function SettingPreview(code:Object = null, onStateChanged:Function = null)
        {
            bridge = code;
            stateChanged = onStateChanged;
            mouseChildren = false;
            viewport.mouseEnabled = viewport.mouseChildren = false;
            addChild(viewport);
            message = MenuStyle.field("", 16, 0, 200, MenuStyle.SMALL_SIZE + 14, MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true);
            MenuStyle.align(message, "center");
            message.multiline = message.wordWrap = true;
            message.visible = false;
            addChild(message);
        }

        public static function pathFor(row:Object):String
        {
            if (!row) return "";
            if (row.type == "bool") {
                var boolPath:String = row.value ? String(row.previewTrue || "") : String(row.previewFalse || "");
                if (boolPath) return boolPath;
            } else if (row.type == "enum" && row.options) {
                for each (var option:Object in row.options) {
                    if (option.value === row.value && option.preview) return String(option.preview);
                }
            }
            return row.preview ? String(row.preview) : "";
        }

        public static function hasPreview(row:Object):Boolean
        {
            return pathFor(row).length > 0;
        }

        public static function choicesFor(row:Object):Array
        {
            var result:Array = [];
            if (!row) return result;
            var fallback:String = row.preview ? String(row.preview) : "";
            if (row.type == "bool") {
                var offPath:String = String(row.previewFalse || fallback);
                var onPath:String = String(row.previewTrue || fallback);
                if (row.previewFalse || row.previewTrue) {
                    if (offPath) result.push({value:false, label:tr("values.off"), path:offPath, isDefault:row.defaultValue === false});
                    if (onPath) result.push({value:true, label:tr("values.on"), path:onPath, isDefault:row.defaultValue === true});
                    return result;
                }
            } else if (row.type == "enum" && row.options) {
                var labels:Array = EnumSetting.labels(row);
                var hasAnyOptionPreview:Boolean = false;
                for each (var check:Object in row.options) if (check.preview) { hasAnyOptionPreview = true; break; }
                if (hasAnyOptionPreview) {
                    for (var i:int = 0; i < row.options.length; ++i) {
                        var option:Object = row.options[i];
                        var optionPath:String = String(option.preview || fallback);
                        if (optionPath) result.push({value:option.value, label:String(labels[i]), path:optionPath, isDefault:option.value === row.defaultValue});
                    }
                    return result;
                }
            }
            if (fallback) {
                var label:String = row.type == "bool" ? tr(row.value ? "values.on" : "values.off") :
                    row.type == "enum" ? EnumSetting.text(row, row.value) : NumericSetting.text(row, row.value);
                result.push({value:row.value, label:label, path:fallback, isDefault:false});
            }
            return result;
        }

        // Convert a validated Data-relative path (e.g. "textures/mod/a.dds") to a URL relative
        // to Interface/OSFSettingsMenu.swf so BSScaleformFileOpener resolves loose and BA2 files.
        public static function urlFor(path:String, code:Object = null):String
        {
            if (!path) return "";
            CONFIG::preview {
                if (code && code.previewImageUrl) return String(code.previewImageUrl(path));
            }
            var normalized:String = path.split("\\").join("/");
            var lower:String = normalized.toLowerCase();
            if (lower.indexOf("interface/") == 0) return normalized.substr(10);
            return "../" + normalized;
        }

        public function get state():String { return loadState; }
        public function get path():String { return currentPath; }
        public function get imageWidth():Number { return activeBitmap && activeBitmap.bitmapData ? activeBitmap.bitmapData.width : 0; }
        public function get imageHeight():Number { return activeBitmap && activeBitmap.bitmapData ? activeBitmap.bitmapData.height : 0; }

        public function resize(width:Number, height:Number):void
        {
            if (boxWidth == width && boxHeight == height) return;
            boxWidth = Math.max(0, width);
            boxHeight = Math.max(0, height);
            viewport.scrollRect = new Rectangle(0, 0, boxWidth, boxHeight);
            paintBackdrop();
            layoutBitmap();
            layoutMessage();
        }

        public function applyPalette():void
        {
            message.textColor = MenuPalette.active.muted;
            paintBackdrop();
        }

        // Keep the previous bitmap on screen while swapping values of the same setting so
        // A/B lighting comparisons do not flash blank between frames.
        public function load(path:String, keepPrevious:Boolean = false):void
        {
            var next:String = path || "";
            if (!next) { clear(); return; }
            if (next == currentPath && loadState == "loaded" && !pendingLoader) return;
            if (pendingLoader && next == pendingPath) return;
            cancelPending();
            if (!keepPrevious) {
                clearActive();
                currentPath = "";
            }
            pendingPath = next;
            setState(activeBitmap ? "swapping" : "loading");
            var url:String = urlFor(next, bridge);
            if (!url) {
                clearActive();
                currentPath = next;
                pendingPath = "";
                setState("error");
                return;
            }
            pendingLoader = new Loader();
            pendingLoader.contentLoaderInfo.addEventListener(Event.COMPLETE, onLoaded);
            pendingLoader.contentLoaderInfo.addEventListener(IOErrorEvent.IO_ERROR, onFailed);
            pendingLoader.contentLoaderInfo.addEventListener(SecurityErrorEvent.SECURITY_ERROR, onFailed);
            try {
                pendingLoader.load(new URLRequest(url));
            } catch (error:Error) {
                cancelPending();
                clearActive();
                currentPath = next;
                setState("error");
            }
        }

        public function clear():void
        {
            cancelPending();
            clearActive();
            currentPath = "";
            setState("empty");
        }

        public function dispose():void
        {
            clear();
        }

        private function onLoaded(event:Event):void
        {
            if (!pendingLoader || event.target != pendingLoader.contentLoaderInfo) return;
            var loader:Loader = pendingLoader;
            var loadedPath:String = pendingPath;
            detachLoader(loader);
            pendingLoader = null;
            pendingPath = "";
            // Only accept decoded Bitmap content; reject disguised SWFs or unexpected display objects.
            var bitmap:Bitmap = loader.content as Bitmap;
            if (!bitmap || !bitmap.bitmapData || bitmap.bitmapData.width <= 0 || bitmap.bitmapData.height <= 0) {
                unloadLoader(loader);
                clearActive();
                setState("error");
                return;
            }
            clearActive();
            activeLoader = loader;
            activeBitmap = bitmap;
            activeBitmap.smoothing = true;
            viewport.addChild(activeBitmap);
            currentPath = loadedPath;
            layoutBitmap();
            setState("loaded");
        }

        private function onFailed(event:Event):void
        {
            if (!pendingLoader || event.target != pendingLoader.contentLoaderInfo) return;
            var failedPath:String = pendingPath;
            cancelPending();
            clearActive();
            currentPath = failedPath;
            setState("error");
        }

        private function cancelPending():void
        {
            if (!pendingLoader) return;
            var loader:Loader = pendingLoader;
            pendingLoader = null;
            pendingPath = "";
            detachLoader(loader);
            try { loader.close(); } catch (error:Error) {}
            unloadLoader(loader);
        }

        private function clearActive():void
        {
            if (activeBitmap && activeBitmap.parent) activeBitmap.parent.removeChild(activeBitmap);
            activeBitmap = null;
            if (activeLoader) unloadLoader(activeLoader);
            activeLoader = null;
        }

        private function detachLoader(loader:Loader):void
        {
            loader.contentLoaderInfo.removeEventListener(Event.COMPLETE, onLoaded);
            loader.contentLoaderInfo.removeEventListener(IOErrorEvent.IO_ERROR, onFailed);
            loader.contentLoaderInfo.removeEventListener(SecurityErrorEvent.SECURITY_ERROR, onFailed);
        }

        private static function unloadLoader(loader:Loader):void
        {
            try { loader.unloadAndStop(); }
            catch (error:Error) {
                try { loader.unload(); } catch (ignored:Error) {}
            }
        }

        private function setState(next:String):void
        {
            loadState = next;
            if (next == "loading" && !activeBitmap) {
                MenuStyle.setText(message, tr("preview.loading"));
                message.visible = true;
            } else if (next == "error") {
                MenuStyle.setText(message, tr("preview.unavailable"));
                message.visible = true;
            } else {
                message.visible = false;
            }
            layoutMessage();
            if (stateChanged != null) stateChanged(next);
        }

        private function paintBackdrop():void
        {
            graphics.clear();
            if (boxWidth <= 0 || boxHeight <= 0) return;
            graphics.beginFill(MenuPalette.active.ink, 0.92);
            graphics.drawRect(0, 0, boxWidth, boxHeight);
            graphics.endFill();
        }

        private function layoutBitmap():void
        {
            if (!activeBitmap || !activeBitmap.bitmapData || boxWidth <= 0 || boxHeight <= 0) return;
            var sourceWidth:Number = activeBitmap.bitmapData.width;
            var sourceHeight:Number = activeBitmap.bitmapData.height;
            if (sourceWidth <= 0 || sourceHeight <= 0) return;
            var scale:Number = Math.min(boxWidth / sourceWidth, boxHeight / sourceHeight);
            activeBitmap.scaleX = activeBitmap.scaleY = scale;
            activeBitmap.x = Math.round((boxWidth - sourceWidth * scale) / 2);
            activeBitmap.y = Math.round((boxHeight - sourceHeight * scale) / 2);
        }

        private function layoutMessage():void
        {
            if (!message || boxWidth <= 0 || boxHeight <= 0) return;
            message.x = 16;
            message.width = Math.max(40, boxWidth - 32);
            message.height = message.textHeight + 10;
            message.y = Math.round((boxHeight - message.height) / 2);
        }
    }
}
