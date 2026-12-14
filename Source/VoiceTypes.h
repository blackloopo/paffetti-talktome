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
    // le ricerche sono tarate sui risultati veri della libreria: ognuna trova da una decina a centinaia di voci
    static const VoiceType t[] = {
        { "AFRICAN AMERICAN",      "AFRICAN AMERICAN  M",  "african american",       "male",   "",     "en", "" },
        { nullptr,                 "AFRICAN AMERICAN  F",  "african american",       "female", "",     "en", "" },
        { nullptr,                 "DEEP",                 "african american deep",  "male",   "",     "en", "deep" },
        { nullptr,                 "RASPY",                "african american raspy", "",       "",     "en", "raspy" },
        { nullptr,                 "ELDER  M",             "african american",       "male",   "old",  "en", "wise" },
        { nullptr,                 "CHURCH MOTHER",        "african american",       "female", "old",  "en", "wise" },
        { nullptr,                 "PASTOR",               "pastor",                 "male",   "",     "en", "preacher" },
        { nullptr,                 "SERMON",               "sermon",                 "",       "",     "en", "preacher" },
        { nullptr,                 "STREETWISE",           "streetwise",             "",       "",     "en", "street" },
        { nullptr,                 "BROOKLYN",             "brooklyn",               "",       "",     "en", "new york" },
        { nullptr,                 "MISSISSIPPI",          "mississippi",            "",       "",     "en", "southern" },
        { nullptr,                 "NEW ORLEANS",          "new orleans",            "",       "",     "en", "southern" },

        { "PULPIT & PORCH",        "THE PREACHER",         "preacher",               "male",   "",     "en", "authoritative" },
        { nullptr,                 "OLD REVEREND",         "southern",               "male",   "old",  "en", "reverend" },
        { nullptr,                 "THE ELDER",            "wise",                   "male",   "old",  "en", "old" },
        { nullptr,                 "GRANDFATHER",          "grandpa",                "male",   "",     "en", "grandfather" },
        { nullptr,                 "GRANDMOTHER",          "grandmother",            "female", "old",  "en", "old" },
        { nullptr,                 "STORYTELLER",          "storyteller",            "",       "",     "en", "narrator" },
        { nullptr,                 "PHILOSOPHER",          "philosopher",            "",       "",     "en", "wise" },
        { nullptr,                 "AUTHORITATIVE",        "authoritative",          "male",   "",     "en", "" },
        { nullptr,                 "COMMANDING",           "commanding",             "male",   "",     "en", "authoritative" },

        { "LATE NIGHT RADIO",      "NIGHT HOST",           "late night",             "male",   "",     "en", "radio" },
        { nullptr,                 "RADIO HOST",           "radio host",             "",       "",     "en", "radio" },
        { nullptr,                 "QUIET STORM",          "sultry",                 "female", "",     "en", "smooth" },
        { nullptr,                 "SMOOTH FM",            "smooth",                 "male",   "",     "en", "radio" },
        { nullptr,                 "RADIO DJ",             "dj",                     "male",   "",     "en", "radio" },
        { nullptr,                 "ANNOUNCER",            "announcer",              "",       "",     "en", "broadcast" },
        { nullptr,                 "NEWSREADER",           "news",                   "",       "",     "en", "anchor" },
        { nullptr,                 "DOCUMENTARY",          "documentary",            "",       "",     "en", "narrator" },
        { nullptr,                 "MOVIE TRAILER",        "trailer",                "male",   "",     "en", "epic" },

        { "SOUL",                  "SOUL MAN",             "soulful",                "male",   "",     "en", "warm" },
        { nullptr,                 "SOUL SISTER",          "soulful",                "female", "",     "en", "warm" },
        { nullptr,                 "DEEP BASS",            "deep bass",              "male",   "",     "en", "deep" },
        { nullptr,                 "BARITONE",             "baritone",               "male",   "",     "en", "deep" },
        { nullptr,                 "VELVET",               "velvet",                 "",       "",     "en", "silky" },
        { nullptr,                 "SMOKY",                "smoky",                  "female", "",     "en", "husky" },
        { nullptr,                 "HUSKY",                "husky",                  "",       "",     "en", "raspy" },
        { nullptr,                 "ROUGH",                "raspy",                  "",       "",     "en", "rough" },
        { nullptr,                 "GRAVEL",               "gravelly",               "male",   "",     "en", "rough" },
        { nullptr,                 "WEATHERED",            "weathered",              "male",   "",     "en", "gravelly" },
        { nullptr,                 "GROWL",                "growl",                  "",       "",     "en", "gravelly" },
        { nullptr,                 "MELLOW",               "mellow",                 "",       "",     "en", "smooth" },
        { nullptr,                 "LAID BACK",            "laid back",              "male",   "",     "en", "mellow" },
        { nullptr,                 "COOL",                 "cool",                   "male",   "",     "en", "smooth" },

        { "STREET",                "CORNER PHILOSOPHER",   "street",                 "male",   "",     "en", "urban" },
        { nullptr,                 "URBAN",                "urban",                  "",       "",     "en", "street" },
        { nullptr,                 "YOUNG & SHARP",        "confident",              "male",   "young", "en", "young" },
        { nullptr,                 "SASSY",                "sassy",                  "female", "",     "en", "confident" },
        { nullptr,                 "HYPE MC",              "energetic",              "male",   "young", "en", "hype" },
        { nullptr,                 "GRITTY",               "gritty",                 "",       "",     "en", "grit" },
        { nullptr,                 "COOL & DRY",           "deadpan",                "",       "",     "en", "monotone" },

        // 0.6.0: le voci da rap. Nella libreria di ElevenLabs c'è una categoria "hip hop" (voci descritte come
        // "hip-hop artist", cadenza da East Coast, West Coast, Atlanta): queste ricerche non sono state provate sul
        // conto vero, il ripiego allarga se trovano poco.
        { "HIP HOP",               "HIP HOP  M",           "hip hop",                "male",   "",     "en", "rapper" },
        { nullptr,                 "HIP HOP  F",           "hip hop",                "female", "",     "en", "rapper" },
        { nullptr,                 "RAPPER",               "rapper",                 "",       "",     "en", "rap" },
        { nullptr,                 "EAST COAST",           "east coast",             "",       "",     "en", "new york" },
        { nullptr,                 "WEST COAST",           "west coast",             "",       "",     "en", "california" },
        { nullptr,                 "ATLANTA",              "atlanta",                "",       "",     "en", "southern" },

        { "POETS & WHISPERS",      "POET",                 "poet",                   "",       "",     "en", "poetic" },
        { nullptr,                 "SPOKEN WORD",          "spoken word",            "",       "",     "en", "poetic" },
        { nullptr,                 "WHISPER",              "whisper",                "",       "",     "en", "asmr" },
        { nullptr,                 "INTIMATE",             "intimate",               "",       "",     "en", "soft" },
        { nullptr,                 "SEDUCTIVE",            "seductive",              "",       "",     "en", "sultry" },
        { nullptr,                 "SENSUAL",              "sensual",                "female", "",     "en", "sultry" },
        { nullptr,                 "BREATHY",              "breathy",                "female", "",     "en", "soft" },
        { nullptr,                 "HYPNOTIC",             "hypnotic",               "",       "",     "en", "calm" },
        { nullptr,                 "MELANCHOLIC",          "melancholic",            "",       "",     "en", "sad" },
        { nullptr,                 "NOSTALGIC",            "nostalgic",              "",       "",     "en", "warm" },
        { nullptr,                 "MEDITATION",           "meditation",             "",       "",     "en", "calm" },
        { nullptr,                 "TIRED",                "tired",                  "",       "",     "en", "weary" },
        { nullptr,                 "CALM",                 "calm",                   "",       "",     "en", "" },
        { nullptr,                 "WARM",                 "warm",                   "",       "",     "en", "" },

        { "ROOTS & ACCENTS",       "SOUTHERN US",          "southern",               "",       "",     "en", "" },
        { nullptr,                 "NEW YORK",             "new york",               "",       "",     "en", "" },
        { nullptr,                 "CHICAGO",              "chicago",                "",       "",     "en", "midwest" },
        { nullptr,                 "DETROIT",              "detroit",                "",       "",     "en", "midwest" },
        { nullptr,                 "JAMAICAN  M",          "jamaican",               "male",   "",     "en", "caribbean" },
        { nullptr,                 "JAMAICAN  F",          "jamaican",               "female", "",     "en", "caribbean" },
        { nullptr,                 "PATOIS",               "patois",                 "",       "",     "en", "jamaican" },
        { nullptr,                 "CARIBBEAN",            "caribbean",              "",       "",     "en", "" },
        { nullptr,                 "NIGERIAN  M",          "nigerian",               "male",   "",     "en", "african" },
        { nullptr,                 "NIGERIAN  F",          "nigerian",               "female", "",     "en", "african" },
        { nullptr,                 "GHANAIAN",             "ghanaian",               "",       "",     "en", "african" },
        { nullptr,                 "KENYAN",               "kenyan",                 "",       "",     "en", "african" },
        { nullptr,                 "SOUTH AFRICAN",        "south african",          "",       "",     "en", "african" },
        { nullptr,                 "LONDON",               "london",                 "",       "",     "en", "british" },
        { nullptr,                 "BRITISH",              "british",                "",       "",     "en", "" },

        { "OTHER LANGUAGES",       "ITALIAN  M",           "",                       "male",   "",     "it", "" },
        { nullptr,                 "ITALIAN  F",           "",                       "female", "",     "it", "" },
        { nullptr,                 "BRAZILIAN  M",         "",                       "male",   "",     "pt", "" },
        { nullptr,                 "BRAZILIAN  F",         "",                       "female", "",     "pt", "" },
        { nullptr,                 "FRENCH",               "",                       "",       "",     "fr", "" },
        { nullptr,                 "SPANISH",              "",                       "",       "",     "es", "" },
        { nullptr,                 "GERMAN",               "",                       "",       "",     "de", "" },
        { nullptr,                 "JAPANESE  M",          "",                       "male",   "",     "ja", "" },
        { nullptr,                 "JAPANESE  F",          "",                       "female", "",     "ja", "" },
        { nullptr,                 "CHINESE  M",           "",                       "male",   "",     "zh", "" },
        { nullptr,                 "CHINESE  F",           "",                       "female", "",     "zh", "" },

        { "MACHINES & CHARACTERS", "INSTRUCTOR",           "instructional",          "",       "",     "en", "clear" },
        { nullptr,                 "TELEPHONE",            "telephone",              "",       "",     "en", "announcer" },
        { nullptr,                 "TEACHER",              "teacher",                "",       "",     "en", "professor" },
        { nullptr,                 "DOCTOR",               "doctor",                 "",       "",     "en", "professional" },
        { nullptr,                 "COLD MACHINE",         "robotic",                "",       "",     "en", "robot" },
        { nullptr,                 "RETRO ROBOT",          "robot",                  "",       "",     "en", "robotic" },
        { nullptr,                 "VILLAIN",              "villain",                "",       "",     "en", "dark" },
        { nullptr,                 "OLD RADIO PLAY",       "vintage",                "",       "",     "en", "old radio" },
        { nullptr,                 "COWBOY",               "cowboy",                 "",       "",     "en", "western" },
    };
    count = (int) (sizeof (t) / sizeof (t[0]));
    return t;
}
}
