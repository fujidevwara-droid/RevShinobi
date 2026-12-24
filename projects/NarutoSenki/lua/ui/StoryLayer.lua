--
-- StoryLayer
--
-- Opened from the StartMenu login button.
-- The C++ side is Classes/UI/StoryLayer.{h,cpp}.
--

-- OMG MOMMY PLS I HATE CODING I WANNA SLEEP ALREADY AWOOOOOOOO GOTH MOMMY CHILL

-- Anyways this is the other stuff idk, like prefix and values in tables

local TRANSITION_PREFIX = {
    Universal = "Tr",
    In = "In",
    Out = "Out",
}

local STORY_FADE_DURATION = 0.35
local isOverlay = false

local PUNCT_DELAYS = {
    [","] = 0.14,
    [";"] = 0.18,
    [":"] = 0.18,
    ["."] = 0.28,
    ["!"] = 0.28,
    ["?"] = 0.28,
}

local test_chapter = {
    initial = {
        map = 1,
        characters = {
            Naruto = {
                speakername = "Naruto",
                sprite = "Naruto",
                mood = "neutral",
            },
        },
    },

    steps = {
        { speaker = "Naruto", mood = "neutral", dialogue = "...?" },
        { speaker = "Naruto", mood = "confused", dialogue = "Huh? Haven't seen you here before! Are you new?" },
        { mood = "casual", dialogue = "I'm Naruto Uzumaki, and I'm going to be the Hokage, believe it!" },

        {
            speaker = "Naruto",
            mood = "bunshin",
            dialogue = "Shadow Clone Jutsu!",
            entercharacters = {
                NarutoClone = {
                    speakername = "Naruto(Clone 1)",
                    sprite = "Naruto",
                    mood = "bunshin",
                    transition = {
                        type = "Universal",
                        name = "Poof",
                        frameToSpawnOn = 2,
                    },
                },
            },
        },

        {
            changemood = {
                character = "NarutoClone",
                mood = "neutral",
            },
            dialogue = "Pretty cool, huh? This is Shadow Clone Jutsu. And I can do more than just one. I'll show you later!",
            mood = "casual",
        },
        { speaker = "NarutoClone", mood = "casual", dialogue = "Believe it!" },
        {
            dialogue = "So, ready to start?",
            speaker = "Naruto",
            leavingcharacters = {
                NarutoClone = {
                    transition = {
                        type = "Universal",
                        name = "Poof",
                        frameToLeaveOn = 2,
                    },
                },
            },
        },
        {
            action = "start_game",
            characters = {
                "Naruto",
            },
            map = "test_map",
            maptype = "Normal",
        },
    },
}

local function makePortraitFrame(spriteName, mood)
    return string.format("#%s_%s.png", spriteName, mood)
end

-- UTF-8 character counting and stuff
local function splitUTF8(text)
    local chars = {}

    for char in tostring(text or ""):gmatch("[%z\1-\127\194-\244][\128-\191]*") do
        table.insert(chars, char)
    end

    return chars
end

local function utf8Length(text)
    return #splitUTF8(text)
end

