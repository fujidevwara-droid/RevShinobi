--
-- SelectLayer
--

-- Plays Resources/Testing.mp4 when the layer opens: stretched over the whole
-- screen, on top of everything (the locked-hero popup is the highest other node,
-- at 5000) except the desktop return button, which sits just above it. It plays
-- once and removes itself, which shows the layer again. It is stopped and freed
-- with the layer when the scene is replaced.
local INTRO_VIDEO = 'Testing.mp4'
local INTRO_VIDEO_Z_ORDER = 10000
local RETURN_BUTTON_Z_ORDER = INTRO_VIDEO_Z_ORDER + 1

function SelectLayer:playIntroVideo()
    local video -- CCVideoSprite:create(INTRO_VIDEO)
    if not video then
        log('SelectLayer: cannot open %s: %s', INTRO_VIDEO,
            CCVideoSprite:getLastCreateError())
        return
    end

    local size = video:getContentSize()
    video:setAnchorPoint(0, 0)
    video:setPosition(0, 0)
    video:setScaleX(display.width / size.width)
    video:setScaleY(display.height / size.height)

    video:registerFinishedHandler(function(v)
        v:removeFromParentAndCleanup(true)
        self._introVideo = nil
    end)
    video:registerErrorHandler(function(v, message)
        log('SelectLayer: video error: %s', tostring(message))
        v:removeFromParentAndCleanup(true)
        self._introVideo = nil
    end)

    self:addChild(video, INTRO_VIDEO_Z_ORDER)
    self._introVideo = video
    video:play()
end

