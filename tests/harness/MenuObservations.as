// Included inside OSFSettingsMenu only for CONFIG::testHarness builds.

private var testCaptureState:String = "idle";
private var testMouseDown:Object = {sequence:0};
private var testMouseClick:Object = {sequence:0};
private var testTranslations:Object;
private var testTranslationRevision:uint = uint.MAX_VALUE;

private function testTranslationState():Object
{
    if (testTranslations && testTranslationRevision == nativeHotkeys.revision) return testTranslations;
    testTranslationRevision = nativeHotkeys.revision;
    var keys:Object = {heading:"$OSFModBindings", action:"$OSFModBindings_osfsettings/openMenu",
        originalContext:"$MainGameplay_osfsettings/openMenu", kbm:"$OSFModBindings_osfsettings/openMenu_KBM",
        gamepad:"$OSFModBindings_osfsettings/openMenu_GP", unicode:"$OSFTranslationProbe_Unicode",
        unknown:"$OSFTranslationProbe_Unknown", vanilla:"$MainGameplay_Forward", requiredHeading:"$$OSFModBindings *"};
    testTranslations = {};
    var field:TextField = new TextField();
    var global:Object = definition("Shared.GlobalFunc");
    for (var name:String in keys) {
        global.SetText(field, keys[name]);
        // Compare supplementary text as exact AS3 UTF-16 units. GFx's narrow
        // string export is not necessarily valid Unicode-scalar UTF-8 for pairs.
        if (name == "unicode") {
            var units:Array = [];
            for (var i:int = 0; i < field.text.length; ++i) units.push(field.text.charCodeAt(i));
            testTranslations[name] = units;
        } else testTranslations[name] = field.text;
    }
    var nativeRows:Array = [];
    for each (var entry:Object in nativeHotkeys.bindings) {
        if (nativeRows.length >= 16) break;
        nativeRows.push({divider:Boolean(entry.bIsDivider), context:entry.uContextID,
            presentationContext:entry.sContextName, action:entry.sInputName, title:nativeHotkeys.title(entry)});
    }
    testTranslations.nativeRows = nativeRows;
    return testTranslations;
}

private var previewToken:String = "";
private var previewError:String = "";
private function testPreviewStep(step:Object):void
{
    previewToken = step.token;
    previewError = "";
    try {
        if (inPlayerPanel()) {
            playerPanel.testStep(step.action,step.index);
            return;
        }
        if (step.action == "togglebool") {
            var field:Object = valueRows[step.mod] && valueRows[step.mod][step.key];
            if (modalBusy() || !field || field.type != "bool" || !field.editable) throw new Error("preview-toggle-unavailable");
            openEntry({kind:"mod",id:step.mod});
            focusNav(false);
            saveSetting(field,!field.value);
            return;
        }
        if (step.action != "editor" || modalBusy() || !actionRows[step.mod] || !actionRows[step.mod][step.key] ||
            !actionRows[step.mod][step.key].playerView) throw new Error("preview-row-unavailable");
        openEntry({kind:"mod",id:step.mod});
        focusNav(false);
        for (var i:int = 0; i < options.entryCount; ++i) {
            var row:Object = options.GetDataForEntry(i).row;
            if (row.playerView && row.key == step.key && row.type == "action") {
                options.selectedIndex = i;
                updateSelection();
                beginAction(row);
                return;
            }
        }
        throw new Error("preview-action-unavailable");
    } catch (error:Error) { previewError = error.toString(); }
}

