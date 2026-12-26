require 'config'

local function main()
    -- avoid memory leak
    collectgarbage('setpause', 100)
    collectgarbage('setstepmul', 5000)
    log('--- Loaded Lua Scripts ---')

    -- Short sounds used by the menus: decode them once, when the app opens
    tools.loadOgg('Menu')
    tools.loadOgg('Intro')
    -- Music is streamed, so only the first track is prepared here
    audio.preloadMusic('Audio/Music/intro_music.ogg')

    local gameScene = GameScene:create()
    hook.registerInitHandlerOnly(gameScene)
    CCDirector:sharedDirector():runWithScene(gameScene)
end

xpcall(main, __G__TRACKBACK__)