function StoryLayer:init(chapter)
    log("Initial StoryLayer...")

    -- Chapter data, so this thing isn't married to test_chapter anymore
    self.chapter = self.chapter or chapter or test_chapter
    local activeChapter = self.chapter

    tools.addSprites("Menu.plist")
    tools.addSprites("Dialogues.plist")

    local initial = activeChapter.initial or {}
    local mapId = initial.map or 1

    -- Background from initial.map
    -- "none" leaves the background out, so the paused match shows through
    if mapId ~= "none" then
        local bgSprite = display.newSprite("#story_bg" .. mapId .. ".png", 0, 0)
        bgSprite:setAnchorPoint(0, 0)
        bgSprite:setScaleX(display.width / bgSprite:getContentSize().width)
        self:addChild(bgSprite, -100)
    end

    -- Character state (one registry for everything, finally)
    self.characters = {}
    self.charOrder = {}
    self.currentSpeakerKey = nil

    -- Dialogue UI
    local dialogueBox = display.newSprite("#dialogue_box.png", 449, 154)
    self:addChild(dialogueBox, 7)
    dialogueBox:setOpacity(0)
    self.dialogueBox = dialogueBox

    self.nameLabel = ui.newTTFLabel({
        text = "",
        size = 20,
        align = ui.TEXT_ALIGN_CENTER,
        x = 70,
        y = 116,
    })
    self.nameLabel:setAnchorPoint(ccp(0, 0.5))
    self.nameLabel:setOpacity(0)
    self:addChild(self.nameLabel, 8)

    self.dialogueLabel = ui.newTTFLabel({
        text = "",
        size = 16,
        align = ui.TEXT_ALIGN_LEFT,
        valign = ui.TEXT_VALIGN_TOP,
        dimensions = CCSizeMake(560, 76),
        x = 40,
        y = 85,
    })
    self.dialogueLabel:setAnchorPoint(ccp(0, 1))
    self.dialogueLabel:setOpacity(0)
    self:addChild(self.dialogueLabel, 8)

    -- Portrait sprite
    self:initInitialCharacters(initial)

    -- Pick the starting speaker
    self.currentSpeakerKey = initial.speaker or self.charOrder[1]

    local startChar = self.currentSpeakerKey
        and self.characters[self.currentSpeakerKey]

    if startChar then
        self.nameLabel:setString(startChar.speakername)
    end

    -- Click dialogue box to advance
    local function onBox(x, y)
        return dialogueBox:boundingBox():containsPoint(ccp(x, y))
    end

    self:registerScriptTouchHandler(function(event, x, y)
        if event == "began" then
            return onBox(x, y)
        elseif event == "ended" and onBox(x, y) then
            self:nextStep()
        end
    end, false, 0, false)

    -- Start hidden, then begin the chapter only after everything is visible
    self.stepIndex = 0
    self.isExiting = false
    self.isFadingOut = false
    self.isTransitioning = false
    self:setTouchEnabled(false)

    self:fadeStoryElementsIn(function()
        if self.isExiting then return end
        self:setTouchEnabled(true)
        self:nextStep()
    end)
end

function StoryLayer:fadeStoryElementsIn(onComplete)
    local nodes = {
        self.dialogueBox,
        self.nameLabel,
        self.dialogueLabel,
    }

    local pending = 0

    for _, key in ipairs(self.charOrder or {}) do
        local entry = self.characters[key]
        if entry and entry.sprite then
            table.insert(nodes, entry.sprite)
        end
    end

    for _, node in ipairs(nodes) do
        if node then
            node:stopAllActions()
            node:setOpacity(0)
            pending = pending + 1
            node:runAction(CCFadeTo:create(STORY_FADE_DURATION, 255))
        end
    end

    if pending == 0 then
        if onComplete then onComplete() end
        return
    end

    self:runAction(CCSequence:createWithTwoActions(
        CCDelayTime:create(STORY_FADE_DURATION),
        CCCallFunc:create(function()
            if onComplete then onComplete() end
        end)
    ))
end

function StoryLayer:exitStoryLayer()
    -- Normal story scenes already fade through replaceSceneWithFade.
    if not isOverlay then
        StoryLayer_BackToStartMenu()
        return
    end

    if self.isFadingOut then return end
    self.isFadingOut = true
    self:setTouchEnabled(false)

    local function fadeOut(node)
        if node then
            node:runAction(CCFadeTo:create(STORY_FADE_DURATION, 0))
        end
    end

    fadeOut(self.dialogueBox)
    fadeOut(self.nameLabel)
    fadeOut(self.dialogueLabel)

    for _, entry in pairs(self.characters or {}) do
        if entry.active and entry.sprite then
            fadeOut(entry.sprite)
        end
    end

    self:runAction(CCSequence:createWithTwoActions(
        CCDelayTime:create(STORY_FADE_DURATION),
        CCCallFunc:create(function()
            StoryLayer_BackToStartMenu()
        end)
    ))
end

function StoryLayer:applyPortrait(speakerKey, spriteName, mood)
    local entry = self.characters and self.characters[speakerKey]

    if not entry or not entry.sprite then
        log("Missing character sprite for speaker: " .. tostring(speakerKey))
        return
    end

    local frameName = string.format("%s_%s.png", spriteName, mood)
    local frame = CCSpriteFrameCache:sharedSpriteFrameCache():spriteFrameByName(frameName)

    if frame then
        entry.sprite:setDisplayFrame(frame)
    else
        log("Missing portrait frame: " .. frameName)
    end
end

