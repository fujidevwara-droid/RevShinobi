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
            dialogue = "So, that's all, this is just for testing, so... goodbye!",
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
            action = "exit_layer"
        },
    },
}

return test_chapter