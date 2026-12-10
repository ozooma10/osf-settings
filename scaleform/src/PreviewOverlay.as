package
{
    import flash.display.Sprite;
    import flash.events.MouseEvent;
    import flash.geom.Point;
    import flash.geom.Rectangle;
    import flash.text.TextField;
    import flash.utils.getTimer;

    // Modal lightbox for inspecting setting preview images at full size, cycling scenes,
    // and comparing two choices side-by-side with a draggable split slider.
    public final class PreviewOverlay extends Sprite
    {
        private static const BOX_WIDTH:Number = 1440;
        private static const BOX_HEIGHT:Number = CONFIG::largeText ? 980 : 968;
        private static const BOX_X:Number = (1920 - BOX_WIDTH) / 2;
        private static const BOX_Y:Number = (1080 - BOX_HEIGHT) / 2;
        private static const PAD_X:Number = 28;
        private static const INNER_WIDTH:Number = BOX_WIDTH - PAD_X * 2;
        private static const HEADER_HEIGHT:Number = CONFIG::largeText ? 90 : 82;
        private static const SCENE_HEIGHT:Number = CONFIG::largeText ? 38 : 34;
        private static const SCENE_ARROW_WIDTH:Number = 36;
        private static const SCENE_GAP:Number = 8;
        private static const MAX_VISIBLE_SCENES:int = 6;
        private static const CHOICE_HEIGHT:Number = CONFIG::largeText ? 46 : 40;
        private static const ACTION_HEIGHT:Number = CONFIG::largeText ? 46 : 40;
        private static const CHOICE_GAP:Number = 10;
        private static const ARROW_WIDTH:Number = 44;
        private static const MAX_VISIBLE_PILLS:int = 6;
        private static const SPLIT_WIDTH:Number = CONFIG::largeText ? 210 : 186;
        private static const APPLY_WIDTH:Number = CONFIG::largeText ? 236 : 206;
        private static const CLOSE_WIDTH:Number = CONFIG::largeText ? 144 : 128;
        private static const SPLIT_STEP:Number = 0.04;
        private static const SPLIT_HOLD_DELAY_MS:int = 180;
        private static const SPLIT_HOLD_SPEED:Number = 0.55;
        private static const TAG_HEIGHT:Number = CONFIG::largeText ? 36 : 32;
        private static const TAG_MAX_WIDTH:Number = 380;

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
        private var splitLeftClip:Sprite = new Sprite();
        private var splitLeftImage:SettingPreview;
        private var splitHitArea:Sprite = new Sprite();
        private var splitDivider:Sprite = new Sprite();
        private var splitLeftTag:Sprite = new Sprite();
        private var splitLeftLabel:TextField;
        private var splitRightTag:Sprite = new Sprite();
        private var splitRightLabel:TextField;
        private var sceneStrip:Sprite = new Sprite();
        private var sceneTitle:TextField;
        private var scenePrevArrow:Sprite = new Sprite();
        private var sceneNextArrow:Sprite = new Sprite();
        private var scenePrevLabel:TextField;
        private var sceneNextLabel:TextField;
        private var sceneCounter:TextField;
        private var choiceStrip:Sprite = new Sprite();
        private var prevArrow:Sprite = new Sprite();
        private var nextArrow:Sprite = new Sprite();
        private var prevLabel:TextField;
        private var nextLabel:TextField;
        private var help:TextField;
        private var splitButton:Sprite = new Sprite();
        private var splitLabel:TextField;
        private var applyButton:Sprite = new Sprite();
        private var applyLabel:TextField;
        private var closeButton:Sprite = new Sprite();
        private var closeLabel:TextField;

        private var row:Object;
        private var items:Array = [];
        private var choicePills:Array = [];
        private var scenePills:Array = [];
        private var selected:int = 0;
        private var scene:int = 0;
        private var lastClosedScene:int = 0;
        private var lastClosedMod:String = "";
        private var lastClosedKey:String = "";
        private var splitMode:Boolean = false;
        private var splitRatio:Number = 0.5;
        private var splitSide:int = 1; // 0 = Left, 1 = Right
        private var leftIndex:int = 0;
        private var rightIndex:int = 1;
        private var slideDir:int = 0;
        private var slideHoldStart:int = 0;
        private var slideLastTick:int = 0;
        private var draggingSplit:Boolean = false;
        private var splitHovered:Boolean = false;
        private var hoveredChoice:int = -1;
        private var hoveredScene:int = -1;
        private var hoveredButton:Sprite;
        private var acceptBlocked:Boolean = false;
        private var acceptDown:Boolean = false;
        private var splitKeyDown:Boolean = false;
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
            viewportFrame.mouseEnabled = false;
            viewportFrame.mouseChildren = true;
            panel.addChild(viewportFrame);

            previewImage = new SettingPreview(code);
            previewImage.name = "previewOverlayImage";
            previewImage.x = 1; previewImage.y = 1;
            previewImage.mouseEnabled = previewImage.mouseChildren = false;
            viewportFrame.addChild(previewImage);

            splitLeftClip.x = 1; splitLeftClip.y = 1;
            splitLeftClip.mouseEnabled = splitLeftClip.mouseChildren = false;
            splitLeftClip.visible = false;
            splitLeftImage = new SettingPreview(code);
            splitLeftImage.name = "previewOverlayLeftImage";
            splitLeftImage.mouseEnabled = splitLeftImage.mouseChildren = false;
            splitLeftClip.addChild(splitLeftImage);
            viewportFrame.addChild(splitLeftClip);

            splitHitArea.name = "previewOverlaySplitArea";
            splitHitArea.x = 1; splitHitArea.y = 1;
            splitHitArea.buttonMode = true;
            splitHitArea.visible = false;
            splitHitArea.addEventListener(MouseEvent.MOUSE_DOWN, splitAreaPressed);
            splitHitArea.addEventListener(MouseEvent.ROLL_OVER, splitAreaHover);
            splitHitArea.addEventListener(MouseEvent.ROLL_OUT, splitAreaHover);
            viewportFrame.addChild(splitHitArea);

            splitDivider.name = "previewOverlayDivider";
            splitDivider.y = 1;
            splitDivider.mouseEnabled = splitDivider.mouseChildren = false;
            splitDivider.visible = false;
            viewportFrame.addChild(splitDivider);

            splitLeftTag.name = "previewOverlaySplitLeft";
            splitLeftTag.buttonMode = true; splitLeftTag.mouseChildren = false; splitLeftTag.visible = false;
            splitLeftLabel = MenuStyle.field("", 14, Math.round((TAG_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                TAG_MAX_WIDTH - 28, TAG_HEIGHT, MenuStyle.SMALL_SIZE, MenuPalette.active.text, true);
            splitLeftTag.addChild(splitLeftLabel);
            splitLeftTag.addEventListener(MouseEvent.MOUSE_DOWN, splitLeftTagPressed);
            splitLeftTag.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            splitLeftTag.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            viewportFrame.addChild(splitLeftTag);

            splitRightTag.name = "previewOverlaySplitRight";
            splitRightTag.buttonMode = true; splitRightTag.mouseChildren = false; splitRightTag.visible = false;
            splitRightLabel = MenuStyle.field("", 14, Math.round((TAG_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                TAG_MAX_WIDTH - 28, TAG_HEIGHT, MenuStyle.SMALL_SIZE, MenuPalette.active.text, true);
            MenuStyle.align(splitRightLabel, "right");
            splitRightTag.addChild(splitRightLabel);
            splitRightTag.addEventListener(MouseEvent.MOUSE_DOWN, splitRightTagPressed);
            splitRightTag.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            splitRightTag.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            viewportFrame.addChild(splitRightTag);

            sceneStrip.name = "previewOverlayScenes";
            sceneStrip.x = PAD_X;
            sceneStrip.visible = false;
            panel.addChild(sceneStrip);

            var sceneLabelWidth:Number = CONFIG::largeText ? 110 : 92;
            sceneTitle = MenuStyle.field(tr("preview.scene"), 0, Math.round((SCENE_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                sceneLabelWidth, SCENE_HEIGHT, MenuStyle.SMALL_SIZE - 1, MenuPalette.active.muted, true);
            sceneStrip.addChild(sceneTitle);

            scenePrevArrow.name = "previewScenePrev";
            scenePrevArrow.buttonMode = true; scenePrevArrow.mouseChildren = false;
            scenePrevLabel = MenuStyle.field("<", 0, Math.round((SCENE_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                SCENE_ARROW_WIDTH, SCENE_HEIGHT, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.text, true);
            MenuStyle.align(scenePrevLabel, "center");
            scenePrevArrow.addChild(scenePrevLabel);
            scenePrevArrow.addEventListener(MouseEvent.MOUSE_DOWN, stepScenePrevPressed);
            scenePrevArrow.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            scenePrevArrow.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            sceneStrip.addChild(scenePrevArrow);

            sceneNextArrow.name = "previewSceneNext";
            sceneNextArrow.buttonMode = true; sceneNextArrow.mouseChildren = false;
            sceneNextLabel = MenuStyle.field(">", 0, Math.round((SCENE_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                SCENE_ARROW_WIDTH, SCENE_HEIGHT, MenuStyle.SMALL_SIZE + 1, MenuPalette.active.text, true);
            MenuStyle.align(sceneNextLabel, "center");
            sceneNextArrow.addChild(sceneNextLabel);
            sceneNextArrow.addEventListener(MouseEvent.MOUSE_DOWN, stepSceneNextPressed);
            sceneNextArrow.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            sceneNextArrow.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            sceneStrip.addChild(sceneNextArrow);

            sceneCounter = MenuStyle.field("", INNER_WIDTH - 92, Math.round((SCENE_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                92, SCENE_HEIGHT, MenuStyle.SMALL_SIZE - 1, MenuPalette.active.muted, true);
            MenuStyle.align(sceneCounter, "right");
            sceneStrip.addChild(sceneCounter);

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

            help = MenuStyle.field("", PAD_X, 0, INNER_WIDTH - SPLIT_WIDTH - APPLY_WIDTH - CLOSE_WIDTH - 52, MenuStyle.SMALL_SIZE + 14, MenuStyle.SMALL_SIZE, MenuPalette.active.muted, true);
            panel.addChild(help);

            splitButton.name = "previewOverlaySplit";
            splitButton.buttonMode = true; splitButton.mouseChildren = false;
            splitLabel = MenuStyle.field("", 10, Math.round((ACTION_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 3, SPLIT_WIDTH - 20, ACTION_HEIGHT, MenuStyle.SMALL_SIZE, MenuPalette.active.text, true);
            MenuStyle.align(splitLabel, "center");
            splitButton.addChild(splitLabel);
            splitButton.addEventListener(MouseEvent.MOUSE_DOWN, splitTogglePressed);
            splitButton.addEventListener(MouseEvent.ROLL_OVER, buttonHover);
            splitButton.addEventListener(MouseEvent.ROLL_OUT, buttonHover);
            panel.addChild(splitButton);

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
        public function get selectedIndex():int { return splitMode ? (splitSide == 0 ? leftIndex : rightIndex) : selected; }
        public function get selectedChoice():Object
        {
            var idx:int = selectedIndex;
            return idx >= 0 && idx < items.length ? items[idx] : null;
        }
        public function get choiceCount():int { return items.length; }
        public function get splitView():Boolean { return visible && splitMode; }
        public function get splitRatioValue():Number { return splitRatio; }
        public function get activeSplitSide():int { return splitSide; }
        public function get leftChoiceIndex():int { return splitMode ? leftIndex : -1; }
        public function get rightChoiceIndex():int { return splitMode ? rightIndex : -1; }
        public function get leftPreviewPath():String { return visible && splitMode ? splitLeftImage.path : ""; }
        public function get rightPreviewPath():String { return visible && splitMode ? previewImage.path : ""; }
        public function get sceneIndex():int { return visible ? scene : 0; }
        public function get sceneCount():int { return visible ? activeSceneCount() : 0; }
        public function get sceneLabel():String { return visible ? activeSceneLabel(scene) : ""; }
        public function get lastSceneIndex():int { return lastClosedScene; }
        public function matchesClosedRow(target:Object):Boolean
        {
            return Boolean(target && lastClosedMod && target.mod == lastClosedMod && target.key == lastClosedKey);
        }

        public function get previewPath():String
        {
            if (!visible) return "";
            if (splitMode) return splitSide == 0 ? splitLeftImage.path : previewImage.path;
            return previewImage.path;
        }

        public function get previewState():String
        {
            if (!visible) return "empty";
            if (!splitMode) return previewImage.state;
            var leftState:String = splitLeftImage.state;
            var rightState:String = previewImage.state;
            if (leftState == "error" || rightState == "error") return "error";
            if (leftState == "loading" || rightState == "loading") return "loading";
            if (leftState == "swapping" || rightState == "swapping") return "swapping";
            if (leftState == "loaded" && rightState == "loaded") return "loaded";
            return "empty";
        }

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

            eyebrow.textColor = help.textColor = sceneTitle.textColor = sceneCounter.textColor = MenuPalette.active.muted;
            heading.textColor = valueBadge.textColor = MenuPalette.active.text;
            currentTag.textColor = MenuPalette.active.accent;
            MenuStyle.setText(eyebrow, eyebrow.text);
            MenuStyle.setText(heading, heading.text);
            MenuStyle.setText(currentTag, currentTag.text);
            MenuStyle.setText(valueBadge, valueBadge.text);
            MenuStyle.setText(sceneTitle, sceneTitle.text);
            MenuStyle.setText(sceneCounter, sceneCounter.text);
            MenuStyle.setText(help, help.text);
            previewImage.applyPalette();
            splitLeftImage.applyPalette();
            if (visible) { paintViewportFrame(); render(); }
        }

        public function open(targetRow:Object, acceptHeld:Boolean, initialScene:int = 0):void
        {
            var nextChoices:Array = SettingPreview.choicesFor(targetRow);
            if (!targetRow || !nextChoices.length) return;
            endSplitDrag();
            row = targetRow;
            items = nextChoices;
            selected = 0;
            for (var i:int = 0; i < items.length; ++i) {
                if (items[i].value === row.value) { selected = i; break; }
            }
            splitMode = false;
            splitRatio = 0.5;
            splitSide = 1;
            leftIndex = 0;
            rightIndex = items.length > 1 ? 1 : 0;
            slideDir = 0;
            scene = Math.max(0, initialScene);
            clampScene();
            lastClosedScene = scene;
            lastClosedMod = String(row.mod || "");
            lastClosedKey = String(row.key || "");
            hoveredChoice = -1;
            hoveredScene = -1;
            hoveredButton = null;
            splitHovered = false;
            acceptBlocked = acceptHeld;
            acceptDown = false;
            splitKeyDown = false;
            MenuStyle.fit(heading, String(row.title || ""));
            visible = true;
            layout();
            render();
            loadImages(false);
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
            lastClosedScene = scene;
            lastClosedMod = row ? String(row.mod || "") : "";
            lastClosedKey = row ? String(row.key || "") : "";
            slideDir = 0;
            endSplitDrag();
            visible = false;
            row = null;
            items = [];
            clearChoicePills();
            clearScenePills();
            selected = 0;
            scene = 0;
            splitMode = false;
            splitRatio = 0.5;
            splitSide = 1;
            leftIndex = 0;
            rightIndex = 1;
            hoveredChoice = -1;
            hoveredScene = -1;
            hoveredButton = null;
            splitHovered = false;
            acceptBlocked = acceptDown = splitKeyDown = false;
            previewImage.clear();
            splitLeftImage.clear();
            splitLeftClip.visible = splitHitArea.visible = splitDivider.visible = false;
            splitLeftTag.visible = splitRightTag.visible = false;
            if (onClosed != null) onClosed();
        }

        public function dispose():void
        {
            slideDir = 0;
            endSplitDrag();
            visible = false;
            row = null;
            items = [];
            clearChoicePills();
            clearScenePills();
            previewImage.dispose();
            splitLeftImage.dispose();
        }

        // Smooth continuous slider motion while holding Left/Right on a gamepad stick, D-pad, or keyboard.
        public function advance():void
        {
            if (!visible || !splitMode || slideDir == 0 || draggingSplit) return;
            var now:int = getTimer();
            if (now - slideHoldStart < SPLIT_HOLD_DELAY_MS) {
                slideLastTick = now;
                return;
            }
            var dt:Number = Math.max(0, Math.min(0.1, (now - slideLastTick) / 1000));
            slideLastTick = now;
            if (dt > 0) setSplitRatio(splitRatio + slideDir * SPLIT_HOLD_SPEED * dt);
        }

        public function userEvent(name:String, pressed:Boolean):Boolean
        {
            if (!visible) return false;
            if (name == "Cancel") {
                if (!pressed) close();
                return true;
            }
            if (name == "Accept") {
                if (pressed) { if (!acceptBlocked) acceptDown = true; }
                else {
                    var applyNow:Boolean = !acceptBlocked && acceptDown;
                    acceptBlocked = acceptDown = false;
                    if (applyNow) applyCurrentChoice();
                }
                return true;
            }
            if (name == "YButton") {
                if (pressed) {
                    if (!splitKeyDown) {
                        splitKeyDown = true;
                        toggleSplitView();
                    }
                } else {
                    splitKeyDown = false;
                }
                return true;
            }
            if (name == "Up" || name == "PageUp") {
                if (pressed && activeSceneCount() > 1) stepScene(-1);
                return true;
            }
            if (name == "Down" || name == "PageDown") {
                if (pressed && activeSceneCount() > 1) stepScene(1);
                return true;
            }
            if (name == "Left") {
                if (splitMode) {
                    if (pressed) {
                        if (slideDir != -1) {
                            slideDir = -1;
                            slideHoldStart = slideLastTick = getTimer();
                            nudgeSplit(-SPLIT_STEP);
                        }
                    } else if (slideDir == -1) {
                        slideDir = 0;
                    }
                } else if (pressed) {
                    if (items.length > 1) stepChoice(-1);
                    else if (activeSceneCount() > 1) stepScene(-1);
                }
                return true;
            }
            if (name == "Right") {
                if (splitMode) {
                    if (pressed) {
                        if (slideDir != 1) {
                            slideDir = 1;
                            slideHoldStart = slideLastTick = getTimer();
                            nudgeSplit(SPLIT_STEP);
                        }
                    } else if (slideDir == 1) {
                        slideDir = 0;
                    }
                } else if (pressed) {
                    if (items.length > 1) stepChoice(1);
                    else if (activeSceneCount() > 1) stepScene(1);
                }
                return true;
            }
            if (name == "LShoulder") {
                if (pressed) {
                    if (splitMode) stepSplitSide(0);
                    else if (items.length > 1) stepChoice(-1);
                    else if (activeSceneCount() > 1) stepScene(-1);
                }
                return true;
            }
            if (name == "RShoulder") {
                if (pressed) {
                    if (splitMode) stepSplitSide(1);
                    else if (items.length > 1) stepChoice(1);
                    else if (activeSceneCount() > 1) stepScene(1);
                }
                return true;
            }
            // Anything else stays unhandled: a mouse button arrives as a disabled named event, and
            // only when the movie declines it does the engine forward the real Scaleform click.
            return false;
        }

        private function activeSceneCount():int
        {
            if (!items.length) return 0;
            if (splitMode) {
                var leftCount:int = choiceSceneCount(leftIndex);
                var rightCount:int = choiceSceneCount(rightIndex);
                return Math.max(leftCount, rightCount);
            }
            return choiceSceneCount(selected);
        }

        private function choiceSceneCount(index:int):int
        {
            if (index < 0 || index >= items.length) return 0;
            var images:Array = items[index].images as Array;
            return images ? images.length : (items[index].path ? 1 : 0);
        }

        private function exactSceneLabel(choice:Object, idx:int):String
        {
            if (!choice) return "";
            var images:Array = choice.images as Array;
            if (images && idx >= 0 && idx < images.length && images[idx].label) return String(images[idx].label);
            return "";
        }

        private function activeSceneLabel(idx:int):String
        {
            if (splitMode) {
                var leftLabel:String = exactSceneLabel(items[leftIndex], idx);
                if (leftLabel) return leftLabel;
                return exactSceneLabel(items[rightIndex], idx);
            }
            return exactSceneLabel(selectedChoice, idx);
        }

        private function clampScene():void
        {
            var total:int = activeSceneCount();
            scene = total > 0 ? Math.max(0, Math.min(scene, total - 1)) : 0;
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
            if (index < 0 || index >= items.length) return;
            if (splitMode) {
                if (index == leftIndex) {
                    if (splitSide != 0) {
                        splitSide = 0;
                        selected = leftIndex;
                        render();
                    }
                    return;
                }
                if (index == rightIndex) {
                    if (splitSide != 1) {
                        splitSide = 1;
                        selected = rightIndex;
                        render();
                    }
                    return;
                }
                if (splitSide == 0) leftIndex = index;
                else rightIndex = index;
                selected = index;
                clampScene();
                layout();
                render();
                loadImages(true);
                return;
            }
            if (index == selected) return;
            selected = index;
            clampScene();
            layout();
            render();
            loadImages(true);
        }

        private function stepSplitSide(side:int):void
        {
            if (!splitMode || items.length < 2) return;
            splitSide = side == 0 ? 0 : 1;
            if (items.length == 2) {
                selected = splitSide == 0 ? leftIndex : rightIndex;
                render();
                return;
            }
            var cur:int = splitSide == 0 ? leftIndex : rightIndex;
            var other:int = splitSide == 0 ? rightIndex : leftIndex;
            var next:int = (cur + 1) % items.length;
            if (next == other) next = (next + 1) % items.length;
            if (splitSide == 0) leftIndex = next;
            else rightIndex = next;
            selected = next;
            clampScene();
            layout();
            render();
            loadImages(true);
        }

        private function stepActiveSplitChoice(delta:int):void
        {
            if (!splitMode || items.length < 2) return;
            if (items.length == 2) {
                splitSide = splitSide == 0 ? 1 : 0;
                selected = splitSide == 0 ? leftIndex : rightIndex;
                render();
                return;
            }
            var cur:int = splitSide == 0 ? leftIndex : rightIndex;
            var other:int = splitSide == 0 ? rightIndex : leftIndex;
            var next:int = (cur + delta + items.length) % items.length;
            if (next == other) next = (next + delta + items.length) % items.length;
            if (splitSide == 0) leftIndex = next;
            else rightIndex = next;
            selected = next;
            clampScene();
            layout();
            render();
            loadImages(true);
        }

        private function stepScene(delta:int):void
        {
            var total:int = activeSceneCount();
            if (total <= 1) return;
            selectScene((scene + delta + total) % total);
        }

        private function selectScene(index:int):void
        {
            var total:int = activeSceneCount();
            if (index < 0 || index >= total || index == scene) return;
            scene = index;
            render();
            loadImages(true);
        }

        public function toggleSplitView():void
        {
            if (!visible || items.length < 2) return;
            slideDir = 0;
            endSplitDrag();
            if (!splitMode) {
                splitMode = true;
                splitRatio = 0.5;
                if (items.length == 2) {
                    leftIndex = 0;
                    rightIndex = 1;
                    splitSide = row && items[1].value !== row.value ? 1 : (row && items[0].value !== row.value ? 0 : selected);
                } else {
                    var savedIdx:int = 0;
                    for (var i:int = 0; i < items.length; ++i) {
                        if (row && items[i].value === row.value) { savedIdx = i; break; }
                    }
                    if (selected != savedIdx) {
                        leftIndex = savedIdx;
                        rightIndex = selected;
                    } else {
                        leftIndex = selected;
                        rightIndex = (selected + 1) % items.length;
                    }
                    splitSide = 1;
                }
                selected = splitSide == 0 ? leftIndex : rightIndex;
            } else {
                selected = splitSide == 0 ? leftIndex : rightIndex;
                splitMode = false;
            }
            clampScene();
            layout();
            render();
            loadImages(true);
        }

        public function setSplitRatio(next:Number):void
        {
            var clamped:Number = Math.max(0, Math.min(1, next));
            if (Math.abs(clamped - splitRatio) < 0.0005 && !draggingSplit) return;
            splitRatio = clamped;
            if (visible && splitMode) updateSplitVisuals();
        }

        private function nudgeSplit(delta:Number):void
        {
            setSplitRatio(Math.round((splitRatio + delta) * 100) / 100);
        }

        private function loadImages(keepPrevious:Boolean):void
        {
            if (splitMode) {
                var leftImg:Object = SettingPreview.imageAt(items[leftIndex], scene);
                var rightImg:Object = SettingPreview.imageAt(items[rightIndex], scene);
                splitLeftImage.load(leftImg ? leftImg.path : "", keepPrevious);
                previewImage.load(rightImg ? rightImg.path : "", keepPrevious);
                updateSplitVisuals();
            } else {
                splitLeftImage.clear();
                splitLeftClip.visible = false;
                var img:Object = SettingPreview.imageAt(selectedChoice, scene);
                previewImage.load(img ? img.path : "", keepPrevious);
            }
        }

        private function layout():void
        {
            var multiChoice:Boolean = items.length > 1;
            var multiScene:Boolean = activeSceneCount() > 1;
            var footerBottom:Number = BOX_HEIGHT - 20;
            var actionY:Number = footerBottom - ACTION_HEIGHT;
            var nextTop:Number = actionY;
            var choiceY:Number = 0;
            if (multiChoice) {
                choiceY = nextTop - CHOICE_HEIGHT - 14;
                nextTop = choiceY;
            }
            var sceneY:Number = 0;
            if (multiScene) {
                sceneY = nextTop - SCENE_HEIGHT - 10;
                nextTop = sceneY;
            }
            var imageBottom:Number = nextTop - 14;
            var frameHeight:Number = Math.max(220, imageBottom - HEADER_HEIGHT);
            viewportHeight = frameHeight;
            paintViewportFrame();

            var imgW:Number = INNER_WIDTH - 2;
            var imgH:Number = frameHeight - 2;
            previewImage.resize(imgW, imgH);
            splitLeftImage.resize(imgW, imgH);

            splitHitArea.graphics.clear();
            if (splitMode) {
                splitHitArea.graphics.beginFill(0x000000, 0);
                splitHitArea.graphics.drawRect(0, 0, imgW, imgH);
                splitHitArea.graphics.endFill();
            }
            splitHitArea.visible = splitMode;
            splitDivider.visible = splitMode;
            splitLeftTag.visible = splitRightTag.visible = splitMode;

            sceneStrip.visible = multiScene;
            sceneStrip.y = sceneY;

            choiceStrip.visible = multiChoice;
            choiceStrip.y = choiceY;

            closeButton.x = PAD_X + INNER_WIDTH - CLOSE_WIDTH;
            closeButton.y = actionY;
            applyButton.visible = multiChoice && Boolean(row && row.editable);
            applyButton.x = closeButton.x - APPLY_WIDTH - 12;
            applyButton.y = actionY;
            splitButton.visible = multiChoice;
            splitButton.x = (applyButton.visible ? applyButton.x : closeButton.x) - SPLIT_WIDTH - 12;
            splitButton.y = actionY;

            var helpRight:Number = (splitButton.visible ? splitButton.x : applyButton.visible ? applyButton.x : closeButton.x) - 20;
            help.width = Math.max(240, helpRight - PAD_X);
            help.y = actionY + Math.round((ACTION_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 3;
            var controlsKey:String;
            if (splitMode) {
                controlsKey = multiScene ? "preview.controlsSplitScenes" :
                    (row && row.editable ? "preview.controlsSplit" : "preview.controlsSplitReadOnly");
            } else if (multiChoice) {
                controlsKey = multiScene ?
                    (row && row.editable ? "preview.controlsBrowseScenes" : "preview.controlsReadOnlyScenes") :
                    (row && row.editable ? "preview.controlsBrowse" : "preview.controlsReadOnly");
            } else {
                controlsKey = multiScene ? "preview.controlsStaticScenes" : "preview.controlsStatic";
            }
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
            if (splitMode) {
                var leftLabel:String = items[leftIndex] ? String(items[leftIndex].label) : "";
                var rightLabel:String = items[rightIndex] ? String(items[rightIndex].label) : "";
                valueBadge.visible = Boolean(leftLabel || rightLabel);
                if (valueBadge.visible) {
                    MenuStyle.fit(valueBadge, leftLabel + "  |  " + rightLabel);
                }
            } else {
                var sceneText:String = activeSceneLabel(scene);
                var badgeText:String = choice && choice.label ? String(choice.label) : "";
                if (items.length > 1) {
                    badgeText += "  (" + (selected + 1) + " / " + items.length + ")";
                } else if (sceneText) {
                    badgeText = badgeText ? badgeText + "  |  " + sceneText : sceneText;
                }
                valueBadge.visible = badgeText.length > 0;
                if (valueBadge.visible) MenuStyle.fit(valueBadge, badgeText);
            }
            updateSplitVisuals();
            renderScenes();
            renderChoices();
            renderActionButtons();
        }

        private function updateSplitVisuals():void
        {
            if (!splitMode || viewportHeight <= 2) {
                splitLeftClip.visible = false;
                splitDivider.visible = false;
                splitLeftTag.visible = splitRightTag.visible = false;
                return;
            }
            var imgW:Number = INNER_WIDTH - 2;
            var imgH:Number = viewportHeight - 2;
            var splitX:Number = Math.round(imgW * splitRatio);
            if (splitX > 0) {
                splitLeftClip.visible = true;
                splitLeftClip.scrollRect = new Rectangle(0, 0, splitX, imgH);
            } else {
                splitLeftClip.visible = false;
            }

            splitDivider.visible = true;
            splitDivider.x = 1 + splitX;
            var activeLine:Boolean = draggingSplit || splitHovered;
            var lineColor:uint = activeLine ? MenuPalette.active.accent : MenuPalette.active.text;
            splitDivider.graphics.clear();
            // Subtle dark outline makes the split seam legible over both bright and dark scenes.
            splitDivider.graphics.beginFill(0x000000, 0.65);
            splitDivider.graphics.drawRect(-2, 0, 4, imgH);
            splitDivider.graphics.endFill();
            splitDivider.graphics.beginFill(lineColor, 0.95);
            splitDivider.graphics.drawRect(-1, 0, 2, imgH);
            splitDivider.graphics.endFill();

            var handleHalf:Number = 19;
            var handleY:Number = Math.round(imgH / 2);
            splitDivider.graphics.beginFill(MenuPalette.active.panel, 0.94);
            splitDivider.graphics.lineStyle(2, lineColor);
            splitDivider.graphics.drawRect(-handleHalf, handleY - handleHalf, handleHalf * 2, handleHalf * 2);
            splitDivider.graphics.endFill();
            splitDivider.graphics.lineStyle();
            // Left and right chevrons inside the grip handle.
            splitDivider.graphics.beginFill(lineColor);
            splitDivider.graphics.moveTo(-11, handleY);
            splitDivider.graphics.lineTo(-4, handleY - 6);
            splitDivider.graphics.lineTo(-4, handleY + 6);
            splitDivider.graphics.lineTo(-11, handleY);
            splitDivider.graphics.moveTo(11, handleY);
            splitDivider.graphics.lineTo(4, handleY - 6);
            splitDivider.graphics.lineTo(4, handleY + 6);
            splitDivider.graphics.lineTo(11, handleY);
            splitDivider.graphics.endFill();

            renderSplitCornerTags();
        }

        private function renderSplitCornerTags():void
        {
            if (!splitMode) return;
            var leftName:String = items[leftIndex] ? String(items[leftIndex].label) : "";
            var rightName:String = items[rightIndex] ? String(items[rightIndex].label) : "";
            paintSplitTag(splitLeftTag, splitLeftLabel, tr("preview.left") + "  |  " + leftName, splitSide == 0, hoveredButton == splitLeftTag, false);
            paintSplitTag(splitRightTag, splitRightLabel, rightName + "  |  " + tr("preview.right"), splitSide == 1, hoveredButton == splitRightTag, true);
            splitLeftTag.x = 14;
            splitLeftTag.y = 14;
            splitRightTag.y = 14;
        }

        private function paintSplitTag(tag:Sprite, field:TextField, text:String, active:Boolean, hovered:Boolean, alignRight:Boolean):void
        {
            tag.visible = true;
            field.x = 14;
            field.width = TAG_MAX_WIDTH - 28;
            field.textColor = active ? MenuPalette.active.text : MenuPalette.active.muted;
            MenuStyle.fit(field, text);
            var tagWidth:Number = Math.min(TAG_MAX_WIDTH, Math.max(110, Math.ceil(field.textWidth) + 40));
            field.width = tagWidth - 28;
            MenuStyle.fit(field, text);
            if (alignRight) tag.x = INNER_WIDTH - tagWidth - 14;
            tag.graphics.clear();
            tag.graphics.beginFill(hovered ? MenuPalette.active.rowHover : MenuPalette.active.ink, 0.86);
            tag.graphics.lineStyle(1, active ? MenuPalette.active.accent : (hovered ? MenuPalette.active.text : MenuPalette.active.line));
            tag.graphics.drawRect(0, 0, tagWidth, TAG_HEIGHT);
            tag.graphics.endFill();
            tag.graphics.lineStyle();
            if (active) {
                tag.graphics.beginFill(MenuPalette.active.accent);
                tag.graphics.drawRect(alignRight ? tagWidth - 4 : 0, 0, 4, TAG_HEIGHT);
                tag.graphics.endFill();
            }
        }

        private function clearScenePills():void
        {
            for each (var entry:Object in scenePills) {
                var pill:Sprite = entry.sprite as Sprite;
                pill.removeEventListener(MouseEvent.MOUSE_DOWN, scenePressed);
                pill.removeEventListener(MouseEvent.ROLL_OVER, sceneHovered);
                pill.removeEventListener(MouseEvent.ROLL_OUT, sceneHovered);
                if (pill.parent == sceneStrip) sceneStrip.removeChild(pill);
            }
            scenePills = [];
            hoveredScene = -1;
        }

        private function renderScenes():void
        {
            var count:int = activeSceneCount();
            if (count <= 1) {
                clearScenePills();
                sceneStrip.visible = false;
                return;
            }
            sceneStrip.visible = true;
            MenuStyle.setText(sceneCounter, (scene + 1) + " / " + count);

            var visibleCount:int = count > MAX_VISIBLE_SCENES ? MAX_VISIBLE_SCENES : count;
            var startIndex:int = 0;
            if (count > MAX_VISIBLE_SCENES) {
                startIndex = Math.max(0, Math.min(scene - Math.floor(visibleCount / 2), count - visibleCount));
            }
            var leftBound:Number = sceneTitle.width + 12;
            var rightBound:Number = INNER_WIDTH - sceneCounter.width - 12;
            var centerWidth:Number = Math.max(240, rightBound - leftBound);
            var availableForPills:Number = centerWidth - (SCENE_ARROW_WIDTH + SCENE_GAP) * 2;
            var pillWidth:Number = Math.min(220, Math.floor((availableForPills - SCENE_GAP * (visibleCount - 1)) / visibleCount));
            var pillsTotalWidth:Number = pillWidth * visibleCount + SCENE_GAP * (visibleCount - 1);
            var clusterWidth:Number = SCENE_ARROW_WIDTH * 2 + SCENE_GAP * 2 + pillsTotalWidth;
            var clusterX:Number = leftBound + Math.round((centerWidth - clusterWidth) / 2);

            scenePrevArrow.x = clusterX;
            scenePrevArrow.y = 0;
            sceneNextArrow.x = clusterX + clusterWidth - SCENE_ARROW_WIDTH;
            sceneNextArrow.y = 0;
            paintSmallArrow(scenePrevArrow, scenePrevLabel);
            paintSmallArrow(sceneNextArrow, sceneNextLabel);

            if (scenePills.length != visibleCount) {
                clearScenePills();
                for (var createSlot:int = 0; createSlot < visibleCount; ++createSlot) {
                    var newPill:Sprite = new Sprite();
                    newPill.buttonMode = true;
                    newPill.mouseChildren = false;
                    var newLabel:TextField = MenuStyle.field("", 10, Math.round((SCENE_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                        pillWidth - 20, SCENE_HEIGHT, MenuStyle.SMALL_SIZE - 1, MenuPalette.active.text, true);
                    MenuStyle.align(newLabel, "center");
                    newPill.addChild(newLabel);
                    newPill.addEventListener(MouseEvent.MOUSE_DOWN, scenePressed);
                    newPill.addEventListener(MouseEvent.ROLL_OVER, sceneHovered);
                    newPill.addEventListener(MouseEvent.ROLL_OUT, sceneHovered);
                    sceneStrip.addChild(newPill);
                    scenePills.push({sprite:newPill, label:newLabel, index:-1});
                }
            }

            var pillsStartX:Number = clusterX + SCENE_ARROW_WIDTH + SCENE_GAP;
            for (var slot:int = 0; slot < visibleCount; ++slot) {
                var idx:int = startIndex + slot;
                var active:Boolean = idx == scene;
                var hovered:Boolean = idx == hoveredScene;
                var entry:Object = scenePills[slot];
                var pill:Sprite = entry.sprite as Sprite;
                var label:TextField = entry.label as TextField;
                entry.index = idx;
                pill.name = "previewScene_" + idx;
                pill.x = pillsStartX + slot * (pillWidth + SCENE_GAP);
                pill.y = 0;

                pill.graphics.clear();
                pill.graphics.beginFill(active ? MenuPalette.active.rowHover : hovered ? MenuPalette.active.panelHover : MenuPalette.active.row);
                pill.graphics.lineStyle(1, active ? MenuPalette.active.accent : (hovered ? MenuPalette.active.text : MenuPalette.active.panelBorder));
                pill.graphics.drawRect(0, 0, pillWidth, SCENE_HEIGHT);
                pill.graphics.endFill();
                pill.graphics.lineStyle();
                if (active) {
                    pill.graphics.beginFill(MenuPalette.active.accent);
                    pill.graphics.drawRect(0, SCENE_HEIGHT - 3, pillWidth, 3);
                    pill.graphics.endFill();
                }

                var rawLabel:String = activeSceneLabel(idx);
                var displayLabel:String = rawLabel ? rawLabel : tr("preview.sceneNumber", {index:idx + 1});
                label.width = pillWidth - 20;
                label.textColor = active ? MenuPalette.active.text : MenuPalette.active.muted;
                MenuStyle.fit(label, displayLabel);
            }
        }

        private function clearChoicePills():void
        {
            for each (var entry:Object in choicePills) {
                var pill:Sprite = entry.sprite as Sprite;
                pill.removeEventListener(MouseEvent.MOUSE_DOWN, choicePressed);
                pill.removeEventListener(MouseEvent.ROLL_OVER, choiceHovered);
                pill.removeEventListener(MouseEvent.ROLL_OUT, choiceHovered);
                if (pill.parent == choiceStrip) choiceStrip.removeChild(pill);
            }
            choicePills = [];
            hoveredChoice = -1;
        }

        private function renderChoices():void
        {
            if (items.length <= 1) {
                clearChoicePills();
                prevArrow.visible = nextArrow.visible = false;
                return;
            }
            var count:int = items.length;
            var windowed:Boolean = count > MAX_VISIBLE_PILLS;
            var visibleCount:int = windowed ? MAX_VISIBLE_PILLS : count;
            var startIndex:int = 0;
            var focusIdx:int = selectedIndex;
            if (windowed) {
                startIndex = Math.max(0, Math.min(focusIdx - Math.floor(visibleCount / 2), count - visibleCount));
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

            // Reuse pill sprites in place so hovering or selecting never destroys the sprite under the cursor.
            if (choicePills.length != visibleCount) {
                clearChoicePills();
                for (var createSlot:int = 0; createSlot < visibleCount; ++createSlot) {
                    var newPill:Sprite = new Sprite();
                    newPill.buttonMode = true;
                    newPill.mouseChildren = false;
                    var newLabel:TextField = MenuStyle.field("", 12, Math.round((CHOICE_HEIGHT - MenuStyle.SMALL_SIZE) / 2) - 4,
                        pillWidth - 24, CHOICE_HEIGHT, MenuStyle.SMALL_SIZE, MenuPalette.active.text, true);
                    MenuStyle.align(newLabel, "center");
                    newPill.addChild(newLabel);
                    var newTag:TextField = MenuStyle.field("", 6, Math.round((CHOICE_HEIGHT - (MenuStyle.SMALL_SIZE - 2)) / 2) - 4,
                        22, CHOICE_HEIGHT, MenuStyle.SMALL_SIZE - 2, MenuPalette.active.accent, true);
                    MenuStyle.align(newTag, "center");
                    newTag.visible = false;
                    newPill.addChild(newTag);
                    newPill.addEventListener(MouseEvent.MOUSE_DOWN, choicePressed);
                    newPill.addEventListener(MouseEvent.ROLL_OVER, choiceHovered);
                    newPill.addEventListener(MouseEvent.ROLL_OUT, choiceHovered);
                    choiceStrip.addChild(newPill);
                    choicePills.push({sprite:newPill, label:newLabel, tag:newTag, index:-1});
                }
            }

            for (var slot:int = 0; slot < visibleCount; ++slot) {
                var idx:int = startIndex + slot;
                var choice:Object = items[idx];
                var isLeft:Boolean = splitMode && idx == leftIndex;
                var isRight:Boolean = splitMode && idx == rightIndex;
                var active:Boolean = splitMode ? (splitSide == 0 ? isLeft : isRight) : idx == selected;
                var secondarySplit:Boolean = splitMode && !active && (isLeft || isRight);
                var hovered:Boolean = idx == hoveredChoice;
                var isCurrent:Boolean = Boolean(row && choice.value === row.value);
                var entry:Object = choicePills[slot];
                var pill:Sprite = entry.sprite as Sprite;
                var label:TextField = entry.label as TextField;
                var sideTag:TextField = entry.tag as TextField;
                entry.index = idx;
                pill.name = "previewChoice_" + idx;
                pill.x = startX + slot * (pillWidth + CHOICE_GAP);
                pill.y = 0;

                pill.graphics.clear();
                pill.graphics.beginFill(active ? MenuPalette.active.selectionFill :
                    (secondarySplit || hovered) ? MenuPalette.active.rowHover : MenuPalette.active.row);
                pill.graphics.lineStyle(1, active ? MenuPalette.active.selectionFill :
                    secondarySplit ? MenuPalette.active.accent : MenuPalette.active.line);
                pill.graphics.drawRect(0, 0, pillWidth, CHOICE_HEIGHT);
                pill.graphics.endFill();
                pill.graphics.lineStyle();

                var leftPad:Number = isLeft ? 34 : (isCurrent ? 28 : 12);
                var rightPad:Number = isRight ? 34 : 12;
                if (isLeft && isCurrent) leftPad = 48;
                label.x = leftPad;
                label.width = Math.max(40, pillWidth - leftPad - rightPad);
                label.textColor = active ? MenuPalette.active.selectionText : MenuPalette.active.text;
                MenuStyle.fit(label, String(choice.label));

                if (isLeft || isRight) {
                    var badgeX:Number = isLeft ? 6 : pillWidth - 28;
                    pill.graphics.beginFill(active ? MenuPalette.active.selectionText : MenuPalette.active.accent, active ? 0.16 : 0.22);
                    pill.graphics.drawRect(badgeX, 6, 22, CHOICE_HEIGHT - 12);
                    pill.graphics.endFill();
                    sideTag.visible = true;
                    sideTag.x = badgeX;
                    sideTag.textColor = active ? MenuPalette.active.selectionText : MenuPalette.active.accent;
                    MenuStyle.setText(sideTag, isLeft ? "L" : "R");
                } else {
                    sideTag.visible = false;
                }

                if (isCurrent) {
                    var textCenterLeft:Number = label.x + (label.width - label.textWidth) / 2;
                    var minDiamondX:Number = isLeft ? 38 : 15;
                    var diamondX:Number = Math.max(minDiamondX, Math.round(textCenterLeft - 14));
                    MenuStyle.diamond(pill.graphics, diamondX, CHOICE_HEIGHT / 2, active ? MenuPalette.active.selectionAccent : MenuPalette.active.accent);
                }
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
            MenuStyle.setText(label, label.text);
        }

        private function paintSmallArrow(button:Sprite, label:TextField):void
        {
            var hovered:Boolean = hoveredButton == button;
            button.graphics.clear();
            button.graphics.beginFill(hovered ? MenuPalette.active.rowHover : MenuPalette.active.row);
            button.graphics.lineStyle(1, hovered ? MenuPalette.active.text : MenuPalette.active.panelBorder);
            button.graphics.drawRect(0, 0, SCENE_ARROW_WIDTH, SCENE_HEIGHT);
            button.graphics.endFill();
            label.textColor = MenuPalette.active.text;
            MenuStyle.setText(label, label.text);
        }

        private function renderActionButtons():void
        {
            if (splitButton.visible) {
                var splitBtnHovered:Boolean = hoveredButton == splitButton;
                splitButton.graphics.clear();
                splitButton.graphics.beginFill(splitMode ? (splitBtnHovered ? MenuPalette.active.selectionFill : MenuPalette.active.rowHover) :
                    (splitBtnHovered ? MenuPalette.active.rowHover : MenuPalette.active.row));
                splitButton.graphics.lineStyle(1, splitMode ? MenuPalette.active.accent : (splitBtnHovered ? MenuPalette.active.text : MenuPalette.active.line));
                splitButton.graphics.drawRect(0, 0, SPLIT_WIDTH, ACTION_HEIGHT);
                splitButton.graphics.endFill();
                splitLabel.textColor = splitMode && splitBtnHovered ? MenuPalette.active.selectionText :
                    splitMode ? MenuPalette.active.accent : MenuPalette.active.text;
                MenuStyle.fit(splitLabel, tr(splitMode ? "preview.singleView" : "preview.splitView"));
            }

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
            MenuStyle.fit(closeLabel, tr("preview.close"));
        }

        private function choiceIndexFor(target:Object):int
        {
            for each (var entry:Object in choicePills) {
                if (entry.sprite == target) return int(entry.index);
            }
            return -1;
        }

        private function sceneIndexFor(target:Object):int
        {
            for each (var entry:Object in scenePills) {
                if (entry.sprite == target) return int(entry.index);
            }
            return -1;
        }

        private function choicePressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            var index:int = choiceIndexFor(event.currentTarget);
            if (index >= 0) selectIndex(index);
        }

        private function choiceHovered(event:MouseEvent):void
        {
            var index:int = choiceIndexFor(event.currentTarget);
            if (index < 0) return;
            var next:int = event.type == MouseEvent.ROLL_OVER ? index : (hoveredChoice == index ? -1 : hoveredChoice);
            if (next == hoveredChoice) return;
            hoveredChoice = next;
            renderChoices();
        }

        private function scenePressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            var index:int = sceneIndexFor(event.currentTarget);
            if (index >= 0) selectScene(index);
        }

        private function sceneHovered(event:MouseEvent):void
        {
            var index:int = sceneIndexFor(event.currentTarget);
            if (index < 0) return;
            var next:int = event.type == MouseEvent.ROLL_OVER ? index : (hoveredScene == index ? -1 : hoveredScene);
            if (next == hoveredScene) return;
            hoveredScene = next;
            renderScenes();
        }

        private function buttonHover(event:MouseEvent):void
        {
            var next:Sprite = event.type == MouseEvent.ROLL_OVER ? event.currentTarget as Sprite :
                (hoveredButton == event.currentTarget ? null : hoveredButton);
            if (hoveredButton == next) return;
            hoveredButton = next;
            if (prevArrow.visible) {
                paintArrow(prevArrow, prevLabel);
                paintArrow(nextArrow, nextLabel);
            }
            if (sceneStrip.visible) {
                paintSmallArrow(scenePrevArrow, scenePrevLabel);
                paintSmallArrow(sceneNextArrow, sceneNextLabel);
            }
            if (splitMode) renderSplitCornerTags();
            renderActionButtons();
        }

        private function splitAreaHover(event:MouseEvent):void
        {
            var next:Boolean = event.type == MouseEvent.ROLL_OVER;
            if (splitHovered == next) return;
            splitHovered = next;
            if (splitMode) updateSplitVisuals();
        }

        private function splitAreaPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            if (!splitMode) return;
            slideDir = 0;
            draggingSplit = true;
            updateSplitFromStage(event.stageX, event.stageY);
            if (stage) {
                stage.addEventListener(MouseEvent.MOUSE_MOVE, onSplitDragMove);
                stage.addEventListener(MouseEvent.MOUSE_UP, onSplitDragEnd, true);
                stage.addEventListener(MouseEvent.MOUSE_UP, onSplitDragEnd, false);
            }
        }

        private function onSplitDragMove(event:MouseEvent):void
        {
            if (!draggingSplit || !splitMode) { endSplitDrag(); return; }
            updateSplitFromStage(event.stageX, event.stageY);
        }

        private function onSplitDragEnd(event:MouseEvent):void
        {
            endSplitDrag();
        }

        private function endSplitDrag():void
        {
            if (stage) {
                stage.removeEventListener(MouseEvent.MOUSE_MOVE, onSplitDragMove);
                stage.removeEventListener(MouseEvent.MOUSE_UP, onSplitDragEnd, true);
                stage.removeEventListener(MouseEvent.MOUSE_UP, onSplitDragEnd, false);
            }
            if (draggingSplit) {
                draggingSplit = false;
                if (visible && splitMode) updateSplitVisuals();
            }
        }

        private function updateSplitFromStage(stageX:Number, stageY:Number):void
        {
            var imgW:Number = Math.max(1, INNER_WIDTH - 2);
            var localX:Number = viewportFrame.globalToLocal(new Point(stageX, stageY)).x - 1;
            splitRatio = Math.max(0, Math.min(1, localX / imgW));
            updateSplitVisuals();
        }

        private function splitLeftTagPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            if (!splitMode || splitSide == 0) return;
            splitSide = 0;
            selected = leftIndex;
            render();
        }

        private function splitRightTagPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            if (!splitMode || splitSide == 1) return;
            splitSide = 1;
            selected = rightIndex;
            render();
        }

        private function splitTogglePressed(event:MouseEvent):void
        {
            event.stopPropagation();
            toggleSplitView();
        }

        private function backdropPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            close();
        }

        private function consumePanelMouse(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
        }

        private function stepPrevPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            if (splitMode) stepActiveSplitChoice(-1);
            else stepChoice(-1);
        }

        private function stepNextPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            if (splitMode) stepActiveSplitChoice(1);
            else stepChoice(1);
        }

        private function stepScenePrevPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            stepScene(-1);
        }

        private function stepSceneNextPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            stepScene(1);
        }

        private function applyPressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            applyCurrentChoice();
        }

        private function closePressed(event:MouseEvent):void
        {
            event.stopPropagation();
            endSplitDrag();
            close();
        }

        private function wheelStep(event:MouseEvent):void
        {
            event.stopPropagation();
            if (draggingSplit || !event.delta) return;
            var dir:int = event.delta < 0 ? 1 : -1;
            if (splitMode) {
                if (activeSceneCount() > 1) stepScene(dir);
                else nudgeSplit(event.delta > 0 ? SPLIT_STEP : -SPLIT_STEP);
            } else if (items.length > 1) {
                stepChoice(dir);
            } else if (activeSceneCount() > 1) {
                stepScene(dir);
            }
        }
    }
}
