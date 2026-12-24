local test_chapter = {
    initial = {
        map = "none",
        characters = {
            Sakura = {
                speakername = "Sakura",
                sprite = "Sakura",
                mood = "neutral",
            },
            Naruto = {
                speakername = "Naruto",
                sprite = "Naruto",
                mood = "neutral",
            },
        },
    },

    steps = {
        {
            speaker = "Sakura",
            mood = "happy",
            dialogue = "Hey, Naruto! Let's have a quick match, alright?",
        },
        {
            speaker = "Naruto",
            mood = "confused",
            dialogue = "Huh? Can't we just take a break for now?",
        },
        {
            speaker = "Sakura",
            mood = "agitated",
            dialogue = "CHA!!! No excuses, stop slacking off!",
        },
        {
            speaker = "Naruto",
            mood = "agitated",
            dialogue = "GYAAAAAH!!!",
        },
        {
            action = "exit_layer",
        },
    },
}

return test_chapter