function StoryLayer:nextStep()
    if self.isExiting or self.isTransitioning then
        return
    end

    -- First tap while typing: instantly reveal the full line
    if self.isTyping then
        self:finishTyping()
        return
    end

    self.stepIndex = self.stepIndex + 1

    local step = self.chapter.steps[self.stepIndex]

    if not step then
        self.isExiting = true
        self:exitStoryLayer()
        return
    end

    if step.action == "exit_layer" then
        self.isExiting = true
        self:exitStoryLayer()
        return
    end

    if step.action == "start_game" then
        if startStoryGame(step.map, step.maptype, step.characters) then
            self.isExiting = true
        end
        return
    end

    local change = step.changemood
    local changed = change and self.characters[change.character]
    if changed and changed.active then
        changed.mood = change.mood
        self:applyPortrait(change.character, changed.spriteName, changed.mood)
    end

    local function applyDialogueAndPortrait(onTypingDone)
        if step.speaker then
            local speakerEntry = self.characters[step.speaker]

            -- Don't let dialogue reference a character that isn't in the scene
            if not speakerEntry or not speakerEntry.active then
                log("Unknown or inactive speaker: " .. tostring(step.speaker))
                self:nextStep()
                return
            end

            self.currentSpeakerKey = step.speaker
        end

        local charData = self.currentSpeakerKey
            and self.characters[self.currentSpeakerKey]

        if charData and charData.active then
            if step.mood then
                charData.mood = step.mood
            end

            self.nameLabel:setString(charData.speakername)
            self:applyPortrait(
                self.currentSpeakerKey,
                charData.spriteName,
                charData.mood
            )
        else
            log("No active speaker available for dialogue.")
        end

        self:startTyping(step.dialogue, step.speed, nil, onTypingDone)
    end

    local hasRosterChange = (
        step.entercharacters ~= nil
        or step.leavingcharacters ~= nil
    )

    if step.dialogue and step.dialogue ~= "" then
        applyDialogueAndPortrait(
            hasRosterChange and function()
                self:applyStepRoster(step)
            end or nil
        )
    elseif hasRosterChange then
        -- No dialogue on this step, just play the enter/leave immediately
        self:applyStepRoster(step)
    end
end

function enterStoryLayer(chapter)
    local storyScene = CCScene:create()
    local storyLayer = StoryLayer:create()

    -- Pass chapter data before the init handler does its thing
    storyLayer.chapter = chapter or test_chapter

    hook.registerInitHandlerOnly(storyLayer)

    storyScene:addChild(storyLayer)
    director.replaceSceneWithFade(storyScene, 1)
end

-- True while the layer sits on top of a paused match

-- Called by StoryEvents with the scene it is about to push
function openStoryDialogue(scene, module)
    local chapter = require(module)
    local storyLayer = StoryLayer:create()
    storyLayer.chapter = chapter
    hook.registerInitHandlerOnly(storyLayer)
    scene:addChild(storyLayer)
    isOverlay = true
    return true -- C++ reads no return value as failure
end

-- Character enter/leave scenes
--slot position cool stuff

local function getSlotPositions(count)
    local y = display.cy - 6

    if count <= 1 then
        return { ccp(display.cx, y) }

    elseif count == 2 then
        local offset = display.width * 0.22

        return {
            ccp(display.cx - offset, y),
            ccp(display.cx + offset, y),
        }

    else
        local offset = display.width * 0.28

        return {
            ccp(display.cx - offset, y),
            ccp(display.cx, y),
            ccp(display.cx + offset, y),
        }
    end
end

--transition frames counting from 1-10 or sum shi

local function collectTransitionFrames(transition, maxProbe)
    if not transition or not transition.name then
        return {}
    end

    local prefix = TRANSITION_PREFIX[transition.type] or "Tr"
    local base = prefix .. transition.name .. "_"
    local cache = CCSpriteFrameCache:sharedSpriteFrameCache()
    local frames = {}
    local limit = transition.frameCount or maxProbe or 64

    for i = 1, limit do
        local frameName = base .. i .. ".png"
        local frame = cache:spriteFrameByName(frameName)

        if not frame then
            break
        end

        table.insert(frames, frame)
    end

    return frames
end

-- moving characters and stuff, cool