private function advanceTestObservations():void
{
    // Observations must never prevent the normal movie from advancing.
    try {
        if (initialized && bridgeReady && !closing && !refreshing && "testPlayerPreview" in BGSCodeObj) {
            var step:Object = BGSCodeObj.testPlayerPreview();
            if (step) testPreviewStep(step);
        }
        if (inPlayerPanel()) {
            BGSCodeObj.testSnapshot(frame,{initialized:true,mod:modID,previewToken:previewToken,
                previewError:previewError,playerView:playerPanel.testState()});
        } else reportTestState();
    }
    catch (error:Error) {
        try { BGSCodeObj.testSnapshot(frame, {initialized:initialized, diagnosticError:error.toString()}); }
        catch (ignored:Error) {}
    }
}
private function testRect(rect:Rectangle):Object
{
    return {x:rect.x, y:rect.y, width:rect.width, height:rect.height};
}
private function testLocalRect(clip:DisplayObject, rect:Rectangle):Object
{
    var first:flash.geom.Point = menuStage.globalToLocal(clip.localToGlobal(rect.topLeft));
    var last:flash.geom.Point = menuStage.globalToLocal(clip.localToGlobal(rect.bottomRight));
    return {x:first.x, y:first.y, width:last.x - first.x, height:last.y - first.y};
}
// Every visible named sprite under a custom panel, so real clicks can aim at its controls.
private function testTargets(container:Sprite, found:Array = null):Array
{
    if (!found) found = [];
    for (var i:int = 0; container && i < container.numChildren; ++i) {
        var child:Sprite = container.getChildAt(i) as Sprite;
        if (!child || !child.visible) continue;
        if (child.name && child.name.indexOf("instance") != 0) found.push({key:child.name, rect:testRect(child.getBounds(menuStage))});
        testTargets(child, found);
    }
    return found;
}
private function testMouseEvent(event:MouseEvent, previous:Object):Object
{
    var target:DisplayObject = event.target as DisplayObject;
    var path:String = "";
    for (var i:int = 0; target && i < 8; ++i) {
        path = (path ? path + "/" : "") + target.name;
        target = target.parent;
    }
    return {sequence:Number(previous.sequence) + 1, frame:frame, x:event.stageX, y:event.stageY,
        target:path, buttonDown:event.buttonDown};
}
private function testClick(event:MouseEvent):void
{
    testMouseClick = testMouseEvent(event, testMouseClick);
}
private function testRow(row:Object):Object
{
    if (!row) return null;
    return {kind:row.more ? "launcherMore" : row.type == "launcher" ? "launcher" : bindingsPage() ? "binding" : issuesPage() ? "issue" : modID ? "setting" : "mod", mod:row.mod, group:String(row.group || ""),
        issueId:String(row.id || ""), severity:String(row.severity || ""), impact:String(row.impact || ""), nextSteps:String(row.nextSteps || ""),
        key:String(row.key || ""), type:String(row.type || ""), value:row.value, message:String(row.message || ""),
        available:Boolean(row.available), actionState:String(row.actionState || ""),
        action:row.action, source:row.source, records:row.records,
        alternate:row.alternate, required:Boolean(row.binding && row.binding.bRequired), title:row.title, editable:Boolean(row.editable), minimum:row.minimum, maximum:row.maximum};
}
private function reportTestState():void
{
    if (!bridgeReady || !("testSnapshot" in BGSCodeObj)) return;
    // Copy only on the movie lane. Geometry is sampled at 10 Hz, with a
    // heartbeat every frame so stalled rendering remains distinguishable.
    if (frame % 6 != 1) { BGSCodeObj.testSnapshot(frame, null); return; }
    var visibleRows:Array = [];
    if (launcher && launcher.visible && menuStage) {
        for each (var card:LauncherCard in launcher.visibleCards) {
            var destination:Object = testRow(card.row); destination.index = card.index;
            destination.rect = testRect(card.getBounds(menuStage)); destination.controlRect = destination.rect;
            visibleRows.push(destination);
        }
    }
    if (options && MovieClip(options).visible && menuStage) {
        for (var i:int = 0; i < options.totalEntryClips; ++i) {
            var clip:MovieClip = options.GetClipByIndex(i) as MovieClip;
            if (!clip || !clip.visible || Object(clip).itemIndex < 0) continue;
            var item:Object = options.GetDataForEntry(Object(clip).itemIndex);
            if (!item) continue;
            var row:Object = testRow(item.row); row.index = Object(clip).itemIndex;
            for (var childIndex:int = 0; childIndex < clip.numChildren; ++childIndex) {
                var rendered:SettingsRow = clip.getChildAt(childIndex) as SettingsRow;
                if (rendered && rendered.visible) { row.valueText = rendered.testValueText; break; }
            }
            // Border is the actual vanilla row hit area, without off-row text bounds.
            row.rect = testRect(DisplayObject(Object(clip).Border_mc).getBounds(menuStage));
            var control:DisplayObject = NumericSetting.isSlider(item.row) ? Object(clip).Slider_mc as DisplayObject : null;
            row.controlRect = control ? testRect(control.getBounds(menuStage)) : row.rect;
            if (inlineSetting(item.row)) {
                row.labelRect = testLocalRect(clip, new Rectangle(0, 0, MenuStyle.CONTROL_X, rowHeight()));
                if (item.row.type == "bool")
                    row.controlRect = testLocalRect(clip, new Rectangle(MenuStyle.CONTROL_X, 0, MenuStyle.CONTROL_WIDTH, rowHeight()));
                else if (item.row.type == "enum") {
                    var stepper:Object = Object(clip).LargeStepper_mc;
                    row.controlRect = testRect(DisplayObject(stepper).getBounds(menuStage));
                    row.leftControlRect = testRect(DisplayObject(stepper.LeftCatcher_mc).getBounds(menuStage));
                    row.rightControlRect = testRect(DisplayObject(stepper.RightCatcher_mc).getBounds(menuStage));
                }
            }
            visibleRows.push(row);
        }
    }
    var extensions:Class = definition("scaleform.gfx.Extensions");
    var requiredActions:Array = [];
    for each (var bindingRow:Object in keybindings.rows) if (bindingRow.binding && bindingRow.binding.bRequired && bindingRow.editable)
        requiredActions.push({action:bindingRow.action,title:bindingRow.title});
    var visible:Rectangle = Object(extensions).visibleRect as Rectangle;
    BGSCodeObj.testSnapshot(frame, {initialized:initialized, closing:closing, previewToken:previewToken, previewError:previewError,
        menuHeading:heading ? heading.text : "", sectionHeading:section ? section.text : "", countText:"",
        largeText:CONFIG::largeText, emptyText:empty ? empty.text : "", detailHint:settingsDetails ? settingsDetails.hintText : "",
        stringEditor:stringEditor.testState(), issueDetails:issueDetails.testState(),
        translations:testTranslationState(),
        conflictText:nativeHotkeys.popup.active ? String(nativeHotkeys.popup.ControlInfo_mc.Label_mc.Text_tf.text) : "",
        refreshing:refreshing || requestedRefresh, startupPhase:startupPhase,
        mod:modID, group:groupID, rootPage:rootPage, issueCount:issues.length,
        navigation:{focused:nav.focused}, editingPanel:editingPanel, editingValue:editingValue(),
        inputReady:!inputCoolingDown() && activationFrame != frame,
        home:{interfacesVisible:launcher.visible, expanded:launcher.expanded, interfacesFocused:launcher.focused},
        actionConfirmation:{active:confirmingAction(), targets:confirmingAction() ? testTargets(actionConfirmation) : []},
        preview:{visible:Boolean(settingsDetails && settingsDetails.previewVisible),
            path:settingsDetails ? settingsDetails.previewPath : "",
            state:settingsDetails ? settingsDetails.previewState : "empty",
            width:settingsDetails ? settingsDetails.previewWidth : 0,
            height:settingsDetails ? settingsDetails.previewHeightPx : 0,
            frameRect:settingsDetails && settingsDetails.previewVisible ? testRect(settingsDetails.previewClip.getBounds(menuStage)) : null,
            overlayVisible:Boolean(previewOverlay && previewOverlay.visible),
            overlayPath:previewOverlay ? previewOverlay.previewPath : "",
            overlayState:previewOverlay ? previewOverlay.previewState : "empty",
            overlayWidth:previewOverlay ? previewOverlay.previewImageWidth : 0,
            overlayHeight:previewOverlay ? previewOverlay.previewImageHeight : 0,
            overlayChoices:previewOverlay ? previewOverlay.choiceCount : 0,
            overlaySelected:previewOverlay ? previewOverlay.selectedIndex : -1,
            overlaySplit:Boolean(previewOverlay && previewOverlay.splitView),
            overlaySplitRatio:previewOverlay ? previewOverlay.splitRatioValue : 0.5,
            overlaySplitSide:previewOverlay ? previewOverlay.activeSplitSide : 1,
            overlayLeftPath:previewOverlay ? previewOverlay.leftPreviewPath : "",
            overlayRightPath:previewOverlay ? previewOverlay.rightPreviewPath : "",
            targets:previewOverlay && previewOverlay.visible ? testTargets(previewOverlay) : [],
            overlayScene:previewOverlay ? previewOverlay.sceneIndex : 0,
            overlayScenes:previewOverlay ? previewOverlay.sceneCount : 0},
        launch:{active:launcher.launching},
        bindings:{state:keybindings.state, count:keybindings.rows.length, requiredActions:requiredActions, selectedKey:keybindings.selectedKey,
            source:keybindings.source, query:keybindings.search.text, searching:searching(), slot:nativeHotkeys.selectedSlot,
            searchRect:testRect(keybindings.search.getBounds(menuStage)),
            sourceRect:testRect(Sprite(keybindings.getChildByName("bindingContent")).getChildByName("bindingSource").getBounds(menuStage)),
            clearRect:testRect(Sprite(keybindings.getChildByName("bindingContent")).getChildByName("clearBindingFilters").getBounds(menuStage)),
            primaryRect:testRect(nativeHotkeys.slotRect(0)), alternateRect:testRect(nativeHotkeys.slotRect(1))},
        selectedIndex:launcherPage() ? launcher.selectedIndex : options ? options.selectedIndex : -1,
        scrollPosition:launcherPage() ? launcher.scrollPosition : options ? options.scrollPosition : 0, selection:testRow(current()), rows:visibleRows,
        stage:{width:1920, height:1080, visibleRect:visible ? testRect(visible) : null},
        mouse:{x:menuStage.mouseX, y:menuStage.mouseY}, mouseDown:testMouseDown, mouseClick:testMouseClick,
        capture:{active:Boolean(captureRow) || nativeHotkeys.busy, ready:captureReady, saving:nativeHotkeys.saving,
            state:nativeHotkeys.busy ? nativeHotkeys.popup.active ? "conflict" : "listening" : testCaptureState,
            mod:captureRow ? captureRow.mod : nativeHotkeys.busy && current() ? current().mod : "",
            key:captureRow ? captureRow.key : nativeHotkeys.busy && current() ? current().key : ""},
        status:status ? status.text : ""});
}
