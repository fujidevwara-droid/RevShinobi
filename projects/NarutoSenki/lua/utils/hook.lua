--
-- Hook for GameLayer
--
hook = {}

function hook.registerHandle(target, handler)
    target:registerScriptHandler(function(event)
        -- invoke handler
        handler(target)
    end)
end

function hook.registerInitHandlerOnly(target)
    if not target.init then
        log('Not found function target:init()')
        return
    end

    target:registerScriptHandler(function(event)
        -- The handler is dropped BEFORE init runs. It used to be dropped after, so an
        -- init() that raised an error halfway left the handler registered, and the next
        -- node event (enterTransitionFinish, exit, ...) ran init() a second time on the
        -- same layer: every sprite was created twice (a second blinking "1p", the old hero
        -- portrait staying under the new one) and the music line at the end was never reached.
        target:unregisterScriptHandler()

        local ok, err = xpcall(function() target:init() end, debug.traceback)
        if not ok then
            -- on Android this goes out like any other Lua print/CCLOG (debug level), which an
            -- errors-only logcat does not show
            log('init() of %s failed: %s', tostring(target.__cname or target.class and target.class.__cname or target), tostring(err))
            error(err, 0)
        end
    end)
end
