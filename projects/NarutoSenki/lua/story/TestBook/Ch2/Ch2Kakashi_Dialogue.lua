local test_chapter = {
    initial = {
        map = "none",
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
        },
    },

    steps = {
        {
            speaker = "Kakashi",
            mood = "happy",
            dialogue = "Sakura is waiting, Naruto. Let's go.",
        },
        {
            speaker = "Naruto",
            mood = "confused",
            dialogue = "Huh? Why?",
        },
        {
            action = "exit_layer",
        },
    },
}

return test_chapter