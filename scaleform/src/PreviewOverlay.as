package
{
    import flash.display.Sprite;
    import flash.events.MouseEvent;
    import flash.text.TextField;

    // Modal lightbox for inspecting a setting's preview image at full size and comparing choices.
    public final class PreviewOverlay extends Sprite
    {
        private static const BOX_WIDTH:Number = 1440;
        private static const BOX_HEIGHT:Number = CONFIG::largeText ? 980 : 968;
        private static const BOX_X:Number = (1920 - BOX_WIDTH) / 2;
        private static const BOX_Y:Number = (1080 - BOX_HEIGHT) / 2;
        private static const PAD_X:Number = 28;
        private static const INNER_WIDTH:Number = BOX_WIDTH - PAD_X * 2;
        private static const HEADER_HEIGHT:Number = CONFIG::largeText ? 90 : 82;
        private static const CHOICE_HEIGHT:Number = CONFIG::largeText ? 46 : 40;
        private static const ACTION_HEIGHT:Number = CONFIG::largeText ? 46 : 40;
        private static const CHOICE_GAP:Number = 10;
        private static const ARROW_WIDTH:Number = 44;
        private static const MAX_VISIBLE_PILLS:int = 6;
        private static const APPLY_WIDTH:Number = CONFIG::largeText ? 240 : 210;
        private static const CLOSE_WIDTH:Number = CONFIG::largeText ? 148 : 132;

        private var backdrop:Sprite = new Sprite();
        private var panel:Sprite = new Sprite();
        private var decoration:Sprite = new Sprite();
        private var eyebrow:TextField;
        private var heading:TextField;
        private var valueBadge:TextField;
        private var currentTag:TextField;
        private var viewportFrame:Sprite = new Sprite();
        private var viewportHeight:Number = 0;
        private var previewImage:SettingPreview;
        private var choiceStrip:Sprite = new Sprite();
        private var prevArrow:Sprite = new Sprite();
        private var nextArrow:Sprite = new Sprite();
        private var prevLabel:TextField;
        private var nextLabel:TextField;
        private var help:TextField;
        private var applyButton:Sprite = new Sprite();
        private var applyLabel:TextField;
        private var closeButton:Sprite = new Sprite();
        private var closeLabel:TextField;

        private var row:Object;
        private var items:Array = [];
        private var selected:int = 0;
        private var hoveredChoice:int = -1;
        private var hoveredButton:Sprite;
        private var acceptBlocked:Boolean = false;
        private var acceptDown:Boolean = false;
        private var xDown:Boolean = false;
        private var onClosed:Function;
        private var onApply:Function;

        public function PreviewOverlay(code:Object, closed:Function, applyCallback:Function)
        {
            name = "previewOverlay";
            onClosed = closed;
            onApply = applyCallback;

            backdrop.name = "previewOverlayBackdrop";
            backdrop.addEventListener(MouseEvent.MOUSE_DOWN, backdropPressed);
            addChild(backdrop);

            panel.x = BOX_X; panel.y = BOX_Y;
            panel.addEventListener(MouseEvent.MOUSE_DOWN, consumePanelMouse);
            addChild(panel);

            decoration.mouseEnabled = decoration.mouseChildren = false;
            panel.addChild(decoration);

            eyebrow = MenuStyle.field(tr("preview.label"), PAD_X, 14, INNER_WIDTH - 460, MenuStyle.SMALL_SIZE + 10, MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true);
            panel.addChild(eyebrow);

            heading = MenuStyle.field("", PAD_X, 14 + MenuStyle.SMALL_SIZE + 4, INNER_WIDTH - 460, MenuStyle.DETAIL_TITLE_SIZE + 14, MenuStyle.DETAIL_TITLE_SIZE);
            panel.addChild(heading);

            currentTag = MenuStyle.field(tr("preview.current"), PAD_X + INNER_WIDTH - 440, 14, 440, MenuStyle.SMALL_SIZE + 10, MenuStyle.SMALL_SIZE, MenuPalette.active.accent, true);
            MenuStyle.align(currentTag, "right");
            panel.addChild(currentTag);

            valueBadge = MenuStyle.field("", PAD_X + INNER_WIDTH - 440, 14 + MenuStyle.SMALL_SIZE + 6, 440, MenuStyle.DETAIL_TITLE_SIZE + 12, MenuStyle.BODY_SIZE + 2, MenuPalette.active.text, true);
            MenuStyle.align(valueBadge, "right");
            panel.addChild(valueBadge);

            viewportFrame.x = PAD_X; viewportFrame.y = HEADER_HEIGHT;
            viewportFrame.mouseEnabled = viewportFrame.mouseChildren = false;
            panel.addChild(viewportFrame);

            previewImage = new SettingPreview(code);
            previewImage.name = "previewOverlayImage";
            previewImage.x = 1; previewImage.y = 1;
            viewportFrame.addChild(previewImage);

            choiceStrip.x = PAD_X;
            panel.addChild(choiceStrip);

            prevArrow.name = "previewOverlayPrev";
            prevArrow.buttonMode = true; prevArrow.mouseChildren = false;
            prevLabel = MenuStyle.field("<", 0, Math.round((CHOICE_HEIGHT - MenuStyle.BODY_SIZE) / 2) - 4, ARROW_WIDTH, CHOICE_HEIGHT, MenuStyle.BODY_SIZE, MenuPalette.active.text, true);
            MenuStyle.align(prevLabel, "center");
            prevArrow.addChild(prevLabel);
            prevArrow.addEventListener(MouseEvent.MOUSE_DOWN, stepPrevPressed);
            prevArrow.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            prevArrow.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            choiceStrip.addChild(prevArrow);

            nextArrow.name = "previewOverlayNext";
            nextArrow.buttonMode = true; nextArrow.mouseChildren = false;
            nextLabel = MenuStyle.field(">", 0, Math.round((CHOICE_HEIGHT - MenuStyle.BODY_SIZE) / 2) - 4, ARROW_WIDTH, CHOICE_HEIGHT, MenuStyle.BODY_SIZE, MenuPalette.active.text, true);
            MenuStyle.align(nextLabel, "center");
            nextArrow.addChild(nextLabel);
            nextArrow.addEventListener(MouseEvent.MOUSE_DOWN, stepNextPressed);
            nextArrow.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            nextArrow.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            choiceStrip.addChild(nextArrow);

            help = MenuStyle.field("", PAD_X, 0, INNER_WIDTH - APPLY_WIDTH - CLOSE_WIDTH - 40, MenuStyle.SMALL_SIZE + 14, MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true);
            panel.addChild(help);

            applyButton.name = "previewOverlayApply";
            applyButton.buttonMode = true; applyButton.mouseChildren = false;
            applyLabel = MenuStyle.field("", 12, Math.round((ACTION_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 3, APPLY_WIDTH - 24, ACTION_HEIGHT, MenuStyle.SMALL_SIZE, MenuPalette.active.selectionText, true);
            MenuStyle.align(applyLabel, "center");
            applyButton.addChild(applyLabel);
            applyButton.addEventListener(MouseEvent.MOUSE_DOWN, applyPressed);
            applyButton.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            applyButton.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            panel.addChild(applyButton);

            closeButton.name = "previewOverlayClose";
            closeButton.buttonMode = true; closeButton.mouseChildren = false;
            closeLabel = MenuStyle.field("", 12, Math.round((ACTION_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 3, CLOSE_WIDTH - 24, ACTION_HEIGHT, MenuStyle.SMALL_SIZE, MenuPalette.active.text, true);
            MenuStyle.align(closeLabel, "center");
            MenuStyle.fit(closeLabel, tr("preview.close"));
            closeButton.addChild(closeLabel);
            closeButton.addEventListener(MouseEvent.MOUSE_DOWN, closePressed);
            closeButton.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            closeButton.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            panel.addChild(closeButton);

            addEventListener(MouseEvent.MOUSE_WHEEL, wheelStep);
            visible = false;
            applyPalette();
        }

        public function get activeRow():Object { return row; }
        public function get selectedIndex():int { return selected; }
        public function get selectedChoice():Object { return selected >= 0 && selected < items.length ? items[selected] : null; }
        public function get choiceCount():int { return items.length; }
        public function get previewPath():String { return visible ? previewImage.path : ""; }
        public function get previewState():String { return visible ? previewImage.state : "empty"; }
        public function get previewImageWidth():Number { return visible ? previewImage.imageWidth : 0; }
        public function get previewImageHeight():Number { return visible ? previewImage.imageHeight : 0; }

        public function applyPalette():void
        {
            backdrop.graphics.clear();
            backdrop.graphics.beginFill(MenuPalette.active.modalShade, 0.9);
            backdrop.graphics.drawRect(-4096, -4096, 10000, 10000);
            backdrop.graphics.endFill();

            panel.graphics.clear();
            panel.graphics.beginFill(MenuPalette.active.panel);
            panel.graphics.lineStyle(1, MenuPalette.active.line);
            panel.graphics.drawRect(0, 0, BOX_WIDTH, BOX_HEIGHT);
            panel.graphics.endFill();

            decoration.graphics.clear();
            MenuDecoration.corners(decoration.graphics, 0, 0, BOX_WIDTH, BOX_HEIGHT);

            eyebrow.textColor = help.textColor = MenuPalette.active.muted;
            heading.textColor = valueBadge.textColor = MenuPalette.active.text;
            currentTag.textColor = MenuPalette.active.accent;
            previewImage.applyPalette();
            if (visible) { paintViewportFrame(); render(); }
        }

        public function open(targetRow:Object, acceptHeld:Boolean):void
        {
            var nextChoices:Array = SettingPreview.choicesFor(targetRow);
            if (!targetRow || !nextChoices.length) return;
            row = targetRow;
            items = nextChoices;
            selected = 0;
            for (var i:int = 0; i < items.length; ++i) {
                if (items[i].value === row.value) { selected = i; break; }
            }
            hoveredChoice = -1;
            hoveredButton = null;
            acceptBlocked = acceptHeld;
            acceptDown = false;
            xDown = false;
            MenuStyle.fit(heading, String(row.title || ""));
            visible = true;
            layout();
            render();
            previewImage.load(items[selected].path, false);
        }

        public function syncRow(updatedRow:Object = null):void
        {
            if (!visible) return;
            if (updatedRow) row = updatedRow;
            render();
        }

        public function close():void
        {
            if (!visible) return;
            visible = false;
            row = null;
            items = [];
            selected = 0;
            hoveredChoice = -1;
            hoveredButton = null;
            acceptBlocked = acceptDown = xDown = false;
            previewImage.clear();
            if (onClosed != null) onClosed();
        }

        public function dispose():void
        {
            visible = false;
            row = null;
            items = [];
            previewImage.dispose();
        }

        public function userEvent(name:String, pressed:Boolean):Boolean
        {
            if (!visible) return false;
            if (name == "Cancel") {
                if (!pressed) close();
            } else if (name == "XButton") {
                if (pressed) xDown = true;
                else if (xDown) { xDown = false; close(); }
            } else if (name == "Accept") {
                if (pressed) { if (!acceptBlocked) acceptDown = true; }
                else {
                    var applyNow:Boolean = !acceptBlocked && acceptDown;
                    acceptBlocked = acceptDown = false;
                    if (applyNow) applyCurrentChoice();
                }
            } else if (pressed && (name == "Left" || name == "LShoulder")) {
                stepChoice(-1);
            } else if (pressed && (name == "Right" || name == "RShoulder")) {
                stepChoice(1);
            }
            return true;
        }

        private function canApplySelected():Boolean
        {
            if (!row || !row.editable || items.length <= 1) return false;
            var choice:Object = selectedChoice;
            return Boolean(choice && choice.value !== row.value);
        }

        private function applyCurrentChoice():void
        {
            if (!canApplySelected() || onApply == null) return;
            onApply(row, selectedChoice.value);
        }

        private function stepChoice(delta:int):void
        {
            if (items.length <= 1) return;
            selectIndex((selected + delta + items.length) % items.length);
        }

        private function selectIndex(index:int):void
        {
            if (index < 0 || index >= items.length || index == selected) return;
            selected = index;
            render();
            previewImage.load(items[selected].path, true);
        }

        private function layout():void
        {
            var multiChoice:Boolean = items.length > 1;
            var footerBottom:Number = BOX_HEIGHT - 20;
            var actionY:Number = footerBottom - ACTION_HEIGHT;
            var stripY:Number = actionY - CHOICE_HEIGHT - 14;
            var imageBottom:Number = multiChoice ? stripY - 14 : actionY - 14;
            var frameHeight:Number = Math.max(220, imageBottom - HEADER_HEIGHT);
            viewportHeight = frameHeight;
            paintViewportFrame();
            previewImage.resize(INNER_WIDTH - 2, frameHeight - 2);

            choiceStrip.visible = multiChoice;
            choiceStrip.y = stripY;

            closeButton.x = PAD_X + INNER_WIDTH - CLOSE_WIDTH;
            closeButton.y = actionY;
            applyButton.x = closeButton.x - APPLY_WIDTH - 12;
            applyButton.y = actionY;
            applyButton.visible = multiChoice && Boolean(row && row.editable);

            var helpRight:Number = (applyButton.visible ? applyButton.x : closeButton.x) - 20;
            help.width = Math.max(240, helpRight - PAD_X);
            help.y = actionY + Math.round((ACTION_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 3;
            var controlsKey:String = multiChoice ? (row && row.editable ? "preview.controlsBrowse" : "preview.controlsReadOnly") : "preview.controlsStatic";
            MenuStyle.fit(help, tr(controlsKey));
        }

        private function paintViewportFrame():void
        {
            viewportFrame.graphics.clear();
            if (viewportHeight <= 0) return;
            viewportFrame.graphics.lineStyle(1, MenuPalette.active.panelBorder);
            viewportFrame.graphics.drawRect(0, 0, INNER_WIDTH, viewportHeight);
            viewportFrame.graphics.lineStyle();
        }

        private function render():void
        {
            var choice:Object = selectedChoice;
            var isCurrent:Boolean = Boolean(row && choice && choice.value === row.value);
            currentTag.visible = items.length > 1 && isCurrent;
            valueBadge.visible = Boolean(choice && choice.label);
            if (valueBadge.visible) {
                var counter:String = items.length > 1 ? "  (" + (selected + 1) + " / " + items.length + ")" : "";
                MenuStyle.fit(valueBadge, String(choice.label) + counter);
            }
            renderChoices();
            renderActionButtons();
        }

        private function renderChoices():void
        {
            // Keep prevArrow and nextArrow as the first two children; rebuild pill sprites cleanly.
            while (choiceStrip.numChildren > 2) choiceStrip.removeChildAt(2);
            if (items.length <= 1) {
                prevArrow.visible = nextArrow.visible = false;
                return;
            }
            var count:int = items.length;
            var windowed:Boolean = count > MAX_VISIBLE_PILLS;
            var visibleCount:int = windowed ? MAX_VISIBLE_PILLS : count;
            var startIndex:int = 0;
            if (windowed) {
                startIndex = Math.max(0, Math.min(selected - Math.floor(visibleCount / 2), count - visibleCount));
            }
            prevArrow.visible = nextArrow.visible = windowed;
            var available:Number = windowed ? INNER_WIDTH - (ARROW_WIDTH + CHOICE_GAP) * 2 : INNER_WIDTH;
            var pillWidth:Number = Math.min(280, Math.floor((available - CHOICE_GAP * (visibleCount - 1)) / visibleCount));
            var totalWidth:Number = pillWidth * visibleCount + CHOICE_GAP * (visibleCount - 1);
            var startX:Number = windowed ? ARROW_WIDTH + CHOICE_GAP + Math.round((available - totalWidth) / 2) :
                Math.round((INNER_WIDTH - totalWidth) / 2);

            if (windowed) {
                prevArrow.x = 0; prevArrow.y = 0;
                nextArrow.x = INNER_WIDTH - ARROW_WIDTH; nextArrow.y = 0;
                paintArrow(prevArrow, prevLabel);
                paintArrow(nextArrow, nextLabel);
            }

            for (var slot:int = 0; slot < visibleCount; ++slot) {
                var idx:int = startIndex + slot;
                var choice:Object = items[idx];
                var active:Boolean = idx == selected;
                var hovered:Boolean = idx == hoveredChoice;
                var isCurrent:Boolean = Boolean(row && choice.value === row.value);

                var pill:Sprite = new Sprite();
                pill.name = "previewChoice_" + idx;
                pill.x = startX + slot * (pillWidth + CHOICE_GAP);
                pill.y = 0;
                pill.buttonMode = true;
                pill.mouseChildren = false;

                pill.graphics.beginFill(active ? MenuPalette.active.selectionFill : hovered ? MenuPalette.active.rowHover : MenuPalette.active.row);
                pill.graphics.lineStyle(1, active ? MenuPalette.active.selectionFill : MenuPalette.active.line);
                pill.graphics.drawRect(0, 0, pillWidth, CHOICE_HEIGHT);
                pill.graphics.endFill();
                pill.graphics.lineStyle();

                var label:TextField = MenuStyle.field("", isCurrent ? 28 : 12, Math.round((CHOICE_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                    pillWidth - (isCurrent ? 40 : 24), CHOICE_HEIGHT, MenuStyle.SMALL_SIZE,
                    active ? MenuPalette.active.selectionText : MenuPalette.active.text, true);
                MenuStyle.align(label, "center");
                MenuStyle.fit(label, String(choice.label));
                pill.addChild(label);
                if (isCurrent) {
                    var textCenterLeft:Number = label.x + (label.width - label.textWidth) / 2;
                    var diamondX:Number = Math.max(15, Math.round(textCenterLeft - 14));
                    MenuStyle.diamond(pill.graphics, diamondX, CHOICE_HEIGHT / 2, active ? MenuPalette.active.selectionAccent : MenuPalette.active.accent);
                }

                pill.addEventListener(MouseEvent.MOUSE_DOWN, makeChoicePress(idx));
                pill.addEventListener(MouseEvent.ROLL_OVER, makeChoiceHover(idx, true));
                pill.addEventListener(MouseEvent.ROLL_OUT, makeChoiceHover(idx, false));
                choiceStrip.addChild(pill);
            }
        }

        private function paintArrow(button:Sprite, label:TextField):void
        {
            var hovered:Boolean = hoveredButton == button;
            button.graphics.clear();
            button.graphics.beginFill(hovered ? MenuPalette.active.rowHover : MenuPalette.active.row);
            button.graphics.lineStyle(1, hovered ? MenuPalette.active.text : MenuPalette.active.line);
            button.graphics.drawRect(0, 0, ARROW_WIDTH, CHOICE_HEIGHT);
            button.graphics.endFill();
            label.textColor = MenuPalette.active.text;
        }

        private function renderActionButtons():void
        {
            if (applyButton.visible) {
                var enabled:Boolean = canApplySelected();
                var hovered:Boolean = enabled && hoveredButton == applyButton;
                applyButton.buttonMode = enabled;
                applyButton.graphics.clear();
                applyButton.graphics.beginFill(enabled ? (hovered ? MenuPalette.active.selectionFill : MenuPalette.active.accent) : MenuPalette.active.row);
                applyButton.graphics.lineStyle(1, enabled ? MenuPalette.active.selectionFill : MenuPalette.active.panelBorder);
                applyButton.graphics.drawRect(0, 0, APPLY_WIDTH, ACTION_HEIGHT);
                applyButton.graphics.endFill();
                applyLabel.textColor = enabled ? MenuPalette.active.selectionText : MenuPalette.active.muted;
                MenuStyle.fit(applyLabel, tr(enabled ? "preview.apply" : "preview.current"));
            }

            var closeHovered:Boolean = hoveredButton == closeButton;
            closeButton.graphics.clear();
            closeButton.graphics.beginFill(closeHovered ? MenuPalette.active.rowHover : MenuPalette.active.row);
            closeButton.graphics.lineStyle(1, closeHovered ? MenuPalette.active.text : MenuPalette.active.line);
            closeButton.graphics.drawRect(0, 0, CLOSE_WIDTH, ACTION_HEIGHT);
            closeButton.graphics.endFill();
            closeLabel.textColor = MenuPalette.active.text;
        }

        private function makeChoicePress(index:int):Function
        {
            return function(event:MouseEvent):void {
                event.stopPropagation();
                selectIndex(index);
            };
        }

        private function makeChoiceHover(index:int, over:Boolean):Function
        {
            return function(event:MouseEvent):void {
                hoveredChoice = over ? index : (hoveredChoice == index ? -1 : hoveredChoice);
                renderChoices();
            };
        }

        private function buttonHover(event:MouseEvent):void
        {
            hoveredButton = event.type == MouseEvent.ROLL_OVER ? event.currentTarget as Sprite : null;
            if (prevArrow.visible) {
                paintArrow(prevArrow, prevLabel);
                paintArrow(nextArrow, nextLabel);
            }
            renderActionButtons();
        }

        private function backdropPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            close();
        }

        private function consumePanelMouse(event:MouseEvent):void
        {
            event.stopPropagation();
        }

        private function stepPrevPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            stepChoice(-1);
        }

        private function stepNextPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            stepChoice(1);
        }

        private function applyPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            applyCurrentChoice();
        }

        private function closePressed(event:MouseEvent):void
        {
            event.stopPropagation();
            close();
        }

        private function wheelStep(event:MouseEvent):void
        {
            event.stopPropagation();
            if (items.length > 1 && event.delta) stepChoice(event.delta < 0 ? 1 : -1);
        }
    }
}