function StoryLayer:relayoutCharacters(duration, onComplete)
    local order = self.charOrder or {}
    local chars = self.characters or {}
    local count = #order

    if count == 0 then
        if onComplete then onComplete() end
        return
    end

    local slots = getSlotPositions(count)
    local dur = duration or 0.25
    local moved = 0

    for i, key in ipairs(order) do
        local entry = chars[key]

        if entry then
            local target = slots[i] or slots[count]
            entry.slotPos = target

            if entry.sprite then
                entry.sprite:stopActionByTag(901)

                local move = CCEaseSineOut:create(
                    CCMoveTo:create(dur, target)
                )

                move:setTag(901)
                entry.sprite:runAction(move)

                moved = moved + 1
            end
        end
    end

    if onComplete then
        if moved == 0 or dur <= 0 then
            onComplete()
        else
            self:runAction(CCSequence:createWithTwoActions(
                CCDelayTime:create(dur),
                CCCallFunc:create(onComplete)
            ))
        end
    end
end

--sick ass transitions go brrr

function StoryLayer:playTransitionEffect(pos, transition, frameDelay, onTriggerFrame, onDone)
    local frames = collectTransitionFrames(transition)
    local delay = frameDelay or 0.06

    if #frames == 0 then
        if onTriggerFrame then onTriggerFrame() end
        if onDone then onDone() end
        return
    end

    local fxSprite = CCSprite:createWithSpriteFrame(frames[1])
    fxSprite:setPosition(pos)
    self:addChild(fxSprite, 6)

    local arr = CCArray:create()

    for i, frame in ipairs(frames) do
        if i > 1 then
            arr:addObject(CCDelayTime:create(delay))
        end

        arr:addObject(CCCallFunc:create(function()
            fxSprite:setDisplayFrame(frame)
        end))

        local triggerFrame = transition.frameToSpawnOn
            or transition.frameToLeaveOn

        if onTriggerFrame and triggerFrame and i == triggerFrame then
            arr:addObject(CCCallFunc:create(onTriggerFrame))
        end
    end

    arr:addObject(CCDelayTime:create(delay))

    arr:addObject(CCCallFunc:create(function()
        fxSprite:removeFromParentAndCleanup(true)

        if onDone then onDone() end
    end))

    fxSprite:runAction(CCSequence:create(arr))
end

--applying and shii

