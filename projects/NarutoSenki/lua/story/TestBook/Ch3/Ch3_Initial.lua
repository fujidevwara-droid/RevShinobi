local test_chapter = {
    initial = {
        map = 1,
        characters = {
            Kakashi = {
                speakername = "Kakashi",
                sprite = "Kakashi",
                mood = "neutral",
            },
            Naruto = {
                speakername = "Naruto",
                sprite = "Naruto",
                mood = "neutral",
            },
            Sakura = {
                speakername = "Sakura",
                sprite = "Sakura",
                mood = "neutral",
            },
        },
    },

    steps = {
        {
            speaker = "Kakashi",
            mood = "happy",
            dialogue = "End of test chapter.",
        },
        {
            speaker = "Naruto",
            mood = "casual",
            dialogue = "Yep! It might've been short, but the dev is still working on more chapter and also other Story Mode features!",
        },
        {
            speaker = "Sakura",
            mood = "happy",
            dialogue = "You heard right! So stay tuned! Goodbye!",
        },
        {
            action = "exit_layer",
        },
    },
}

return test_chapter
