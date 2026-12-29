--
-- ChapterLayer (Lua only)
--
-- Opened from StoryLayer's start button. Lays out the chapter map, left to
-- right, from book_chapters.
--

local book_chapters = {
    {type = 'straight_chapter', chapter_type = 'dialogue'},
    {type = 'straight_path'},
    {type = 'straight_chapter', chapter_type = 'battle'},
    {type = 'straight_path'},
    {type = 'straight_chapter', chapter_type = 'dialogue'}
}

-- Sprite under each piece type
local pieceFrames = {
    straight_chapter = '#handler_straight.png',
    straight_path = '#pathway_straight2.png'
}

-- Left edge of the first piece, and how far each piece overlaps the last
local MAP_X = 20
local MAP_OVERLAP = 4
-- Indicator slide speed, in points per second
local MOVE_SPEED = 250

-- Opens the dialogue in lua/story/<book>/Ch<n>/Ch<n>_Initial.lua. False if it
-- could not be loaded.
local function openChapter(bookIndex, book, chapter)
    local name = 'Ch' .. chapter
    local path = string.format('story.%s.%s.%s_Initial', book, name, name)
    local ok, data = pcall(require, path)
    if not ok then
        log('could not load %s: %s', path, data)
        return false
    end

    enterDialogueLayer(data, {
        complete = function() KTools:saveChapterComplete(book, chapter) end,
        back = function() enterChapterLayer(bookIndex, book, chapter) end
    })
    return true
end

-- Type of the book's first chapter (the first piece with an icon)
local function firstChapterType()
    for _, piece in ipairs(book_chapters) do
        if piece.chapter_type then return piece.chapter_type end
    end
end

ChapterLayer = class('ChapterLayer', function() return display.newLayer() end)

function ChapterLayer:ctor(bookIndex, book, chapter)
    self._bookIndex = bookIndex
    self._book = book
    self._startChapter = chapter
end

function ChapterLayer:init()
    log('Initial ChapterLayer...')

    -- return_btn.png lives in Record.plist, start_btn.png in Select.plist
    tools.addSprites('Record.plist')
    tools.addSprites('Select.plist')
    tools.addSprites('StoryLayer.plist')

    local bgSprite = display.newSprite('blue_bg.png', 0, 0)
    bgSprite:fullScreen()
    bgSprite:setAnchorPoint(0, 0)
    self:addChild(bgSprite, -5)

    self:initMap()

    local start_bt = ui.newImageMenuItem({
        image = display.newSprite('#start_btn.png'),
        listener = function() self:onStartChapter() end
    })
    local startMenu = ui.newMenu({start_bt})
    startMenu:setPosition(display.width / 2, 50)
    self:addChild(startMenu, 5)

    local menu_bar_b = display.newSprite('menu_bar2.png')
    menu_bar_b:setAnchorPoint(0, 0)
    menu_bar_b:fullScreen()
    self:addChild(menu_bar_b, 2)

    local menu_bar_t = display.newSprite('menu_bar3.png')
    menu_bar_t:setAnchorPoint(0, 0)
    menu_bar_t:setPosition(0,
                           display.height - menu_bar_t:getContentSize().height)
    menu_bar_t:fullScreen()
    self:addChild(menu_bar_t, 2)

    local return_bt = ui.newImageMenuItem({
        image = display.newSprite('#return_btn.png'),
        listener = function() self:onBack() end
    })
    local menu = ui.newMenu({return_bt})
    menu:setPosition(display.width - 38, 86)
    self:addChild(menu, 5)

    -- Android back key
    self:setKeypadEnabled(true)
    self:registerScriptKeypadHandler(function(event)
        if event == 'backClicked' then self:onBack() end
    end)
end

