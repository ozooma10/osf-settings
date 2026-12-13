package
{
    import flash.display.Sprite;
    import flash.display.Stage;
    import flash.events.MouseEvent;
    import flash.geom.Point;
    import flash.text.TextField;
    import flash.utils.getTimer;

    // The host owns only the viewport, input and standard command controls.
    // The provider owns the model, command IDs, labels, values and persistence.
    public final class PlayerViewPanel extends Sprite
    {
        private static const VIEW_TOP:int = 116;
        private static const ROW_HEIGHT:int = 72;
        private static const ROW_GAP:int = 6;
        private static const STATUS_HEIGHT:int = 74;

        private var code:Object;
        private var closed:Function;
        private var row:Object;
        private var palette:MenuPalette;
        private var subject:TextField, detail:TextField, status:TextField, help:TextField;
        private var legend:TextField;
        private var gamepad:Boolean;
        private var providerHelp:String;
        private var viewport:Sprite = new Sprite();
        private var marker:Sprite = new Sprite();
        private var entries:Array = [];
        private var controls:Array = [];
        private var commands:Array = [];
        private var selected:int;
        private var yaw:Number, magnification:Number;
        private var dragging:int;
        private var dragStage:Stage;
        private var lastPoint:Point;
        private var deltaX:Number, deltaY:Number;
        private var acceptBlocked:Boolean;
        private var held:String = "";
        private var repeatAt:int;
        private var ready:Boolean;
        private var backButton:Sprite = new Sprite();
        private var waiting:Boolean;
        private var closeRequested:Boolean;
        private var selector:Boolean, thumbnail:Boolean;
        private var grid:PlayerViewPicker;
        private var card:PlayerViewImage;

        public function PlayerViewPanel(nativeCode:Object, onClosed:Function)
        {
            code = nativeCode; closed = onClosed; visible = false;
            name = "playerViewPanel";
        }

        private function field(owner:Sprite, text:String, x:int, y:int, w:int, size:int, color:uint, centered:Boolean = false):TextField
        {
            var label:TextField = MenuStyle.field(text, x, y, w, size+16, size, color);
            if (centered) MenuStyle.align(label, "center");
            owner.addChild(label);
            return label;
        }
        private function box(owner:Sprite, x:Number, y:Number, w:Number, h:Number, color:uint, alpha:Number = 1):void
        {
            owner.graphics.beginFill(color, alpha); owner.graphics.drawRect(x,y,w,h); owner.graphics.endFill();
        }
        private function setLabel(label:TextField, text:String):void
        {
            if (label.text != text) MenuStyle.fit(label, text);
        }

        public function open(source:Object, orbit:Number, zoom:Number, heldAccept:Boolean):void
        {
            palette = MenuPalette.active;
            row = source; selected = 0; acceptBlocked = heldAccept;
            gamepad = false; providerHelp = "";
            yaw = orbit; magnification = zoom;
            waiting = closeRequested = false; deltaX = deltaY = 0; held = ""; controls = []; commands = [];
            if (grid) grid.dispose();
            if (card) card.show(null);
            while (numChildren) removeChildAt(0);
            entries = [];
            selector = thumbnail = false; grid = null;
            CONFIG::testHarness { testPicker = null; }
            drawPanel();
            buildControls();
        }
        private function drawPanel():void
        {
            graphics.clear();
            var bg:uint = palette.background < 0 ? palette.ink : palette.background;
            // 920 x 824 transparent opening, centred at (1336, 528).
            box(this,-4096,-4096,10112,4212,bg);
            if (thumbnail) {
                box(this,-4096,VIEW_TOP,4220,124,bg);
                box(this,260,VIEW_TOP,616,124,bg);
                box(this,-4096,VIEW_TOP+124,4972,700,bg);
            } else box(this,-4096,VIEW_TOP,4972,824,bg);
            box(this,1796,VIEW_TOP,4220,824,bg);
            box(this,-4096,940,10112,4200,bg);
            box(this,124,99,1672,2,palette.line);
            box(this,124,958,1672,2,palette.line);
        }
        private function buildControls():void
        {
            var provider:TextField = field(this,"",124,15,704,MenuStyle.SMALL_SIZE,palette.accent);
            setLabel(provider,String(row.modTitle).toUpperCase());
            var title:TextField = field(this,"",124,43,704,MenuStyle.TITLE_SIZE,palette.text);
            setLabel(title,row.title);
            subject = field(this,"",876,13,920,MenuStyle.DETAIL_TITLE_SIZE,palette.text);
            detail = field(this,"",876,54,920,MenuStyle.BODY_SIZE,palette.muted);
            status = field(this,"",124,VIEW_TOP,704,MenuStyle.BODY_SIZE,palette.accent);
            help = field(this,"",876,972,920,MenuStyle.BODY_SIZE,palette.text,true);
            legend = field(this,"",876,1016,920,MenuStyle.SMALL_SIZE,palette.muted,true);

            var textTop:int = (ROW_HEIGHT - MenuStyle.BODY_SIZE - 8) / 2;
            for (var i:int = 0; i < 8; ++i) {
                var b:Sprite = new Sprite();
                b.x = 124; b.name = String(i); b.mouseChildren = false; b.buttonMode = true;
                b.addEventListener(MouseEvent.CLICK, clickRow);
                b.addEventListener(MouseEvent.ROLL_OVER, rollRow);
                addChild(b);
                entries.push({clip:b,label:field(b,"",18,textTop,340,MenuStyle.BODY_SIZE,palette.text),
                    less:field(b,"<",365,textTop,60,MenuStyle.BODY_SIZE,palette.text,true),
                    value:field(b,"",427,textTop,206,MenuStyle.BODY_SIZE,palette.text,true),
                    more:field(b,">",636,textTop,60,MenuStyle.BODY_SIZE,palette.text,true)});
                if (i == 0) {
                    card = new PlayerViewImage(b,14,8,108);
                    entries[0].cardLabel = field(b,"",158,18,520,MenuStyle.SMALL_SIZE,palette.muted);
                    entries[0].cardName = field(b,"",158,53,478,MenuStyle.DETAIL_TITLE_SIZE,palette.text);
                }
                b.visible = false;
            }
            backButton = new Sprite();
            backButton.x = 124; backButton.y = 976; backButton.mouseChildren = false; backButton.buttonMode = true;
            box(backButton,0,0,195,56,palette.row);
            MenuStyle.centerLabel(field(backButton,tr("buttons.back"),0,0,195,MenuStyle.BODY_SIZE,palette.text,true),56);
            backButton.addEventListener(MouseEvent.CLICK, backClick);
            addChild(backButton);
            viewport = new Sprite(); viewport.name = "playerViewViewport"; viewport.x = 876; viewport.y = VIEW_TOP;
            box(viewport,0,0,920,824,palette.panel);
            viewport.addEventListener(MouseEvent.MOUSE_DOWN, beginViewDrag);
            viewport.addEventListener(MouseEvent.MOUSE_WHEEL, wheel);
            addChild(viewport);
            marker = new Sprite(); marker.name = "playerViewMarker"; marker.buttonMode = true;
            marker.graphics.lineStyle(3,palette.selectionFill);
            marker.graphics.beginFill(palette.accent,0.10);
            marker.graphics.drawCircle(0,0,26); marker.graphics.endFill();
            marker.graphics.lineStyle(2,palette.ink);
            marker.graphics.drawCircle(0,0,23);
            marker.visible = false; viewport.addChild(marker);
            setLabel(status,tr("preview.loading"));
            ready = false; visible = true;
        }

        public function close():void
        {
            if (!visible) return;
            if (grid && !row.panelOnly) { grid.back(); return; }
            if (grid) { grid.dispose(); removeChild(grid); grid = null; }
            release();
            if (waiting || commands.length || deltaX || deltaY) { closeRequested = true; return; }
            card.show(null);
            visible = false; row = null;
            closed(yaw,magnification);
        }
        public function release():void
        {
            if (dragStage) {
                dragStage.removeEventListener(MouseEvent.MOUSE_MOVE, moveViewDrag, true);
                dragStage.removeEventListener(MouseEvent.MOUSE_UP, endViewDrag, true);
                dragStage = null;
            }
            dragging = 0; held = ""; acceptBlocked = false;
        }
        private function endViewDrag(e:MouseEvent):void { release(); }
        private function backClick(e:MouseEvent):void { close(); }
        private function beginViewDrag(e:MouseEvent):void
        {
            if (!ready || !stage || closeRequested) return;
            dragging = e.target == marker ? 2 : 1;
            lastPoint = globalToLocal(new Point(e.stageX,e.stageY));
            dragStage = stage;
            dragStage.addEventListener(MouseEvent.MOUSE_MOVE, moveViewDrag, true);
            dragStage.addEventListener(MouseEvent.MOUSE_UP, endViewDrag, true);
            e.stopPropagation();
        }
        private function moveViewDrag(e:MouseEvent):void
        {
            // Keep even short drags that begin and end between two native updates.
            var point:Point = globalToLocal(new Point(e.stageX,e.stageY));
            if (dragging == 1) yaw += (point.x-lastPoint.x)*0.008;
            else {
                deltaX += (point.x-lastPoint.x)/920;
                deltaY += (lastPoint.y-point.y)/920;
            }
            lastPoint = point;
        }
        private function wheel(e:MouseEvent):void
        {
            adjustZoom(e.delta); e.stopPropagation();
        }
        private function adjustZoom(by:Number):void
        {
            magnification = Math.max(0.5,Math.min(2,magnification*Math.pow(1.08,by)));
        }
        private function rollRow(e:MouseEvent):void
        {
            var i:int = int(e.currentTarget.name);
            if (i < controls.length && controls[i].enabled && !dragging) { selected = i; paint(); }
        }
        private function clickRow(e:MouseEvent):void
        {
            var i:int = int(e.currentTarget.name);
            if (i >= controls.length || !controls[i].enabled) return;
            selected = i;
            if (!controls[i].secondary) fire(0);
            else if (e.localX >= 350) fire(e.localX < 530 ? -1 : 1);
            paint();
        }
        private function fire(direction:int):void
        {
            if (selected >= controls.length) return;
            var item:Object = controls[selected];
            if (!item.enabled || Boolean(item.secondary) != Boolean(direction)) return;
            var cmd:int = int(direction > 0 ? item.secondary : item.primary);
            if (cmd > 0 && commands.length < 12) commands.push(cmd);
        }
        private function move(delta:int):void
        {
            for (var i:int = 0; i < controls.length; ++i) {
                selected = (selected+delta+controls.length)%controls.length;
                if (controls[selected].enabled) break;
            }
            paint();
        }

        public function userEvent(key:String, pressed:Boolean):Boolean
        {
            // Decline disabled named events so Starfield forwards the actual mouse input.
            var camera:Boolean = key == "LShoulder" || key == "RShoulder" || key == "XButton" ||
                key == "YButton" || key == "PageUp" || key == "PageDown";
            if (!camera && key != "Up" && key != "Down" && key != "Left" && key != "Right" &&
                key != "Accept" && key != "Cancel") return false;
            if (!pressed) {
                if (key == held) held = "";
                if (key == "Accept") acceptBlocked = false;
                if (key == "Cancel") close();
                return true;
            }
            if (grid) {
                if (key == "Accept" && acceptBlocked) return true;
                if (key == "Accept") acceptBlocked = true;
                grid.press(key); return true;
            }
            if (held == key) return true;
            if (key == "Up" || key == "Down") move(key == "Up" ? -1 : 1);
            else if (key == "Left" || key == "Right" || camera) {
                held = key; repeatAt = getTimer()+340; step();
            } else if (key == "Accept" && !acceptBlocked) { acceptBlocked = true; fire(0); }
            return true;
        }
        private function step():void
        {
            if (held == "LShoulder" || held == "RShoulder") yaw += held == "LShoulder" ? -0.1 : 0.1;
            else if (held == "XButton" || held == "PageDown") adjustZoom(-1);
            else if (held == "YButton" || held == "PageUp") adjustZoom(1);
            else fire(held == "Left" ? -1 : 1);
        }

        // Keep the status beside the first action, after any leading steppers.
        private function layoutControls(items:Array):void
        {
            var top:int = VIEW_TOP;
            var split:int = selector ? 1 : 0;
            while (split < items.length && items[split].secondary) ++split;
            for (var i:int = 0; i <= items.length; ++i) {
                if (i == split && status.text.length) {
                    status.y = top + (STATUS_HEIGHT - MenuStyle.BODY_SIZE - 8) / 2;
                    top += STATUS_HEIGHT;
                }
                if (i < items.length) {
                    entries[i].clip.y = top;
                    top += (selector && i == 0 ? 124 : ROW_HEIGHT) + ROW_GAP;
                }
            }
        }

        private function paint():void
        {
            for (var i:int = 0; i < entries.length; ++i) {
                var entry:Object = entries[i], b:Sprite = entry.clip;
                b.visible = i < controls.length;
                if (!b.visible) continue;
                var item:Object = controls[i], active:Boolean = i == selected && item.enabled;
                var ink:uint = active ? palette.selectionText : palette.text;
                b.graphics.clear();
                if (i == 0) {
                    entry.cardLabel.visible = entry.cardName.visible = selector;
                    entry.label.visible = !selector;
                }
                if (i == 0 && selector) {
                    box(b,0,0,136,124,palette.panel,thumbnail ? 0.01 : 1);
                    var frame:uint = active ? palette.selectionFill : palette.line;
                    box(b,0,0,136,2,frame);
                    box(b,0,122,136,2,frame);
                    box(b,0,2,2,120,frame);
                    box(b,136,0,568,124,active ? palette.selectionFill : palette.row);
                    b.alpha = 1; b.mouseEnabled = item.enabled;
                    entry.less.visible = entry.value.visible = false;
                    entry.more.visible = item.enabled;
                    entry.more.y = 45;
                    entry.more.textColor = entry.cardName.textColor = ink;
                    entry.cardLabel.textColor = active ? ink : palette.muted;
                    MenuStyle.fit(entry.cardLabel,String(item.label).toUpperCase());
                    MenuStyle.fit(entry.cardName,item.value);
                    continue;
                }
                box(b,0,0,704,ROW_HEIGHT,active ? palette.selectionFill : palette.row);
                b.alpha = item.enabled ? 1 : 0.47;
                b.mouseEnabled = item.enabled;
                entry.less.visible = entry.more.visible = entry.value.visible = Boolean(item.secondary);
                entry.label.width = item.secondary ? 340 : 670;
                entry.label.textColor = entry.less.textColor = entry.more.textColor = entry.value.textColor = ink;
                setLabel(entry.label,item.label); setLabel(entry.value,item.value);
            }
        }

        private function requestChoice(command:int):void
        {
            if (row && row.panelOnly) { close(); return; }
            if (command > 0 && !commands.length && !waiting) commands.push(command);
        }

        private function showPicker(data:Object,heading:String):void
        {
            if (!grid) {
                held = "";
                graphics.clear();
                for (var i:int = 0; i < numChildren; ++i) getChildAt(i).visible = false;
                card.show(null);
                grid = new PlayerViewPicker(requestChoice);
                addChild(grid);
            }
            grid.update(data,heading,gamepad);
        }

        CONFIG::testHarness {
            private var testPicker:Object;
            public function testState():Object
            {
                var info:Object = {ready:ready, status:status.text, title:subject.text,
                    valueText:controls.length ? controls[0].value : "", expanded:Boolean(grid),
                    inputReady:!waiting && !commands.length && !closeRequested};
                if (testPicker) {
                    if (grid && testPicker.actionStatus) info.status = testPicker.actionStatus;
                    info.index = testPicker.activeTab; info.position = testPicker.page;
                    info.count = testPicker.choices.length; info.available = 0;
                    for (var i:int = 0; i < info.count; ++i) {
                        var item:Object = testPicker.choices[i];
                        if (item.ready && (grid ? grid.loaded(i) : card.loaded)) ++info.available;
                        else if (!item.failed) info.inputReady = false;
                    }
                }
                return info;
            }
            public function testStep(action:String, index:int):void
            {
                if (!ready || waiting || commands.length || closeRequested) throw new Error("preview-busy");
                if (action == "back") { close(); return; }
                if (!grid) {
                    if (action == "picker" && selector && controls[0].enabled) {
                        selected = 0; fire(0); return;
                    }
                    if (action == "rotate") { yaw += 0.35; return; }
                    if (action == "zoom") { adjustZoom(1); return; }
                } else {
                    var command:int = 0;
                    if (action == "gridaction") command = testPicker.actionCommand;
                    if (action == "tab" && testPicker.tabs[index]) command = testPicker.tabs[index].command;
                    if (action == "choice" && testPicker.choices[index]) command = testPicker.choices[index].command;
                    if (action == "next" || action == "previous") command = testPicker[action];
                    if (command > 0) { requestChoice(command); return; }
                }
                throw new Error("preview-step-unavailable");
            }
        }

        public function advance():void
        {
            if (held && getTimer() >= repeatAt) { step(); repeatAt = getTimer()+75; }
            var command:int = commands.length ? int(commands.shift()) : 0;
            var failed:int = grid ? grid.failedImage : card.failed;
            var result:Object = failed ? code.playerView(row.mod,row.key,0,yaw,magnification,command,deltaX,deltaY,failed)
                                       : code.playerView(row.mod,row.key,0,yaw,magnification,command,deltaX,deltaY);
            deltaX = deltaY = 0;
            waiting = result && result.busy;
            if (closeRequested && !waiting && !commands.length) { close(); return; }
            // Device changes can arrive without any new provider labels or values.
            if (result && (result.controls || gamepad != Boolean(result.gamepad))) {
                gamepad = Boolean(result.gamepad);
                if (result.controls) providerHelp = result.help;
                setLabel(help,gamepad && result.marker ? tr("preview.stickMove") : providerHelp);
                setLabel(legend,tr(gamepad ? "preview.padCamera" : "preview.playerControls"));
                if (grid && !result.controls) grid.updateHint(gamepad);
            }
            if (!result || !result.ready) {
                if (result && result.failed) setLabel(status,tr("preview.panelUnavailable"));
                return;
            }
            if (!ready) {
                ready = true; viewport.graphics.clear(); box(viewport,0,0,920,824,0,0.01);
            }
            marker.x = result.mx-876; marker.y = result.my-VIEW_TOP;
            marker.visible = marker.x >= 26 && marker.x <= 894 && marker.y >= 26 && marker.y <= 798;
            if (!result.controls) return;
            CONFIG::testHarness { testPicker = result.picker; }
            if (result.picker && result.picker.open) {
                if (row.panelOnly) {
                    result.picker.standalone = true;
                    result.picker.actionStatus = result.status;
                }
                showPicker(result.picker,row.panelOnly ? row.title : result.controls[0].label);
                return;
            }
            var restore:Boolean = Boolean(grid);
            if (restore) {
                grid.dispose();
                removeChild(grid); grid = null;
                for (var child:int = 0; child < numChildren; ++child) getChildAt(child).visible = true;
                selected = 0;
            }
            selector = Boolean(result.picker);
            card.show(selector ? result.picker.choices[0] : null);
            var showThumb:Boolean = selector && result.picker.choices.length && result.picker.choices[0].ready;
            if (restore || showThumb != thumbnail) {
                thumbnail = showThumb;
                drawPanel();
                restore = true;
            }
            setLabel(subject,result.subject); setLabel(detail,result.detail);
            setLabel(status,result.status);
            var next:Array = result.controls;
            layoutControls(next);
            var changed:Boolean = restore || next.length != controls.length;
            for (var i:int = 0; !changed && i < next.length; ++i) {
                changed = next[i].value != controls[i].value || next[i].label != controls[i].label ||
                    next[i].enabled != controls[i].enabled || next[i].primary != controls[i].primary ||
                    next[i].secondary != controls[i].secondary;
            }
            if (changed) {
                controls = next;
                if (selected >= controls.length) selected = 0;
                if (controls.length && !controls[selected].enabled) move(1);
                else paint();
            }
        }
    }
}
