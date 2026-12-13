package
{
    import flash.display.Sprite;
    import flash.events.MouseEvent;
    import flash.text.TextField;

    // Each visible tile can show a DDS or open onto a live model.
    public final class PlayerViewPicker extends Sprite
    {
        private var palette:MenuPalette = MenuPalette.active;
        private var send:Function;
        private var page:Object;
        private var focus:int = 0, columns:int = 4;
        private var tiles:Array = [];
        private var prev:Sprite, next:Sprite;
        private var counter:TextField, nameLine:TextField, title:TextField;
        private var backLabel:TextField, hint:TextField;

        public function PlayerViewPicker(onCommand:Function)
        {
            send = onCommand;
            name = "playerViewPicker";
            title = label(this,"",124,84,1280,MenuStyle.TITLE_SIZE,palette.text);
            prev = button("prev",1462,88,72,60,"<");
            counter = label(this,"",1534,100,190,MenuStyle.BODY_SIZE,palette.text,true);
            next = button("next",1724,88,72,60,">");
            for (var i:int = 0; i < 12; ++i) {
                var tile:Sprite = button("choice"+i,0,0,409,240);
                tile.addEventListener(MouseEvent.ROLL_OVER, hover);
                tiles.push({clip:tile, image:new PlayerViewImage(tile,114.5,4,180), label:label(tile,"",9,195,391,MenuStyle.BODY_SIZE,palette.text,true),
                    state:label(tile,"",10,77,389,MenuStyle.BODY_SIZE,palette.muted,true)});
            }
            backLabel = label(button("back",124,976,195,56),"",4,0,187,MenuStyle.BODY_SIZE,palette.text,true);
            nameLine = label(this,"",355,964,1441,MenuStyle.BODY_SIZE,palette.text);
            hint = label(this,"",355,1008,1441,MenuStyle.SMALL_SIZE,palette.muted);
            addEventListener(MouseEvent.MOUSE_WHEEL, wheel);
        }

        private function fill(owner:Sprite,x:Number,y:Number,w:Number,h:Number,color:uint,alpha:Number = 1):void
        {
            owner.graphics.beginFill(color,alpha);
            owner.graphics.drawRect(x,y,w,h);
            owner.graphics.endFill();
        }
        private function label(owner:Sprite,text:String,x:int,y:int,w:int,size:int,color:uint,center:Boolean=false):TextField
        {
            var field:TextField = MenuStyle.field(text,x,y,w,size+16,size,color);
            if (center) MenuStyle.align(field,"center");
            owner.addChild(field);
            return field;
        }
        private function button(id:String,x:int,y:int,w:int,h:int,text:String = ""):Sprite
        {
            var b:Sprite = new Sprite();
            b.name = id; b.x = x; b.y = y; b.mouseChildren = false; b.buttonMode = true;
            fill(b,0,0,w,h,palette.row);
            if (text) label(b,text,0,11,w,MenuStyle.BODY_SIZE,palette.text,true);
            b.addEventListener(MouseEvent.CLICK,clickButton);
            addChild(b);
            return b;
        }
        private function layoutGrid(data:Object):void
        {
            columns = data.columns || 4;
            var rows:int = data.rows || 3;
            var scale:Number = data.scale || 1;
            var left:Number = data.left || 124, top:Number = data.top || 184;
            var right:Number = left + (columns*421-12)*scale;
            var bottom:Number = top + (rows*249-9)*scale;
            var bg:uint = palette.background < 0 ? palette.ink : palette.background;
            graphics.clear();
            fill(this,-4096,-4096,10112,4096+top,bg);
            fill(this,-4096,top,4096+left,bottom-top,bg);
            fill(this,right,top,6016-right,bottom-top,bg);
            fill(this,-4096,bottom,10112,5180-bottom,bg);
            fill(this,124,164,1672,2,palette.line);
            fill(this,124,950,1672,2,palette.line);
            for (var i:int = 0; i < tiles.length; ++i) {
                var b:Sprite = tiles[i].clip;
                b.visible = i < rows*columns;
                if (!b.visible) continue;
                b.x = left + (i%columns)*421*scale;
                b.y = top + int(i/columns)*249*scale;
                b.scaleX = b.scaleY = scale;
                if (i%columns < columns-1) fill(this,b.x+409*scale,b.y,12*scale,249*scale,bg);
                if (i+columns < rows*columns) fill(this,b.x,b.y+240*scale,409*scale,9*scale,bg);
            }
        }

        public function updateHint(gamepad:Boolean):void
        {
            var text:String = "";
            if (!page.standalone && page.pages > 1) text = tr(gamepad ? "preview.padPages" : "preview.pageControls");
            MenuStyle.fit(hint,text);
            nameLine.y = hint.text.length ? 964 : 985;
        }
        public function update(data:Object, heading:String, gamepad:Boolean):void
        {
            var changed:Boolean = !page || page.page != data.page;
            if (!page || page.columns != data.columns || page.rows != data.rows || page.scale != data.scale)
                layoutGrid(data);
            page = data;
            MenuStyle.fit(title,heading);
            MenuStyle.fit(backLabel,tr(page.standalone ? (page.busy ? "buttons.cancel" : "buttons.done") : "buttons.back"));
            MenuStyle.centerLabel(backLabel,56);
            prev.visible = next.visible = counter.visible = !page.standalone && page.pages > 1;
            updateHint(gamepad);
            if (changed) {
                focus = 0;
                for (var i:int = 0; i < page.choices.length; ++i)
                    if (page.choices[i].selected) focus = i;
            }
            MenuStyle.setText(counter,(int(page.page)+1)+" / "+page.pages);
            prev.mouseEnabled = Boolean(page.previous);
            next.mouseEnabled = Boolean(page.next);
            prev.alpha = prev.mouseEnabled ? 1 : 0.4; next.alpha = next.mouseEnabled ? 1 : 0.4;
            for (i = 0; i < tiles.length; ++i) tiles[i].image.show(page.choices[i]);
            paint();
        }

        public function dispose():void
        {
            for each (var tile:Object in tiles) tile.image.show(null);
        }
        public function get failedImage():int
        {
            for each (var tile:Object in tiles) if (tile.image.failed) return tile.image.failed;
            return 0;
        }
        CONFIG::testHarness {
            public function loaded(i:int):Boolean { return tiles[i].image.loaded; }
        }
        private function paint():void
        {
            for (var i:int = 0; i < tiles.length; ++i) {
                var tile:Object = tiles[i], b:Sprite = tile.clip;
                b.graphics.clear();
                var item:Object = page.choices[i];
                tile.label.visible = Boolean(item);
                tile.state.visible = Boolean(item && !item.ready);
                b.mouseEnabled = Boolean(item) && !page.standalone;
                if (!item) {
                    fill(b,0,0,409,240,palette.background < 0 ? palette.ink : palette.background);
                    continue;
                }
                var active:Boolean = i == focus && !page.standalone;
                var edge:uint = active ? palette.selectionFill : item.selected && !page.standalone ? palette.accent : palette.line;
                fill(b,0,0,409,188,palette.panel,item.ready ? 0.01 : 1);
                fill(b,0,188,409,52,active ? palette.selectionFill : palette.row);
                fill(b,0,0,409,3,edge);
                fill(b,0,3,3,185,edge); fill(b,406,3,3,185,edge);
                if (item.selected && !page.standalone) MenuStyle.diamond(b.graphics,22,22,palette.accent);
                tile.label.textColor = active ? palette.selectionText : palette.text;
                MenuStyle.fit(tile.label,item.label);
                if (!item.ready) MenuStyle.fit(tile.state,item.failed ? tr("preview.noThumbnail") : tr("preview.loading"));
            }
            MenuStyle.fit(nameLine,page.standalone ? page.status : page.choices[focus] ? page.choices[focus].label : "");
        }
        private function hover(e:MouseEvent):void
        {
            if (page.standalone) return;
            focus = int(e.currentTarget.name.substr(6));
            paint();
        }
        private function wheel(e:MouseEvent):void
        {
            if (!page.standalone && e.delta) send(e.delta > 0 ? page.previous : page.next);
            e.stopPropagation();
        }
        private function clickButton(e:MouseEvent):void
        {
            var id:String = e.currentTarget.name;
            if (id == "back") back();
            else if (page.standalone) return;
            else if (id == "prev" || id == "next") send(id == "prev" ? page.previous : page.next);
            else choose(int(id.substr(6)));
        }
        private function choose(i:int):void
        {
            var item:Object = page.choices[i];
            if (item) send(item.command);
        }
        public function back():void { send(page.close); }
        public function press(key:String):void
        {
            if (page.standalone) {
                if (key == "Accept" && !page.busy) back();
                return;
            }
            if (key == "Accept") choose(focus);
            else if (key == "PageUp" || key == "XButton") send(page.previous);
            else if (key == "PageDown" || key == "YButton") send(page.next);
            else if (key == "Left" || key == "Right" || key == "Up" || key == "Down") {
                var delta:int = key == "Up" ? -columns : key == "Down" ? columns : key == "Left" ? -1 : 1;
                focus = Math.max(0,Math.min(page.choices.length-1,focus+delta));
                paint();
            }
        }
    }
}
