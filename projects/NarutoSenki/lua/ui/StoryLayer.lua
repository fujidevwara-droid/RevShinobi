--
-- StoryLayer
--
-- Test layer opened from the StartMenu login button. Edit this file to change it:
-- no C++ rebuild is needed. The C++ side is Classes/UI/StoryLayer.{h,cpp}.
--

function StoryLayer:init()
    log('Initial StoryLayer...')

    tools.addSprites('Menu.plist')

    local bgSprite = display.newSprite('red_bg.png', 0, 0)
    bgSprite:setAnchorPoint(0, 0)
    bgSprite:setScaleX(display.width / bgSprite:getContentSize().width)
    self:addChild(bgSprite, -100)

    -- menu bars
    local menu_bar_b = display.newSprite('menu_bar2.png')
    menu_bar_b:setAnchorPoint(0, 0)
    menu_bar_b:setScaleX(display.width / menu_bar_b:getContentSize().width)
    self:addChild(menu_bar_b, 2)

    local menu_bar_t = display.newSprite('menu_bar3.png')
    menu_bar_t:setAnchorPoint(0, 0)
    menu_bar_t:setPosition(0, display.height - menu_bar_t:getContentSize().height)
    menu_bar_t:setScaleX(display.width / menu_bar_t:getContentSize().width)
    self:addChild(menu_bar_t, 2)

    local title = display.newSprite('#startmenu_title.png')
    title:setAnchorPoint(0, 0)
    title:setPosition(2, display.height - title:getContentSize().height - 2)
    self:addChild(title, 3)

    local label = ui.newTTFLabel({
        text = 'StoryLayer',
        size = 20,
        x = display.width / 2,
        y = display.height / 2
    })
    self:addChild(label, 5)

    -- return button
    local return_btn = ui.newImageMenuItem({
        image = 'UI/return_btn.png',
        listener = StoryLayer_BackToStartMenu
    })
    local menu = ui.newMenu({return_btn})
    menu:setPosition(display.width - 38, 65)
    self:addChild(menu, 5)
end

function enterStoryLayer()
    local storyScene = CCScene:create()
    local storyLayer = StoryLayer:create()

    hook.registerInitHandlerOnly(storyLayer)

    storyScene:addChild(storyLayer)
    director.replaceSceneWithFade(storyScene, 1)
end

function StoryLayer_BackToStartMenu()
    audio.playSound('Audio/Menu/cancel.ogg')
    local menuScene = CCScene:create()
    local menuLayer = StartMenu:create()

    hook.registerInitHandlerOnly(menuLayer)
    menuScene:addChild(menuLayer)
    director.replaceSceneWithFade(menuScene, 1)
end