-- Each piece starts at the previous one's x + width - MAP_OVERLAP.
-- Handlers and pathways share a z order; chapter icons sit one above, and
-- the position indicator one above the icons. Only pieces with an icon count
-- as chapters. Everything past the next chapter to finish stays hidden.
function ChapterLayer:initMap()
    local x, y = MAP_X, display.height / 2

    self._points = {}   -- centre of every piece, in map order
    self._chapters = {} -- chapter number -> {piece = index, type = ...}

    for index, piece in ipairs(book_chapters) do
        local base = display.newSprite(pieceFrames[piece.type])
        base:setAnchorPoint(CCPoint(0, 0.5))
        base:setPosition(x, y)
        self:addChild(base, 0)

        local width = base:getContentSize().width
        self._points[index] = CCPoint(x + width / 2, y)

        if piece.chapter_type then
            local number = #self._chapters + 1
            self._chapters[number] = {piece = index, type = piece.chapter_type}

            local complete = KTools:isChapterComplete(self._book, number)

            -- Finished dialogue chapters also swap their icon
            local iconName = piece.chapter_type .. '_icon'
            if complete and piece.chapter_type == 'dialogue' then
                iconName = 'dialogue_icon2'
            end

            local icon_bt = ui.newImageMenuItem({
                image = display.newSprite('#' .. iconName .. '.png'),
                listener = function() self:moveToChapter(number) end
            })
            local iconMenu = ui.newMenu({icon_bt})
            iconMenu:setPosition(self._points[index])
            self:addChild(iconMenu, 1)

            -- Tick on the icon's bottom left
            if complete then
                local done = display.newSprite('#chapter_complete.png')
                done:setAnchorPoint(CCPoint(0, 0))
                local size = icon_bt:getContentSize()
                done:setPosition(self._points[index].x - size.width / 2,
                                 y - size.height / 2)
                self:addChild(done, 2)
            end

            -- The map ends at the first unfinished chapter
            if not complete then break end
        end

        x = x + width - MAP_OVERLAP
    end

    self._chapter = self._startChapter or 1
    self._moving = false

    local indicator = display.newSprite('#position_indicator.png')
    indicator:setPosition(self._points[self._chapters[self._chapter].piece])
    self:addChild(indicator, 2)
    self._indicator = indicator
end

-- Slides the indicator piece by piece, forwards or backwards, so it follows
-- the pathways in between
function ChapterLayer:moveToChapter(number)
    if self._moving or number == self._chapter then return end

    local from = self._chapters[self._chapter].piece
    local to = self._chapters[number].piece
    local step = to > from and 1 or -1

    local actions = {}
    for index = from + step, to, step do
        local a, b = self._points[index - step], self._points[index]
        local dx, dy = b.x - a.x, b.y - a.y
        local duration = math.sqrt(dx * dx + dy * dy) / MOVE_SPEED
        actions[#actions + 1] = CCMoveTo:create(duration, b)
    end
    actions[#actions + 1] = CCCallFunc:create(function()
        self._chapter = number
        self._moving = false
    end)

    audio.playSound('Audio/Menu/chang_btn.ogg')
    self._moving = true
    self._indicator:runAction(transition.sequence(actions))
end

function ChapterLayer:onStartChapter()
    if self._moving then return end

    local chapter = self._chapters[self._chapter]
    log('start chapter %d: %s', self._chapter, chapter.type)

    if openChapter(self._bookIndex, self._book, self._chapter) then
        audio.playSound('Audio/Menu/chang_btn.ogg')
    end
end

function ChapterLayer:onBack()
    self:setKeypadEnabled(false)
    audio.playSound('Audio/Menu/cancel.ogg')
    enterStoryLayer(self._bookIndex)
end

-- chapter is only given when returning from one
function enterChapterLayer(bookIndex, book, chapter)
    -- A book that hasn't been started goes straight into its opening dialogue
    if not chapter and firstChapterType() == 'dialogue'
        and not KTools:isChapterComplete(book, 1)
        and openChapter(bookIndex, book, 1) then
        return
    end

    local chapterScene = CCScene:create()
    local chapterLayer = ChapterLayer.new(bookIndex, book, chapter)

    chapterLayer:init()

    chapterScene:addChild(chapterLayer)
    director.replaceSceneWithFade(chapterScene, 1)
end