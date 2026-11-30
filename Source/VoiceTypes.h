// TALKTOME – tipi di voce: ricerche già pronte nella libreria di ElevenLabs
#pragma once

namespace ttm
{
/** Un tipo di voce = una ricerca salvata. query/fallback: parole cercate in nome, descrizione ed etichette
    delle voci; gender: "", "male", "female"; age: "", "young", "middle_aged", "old"; lang: codice lingua. */
struct VoiceType
{
    const char* group;      // intestazione (non nullo solo sulla prima voce del gruppo)
    const char* name;
    const char* query;
    const char* gender;
    const char* age;
    const char* lang;
    const char* fallback;   // se la prima ricerca trova poco, si aggiunge questa
};

inline const VoiceType* voiceTypeTable (int& count)
{
    static const VoiceType t[] = {
        { "PULPIT & PORCH",      "THE PREACHER",         "preacher",         "male",   "",     "en", "authoritative" },
        { nullptr,               "OLD REVEREND",         "reverend",         "male",   "old",  "en", "wise" },
        { nullptr,               "CHURCH MOTHER",        "gospel",           "female", "",     "en", "soulful" },
        { nullptr,               "THE ELDER",            "wise",             "male",   "old",  "en", "old" },
        { nullptr,               "GRANDFATHER",          "grandfather",      "male",   "old",  "en", "old" },
        { nullptr,               "GRANDMOTHER",          "grandmother",      "female", "old",  "en", "old" },
        { nullptr,               "STORYTELLER",          "storyteller",      "",       "",     "en", "narrator" },

        { "LATE NIGHT RADIO",    "NIGHT HOST",           "late night",       "male",   "",     "en", "radio" },
        { nullptr,               "QUIET STORM",          "sultry",           "female", "",     "en", "smooth" },
        { nullptr,               "SMOOTH FM",            "smooth",           "male",   "",     "en", "radio" },
        { nullptr,               "RADIO DJ",             "radio dj",         "",       "",     "en", "radio" },
        { nullptr,               "ANNOUNCER",            "announcer",        "",       "",     "en", "broadcast" },
        { nullptr,               "NEWSREADER",           "news",             "",       "",     "en", "anchor" },
        { nullptr,               "DOCUMENTARY",          "documentary",      "",       "",     "en", "narrator" },
        { nullptr,               "MOVIE TRAILER",        "trailer",          "male",   "",     "en", "epic" },

        { "SOUL",                "SOUL MAN",             "soulful",          "male",   "",     "en", "warm" },
        { nullptr,               "SOUL SISTER",          "soulful",          "female", "",     "en", "warm" },
        { nullptr,               "DEEP BASS",            "deep bass",        "male",   "",     "en", "deep" },
        { nullptr,               "BARITONE",             "baritone",         "male",   "",     "en", "deep" },
        { nullptr,               "VELVET",               "velvet",           "",       "",     "en", "silky" },
        { nullptr,               "SMOKY",                "smoky",            "female", "",     "en", "husky" },
        { nullptr,               "HUSKY",                "husky",            "",       "",     "en", "raspy" },
        { nullptr,               "RASPY",                "raspy",            "",       "",     "en", "rough" },
        { nullptr,               "GRAVEL",               "gravelly",         "male",   "",     "en", "rough" },
        { nullptr,               "BLUESMAN",             "blues",            "male",   "",     "en", "gravelly" },
        { nullptr,               "JAZZ CAT",             "jazz",             "",       "",     "en", "smooth" },

        { "STREET",              "CORNER PHILOSOPHER",   "street",           "male",   "",     "en", "urban" },
        { nullptr,               "URBAN",                "urban",            "",       "",     "en", "street" },
        { nullptr,               "YOUNG & SHARP",        "confident",        "male",   "young","en", "young" },
        { nullptr,               "SASSY",                "sassy",            "female", "",     "en", "confident" },
        { nullptr,               "HYPE MC",              "hype",             "",       "",     "en", "energetic" },
        { nullptr,               "GRITTY",               "gritty",           "",       "",     "en", "rough" },
        { nullptr,               "COOL & DRY",           "deadpan",          "",       "",     "en", "monotone" },

        { "POETS & WHISPERS",    "POET",                 "poet",             "",       "",     "en", "poetic" },
        { nullptr,               "SPOKEN WORD",          "spoken word",      "",       "",     "en", "poetic" },
        { nullptr,               "WHISPER",              "whisper",          "",       "",     "en", "asmr" },
        { nullptr,               "INTIMATE",             "intimate",         "",       "",     "en", "soft" },
        { nullptr,               "SEDUCTIVE",            "seductive",        "",       "",     "en", "sultry" },
        { nullptr,               "MEDITATION",           "meditation",       "",       "",     "en", "calm" },
        { nullptr,               "TIRED",                "tired",            "",       "",     "en", "weary" },
        { nullptr,               "CALM",                 "calm",             "",       "",     "en", "" },
        { nullptr,               "WARM",                 "warm",             "",       "",     "en", "" },

        { "ROOTS & ACCENTS",     "AFRICAN AMERICAN  M",  "african american", "male",   "",     "en", "" },
        { nullptr,               "AFRICAN AMERICAN  F",  "african american", "female", "",     "en", "" },
        { nullptr,               "SOUTHERN US",          "southern",         "",       "",     "en", "" },
        { nullptr,               "NEW YORK",             "new york",         "",       "",     "en", "" },
        { nullptr,               "CHICAGO",              "chicago",          "",       "",     "en", "midwest" },
        { nullptr,               "DETROIT",              "detroit",          "",       "",     "en", "midwest" },
        { nullptr,               "JAMAICAN  M",          "jamaican",         "male",   "",     "en", "caribbean" },
        { nullptr,               "JAMAICAN  F",          "jamaican",         "female", "",     "en", "caribbean" },
        { nullptr,               "CARIBBEAN",            "caribbean",        "",       "",     "en", "" },
        { nullptr,               "NIGERIAN",             "nigerian",         "",       "",     "en", "african" },
        { nullptr,               "GHANAIAN",             "ghanaian",         "",       "",     "en", "african" },
        { nullptr,               "KENYAN",               "kenyan",           "",       "",     "en", "african" },
        { nullptr,               "SOUTH AFRICAN",        "south african",    "",       "",     "en", "african" },
        { nullptr,               "LONDON",               "london",           "",       "",     "en", "british" },
        { nullptr,               "BRITISH",              "british",          "",       "",     "en", "" },

        { "OTHER LANGUAGES",     "ITALIAN  M",           "",                 "male",   "",     "it", "" },
        { nullptr,               "ITALIAN  F",           "",                 "female", "",     "it", "" },
        { nullptr,               "BRAZILIAN  M",         "",                 "male",   "",     "pt", "" },
        { nullptr,               "BRAZILIAN  F",         "",                 "female", "",     "pt", "" },
        { nullptr,               "FRENCH",               "",                 "",       "",     "fr", "" },
        { nullptr,               "SPANISH",              "",                 "",       "",     "es", "" },
        { nullptr,               "GERMAN",               "",                 "",       "",     "de", "" },
        { nullptr,               "JAPANESE",             "",                 "",       "",     "ja", "" },

        { "MACHINES & CHARACTERS","INSTRUCTOR",          "instructional",    "",       "",     "en", "clear" },
        { nullptr,               "FLIGHT ATTENDANT",     "airline",          "female", "",     "en", "announcer" },
        { nullptr,               "TEACHER",              "teacher",          "",       "",     "en", "professor" },
        { nullptr,               "DOCTOR",               "doctor",           "",       "",     "en", "professional" },
        { nullptr,               "COLD MACHINE",         "robotic",          "",       "",     "en", "robot" },
        { nullptr,               "VILLAIN",              "villain",          "",       "",     "en", "dark" },
        { nullptr,               "OLD RADIO PLAY",       "vintage",          "",       "",     "en", "old radio" },
        { nullptr,               "COWBOY",               "cowboy",           "",       "",     "en", "western" },
    };
    count = (int) (sizeof (t) / sizeof (t[0]));
    return t;
}
}