function SelectLayer:init()
    log('Initial SelectLayer...')

    -- A new SelectLayer can be handed the Lua table of a deleted one, so drop
    -- the fields that are not otherwise reset below.
    log('stale target: %s', tostring(self._skin_switch_target)) -- temporary check
    self._skin_switch_target = nil
    self._lockedPopupLayer = nil

    self.mode = _G.mode
    self.enableCustomSelect = _G.enableCustomSelect

    -- Duels / Arcade: one hero on the field and two on the bench. You pick all
    -- three; the enemy side is rolled by the game.
    self.isArenaMode = self.mode == GameMode.Duels or self.mode == GameMode.Arcade
    self.is1v1Mode = self.mode == GameMode.OneVsOne

    if self.isArenaMode then
        self.enableCustomSelect = true
        self.is3v3Mode = false
        self.is4v4Mode = false
    elseif self.mode == GameMode.OneVsOne then
        -- You pick yourself and your one opponent. This does not depend on the
        -- cheat level the way the team-size modes' custom selection does.
        self.enableCustomSelect = true
        self.is3v3Mode = false
        self.is4v4Mode = false
    elseif self.mode == GameMode.Clone then
        self.enableCustomSelect = false
        self.is3v3Mode = false
        self.is4v4Mode = false
    else
        self.is3v3Mode = self.mode == GameMode.Classic or self.mode ==
                             GameMode.RandomDeathmatch
        self.is4v4Mode = self.mode == GameMode.FourVsFour or self.mode ==
                             GameMode.HardCore_4Vs4
    end
    self.enableHardCore = false

    self.pageNum = 3

    self._comLabel1 = nil
    self._comLabel2 = nil
    self._comLabel3 = nil
    self._com1Select = nil
    self._com2Select = nil
    self._com3Select = nil

    self._heroName = nil
    self._heroHalfImage = nil

    self.pageLayers = {}
    self.pageButtons = {}

    self._playerSelect = nil
    self.selectHero = nil

    tools.addSprites('Record.plist', 'Record2.plist', 'Select.plist',
                     'UI.plist', 'Report.plist', 'Ougis.plist', 'Ougis2.plist',
                     'Map.plist', 'Gears.plist')

    -- if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID then
    -- if not KTools:checkMD5() then
    -- 	SimpleAudioEngine:sharedEngine():stopBackgroundMusic()
    -- 	CCDirector:sharedDirector():end()
    -- 	return false
    -- end
    -- end

    local width, height = display.width, display.height

    local bg_src = self.enableCustomSelect and 'red_bg.png' or 'blue_bg.png'
    local bgSprite = display.newSprite(self:skin('bg', bg_src), 0, 0)
    bgSprite:setAnchorPoint(0, 0)
    bgSprite:fullScreen()
    self:addChild(bgSprite, self:adjust('bg', bgSprite, -5))

    self._introVideo = nil
    self:playIntroVideo()

    -- produce groud
    local gold_left = display.newSprite(self:skin('gold_left', '#gold_left.png'), 0, 20)
    gold_left:setAnchorPoint(0, 0)
    self:addChild(gold_left, self:adjust('gold_left', gold_left, 1))

    local gold_right = display.newSprite(self:skin('gold_right', '#gold_right.png'))
    gold_right:setAnchorPoint(0, 1)
    gold_right:setPosition(width - gold_right:getContentSize().width - 20,
                           height - 20)
    self:addChild(gold_right, self:adjust('gold_right', gold_right, 1))

    -- produce the cloud
    local cloud_left = display.newSprite(self:skin('cloud_left', '#cloud.png'), 0, 15)
    cloud_left:setAnchorPoint(0, 0)
    cloud_left:setFlipX(true)
    cloud_left:setFlipY(true)
    self:addChild(cloud_left, self:adjust('cloud_left', cloud_left, 2))

    local cmv1 = CCMoveBy:create(1, CCPoint(-15, 0))
    local cseq1 = CCRepeatForever:create(
                      transition.sequence({cmv1, cmv1:reverse()}))
    cloud_left:runAction(cseq1)

    local cloud_right = display.newSprite(self:skin('cloud_right', '#cloud.png'))
    cloud_right:setAnchorPoint(0, 0)
    cloud_right:setPosition(width - cloud_right:getContentSize().width, 15)
    cloud_right:setFlipY(true)
    self:addChild(cloud_right, self:adjust('cloud_right', cloud_right, 2))

    local cmv2 = CCMoveBy:create(1, CCPoint(15, 0))
    local cseq2 = CCRepeatForever:create(
                      transition.sequence({cmv2, cmv2:reverse()}))
    cloud_right:runAction(cseq2)

    local cloud_top = display.newSprite(self:skin('cloud_top', '#cloud_top.png'))
    cloud_top:setAnchorPoint(0.5, 0)
    cloud_top:setPosition(width / 2,
                          height - (cloud_top:getContentSize().height + 12))
    self:addChild(cloud_top, self:adjust('cloud_top', cloud_top, 1))

    -- produce the menu_bar
    local menu_bar_b = display.newSprite(self:skin('menu_bar_b', 'menu_bar2.png'))
    menu_bar_b:setAnchorPoint(0, 0)
    menu_bar_b:fullScreen()
    self:addChild(menu_bar_b, self:adjust('menu_bar_b', menu_bar_b, 2))

    local menu_bar_t = display.newSprite(self:skin('menu_bar_t', 'menu_bar3.png'))
    menu_bar_t:setAnchorPoint(0, 0)
    menu_bar_t:setPosition(0, height - menu_bar_t:getContentSize().height)
    menu_bar_t:fullScreen()
    self:addChild(menu_bar_t, self:adjust('menu_bar_t', menu_bar_t, 2))

    local select_title = display.newSprite(self:skin('title', '#hcmode_title.png'))
    select_title:setAnchorPoint(0, 0)
    select_title:setPosition(2,
                             height - select_title:getContentSize().height - 2)
    self:addChild(select_title, self:adjust('title', select_title, 3))

    local selectNameList = {}
    local selectButtons = {}

    for i = 1, self.pageNum do
        -- initial page list
        local index = i
        local pageLayer = TouchGroup:create() -- display.newLayer()
        local page_btn = ui.newImageMenuItem({
            image = '#page' .. tostring(i) .. '_off.png',
            imageSelected = '#page' .. tostring(i) .. '_on.png',
            listener = function()
                return self:onPageButtonClick(index)
            end
        })

        self:addChild(pageLayer, 5)
        if i == 1 then
            pageLayer:show()
            page_btn:selected()
        else
            pageLayer:hide()
            pageLayer:setPositionY(2000)
        end

        table.insert(self.pageLayers, pageLayer)
        table.insert(self.pageButtons, page_btn)
    end

    -- SELECTGRID:BEGIN
    -- Generated by DebugTool.exe (Select screen editor, Grid). Do not edit by hand: the block is rewritten on
    -- every save. Normal, Duels / Arcade and 1 vs 1 are separate settings.
    -- grid Normal columns=7 rows=3 padx=27 pady=72 groupsize=4 grouppad=10 offsetx=-36 offsety=-112
    -- grid Duels columns=7 rows=3 padx=27 pady=72 groupsize=4 grouppad=10 offsetx=-36 offsety=-112
    -- grid OneVsOne columns=7 rows=3 padx=27 pady=72 groupsize=4 grouppad=10 offsetx=-36 offsety=-112
    local gridColumns, gridRows, gridPadX, gridPadY, gridGroupSize, gridGroupPad, gridOffsetX, gridOffsetY
    if self.isArenaMode then
        gridColumns, gridRows, gridPadX, gridPadY, gridGroupSize, gridGroupPad, gridOffsetX, gridOffsetY = 7, 3, 27, 72, 4, 10, -36, -112
    elseif self.is1v1Mode then
        gridColumns, gridRows, gridPadX, gridPadY, gridGroupSize, gridGroupPad, gridOffsetX, gridOffsetY = 7, 3, 27, 72, 4, 10, -36, -112
    else
        gridColumns, gridRows, gridPadX, gridPadY, gridGroupSize, gridGroupPad, gridOffsetX, gridOffsetY = 7, 3, 27, 72, 4, 10, -36, -112
    end
    -- SELECTGRID:END

    local charactersList = ns.CharactersLayout
    local pageNum = #self.pageLayers

    for i = 1, #charactersList do
        local charName = charactersList[i]

        selectNameList[#selectNameList + 1] = charName

        local idx = i - 1
        local Column = idx % gridColumns
        local Row = toint(idx / gridColumns)
        local Page = toint(idx / (gridColumns * gridRows))
        -- log(
        --     ' -> load character %s\t[ Column: %d Row: %d Page: %d ] [ pos: %f, %f ]',
        --     charName, Column, Row, Page,
        --     width / 2 - 36 + (Column - 1) * 27 + Column / 4 * 10,
        --     height - 112 - (72 * (Row - 3 * Page)))

        local select_btn = SelectButton:create(charName .. '_select.png')
        select_btn._selectLayer = self
        select_btn._charName = charName
        select_btn._baseCharName = charName
        select_btn:refreshLockedVisual()
        --           -- LAYOUT --
        -- --- LEFT ---        --- RIGHT ---
        -- 1, 2, 3, 4, padding 5, 6, 7
        local groupPadding = toint(Column / gridGroupSize) * gridGroupPad
        select_btn:setPosition(CCPoint(width / 2 + gridOffsetX +
                                           (Column - 1) * gridPadX +
                                           groupPadding,
                                       height + gridOffsetY -
                                           (gridPadY * (Row - gridRows * Page))))

        if Page + 1 > pageNum then
            log('Select page index out of range')
            break
        end
        self.pageLayers[Page + 1]:addWidget(select_btn)

        selectButtons[#selectButtons + 1] = select_btn
    end

    local page_menu = ui.newMenu(self.pageButtons)
    local pageVertical, pagePadding = self:pageLayout()
    if pageVertical then
        page_menu:alignItemsVerticallyWithPadding(pagePadding)
    else
        page_menu:alignItemsHorizontallyWithPadding(pagePadding)
    end
    page_menu:setPosition(width / 2 + 48, 42)
    self:addChild(page_menu, self:adjust('page_menu', page_menu, 10))

    self.selectButtons = selectButtons
    self.selectNameList = selectNameList
    self:setSelectList(table.toCCArray(selectNameList))

    local hero = selectNameList[1]
    if hero then
        local heroHalfImage = display.newSprite('#' .. hero .. '_half.png', 10,
                                                10)
        heroHalfImage:setAnchorPoint(0, 0)
        self:addChild(heroHalfImage, 1)

        local heroName = display.newSprite('#' .. hero .. '_font.png', 100, 20)
        heroName:setAnchorPoint(0.5, 0)
        self:addChild(heroName, 5)

        self._heroName = heroName
        self._heroHalfImage = heroHalfImage
    end

    local selectBtn = selectButtons[1]
    local selectImg = display.newSprite('#1p.png', selectBtn:getPositionX() - 2,
                                        selectBtn:getPositionY() - 2)
    selectImg:setAnchorPoint(0, 0)
    self:addChild(selectImg, 500)
    local blink = CCBlink:create(0.6, 1)
    selectImg:runAction(CCRepeatForever:create(blink))
    self._selectImg = selectImg
    self.selectHero = selectBtn._charName

    if self.enableCustomSelect then
        if self.isArenaMode then
            self:initCustomSelectModeArena()
        elseif self.is1v1Mode then
            self:initCustomSelectMode1v1()
        elseif self.is3v3Mode or self.is4v4Mode then
            self:initCustomSelectMode()
        end
    end

    local ranking_btn = ui.newImageMenuItem({
        image = self:skin('ranking', '#ranking_btn.png'),
        listener = handler(self, SelectLayer.onRankingButtonClick)
    })
    ranking_btn:setAnchorPoint(1, 0.5)
    local menu3 = ui.newMenu({ranking_btn})
    menu3:setPosition(width - 15, height - 34)
    self:addChild(menu3, self:adjust('ranking', menu3, 5))

    local start_btn = ui.newImageMenuItem({
        image = self:skin('start', '#start_btn.png'),
        -- call c++ layer function
        listener = function() self:onGameStart() end
    })
    local menu = ui.newMenu({start_btn})
    menu:setAnchorPoint(0, 0)
    menu:setPosition(width - 40, 36)
    self:addChild(menu, self:adjust('start', menu, 5))

    local skill_btn = ui.newImageMenuItem({
        image = self:skin('skill', '#skill_btn.png'),
        listener = handler(self, SelectLayer.onSkillMenuButtonClick)
    })
    local menu2 = ui.newMenu({skill_btn})
    menu2:setAnchorPoint(0, 0)
    menu2:setPosition(width - 35, 96)
    self:addChild(menu2, self:adjust('skill', menu2, 5))

    -- Skin switch button (only visible for heroes that have a skin)
    local skin_switch_btn = ui.newImageMenuItem({
        image = self:skin('switch', '#switch_btn.png'),
        listener = handler(self, SelectLayer.onSkinSwitchButtonClick)
    })

    local skinMenu = ui.newMenu({skin_switch_btn})
    skinMenu:setAnchorPoint(0, 0)
    skinMenu:setPosition(width - 25, 185)
    self:addChild(skinMenu, self:adjust('switch', skinMenu, 5))

    self._skinSwitchBtn = skin_switch_btn
    self._skinMenu = skinMenu
    self._selectedBtn = selectBtn
    self:refreshSkinSwitchButton()

    -- Desktop return button
    if _G.platform == 'desktop' then
        local skill_btn = ui.newImageMenuItem({
            image = '#return_btn.png',
            listener = backToStartMenu
        })
        local menu3 = ui.newMenu({skill_btn})
        menu3:setAnchorPoint(0, 0)
        menu3:setPosition(width - 35, 135)
        self:addChild(menu3, RETURN_BUTTON_Z_ORDER)
    end

    -- sprites added with DebugTool.exe (Select screen editor)
    self:addCustomSprites()

    if save.isBGM() then audio.playMusic(ns.music.SELECT_MUSIC, true) end
end

-- SELECTEDIT:BEGIN
-- Generated by DebugTool.exe (Select screen editor). Do not edit by hand: the block is rewritten on every save.
-- Normal, Duels / Arcade and 1 vs 1 are separate. An image is '#frame.png' (a frame of a plist the game loads)
-- or an image file of the Resources folder. With nothing edited the three methods below change nothing.

function SelectLayer:skin(id, default)
    if self.isArenaMode then
    elseif self.is1v1Mode then
    else
    end
    return default
end

function SelectLayer:adjust(id, node, z)
    local dx, dy, s = 0, 0, 1
    if self.isArenaMode then
    elseif self.is1v1Mode then
    else
    end
    if dx ~= 0 or dy ~= 0 then
        node:setPosition(node:getPositionX() + dx, node:getPositionY() + dy)
    end
    if s ~= 1 then
        node:setScaleX(node:getScaleX() * s)
        node:setScaleY(node:getScaleY() * s)
    end
    return z
end

function SelectLayer:pageLayout()
    if self.isArenaMode then
    elseif self.is1v1Mode then
    else
    end
    return false, 20
end

function SelectLayer:addCustomSprites()
    -- no sprites added
end
-- SELECTEDIT:END

-- One team slot (the empty frame and its label) in a node of its own, so every slot can be moved and
-- scaled separately (SelectLayer:adjust). x, y: where the slot's lower left corner goes; the label sits
-- labelPad + 18 to the right of the frame and labelFrac of its height up.
-- Returns the frame sprite, the label sprite and the frame's width.
function SelectLayer:newTeamSlot(parent, id, x, y, labelPad, labelFrac)
    local slot = display.newNode()
    slot:setPosition(x, y)

    local selector = display.newSprite(self:skin(id, '#unknow_select.png'))
    selector:setAnchorPoint(0, 0)
    slot:addChild(selector)

    local size = selector:getContentSize()
    local label = display.newSprite('#com_label.png')
    label:setPosition(size.width + labelPad + 18, size.height * labelFrac)
    slot:addChild(label)

    parent:addChild(slot, self:adjust(id, slot, 0))
    return selector, label, size.width
end

-- The label of a slot once its hero is confirmed ("ready"): com_label2.png unless the editor replaced it.
function SelectLayer:setReadyLabel(label, id)
    local image = self:skin(id .. '_ready', '#com_label2.png')
    if string.byte(image) == 35 then -- first char is #
        label:setDisplayFrame(display.newSpriteFrame(string.sub(image, 2)))
        return
    end
    local texture = CCTextureCache:sharedTextureCache():addImage(image)
    if texture then
        local size = texture:getContentSize()
        label:setTexture(texture)
        label:setTextureRect(CCRect(0, 0, size.width, size.height))
    end
end

function SelectLayer:initCustomSelectMode()
    log('Initial Custom Select Mode...')
    local teamSelector = display.newLayer()
    -- local uiLayer = TouchGroup:create()
    -- teamSelector:addChild(uiLayer, 5)

    -- local hardcore_switch_btn = CheckBox:create()
    -- hardcore_switch_btn:loadTextures( -- load textures
    -- "check_bg.png", "check_bg.png", "check.png", "", "", ns.UITexType.Local)
    -- -- "", -- backGround
    -- -- "", -- backGroundSelected
    -- -- "", -- cross
    -- -- "", -- backGroundDisabled
    -- -- "", -- frontCrossDisabled
    -- -- ns.UITexType.Plist)
    -- hardcore_switch_btn:setPosition(
    --     CCPoint(text:getContentSize().width + 5, 260))
    -- hardcore_switch_btn:setScale(0.4)
    -- hardcore_switch_btn:addEventListenerCheckBox(
    --     function(_, event)
    --         self.enableHardCore = event == ns.CheckBoxEventType.selected
    --         -- log('Is enable hardcore [ %s ]', tostring(self.enableHardCore))
    --     end)
    -- uiLayer:addWidget(hardcore_switch_btn)

    local teamBg = display.newSprite(self:skin('team_bg', '#team_bg.png'), 0, 185)
    teamBg:setAnchorPoint(0, 0)
    self:addChild(teamBg, self:adjust('team_bg', teamBg, 50))

    -- the com slots: each one has its own node (move / scale / images)
    local x, y = 2, 194
    local width
    self._comSelector1, self._comLabel1, width =
        self:newTeamSlot(teamSelector, 'team_slot1', x, y, 2, 1 / 2)
    x = x + width + 40
    self._comSelector2, self._comLabel2, width =
        self:newTeamSlot(teamSelector, 'team_slot2', x, y, 2, 1 / 2)

    if self.is4v4Mode then
        x = x + width + 40
        self._comSelector3, self._comLabel3 =
            self:newTeamSlot(teamSelector, 'team_slot3', x, y, 3, 1 / 3)
    end

    self:addChild(teamSelector, self:adjust('team_slots', teamSelector, 50))
end

-- 1 VS 1: a single opponent slot, no allies.
function SelectLayer:initCustomSelectMode1v1()
    log('Initial Custom Select Mode (1v1)...')
    local teamSelector = display.newLayer()

    local teamBg = display.newSprite(self:skin('team_bg', '#team_bg.png'), 0, 185)
    teamBg:setAnchorPoint(0, 0)
    self:addChild(teamBg, self:adjust('team_bg', teamBg, 50))

    self._comSelector1, self._comLabel1 =
        self:newTeamSlot(teamSelector, 'team_slot1', 2, 194, 2, 1 / 2)

    self:addChild(teamSelector, self:adjust('team_slots', teamSelector, 50))
end

-- Arena: two bench slots next to the player's own pick.
function SelectLayer:initCustomSelectModeArena()
    log('Initial Custom Select Mode (arena)...')
    local teamSelector = display.newLayer()

    local teamBg = display.newSprite(self:skin('team_bg', '#team_bg.png'), 0, 185)
    teamBg:setAnchorPoint(0, 0)
    self:addChild(teamBg, self:adjust('team_bg', teamBg, 50))

    local x, y = 2, 194
    local width
    self._allySelector1, self._allyLabel1, width =
        self:newTeamSlot(teamSelector, 'team_slot1', x, y, 2, 1 / 2)
    self._allySelector2, self._allyLabel2 =
        self:newTeamSlot(teamSelector, 'team_slot2', x + width + 40, y, 2, 1 / 2)

    self:addChild(teamSelector, self:adjust('team_slots', teamSelector, 50))
end

function SelectLayer:onQuestBtn()
    -- not support
    self:setTip('ComingSoon')
end

function SelectLayer:onRankingButtonClick()
    -- not support
    self:setTip('ComingSoon')
end

function SelectLayer:onSkillMenuButtonClick()
    local scene = CCScene:create()
    local skillLayer = SkillLayer:create(self)
    scene:addChild(skillLayer)

    director.pushScene(scene)
end

function SelectLayer:onPageButtonClick(index)
    audio.playSound(ns.menu.SELECT_SOUND)

    for i, pageBtn in pairs(self.pageButtons) do
        if i == index then
            pageBtn:selected()
        else
            pageBtn:unselected()
        end
    end
    for i, pageLayer in pairs(self.pageLayers) do
        if i == index then
            pageLayer:show()
            pageLayer:setPositionY(0)
        else
            pageLayer:hide()
            pageLayer:setPositionY(10000)
        end
    end
end

-- Skin switch button. The blink animates the renderer's opacity rather than
-- hiding the item, so the touch hitbox is never lost.
function SelectLayer:startSkinSwitchBlink()
    if not self._skin_switch_target then
        if self._skinSwitchBtn and self._skinSwitchBtn.getVirtualRenderer then
            self._skin_switch_target = self._skinSwitchBtn:getVirtualRenderer()
        else
            self._skin_switch_target = self._skinSwitchBtn
        end
    end

    if self._skin_switch_target then
        self._skin_switch_target:stopAllActions()
        local fadeOut = CCFadeTo:create(0.3, 0)
        local fadeIn = CCFadeTo:create(0.3, 255)
        local seq = CCSequence:createWithTwoActions(fadeOut, fadeIn)
        self._skin_switch_target:runAction(CCRepeatForever:create(seq))
    end
end

function SelectLayer:stopSkinSwitchBlink()
    if self._skin_switch_target then
        self._skin_switch_target:stopAllActions()
        self._skin_switch_target:setOpacity(255)
    end
end

function SelectLayer:refreshSkinSwitchButton()
    if not self._skinMenu or not self._selectedBtn then return end

    if self._selectedBtn.hasSkin and self._selectedBtn:hasSkin() then
        self._skinMenu:setVisible(true)
        self:startSkinSwitchBlink()
    else
        self:stopSkinSwitchBlink()
        self._skinMenu:setVisible(false)
    end
end

-- The small slot being picked once the player is locked in (same order as
-- setSelected), or nil when every slot is filled.
function SelectLayer:activeSmallSelector()
    if not self._selectImg then return nil end

    if self.isArenaMode then
        if not self._com1Select then return self._allySelector1 end
        if not self._com2Select then return self._allySelector2 end
        return nil
    end

    if not self._com1Select then return self._comSelector1 end
    if not self._com2Select then return self._comSelector2 end
    if not self._com3Select then return self._comSelector3 end
end

function SelectLayer:onSkinSwitchButtonClick()
    if not self._selectedBtn or not self._selectedBtn.hasSkin or
        not self._selectedBtn:hasSkin() then return end

    -- Once the player's hero is locked in, the skin can no longer change.
    if self._playerSelect and not self.enableCustomSelect then return end

    local smallSelector
    if self._playerSelect then
        smallSelector = self:activeSmallSelector()
        if not smallSelector then return end
    end

    audio.playSound('Audio/Menu/chang_btn.ogg')

    self._selectedBtn:cycleSkin()
    self.selectHero = self._selectedBtn._charName

    -- Picking a COM or ally: the half portrait and name stay the player's
    if smallSelector then
        smallSelector:setDisplayFrame(
            display.newSpriteFrame(self.selectHero .. '_small.png'))
        return
    end

    if self._heroHalfImage then
        self._heroHalfImage:removeFromParent()
        local charName = '#' .. self.selectHero
        self._heroHalfImage = display.newSprite(charName .. '_half.png', 10, 10)
        self._heroHalfImage:setAnchorPoint(CCPoint(0, 0))
        self:addChild(self._heroHalfImage, 1)
    end

    if self._heroName then
        self._heroName:removeFromParent()
        local charName = '#' .. self.selectHero
        self._heroName = display.newSprite(charName .. '_font.png', 100, 20)
        self._heroName:setAnchorPoint(CCPoint(0.5, 0))
        self:addChild(self._heroName, 5)
    end
end

function SelectLayer:setSelected(btn)
    if self._selectImg then
        self._selectImg:setPosition(CCPoint(btn:getPositionX() - 2,
                                            btn:getPositionY() - 2))
    end

    if not self.enableCustomSelect and self._playerSelect then return end

    self.selectHero = btn._charName
    self._selectedBtn = btn
    self:refreshSkinSwitchButton()

    local fd = CCFadeOut:create(1.0)
    local seq = CCRepeatForever:create(transition.sequence({fd, fd:reverse()}))

    if not self._playerSelect then
        if btn._clickTime >= 2 then
            self:setSelectHero(btn._charName)
            self._playerSelect = self.selectHero

            if not self.enableCustomSelect then
                self._selectImg:removeFromParent()
                self._selectImg = nil
            else
                if self._comLabel1 then
                    self._comLabel1:runAction(seq)
                elseif self._allyLabel1 then
                    self._allyLabel1:runAction(seq)
                end
            end
        end

        self._heroHalfImage:removeFromParent()
        local charName = '#' .. btn._charName

        self._heroHalfImage = display.newSprite(charName .. '_half.png', 10, 10)
        self._heroHalfImage:setAnchorPoint(CCPoint(0, 0))
        self:addChild(self._heroHalfImage, 1)

        self._heroName:removeFromParent()
        self._heroName = display.newSprite(charName .. '_font.png', 100, 20)
        self._heroName:setAnchorPoint(CCPoint(0.5, 0))
        self:addChild(self._heroName, 5)
    elseif self.isArenaMode and not self._com1Select then
        self._allySelector1:setDisplayFrame(
            display.newSpriteFrame(self.selectHero .. '_small.png'))

        if btn._clickTime >= 2 then
            self._com1Select = self.selectHero
            self:setCom1Select(self._com1Select)

            self._allyLabel1:stopAllActions()
            self._allyLabel1:setOpacity(255)
            self:setReadyLabel(self._allyLabel1, 'team_slot1')

            -- the second slot takes over the blinking
            self._allyLabel2:runAction(seq)
        end
    elseif self.isArenaMode and not self._com2Select then
        self._allySelector2:setDisplayFrame(
            display.newSpriteFrame(self.selectHero .. '_small.png'))

        if btn._clickTime >= 2 then
            self._com2Select = self.selectHero
            self:setCom2Select(self._com2Select)

            self._allyLabel2:stopAllActions()
            self._allyLabel2:setOpacity(255)
            self:setReadyLabel(self._allyLabel2, 'team_slot2')

            self._selectImg:removeFromParent()
            self._selectImg = nil
        end
    elseif not self._com1Select then
        self._comSelector1:setDisplayFrame(
            display.newSpriteFrame(self.selectHero .. '_small.png'))

        if btn._clickTime >= 2 then
            self._com1Select = self.selectHero
            self:setCom1Select(self._com1Select)

            self._comLabel1:stopAllActions()
            self._comLabel1:setOpacity(255)
            self:setReadyLabel(self._comLabel1, 'team_slot1')

            -- One opponent is all a 1 VS 1 needs: nothing left to pick.
            if self.is1v1Mode then
                self._selectImg:removeFromParent()
                self._selectImg = nil
            end
        end
    elseif not self._com2Select then
        self._comSelector2:setDisplayFrame(
            display.newSpriteFrame(self.selectHero .. '_small.png'))

        if btn._clickTime >= 2 then
            self._com2Select = self.selectHero
            self:setCom2Select(self._com2Select)

            self._comLabel2:stopAllActions()
            self._comLabel2:setOpacity(255)
            self:setReadyLabel(self._comLabel2, 'team_slot2')
        end
    elseif not self._com3Select then
        self._comSelector3:setDisplayFrame(
            display.newSpriteFrame(self.selectHero .. '_small.png'))

        if btn._clickTime >= 2 then
            self._com3Select = self.selectHero
            self:setCom3Select(self._com3Select)

            self._comLabel3:stopAllActions()
            self._comLabel3:setOpacity(255)
            self:setReadyLabel(self._comLabel3, 'team_slot3')

            self._selectImg:removeFromParent()
            self._selectImg = nil
        end
    end
end

function SelectLayer:noComSelect()
    if self.isArenaMode then
        -- done once both bench slots are filled
        return self._com2Select
    elseif self.is4v4Mode then
        return self._com3Select
    elseif self.is3v3Mode then
        return self._com2Select
    elseif self.is1v1Mode then
        return self._com1Select
    else
        return self._playerSelect
    end
end

function backToStartMenu()
    log('back to main menu')

    _G.mode = nil
    audio.playSound('Audio/Menu/cancel.ogg')
    local menuScene = CCScene:create()
    local menuLayer = StartMenu:create()

    hook.registerInitHandlerOnly(menuLayer)
    menuScene:addChild(menuLayer)
    director.replaceSceneWithFade(menuScene, 1)
end

local function wordWrap(text, maxCharsPerLine)
    local lines = {}
    local currentLine = ''

    for word in text:gmatch('%S+') do
        if #currentLine == 0 then
            currentLine = word
        elseif #currentLine + 1 + #word <= maxCharsPerLine then
            currentLine = currentLine .. ' ' .. word
        else
            table.insert(lines, currentLine)
            currentLine = word
        end
    end
    if #currentLine > 0 then table.insert(lines, currentLine) end

    return table.concat(lines, '\n')
end

local function hasFrame(name)
    return CCSpriteFrameCache:sharedSpriteFrameCache():spriteFrameByName(name) ~= nil
end

-- Shown when a locked hero is confirmed: what to do to unlock it. A hero with
-- several requirements cycles through them every two seconds.
function SelectLayer:showLockedCharPopup(heroName)
    -- Do not stack a second popup on top of one that is showing.
    if self._lockedPopupLayer then return end

    audio.playSound('Audio/Menu/select.ogg')

    local width, height = display.width, display.height
    local layer = CCLayer:create()

    local bg = display.newSprite('#confirm_bg.png', width / 2, height / 2)
    bg:setScaleY(1.25) -- taller than the confirm popup, same width
    layer:addChild(bg, 1)

    -- The title art is optional; a text label stands in without it.
    local title
    if hasFrame('locked_title.png') then
        title = display.newSprite('#locked_title.png', width / 2, height / 2 + 60)
    else
        title = CCLabelBMFont:create('LOCKED', 'Fonts/1.fnt')
        title:setScale(0.5)
        title:setPosition(width / 2, height / 2 + 60)
    end
    layer:addChild(title, 2)

    local labelScale = 0.35

    local wrapLimit = string.len(tostring(heroName)) > 8 and 22 or 26
    local header = wordWrap(
        string.format('Unlock the character [%s] by doing the following:',
                      tostring(heroName)), wrapLimit)
    local headerLabel = CCLabelBMFont:create(header, 'Fonts/1.fnt',
                                             kCCLabelAutomaticWidth,
                                             kCCTextAlignmentCenter)
    headerLabel:setScale(labelScale)
    headerLabel:setPosition(width / 2, height / 2 + 28)
    layer:addChild(headerLabel, 2)

    -- one string, lines separated by "\n" (the bridge only passes strings)
    local lines = {}
    for line in string.gmatch(KTools:getUnlockConditionLines(heroName), '([^\n]+)') do
        table.insert(lines, wordWrap(line, 28))
    end
    if #lines == 0 then lines = {''} end

    local conditionLabel = CCLabelBMFont:create(lines[1], 'Fonts/1.fnt',
                                                kCCLabelAutomaticWidth,
                                                kCCTextAlignmentCenter)
    conditionLabel:setScale(labelScale)
    conditionLabel:setPosition(width / 2, height / 2 - 12)
    layer:addChild(conditionLabel, 2)

    -- An action on the label, so it stops by itself when the label is removed
    -- or the whole layer is left.
    if #lines > 1 then
        local idx = 1
        local nextLine = CCCallFunc:create(function()
            idx = idx % #lines + 1
            conditionLabel:setString(lines[idx])
        end)
        conditionLabel:runAction(CCRepeatForever:create(transition.sequence({
            CCDelayTime:create(2.0), nextLine
        })))
    end

    local function closePopup()
        layer:removeFromParent()
        self._lockedPopupLayer = nil
    end

    -- ok_btn art is optional too: the confirm popup's own button stands in.
    local okName = hasFrame('ok_btn1.png') and 'ok' or 'yes'
    local okItem = ui.newImageMenuItem({
        image = '#' .. okName .. '_btn1.png',
        imageSelected = '#' .. okName .. '_btn2.png',
        listener = closePopup,
        sound = 'Audio/Menu/confirm.ogg',
        x = width / 2,
        y = height / 2 - 48
    })
    layer:addChild(ui.newMenu({okItem}), 2)

    self._lockedPopupLayer = layer
    self:addChild(layer, 5000)
end