function StoryLayer:applyStepRoster(step)
    local hasEnter = step.entercharacters ~= nil
    local hasLeave = step.leavingcharacters ~= nil

    if not hasEnter and not hasLeave then
        return
    end

    self.isTransitioning = true

    -- 1. Remove leaving characters from order first so remaining ones slide to their new slots
    local leavingList = {}

    if hasLeave then
        for key, cfg in pairs(step.leavingcharacters) do
            table.insert(leavingList, { key = key, cfg = cfg })

            for i = #self.charOrder, 1, -1 do
                if self.charOrder[i] == key then
                    table.remove(self.charOrder, i)
                end
            end
        end
    end

    local enterList = {}

    if hasEnter then
        for key, cfg in pairs(step.entercharacters) do
            table.insert(enterList, { key = key, cfg = cfg })

            local exists = false

            for _, existing in ipairs(self.charOrder) do
                if existing == key then
                    exists = true
                    break
                end
            end

            if not exists then
                table.insert(self.charOrder, key)
            end
        end
    end

    -- Assign the final positions before the animations start
    local finalSlots = getSlotPositions(#self.charOrder)

    for i, key in ipairs(self.charOrder) do
        local slotPos = finalSlots[i] or finalSlots[#finalSlots]
        local entry = self.characters[key] or {}

        entry.slotPos = slotPos
        self.characters[key] = entry
    end

    local function finishRoster()
        self.isTransitioning = false
    end

    local function runEnters()
        if #enterList == 0 then
            finishRoster()
            return
        end

        local remaining = #enterList

        for _, item in ipairs(enterList) do
            local key, cfg = item.key, item.cfg
            local entry = self.characters[key] or {}

            entry.speakername = cfg.speakername or entry.speakername or key
            entry.spriteName = cfg.sprite or entry.spriteName or key
            entry.mood = cfg.mood or entry.mood or "neutral"
            entry.active = true
            entry.slotPos = entry.slotPos or ccp(display.cx, display.cy - 6)

            self.characters[key] = entry

            local tr = cfg.transition or {}
            local spawned = false

            local function spawnChar()
                if spawned then return end
                spawned = true

                if entry.sprite then
                    entry.sprite:removeFromParentAndCleanup(true)
                end

                local frameName = makePortraitFrame(
                    entry.spriteName,
                    entry.mood
                )

                local spr = display.newSprite(
                    frameName,
                    entry.slotPos.x,
                    entry.slotPos.y
                )

                spr:setOpacity(0)
                self:addChild(spr, 5)

                spr:runAction(CCFadeTo:create(STORY_FADE_DURATION, 255))
                entry.sprite = spr
            end

            self:playTransitionEffect(
                entry.slotPos,
                tr,
                0.06,
                spawnChar,
                function()
                    spawnChar()

                    remaining = remaining - 1

                    if remaining <= 0 then
                        finishRoster()
                    end
                end
            )
        end
    end

    -- 2. Slide surviving/final roster into place, and play leave FX in parallel

    local pending = 1 -- relayout
    local leaveRemaining = #leavingList

    if leaveRemaining > 0 then
        pending = pending + 1

        for _, item in ipairs(leavingList) do
            local key, cfg = item.key, item.cfg
            local entry = self.characters[key]
            local tr = cfg.transition or {}

            local pos = (entry and entry.sprite)
                and ccp(entry.sprite:getPosition())
                or ccp(display.cx, display.cy - 6)

            local fadeStarted = false
            local leaveFinished = false

            local function finishLeave()
                if leaveFinished then return end
                leaveFinished = true

                if entry then
                    entry.active = false
                    entry.sprite = nil
                end

                leaveRemaining = leaveRemaining - 1

                if leaveRemaining <= 0 then
                    pending = pending - 1

                    if pending == 0 then
                        runEnters()
                    end
                end
            end

            local function fadeOutChar()
                if fadeStarted then return end
                fadeStarted = true

                if not entry or not entry.sprite then
                    finishLeave()
                    return
                end

                local leavingSprite = entry.sprite

                leavingSprite:runAction(CCSequence:createWithTwoActions(
                    CCFadeTo:create(STORY_FADE_DURATION, 0),

                    CCCallFunc:create(function()
                        leavingSprite:removeFromParentAndCleanup(true)

                        if entry.sprite == leavingSprite then
                            entry.sprite = nil
                        end

                        finishLeave()
                    end)
                ))
            end

            self:playTransitionEffect(
                pos,
                tr,
                0.06,
                fadeOutChar,
                function()
                    -- Don't continue until the character is actually gone
                    fadeOutChar()
                end
            )
        end
    end

    self:relayoutCharacters(0.25, function()
        pending = pending - 1

        if pending == 0 then
            runEnters()
        end
    end)
end

--for starts

function StoryLayer:initInitialCharacters(initial)
    self.characters = {}
    self.charOrder = {}

    local chars = initial and initial.characters

    if not chars then
        return
    end

    -- Preserve deterministic order if an explicit order table is given; otherwise sort keys
    local keys = {}

    if initial.order and #initial.order > 0 then
        for _, k in ipairs(initial.order) do
            if chars[k] then
                table.insert(keys, k)
            end
        end
    else
        for k in pairs(chars) do
            table.insert(keys, k)
        end

        table.sort(keys)
    end

    local slots = getSlotPositions(#keys)

    for i, key in ipairs(keys) do
        local cfg = chars[key]
        local pos = slots[i] or slots[#slots]
        local spriteName = cfg.sprite or key
        local mood = cfg.mood or "neutral"

        local frameName = makePortraitFrame(spriteName, mood)
        local spr = display.newSprite(frameName, pos.x, pos.y)

        spr:setOpacity(0)
        self:addChild(spr, 5)

        self.characters[key] = {
            speakername = cfg.speakername or key,
            spriteName = spriteName,
            mood = mood,
            slotPos = pos,
            sprite = spr,
            active = true,
        }

        table.insert(self.charOrder, key)
    end
end

-- Dialogue stuff, step on me plsss

function StoryLayer:wrapDialogueText(text, maxChars)
    maxChars = maxChars or 73
    text = tostring(text or ""):gsub("\r\n", "\n")

    local wrappedLines = {}

    for paragraph in (text .. "\n"):gmatch("(.-)\n") do
        if paragraph == "" then
            table.insert(wrappedLines, "")
        else
            local currentLine = ""

            for word in paragraph:gmatch("%S+") do
                local wordLength = utf8Length(word)

                if currentLine == "" then
                    -- Edge case: a single word longer than maxChars still has to fit
                    if wordLength > maxChars then
                        local chars = splitUTF8(word)
                        local pos = 1

                        while pos <= #chars do
                            local chunk = {}

                            for i = pos, math.min(pos + maxChars - 1, #chars) do
                                table.insert(chunk, chars[i])
                            end

                            table.insert(wrappedLines, table.concat(chunk))
                            pos = pos + maxChars
                        end
                    else
                        currentLine = word
                    end
                else
                    local candidate = currentLine .. " " .. word

                    if utf8Length(candidate) <= maxChars then
                        currentLine = candidate
                    else
                        table.insert(wrappedLines, currentLine)
                        currentLine = word

                        if wordLength > maxChars then
                            local chars = splitUTF8(word)
                            local pos = 1

                            while pos <= #chars do
                                local chunk = {}

                                for i = pos, math.min(pos + maxChars - 1, #chars) do
                                    table.insert(chunk, chars[i])
                                end

                                table.insert(wrappedLines, table.concat(chunk))
                                pos = pos + maxChars
                            end

                            currentLine = ""
                        end
                    end
                end
            end

            if currentLine ~= "" then
                table.insert(wrappedLines, currentLine)
            end
        end
    end

    return table.concat(wrappedLines, "\n")
end

-- Typing delays, but now we're counting actual characters instead of bytes

local function getCharDelay(chars, index, baseDelay)
    local ch = chars[index]
    local nextCh = chars[index + 1]

    -- Handle "..." as a single pause instead of pausing three times
    if ch == "." and nextCh == "." then
        return baseDelay
    end

    if ch == "."
        and chars[index - 2] == "."
        and chars[index - 1] == "." then
        return 0.36
    end

    local extra = PUNCT_DELAYS[ch]

    if extra then
        -- Avoid double-pausing on "?!" or "!! " if followed by space/end
        if not nextCh or nextCh == " " or nextCh == "\n" then
            return baseDelay + extra
        end

        return baseDelay + extra * 0.5
    end

    if ch == "\n" then
        return baseDelay + 0.16
    end

    return baseDelay
end

function StoryLayer:startTyping(rawText, speed, maxChars, onComplete)
    local formatted = self:wrapDialogueText(rawText, maxChars or 73)

    self.fullText = formatted
    self.fullChars = splitUTF8(formatted)
    self.charIndex = 0
    self.isTyping = true
    self.onTypingDone = onComplete

    self.dialogueLabel:stopAllActions()
    self.dialogueLabel:setString("")

    if #self.fullChars == 0 then
        self.isTyping = false

        if onComplete then
            self.onTypingDone = nil
            onComplete()
        end

        return
    end

    local baseDelay = speed or 0.02
    local total = #self.fullChars

    local function typeNext()
        if not self.isTyping then
            return
        end

        self.charIndex = self.charIndex + 1

        self.dialogueLabel:setString(
            table.concat(self.fullChars, "", 1, self.charIndex)
        )

        if self.charIndex >= total then
            self.isTyping = false

            local cb = self.onTypingDone
            self.onTypingDone = nil

            if cb then cb() end
            return
        end

        local delay = getCharDelay(
            self.fullChars,
            self.charIndex,
            baseDelay
        )

        local seq = CCSequence:createWithTwoActions(
            CCDelayTime:create(delay),
            CCCallFunc:create(typeNext)
        )

        self.dialogueLabel:runAction(seq)
    end

    typeNext()
end

function StoryLayer:finishTyping()
    self.dialogueLabel:stopAllActions()
    self.dialogueLabel:setString(self.fullText or "")

    self.isTyping = false
    self.charIndex = self.fullChars and #self.fullChars or 0

    local cb = self.onTypingDone
    self.onTypingDone = nil

    if cb then cb() end
end

function StoryLayer_BackToStartMenu()
    audio.playSound("Audio/Menu/cancel.ogg")

    -- Over a match, leaving means going back to it
    if isOverlay then
        isOverlay = false
        CCDirector:sharedDirector():popScene()
        return
    end

    local menuScene = CCScene:create()
    local menuLayer = StartMenu:create()

    hook.registerInitHandlerOnly(menuLayer)

    menuScene:addChild(menuLayer)
    director.replaceSceneWithFade(menuScene, 1)
end