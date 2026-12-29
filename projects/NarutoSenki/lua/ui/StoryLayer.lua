-- Covers are '<cover or book>_cover.png' in StoryLayer.plist
local books = {
    [0] = {
        book = 'TestBook', -- folder in lua/story
        cover = 'BookTest',
        book_title = "Test Book: Uzumaki Naruto's Shenanigans"
    },
    [1] = {
        book = 'Book1',
        book_title = 'Chapter 1: Enter Uzumaki Naruto'
    }
}

local comingSoon = {'Book1'}

--
-- StoryLayer
--
-- Opened from the StartMenu login button.
-- The C++ side is Classes/UI/StoryLayer.{h,cpp}.
--

local function getSortedBookKeys()
    local keys = {}
    for k in pairs(books) do
        if type(k) == 'number' then
            table.insert(keys, k)
        end
    end
    table.sort(keys)
    return keys
end

local function isComingSoon(bookName)
    if table and table.has then
        return table.has(comingSoon, bookName)
    end
    for _, v in ipairs(comingSoon) do
        if v == bookName then return true end
    end
    return false
end

function StoryLayer:init()
    log('Initial StoryLayer...')

    -- return_btn.png lives in Record.plist
    tools.addSprites('Record.plist')
    -- start_btn.png lives in Select.plist
    tools.addSprites('Select.plist')
    tools.addSprites('StoryLayer.plist')

    -- Container for sliding book pages
    local carouselRoot = CCNode:create()
    carouselRoot:setPosition(0, 0)
    self:addChild(carouselRoot, 0)
    self._carouselRoot = carouselRoot

    self._bookKeys = getSortedBookKeys()
    self._currentPage = nil
    self._cover = nil
    self._isScrolling = false

    -- Arrows stay pinned above scrolling pages
    local function addArrow(frame, x, step)
        local arrow = ui.newImageMenuItem({
            image = display.newSprite(frame),
            listener = function()
                audio.playSound('Audio/Menu/chang_btn.ogg')
                self:stepBook(step)
            end
        })
        local arrowMenu = ui.newMenu({arrow})
        arrowMenu:setPosition(x, display.height / 2)
        self:addChild(arrowMenu, 20)
        return arrowMenu
    end

    self._leftArrow = addArrow('#left_arrow.png', 22, -1)
    self._rightArrow = addArrow('#right_arrow.png', display.width - 22, 1)

    -- Return button stays pinned
    local return_bt = ui.newImageMenuItem({
        image = display.newSprite('#return_btn.png'),
        listener = StoryLayer_BackToStartMenu
    })
    local returnMenu = ui.newMenu({return_bt})
    returnMenu:setPosition(display.width - 38, 86)
    self:addChild(returnMenu, 20)

    local startKey = self.startBook
    if startKey == nil or not books[startKey] then
        startKey = self._bookKeys[1] or 0
    end
    self:showBook(startKey, 0)
end

function StoryLayer:buildBookPage(bookKey)
    local cfg = books[bookKey]
    if not cfg then return nil end

    local page = CCNode:create()
    page:setPosition(0, 0)

    local coverName = cfg.cover or cfg.book
    local cover = display.newSprite('#' .. coverName .. '_cover.png', 0, 0)
    cover:fullScreen()
    cover:setAnchorPoint(0, 0)
    page:addChild(cover, 1)

    -- Anchored by its left edge, so longer text only grows to the right
    local title = CCLabelBMFont:create(cfg.book_title or '', 'Fonts/title.fnt')
    title:setAnchorPoint(ccp(0, 0.5))
    title:setPosition(10, display.height - 18)
    title:setScale(0.8)
    page:addChild(title, 4)

    if isComingSoon(cfg.book) then
        local overlay = CCLayerColor:create(ccc4(0, 0, 0, 150))
        overlay:setContentSize(CCSizeMake(display.width, display.height))
        overlay:setPosition(0, 0)
        page:addChild(overlay, 5)

        local comingLabel = CCLabelBMFont:create('Coming Soon', 'Fonts/title.fnt')
        comingLabel:setPosition(display.width / 2, display.height / 2)
        page:addChild(comingLabel, 6)
    else
        local start_bt = ui.newImageMenuItem({
            image = display.newSprite('#start_btn.png'),
            listener = function() self:onStartBook() end
        })
        local startMenu = ui.newMenu({start_bt})
        startMenu:setPosition(display.width / 2, 56)
        page:addChild(startMenu, 5)
    end

    return page
end

function StoryLayer:findKeyIndex(bookKey)
    for i, k in ipairs(self._bookKeys) do
        if k == bookKey then return i end
    end
    return nil
end

function StoryLayer:updateArrows()
    local keys = self._bookKeys
    if not keys or #keys == 0 then
        self._leftArrow:setVisible(false)
        self._rightArrow:setVisible(false)
        return
    end

    local idx = self:findKeyIndex(self._bookKey) or 1
    self._leftArrow:setVisible(idx > 1)
    self._rightArrow:setVisible(idx < #keys)
end

function StoryLayer:stepBook(delta)
    if self._isScrolling then return end
    local idx = self:findKeyIndex(self._bookKey)
    if not idx then return end

    local nextIdx = idx + delta
    if nextIdx < 1 or nextIdx > #self._bookKeys then
        return
    end

    self:showBook(self._bookKeys[nextIdx], delta)
end

-- direction: -1 (prev book, slides right), +1 (next book, slides left), 0 (instant)
function StoryLayer:showBook(bookKey, direction)
    if not books[bookKey] then return end

    local newPage = self:buildBookPage(bookKey)
    if not newPage then return end

    local oldPage = self._currentPage
    self._bookKey = bookKey
    self._bookIndex = bookKey
    self:updateArrows()

    local dur = 0.32
    local w = display.width

    if not oldPage or not direction or direction == 0 then
        if oldPage then
            oldPage:removeFromParentAndCleanup(true)
        end
        newPage:setPosition(0, 0)
        self._carouselRoot:addChild(newPage)
        self._currentPage = newPage
        return
    end

    self._isScrolling = true

    local enterX = (direction > 0) and w or -w
    local exitX  = (direction > 0) and -w or w

    newPage:setPosition(enterX, 0)
    self._carouselRoot:addChild(newPage)

    newPage:runAction(CCEaseSineOut:create(CCMoveTo:create(dur, ccp(0, 0))))

    local exitArr = CCArray:create()
    exitArr:addObject(CCEaseSineOut:create(CCMoveTo:create(dur, ccp(exitX, 0))))
    exitArr:addObject(CCCallFunc:create(function()
        oldPage:removeFromParentAndCleanup(true)
        self._currentPage = newPage
        self._isScrolling = false
    end))
    oldPage:runAction(CCSequence:create(exitArr))
end

function StoryLayer:onStartBook()
    if self._isScrolling then return end
    local cfg = books[self._bookKey]
    if not cfg then return end

    audio.playSound('Audio/Menu/chang_btn.ogg')
    enterChapterLayer(self._bookKey, cfg.book)
end

function enterStoryLayer(bookIndex)
    local storyScene = CCScene:create()
    local storyLayer = StoryLayer:create()

    storyLayer.startBook = bookIndex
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
