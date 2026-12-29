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
        { speaker = "Naruto", mood = "neutral", dialogue = "... Huh?" },
        { speaker = "Naruto", mood = "confused", dialogue = "Where is everyone?" },
        { speaker = "Naruto", mood = "agitated", dialogue = "WAIT! I forgot! We were supposed to be on the training field!" },
        { mood = "casual", dialogue = "I can probably get there on time, so I'll head out!" },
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

return test_chapter