#include "Writer.h"
#include "Sing.h"
#include <vector>

// Regole di scrittura (valgono per ogni riga qui sotto):
//  - immagini concrete, frasi asciutte, niente slogan da club, niente punti esclamativi, niente rime facili
//  - {w} = la parola scritta dall'utente, {W} = la stessa con l'iniziale maiuscola,
//    {b} = la parola senza articolo o possessivo davanti (per "all the {b}", "my {b}")
//  - la parola non deve comparire in tutte le righe: metà delle righe vive senza
//  - tutto materiale originale: nessuna citazione di dischi, sermoni o testi esistenti

namespace ttm
{
namespace
{
using Pool = std::vector<const char*>;

struct Style
{
    const char* name;
    const char* hint;
    Pool open, body, close;
};

const std::vector<Style>& styles()
{
    static const std::vector<Style> s = {
    //----------------------------------------------------------------------------------
    { "SERMON", "a preacher's cadence: address the room, repeat, build",
      { "I want to talk to you tonight about {w}.",
        "Somebody in this room needs to hear about {w}.",
        "Before the lights come up, one word. {W}.",
        "They told you {w} was for other people. They lied.",
        "Turn to the person next to you. Say {w}. Say it like you mean it.",
        "I didn't come here to make you comfortable. I came to talk about {w}." },
      { "You can't buy {w}. You can't borrow it. You can't download it.",
        "{W} don't ask who your father was.",
        "I have seen {w} walk into a room and change the temperature.",
        "{W} was here before the building. {W} will be here after.",
        "You've been carrying {w} in your coat pocket like loose change.",
        "Some of you been praying for rain and cursing the mud.",
        "The drum was the first telephone. Somebody is still calling.",
        "Nobody in here is a stranger. Not tonight. Not on this floor.",
        "You don't need permission. You never did.",
        "What you been running from already knows your address.",
        "I'm not asking you to believe. I'm asking you to listen.",
        "It gets heavy before it gets holy.",
        "Slow down. The message is in the low end.",
        "They closed the church, so we brought it down the stairs.",
        "Your body remembered before you did." },
      { "Now say it with me. {W}.",
        "And if nobody told you today: {w} is yours.",
        "Don't clap. Just nod if you heard me.",
        "That's the whole sermon. {W}. Go home with it.",
        "Amen is just another word for keep going." } },
    //----------------------------------------------------------------------------------
    { "NIGHT RADIO", "a late-night host talking to whoever is still awake",
      { "It's three forty in the morning and you're still with me.",
        "You're listening to the low end of the dial. Stay there.",
        "Good evening to the night shift, the cab drivers, the ones who can't sleep.",
        "This is the part of the night nobody sponsors.",
        "If you just tuned in, we were talking about {w}.",
        "The lines are open. Tonight's subject: {w}." },
      { "Somebody called earlier, wouldn't leave a name. Just said {w}, and hung up.",
        "This next one goes out to whoever left the kitchen light on.",
        "{W}. I looked it up. The book didn't help.",
        "I've got a caller on line two who says {w} saved her life. I believe her.",
        "The city sounds different after three. Softer. Like it's telling the truth.",
        "Rain on the east side, clear over the river, and nothing but {w} in between.",
        "No requests tonight. I'm playing what the room needs.",
        "I'm going to let this one run long. You've got nowhere to be.",
        "Somewhere a dryer is still turning. Somewhere a bus is running empty.",
        "They don't measure this hour in ratings. They measure it in who's still awake.",
        "Keep the volume low. The neighbors deserve their sleep. You deserve this.",
        "I've been doing this show eleven years. I still don't know what {w} is. I know what it sounds like.",
        "The signal carries further at night. So does everything else." },
      { "Stay where you are. More on {w} after this.",
        "That's all the talking I've got. The rest is music.",
        "Whoever you are, wherever you're parked: {w}.",
        "Don't touch that dial. It's the only warm thing in the room.",
        "This is the low end of the dial, signing nothing off." } },
    //----------------------------------------------------------------------------------
    { "SPOKEN WORD", "a poet at a microphone: images, short lines",
      { "{W}.",
        "Call it {w}.",
        "Listen.",
        "This is what I know about {w}.",
        "Nobody taught me {w}. I caught it, like weather." },
      { "{W} is the sound a key makes in the right door.",
        "{W}, like a streetlight that stays on in the daytime.",
        "My grandmother kept {w} in a tin above the stove.",
        "I have seen {w} folded small enough to fit in a fist.",
        "Concrete remembers every foot.",
        "The bass is a slow animal. It knows where you live.",
        "We were taught to whisper. We learned to hum instead.",
        "A room is only four walls until somebody sweats in it.",
        "There is a language under this one. You are already fluent.",
        "Even the smoke moves in time.",
        "What the hands know, the mouth can't say.",
        "I wore {w} like a borrowed coat. It fit by morning.",
        "Salt on the lip. Dust in the groove. {W} in the dark.",
        "Ask the floor. The floor was there." },
      { "That's it. That's {w}.",
        "And still. {W}.",
        "Write that down, or don't. It will find you.",
        "I said what I said. The drum said the rest.",
        "{W}. Again. {W}." } },
    //----------------------------------------------------------------------------------
    { "STREET", "corner philosophy: dry, funny, been there",
      { "Let me tell you something about {w}.",
        "See, people got {w} all wrong.",
        "You want to know about {w}? Sit down.",
        "I'm only going to say this once. {W}.",
        "Man, listen." },
      { "{W} is like rent. It comes due whether you're home or not.",
        "Everybody wants {w}. Nobody wants to carry it up the stairs.",
        "I knew a man had all the {b} in the world. Couldn't dance a step.",
        "You don't find {w}. You stand still long enough, it finds you.",
        "They'll sell you {w} in a bottle. Read the label. It's water.",
        "My uncle used to say: never trust a quiet room or a loud man.",
        "Ain't nothing free but the sidewalk, and they're working on that.",
        "You can tell everything about a person by what they do when the record skips.",
        "The block don't sleep. It just closes one eye.",
        "I'm not saying I'm right. I'm saying I was there.",
        "Money talks. {W} don't have to.",
        "Half of {w} is showing up. The other half is knowing when to leave." },
      { "That's {w}. Don't let nobody tell you different.",
        "Anyway. That's just what I heard.",
        "You'll see. Give it a year.",
        "Now you know. Do something with it." } },
    //----------------------------------------------------------------------------------
    { "MANIFESTO", "cold, collective, declarative: we, not I",
      { "Article one. {W}.",
        "We, the undersigned, declare {w}.",
        "This is a statement on {w}.",
        "Point one.",
        "Let the record show." },
      { "{W} is not a product.",
        "{W} belongs to whoever is in the room.",
        "We refuse the easy version of {w}.",
        "No logos. No guest list. No explanation.",
        "The machine is not the enemy. The machine is the drum.",
        "We do not perform. We repeat until it becomes true.",
        "Tempo is a political position.",
        "Every loop is a small refusal to move on.",
        "We were not invited, so we built the room.",
        "Silence is part of the arrangement.",
        "{W} cannot be owned. Only kept alive.",
        "Low frequencies are common property.",
        "We keep the lights down so nobody has to be anybody." },
      { "End of statement.",
        "Signed: everyone still here.",
        "Repeat as necessary. {W}.",
        "This document expires at sunrise.",
        "No questions will be taken." } },
    //----------------------------------------------------------------------------------
    { "CONFESSION", "first person, close, said in the dark",
      { "I never told anybody this.",
        "Come closer. This is about {w}.",
        "I'm only saying this because it's dark.",
        "Okay. {W}. Here's the truth." },
      { "I used to think {w} was something that happened to other people.",
        "I kept {w} in the glovebox for three years.",
        "I said I was fine. What I had was {w}.",
        "The first time I felt {w}, I was standing next to a speaker taller than my father.",
        "I don't dance to be seen. I dance so I can stop explaining.",
        "I left before the lights came on. I always do.",
        "Some nights the only honest thing in the room is the kick drum.",
        "I wrote your number on my hand, and then I washed my hands.",
        "I'm not lonely. I'm just tuned to a different station.",
        "I gave {w} away once. It came back wearing my clothes.",
        "I don't remember the song. I remember who was standing next to me.",
        "If you see me with my eyes closed, I'm not sleeping. I'm home." },
      { "Don't tell anyone. Or tell everyone. {W}.",
        "That's all. You can turn the light back on.",
        "I feel lighter. Do you?",
        "So that's my {b}. What's yours?",
        "Forget I said anything." } },
    //----------------------------------------------------------------------------------
    { "INSTRUCTIONS", "a calm recorded voice giving orders: tape, clinic, airline",
      { "Please listen carefully. These are your instructions for {w}.",
        "Step one.",
        "Welcome. This recording will guide you through {w}.",
        "Before we begin, remove your watch." },
      { "Place {w} on the floor in front of you.",
        "Breathe in for four. Hold {w} for four. Let go for eight.",
        "Do not operate {w} while standing still.",
        "Locate the low end. Stand inside it.",
        "Lower your shoulders. Lower them again.",
        "If you feel nothing, increase the volume by one.",
        "Repeat the last movement until it no longer belongs to you.",
        "Close your eyes. The room will remain where you left it.",
        "Keep your hands where the bass can see them.",
        "In the event of silence, do not panic. It is part of the record.",
        "Step two. Forget step one.",
        "Count the kick, not the minutes.",
        "You may now apply {w} generously.",
        "Do not check your phone. The phone is not in the room." },
      { "This concludes your instructions. {W} will continue without you.",
        "You are now ready. Begin.",
        "Thank you for your attention. Please return to your body.",
        "Repeat until morning.",
        "End of side one." } },
    //----------------------------------------------------------------------------------
    { "ANNOUNCER", "station ident, platform announcement, documentary narrator",
      { "Attention, please.",
        "You are listening to {w}.",
        "The following programme concerns {w}.",
        "This is a public service announcement.",
        "Ladies and gentlemen, good evening." },
      { "{W} is now arriving on platform two.",
        "{W} is brought to you by nobody. It was already here.",
        "The time is exactly now.",
        "Due to {w}, tonight's programme will run until further notice.",
        "Passengers are reminded to keep their {b} with them at all times.",
        "In a basement with one red light, something began.",
        "Scientists are unable to explain {w}. Dancers have stopped asking.",
        "We interrupt this silence for the following record.",
        "The management accepts no responsibility for what the bass does.",
        "Please stand clear of the speakers. They are doing their job.",
        "This frequency is reserved for people who stayed.",
        "Our records indicate you have been here before." },
      { "This has been {w}. Thank you for staying.",
        "Normal service will not resume.",
        "That is the end of the announcement. The floor is yours.",
        "{W}. Station identification complete.",
        "Mind the gap between the kick and the snare." } },
    //----------------------------------------------------------------------------------
    { "MEMORY", "oral history: somebody remembering how it was",
      { "I remember the first time I heard {w}.",
        "This was before all of that. Before {w} had a name.",
        "You have to understand, we didn't have much. We had {w}.",
        "People ask me what it was like. I say {w}. That's all I say.",
        "Let me go back." },
      { "The place had no sign. You found it by the sound coming up through the sidewalk.",
        "Somebody's cousin had the keys. That's how everything started back then.",
        "We didn't call it {w}. We didn't call it anything. We just went.",
        "There was one speaker that buzzed. We loved that speaker.",
        "He played the same record three times in a row and nobody left.",
        "My mother thought I was at the library. In a way, I was.",
        "You'd come out and it was daylight, and the buses were running, and you felt like you knew a secret.",
        "Nobody took pictures. That's why it still feels like ours.",
        "It cost two dollars to get in. One if you carried a crate.",
        "The walls were sweating. I mean the actual walls.",
        "{W}. That was the whole thing. That was the reason.",
        "I can't tell you the names of the records. I can hum every one.",
        "We were kids. We thought the night belonged to us. For a while, it did." },
      { "That's what {w} was. You had to be there. Now you kind of were.",
        "They tore the building down. Doesn't matter. I know where it is.",
        "I'd do it all again. Maybe bring a jacket.",
        "Anyway. That was a long time ago. That was last night.",
        "So when you ask me about {w}, that's what I think of." } },
    //----------------------------------------------------------------------------------
    { "CHANT", "short hits made to sit on the beat (try it in FLOW)",
      { "What's the word? {W}.",
        "One word. One room. One sound.",
        "Say it. {W}. Say it slow.",
        "This is not a test." },
      { "{W} in the left. {W} in the right.",
        "Low. Lower. Right there.",
        "Don't stop. Don't talk. Don't think.",
        "Round and round and down.",
        "Hold it. Hold it. Let it go.",
        "Back up. Come in. Stay.",
        "Bring it down. Bring it back.",
        "Hands, feet, heart, heat.",
        "Nobody move. Everybody move.",
        "{W}. All night. {W}.",
        "Left foot. Right foot. No rush.",
        "Dark room. Red light. Good friends.",
        "Give me four. Give me four more.",
        "Slow. Like you mean it.",
        "Not yet. Not yet. Now.",
        "Keep it. Keep it. Keep it there.",
        "Who's got {w}? We got {w}." },
      { "{W}. That's the word.",
        "One more time. {W}.",
        "And down. And out.",
        "Same again tomorrow." } },
    //----------------------------------------------------------------------------------
    { "DIALOGUE", "two voices, A and B: short questions, shorter answers", {}, {}, {} },
    };
    return s;
}

/** Scene a due voci. Ogni riga comincia con 'A' o 'B'. */
const std::vector<std::vector<const char*>>& scenes()
{
    static const std::vector<std::vector<const char*>> sc = {
        { "AWhat do you call this?", "B{W}.", "AWhere did you get it?", "BIt was in the room when I came in.", "ACan I have some?", "BYou already do." },
        { "AAre you still there?", "BI'm here.", "ASay something.", "B{W}.", "ASay it again.", "B{W}. Slower this time." },
        { "AWhat time is it?", "BLate enough for {w}.", "AShould we go?", "BGo where? This is where." },
        { "ADo you remember {w}?", "BI remember the room.", "AWhat about the room?", "BIt was dark. Everybody was honest.", "AAnd then?", "BThen the lights came on." },
        { "ATell me about {w}.", "BNo.", "AWhy not?", "BBecause you'd try to explain it.", "AI won't.", "BThen you already know." },
        { "AIs this the line for {w}?", "BThere's no line.", "AThen how do I get in?", "BYou're in. You've been in." },
        { "AI heard {w} is over.", "BWho told you that?", "AEverybody.", "BEverybody went home. We're still here." },
        { "AWhat are you listening to?", "B{W}.", "AI don't hear anything.", "BGive it eight bars." },
        { "AOne more?", "BOne more.", "AYou said that an hour ago.", "BAnd I was right." },
        { "AHello?", "BYou called me.", "AI did. I wanted to say {w}.", "BThen say it.", "A{W}.", "BOkay. Goodnight." },
        { "AHow long have we been here?", "BSince {w}.", "AThat long?", "BIt goes quick when nobody's counting." },
        { "AWhat's it about?", "BIt's about {w}.", "AThat's all?", "BThat's plenty." },
    };
    return sc;
}

struct Theme { const char* keys; Pool lines; };

const std::vector<Theme>& themes()
{
    static const std::vector<Theme> t = {
        { " night midnight dark darkness late evening moon nighttime notte buio sera luna ",
          { "The night doesn't end. It just hands you over.",
            "After midnight the city belongs to the people who clean it.",
            "The dark is not empty. It's just not showing off.",
            "Streetlights hum in a key nobody wrote down.",
            "Morning is a rumor until the birds confirm it." } },
        { " love heart lover kiss baby desire romance tender touch amore cuore bacio ",
          { "I didn't fall. I walked in with my eyes open.",
            "You learn somebody's name last. First you learn how they stand.",
            "Love is mostly staying in the room.",
            "Two people at a bus stop sharing one pair of headphones. That's the whole religion.",
            "It wasn't a spark. It was a pilot light. It never went out." } },
        { " body dance dancing dancer move moving sweat hips feet hands skin ballare corpo danza sudore ",
          { "The body keeps better time than the clock.",
            "Sweat is just the body applauding.",
            "Your feet figured it out an hour ago. Let the rest of you catch up.",
            "Nobody dances wrong. Some people just dance early.",
            "The hips don't negotiate." } },
        { " city street streets block town concrete corner subway train downtown citta strada quartiere ",
          { "The city is an instrument. Most people only play the horn.",
            "Every corner store is somebody's cathedral.",
            "Under the street there's another street, and it has better records.",
            "The train says the same thing every night. It's still right." } },
        { " time tomorrow yesterday clock hour hours minute forever future past tempo domani ieri futuro ",
          { "Time is the only drum machine nobody can program.",
            "Tomorrow is already loading the truck.",
            "A loop is how you make a minute stay.",
            "The future came early and nobody had the keys." } },
        { " freedom free liberation liberty escape chain chains liberta libero ",
          { "It's not a feeling. It's a practice. Like scales.",
            "Nobody hands it to you. You leave with it.",
            "Free is what you are at four in the morning with nothing to prove.",
            "The door was never locked. It was just heavy." } },
        { " god soul spirit faith pray prayer heaven church holy gospel anima dio fede spirito ",
          { "Faith is hearing the record before the needle drops.",
            "Some people kneel. Some people two-step. Same direction.",
            "The soul is not a genre.",
            "I never saw the light. I heard it, though." } },
        { " money work job rent boss cash pay hustle shift soldi lavoro affitto ",
          { "Rent is due on the first. The spirit is due every night.",
            "They pay you for the hours. The nights are yours.",
            "Money is loud. Listen past it.",
            "I worked a double so I could stand in the dark for two dollars." } },
        { " water rain river ocean sea wave waves flood acqua pioggia mare fiume ",
          { "Water finds the low place and stays there. So does bass.",
            "It rained all week. The records swelled. They sounded better.",
            "A river doesn't rush. It just refuses to stop.",
            "Everything I know about rhythm I learned from a leaking tap." } },
        { " fire heat hot burn burning flame summer sun fuoco caldo estate sole ",
          { "Heat rises. So we went downstairs.",
            "Summer in the city is one long held note.",
            "You don't put this kind of fire out. You feed it and sit close.",
            "The asphalt was soft. So were we." } },
        { " machine machines computer robot electric electricity signal radio wire technology macchina elettricita ",
          { "The machine doesn't get tired. That's why it needs us.",
            "Somebody soldered this feeling by hand.",
            "Electricity is just lightning that learned to keep time.",
            "The drum machine never asks where you were last night." } },
        { " home house room kitchen mother father family door basement casa madre padre famiglia stanza ",
          { "Home is wherever the bass comes through the wall.",
            "My mother's kitchen radio taught me everything. The rest was volume.",
            "A house is not a building. It's who's allowed to stay.",
            "We kept the good records under the bed, like money." } },
        { " music rhythm bass drum drums beat groove record records vinyl song sound musica ritmo disco suono ",
          { "A record is a circle that learned to talk.",
            "The groove is a road somebody already walked for you.",
            "Bass is just a rumor the floor believes.",
            "Count to four. Now mean it." } },
        { " truth lie lies honest real secret verita bugia segreto ",
          { "The truth has a tempo. Most people rush it.",
            "A lie needs a microphone. The truth just needs a room.",
            "Say it plain. Let the echo do the decorating." } },
        { " silence quiet sleep dream dreams dreaming sogno silenzio dormire ",
          { "Silence is the first track on every record.",
            "I don't dream in pictures. I dream in low frequencies.",
            "Sleep is for the people who got what they came for." } },
    };
    return t;
}

const char* const defaultWords[] = { "the night", "tomorrow", "the room", "water", "patience", "the low end", "your name", "home" };

struct MoodTags { const char* name; const char* start; const char* mid; const char* end; float intensity; };
const MoodTags moods[] = {
    { "LOW & SLOW", "[low, unhurried]",               nullptr,                 nullptr,                           0.45f },
    { "WARM",       "[warm, close to the microphone]", nullptr,                 nullptr,                           0.50f },
    { "DEADPAN",    "[flat, matter-of-fact]",          nullptr,                 nullptr,                           0.15f },
    { "WHISPER",    "[whispering]",                    nullptr,                 nullptr,                           0.40f },
    { "BUILDING",   "[quiet, measured]",               "[gradually building]",  "[full voice, with conviction]",   0.75f },
    { "PREACHING",  "[preaching, full voice]",         nullptr,                 "[louder, almost shouting]",       0.95f },
    { "TIRED",      "[tired, late at night]",          nullptr,                 "[sighs]",                         0.50f },
    { "URGENT",     "[urgent, quick]",                 nullptr,                 nullptr,                           0.80f },
};
const int numMoods = (int) (sizeof (moods) / sizeof (moods[0]));

bool hasSlot (const char* s) { return std::strstr (s, "{w}") != nullptr || std::strstr (s, "{W}") != nullptr || std::strstr (s, "{b}") != nullptr; }

juce::String fill (const char* tpl, const juce::String& word)
{
    auto w = word.trim();
    auto W = w.substring (0, 1).toUpperCase() + w.substring (1);
    auto b = w;
    for (auto* lead : { "the ", "a ", "an ", "my ", "your ", "our ", "his ", "her ", "their " })
        if (b.startsWithIgnoreCase (lead) && b.length() > (int) std::strlen (lead)) { b = b.substring ((int) std::strlen (lead)); break; }
    return juce::String::fromUTF8 (tpl).replace ("{w}", w).replace ("{W}", W).replace ("{b}", b);
}

const Pool* themeFor (const juce::String& word)
{
    juce::StringArray toks;
    toks.addTokens (word.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz "), " ", "");
    for (auto& th : themes())
        for (auto& tk : toks)
            if (tk.length() >= 3 && juce::String (th.keys).contains (" " + tk + " "))
                return &th.lines;
    return nullptr;
}

/** estrae senza ripetere */
struct Picker
{
    juce::Random& r; std::vector<const char*> items;
    Picker (juce::Random& rr, const Pool& p) : r (rr), items (p) {}
    const char* take (int wantSlot /* -1 qualsiasi, 0 senza, 1 con */)
    {
        std::vector<int> ok;
        for (int i = 0; i < (int) items.size(); ++i)
            if (wantSlot < 0 || (int) hasSlot (items[(size_t) i]) == wantSlot) ok.push_back (i);
        if (ok.empty()) { if (items.empty()) return nullptr; for (int i = 0; i < (int) items.size(); ++i) ok.push_back (i); }
        const int k = ok[(size_t) r.nextInt ((int) ok.size())];
        auto* s = items[(size_t) k];
        items.erase (items.begin() + k);
        return s;
    }
};

//======================================================================================
// ALTRE LINGUE
// Lo scrittore interno in lingue e dialetti diversi dall'inglese. Le direzioni fra [parentesi] restano in inglese:
// il modello vocale le capisce così in ogni lingua. La parola digitata viene tradotta se è nel dizionario
// (night -> la notte, 夜, 夜晚...), altrimenti resta com'è (si può anche digitarla già nella lingua scelta).
//======================================================================================
struct Lang
{
    const char* name;
    const char* aiName;
    const char* aiNotes;
    Pool open, body, close;
    std::vector<Pool> scenes;          // battute che cominciano con 'A' o 'B'
};

const std::vector<Lang>& langs()
{
    static const std::vector<Lang> l = {
    //----------------------------------------------------------------------------------
    { "ENGLISH", "English", "", {}, {}, {}, {} },
    //----------------------------------------------------------------------------------
    { "PATOIS", "Jamaican Patois (Patwa)",
      "Write it the way Jamaicans write Patwa today (mi, yuh, nuh, di, dem, cyaan, weh, deh, pon, inna, likkle, seh, wah). "
      "The tradition is the sound system, the selector on the mic, the dub poet, the yard, the old people's proverbs. "
      "Authentic and respectful: no caricature, no stacked Rasta cliches, no lines from existing songs.",
      { "Mi waan talk to yuh bout {w}.",
        "Listen mi now. Dis a fi di ones weh still awake.",
        "Hear wah mi a seh. {W}.",
        "Nuh badda rush. Tek yuh time an hear mi.",
        "Every man an every woman inna di dance, listen.",
        "Mi nah go long. Jus one word: {w}." },
      { "{W} nuh business wid who yuh faada be.",
        "Dem cyaan sell yuh {w}. Dem cyaan tek it weh.",
        "Di bass a talk, an di bass nuh tell lie.",
        "Mi see {w} walk inna di yard an change di whole vibes.",
        "One one coco full basket.",
        "Likkle by likkle, di riddim build di house.",
        "Di sound system a mi church. Di speaker box a mi pulpit.",
        "Nuh watch di clock. Feel di drum.",
        "Wi did deh yah from long time, an wi still deh yah.",
        "Mi heart a beat pon di one drop.",
        "When di rain fall, it nuh fall pon one man roof.",
        "Nuff a dem talk. Few a dem know.",
        "Mi carry {w} inna mi pocket like a ole coin.",
        "Tun it up. Mek di wall dem shake.",
        "Bredda, di ting deep. Deeper dan di sea.",
        "Di dark nuh fi frighten yuh. A deh so di light start.",
        "Wah fi yuh cyaan be un-fi yuh.",
        "Slow down. Di message deh inna di bottom end." },
      { "Seh it wid mi now. {W}.",
        "Walk good. An carry {w} wid yuh.",
        "Dat a di whole message. {W}.",
        "Nuh clap. Jus nod if yuh hear mi.",
        "Respect. Mi gone.",
        "Hold it deh. Hold it." },
      { { "AYuh hear dat?", "BA di bass a call wi.", "ACall wi weh?", "BBack to {w}." },
        { "AWeh yuh did deh all night?", "BInna di dance. Inna {w}.", "AAn yuh come back?", "BMi nuh come back yet." },
        { "AWah {w} mean to yuh?", "BEveryting, bredda.", "AEveryting?", "BEveryting." } } },
    //----------------------------------------------------------------------------------
    { "BRAZILIAN", "Brazilian Portuguese",
      "Brazilian Portuguese as people speak it today in Rio, Sao Paulo or Salvador (ta, pra, a gente, mano, ce), never European Portuguese. "
      "The tradition is the baile, the roda, late-night radio, street poetry, the terreiro drum. Natural, not a tourist postcard.",
      { "Escuta só. Eu quero falar de {w}.",
        "Três da manhã, e você ainda tá aqui.",
        "Chega mais. Isso aqui é pra quem ficou.",
        "Presta atenção. Uma palavra só: {w}.",
        "Não precisa ter pressa. A noite é nossa.",
        "Ó, vou falar baixinho. Só pra você." },
      { "{W} não tem dono, mano.",
        "{W} não se compra. Não se empresta.",
        "O grave fala, e o grave não mente.",
        "A cidade dorme, mas o tambor não.",
        "Eu vi {w} entrar na sala e mudar tudo.",
        "O suor na pele é a nossa oração.",
        "Devagar. A mensagem tá no grave.",
        "Fecharam a igreja, a gente desceu pro porão.",
        "Cada batida é uma porta aberta.",
        "Seu corpo lembrou antes de você.",
        "Saudade também dança.",
        "Quem não se mexe não sente a corrente.",
        "Tô carregando {w} no bolso, feito moeda velha.",
        "A luz vai acender. Mas ainda não.",
        "Aqui ninguém é estranho. Hoje não.",
        "Fica. Só mais uma.",
        "O mar lá fora e o mar aqui dentro.",
        "É no escuro que a gente se reconhece." },
      { "Agora fala comigo: {w}.",
        "Leva {w} pra casa.",
        "É isso. {W}. Só isso.",
        "Não aplaude. Só balança a cabeça.",
        "Fica com Deus. E fica com o grave.",
        "Segura. Segura aí." },
      { { "ATá ouvindo isso?", "BÉ o grave chamando.", "AChamando pra onde?", "BPra {w}." },
        { "AOnde você tava a noite toda?", "BNo meio da pista.", "AE voltou?", "BAinda não." },
        { "AO que é {w} pra você?", "BTudo.", "ATudo?", "BTudo, irmão." } } },
    //----------------------------------------------------------------------------------
    { "JAPANESE", "Japanese",
      "Natural spoken Japanese, mostly plain form, written normally with kanji and kana (never romaji). "
      "Spare and cool, like a late-night radio voice or a poet reading in a small bar. Short sentences.",
      { "聞いてくれ。{w}の話をしよう。",
        "午前三時。まだ起きてるんだな。",
        "急がなくていい。夜はまだ長い。",
        "ひとことだけ。{w}。",
        "灯りが点く前に、少しだけ。",
        "ここにいる全員に言いたい。" },
      { "{w}は、誰のものでもない。",
        "{w}は買えない。借りることもできない。",
        "低音は嘘をつかない。",
        "街は眠っても、太鼓は眠らない。",
        "{w}が部屋に入ってきて、空気が変わった。",
        "ゆっくりでいい。答えは低音の中にある。",
        "体のほうが先に覚えていた。",
        "ここに他人はいない。今夜は。",
        "汗が祈りの代わりだ。",
        "雨を待つなら、泥を嫌うな。",
        "ポケットの中に{w}をしまっておけ。",
        "暗闇は怖くない。光はそこから始まる。",
        "止まるな。でも急ぐな。",
        "一歩ずつ。一拍ずつ。",
        "音が消えても、揺れは残る。",
        "許可はいらない。最初から。",
        "壁が震えてる。それでいい。",
        "目を閉じて。低いところを聴け。" },
      { "一緒に言ってくれ。{w}。",
        "{w}を持って帰れ。",
        "それだけだ。{w}。",
        "拍手はいらない。うなずくだけでいい。",
        "また夜に会おう。",
        "そのまま。そのまま。" },
      { { "A聞こえるか？", "B低音が呼んでる。", "Aどこへ？", "B{w}へ。" },
        { "Aどこにいたんだ？", "Bフロアの真ん中。", "A戻ってきたのか？", "Bまだだ。" },
        { "A{w}って、何だと思う？", "B全部だよ。", "A全部？", "B全部。" } } },
    //----------------------------------------------------------------------------------
    { "CHINESE", "Mandarin Chinese (simplified characters)",
      "Natural spoken Mandarin, simplified characters, no pinyin. Spare and cool, like a late-night radio host or a poet. Short sentences.",
      { "听我说。我们来聊聊{w}。",
        "凌晨三点，你还醒着。",
        "别急。夜还很长。",
        "只说一个词：{w}。",
        "灯亮之前，再听我说一句。",
        "这里的每一个人，听好了。" },
      { "{w}不属于任何人。",
        "{w}买不到，也借不到。",
        "低音不会说谎。",
        "城市睡了，鼓声没睡。",
        "{w}走进房间，空气就变了。",
        "慢一点。答案在低音里。",
        "身体比你先记住了。",
        "今晚这里没有陌生人。",
        "汗水就是我们的祈祷。",
        "把{w}放在口袋里，像一枚旧硬币。",
        "黑暗不可怕。光从那里开始。",
        "别停。但也别急。",
        "一步一步。一拍一拍。",
        "声音消失了，震动还在。",
        "你不需要谁的允许。",
        "墙在抖。这就对了。",
        "闭上眼睛。听最低的地方。",
        "雨落下来，不只落在一个人的屋顶。" },
      { "跟我一起说：{w}。",
        "把{w}带回家。",
        "就这样。{w}。",
        "不用鼓掌。点头就好。",
        "夜里再见。",
        "别动。就这样。" },
      { { "A你听到了吗？", "B低音在叫我们。", "A叫我们去哪儿？", "B去{w}。" },
        { "A你整晚去哪儿了？", "B舞池中间。", "A回来了吗？", "B还没有。" },
        { "A{w}对你来说是什么？", "B一切。", "A一切？", "B一切。" } } },
    //----------------------------------------------------------------------------------
    { "ITALIAN", "Italian",
      "Everyday spoken Italian, dry and concrete, like a night radio voice or a poet in a basement. No pompous or operatic tone.",
      { "Ascoltami. Voglio parlarti di {w}.",
        "Sono le tre del mattino e sei ancora qui.",
        "Non c'è fretta. La notte è lunga.",
        "Una parola sola: {w}.",
        "Prima che accendano le luci, un'ultima cosa.",
        "A tutti quelli che sono rimasti." },
      { "{W} non ha padrone.",
        "{W} non si compra. Non si presta.",
        "Il basso parla, e il basso non mente.",
        "La città dorme, il tamburo no.",
        "Ho visto {w} entrare in una stanza e cambiare l'aria.",
        "Piano. Il messaggio sta nelle basse.",
        "Il corpo se lo ricordava prima di te.",
        "Stanotte qui nessuno è straniero.",
        "Il sudore è la nostra preghiera.",
        "Hanno chiuso la chiesa, siamo scesi in cantina.",
        "Il buio non fa paura. La luce comincia lì.",
        "Non fermarti. Ma non correre.",
        "Un passo alla volta. Un colpo alla volta.",
        "Il suono finisce, la vibrazione resta.",
        "Non ti serve il permesso di nessuno.",
        "I muri tremano. Va bene così.",
        "Chiudi gli occhi. Ascolta in basso.",
        "Porto {w} in tasca come una moneta vecchia." },
      { "Dillo con me: {w}.",
        "Portati {w} a casa.",
        "È tutto qui. {W}.",
        "Non applaudire. Fai solo sì con la testa.",
        "Ci vediamo stanotte.",
        "Resta lì. Resta." },
      { { "ALo senti?", "BÈ il basso che ci chiama.", "ADove?", "BVerso {w}." },
        { "ADov'eri tutta la notte?", "BIn mezzo alla pista.", "AE sei tornato?", "BNon ancora." },
        { "ACos'è {w} per te?", "BTutto.", "ATutto?", "BTutto." } } },
    //----------------------------------------------------------------------------------
    { "SPANISH", "Spanish (Caribbean / Latin American)",
      "Everyday Latin American and Caribbean Spanish (Havana, San Juan, Santo Domingo, Mexico City), not Castilian. "
      "Dry, close, like a night radio voice or a street poet. No telenovela drama.",
      { "Escúchame. Quiero hablarte de {w}.",
        "Son las tres de la mañana y sigues aquí.",
        "No hay prisa. La noche es larga.",
        "Una sola palabra: {w}.",
        "Antes de que prendan las luces, una cosa más.",
        "Para todos los que se quedaron." },
      { "{W} no tiene dueño.",
        "{W} no se compra. No se presta.",
        "El bajo habla, y el bajo no miente.",
        "La ciudad duerme, el tambor no.",
        "Cuando llega {w}, cambia el aire.",
        "Despacio. El mensaje está en lo grave.",
        "Tu cuerpo se acordó antes que tú.",
        "Esta noche aquí nadie es extraño.",
        "El sudor es nuestra oración.",
        "Cerraron la iglesia y bajamos al sótano.",
        "La oscuridad no asusta. Ahí empieza la luz.",
        "No pares. Pero no corras.",
        "Paso a paso. Golpe a golpe.",
        "El sonido se va, la vibración se queda.",
        "No necesitas permiso de nadie.",
        "Las paredes tiemblan. Así está bien.",
        "Cierra los ojos. Escucha abajo.",
        "Llevo {w} en el bolsillo, como una moneda vieja." },
      { "Dilo conmigo: {w}.",
        "Llévate {w} a casa.",
        "Eso es todo. {W}.",
        "No aplaudas. Solo asiente.",
        "Nos vemos en la noche.",
        "Quédate ahí. Quédate." },
      { { "A¿Lo oyes?", "BEs el bajo que nos llama.", "A¿Adónde?", "BHacia {w}." },
        { "A¿Dónde estuviste toda la noche?", "BEn medio de la pista.", "A¿Y volviste?", "BTodavía no." },
        { "A¿Qué es {w} para ti?", "BTodo.", "A¿Todo?", "BTodo." } } },
    //----------------------------------------------------------------------------------
    { "FRENCH", "French",
      "Everyday spoken French, dry and close, like a night radio voice or a slam poet. No literary pomp.",
      { "Écoute-moi. Je veux te parler de {w}.",
        "Il est trois heures du matin et tu es encore là.",
        "Rien ne presse. La nuit est longue.",
        "Un seul mot : {w}.",
        "Avant qu'on rallume, encore une chose.",
        "À tous ceux qui sont restés." },
      { "{W} n'appartient à personne.",
        "{W}, ça ne s'achète pas. Ça ne se prête pas.",
        "La basse parle, et la basse ne ment pas.",
        "La ville dort, le tambour non.",
        "Quand {w} entre, l'air change.",
        "Doucement. Le message est dans les graves.",
        "Ton corps s'en souvenait avant toi.",
        "Ce soir, ici, personne n'est étranger.",
        "La sueur, c'est notre prière.",
        "Ils ont fermé l'église, on est descendus à la cave.",
        "Le noir ne fait pas peur. C'est là que la lumière commence.",
        "Ne t'arrête pas. Mais ne cours pas.",
        "Pas à pas. Coup après coup.",
        "Le son s'en va, la vibration reste.",
        "Tu n'as besoin de la permission de personne.",
        "Les murs tremblent. C'est bien.",
        "Ferme les yeux. Écoute en bas.",
        "Je garde {w} dans ma poche, comme une vieille pièce." },
      { "Dis-le avec moi : {w}.",
        "Ramène {w} chez toi.",
        "C'est tout. {W}.",
        "N'applaudis pas. Hoche juste la tête.",
        "On se revoit cette nuit.",
        "Reste là. Reste." },
      { { "ATu entends ça ?", "BC'est la basse qui nous appelle.", "AOù ça ?", "BVers {w}." },
        { "AOù tu étais toute la nuit ?", "BAu milieu de la piste.", "AEt tu es revenu ?", "BPas encore." },
        { "AC'est quoi, {w}, pour toi ?", "BTout.", "ATout ?", "BTout." } } },
    };
    return l;
}

// la parola digitata, tradotta: inglese -> patois, portoghese, giapponese, cinese, italiano, spagnolo, francese
struct DictRow { const char* en; const char* t[7]; };
const DictRow dict[] = {
    { "night",    { "night", "noite", "夜", "夜晚", "la notte", "la noche", "la nuit" } },
    { "time",     { "time", "tempo", "時間", "时间", "il tempo", "el tiempo", "le temps" } },
    { "love",     { "love", "amor", "愛", "爱", "l'amore", "el amor", "l'amour" } },
    { "body",     { "body", "corpo", "体", "身体", "il corpo", "el cuerpo", "le corps" } },
    { "city",     { "city", "cidade", "街", "城市", "la città", "la ciudad", "la ville" } },
    { "freedom",  { "freedom", "liberdade", "自由", "自由", "la libertà", "la libertad", "la liberté" } },
    { "spirit",   { "spirit", "espírito", "魂", "灵魂", "lo spirito", "el espíritu", "l'esprit" } },
    { "soul",     { "soul", "alma", "魂", "灵魂", "l'anima", "el alma", "l'âme" } },
    { "money",    { "money", "dinheiro", "金", "钱", "i soldi", "el dinero", "l'argent" } },
    { "water",    { "wata", "água", "水", "水", "l'acqua", "el agua", "l'eau" } },
    { "fire",     { "fyah", "fogo", "火", "火", "il fuoco", "el fuego", "le feu" } },
    { "home",     { "yaad", "casa", "家", "家", "casa", "la casa", "la maison" } },
    { "music",    { "music", "música", "音楽", "音乐", "la musica", "la música", "la musique" } },
    { "truth",    { "truth", "verdade", "真実", "真相", "la verità", "la verdad", "la vérité" } },
    { "silence",  { "silence", "silêncio", "沈黙", "沉默", "il silenzio", "el silencio", "le silence" } },
    { "light",    { "light", "luz", "光", "光", "la luce", "la luz", "la lumière" } },
    { "dark",     { "dark", "escuro", "闇", "黑暗", "il buio", "la oscuridad", "le noir" } },
    { "darkness", { "dark", "escuro", "闇", "黑暗", "il buio", "la oscuridad", "le noir" } },
    { "heart",    { "heart", "coração", "心", "心", "il cuore", "el corazón", "le cœur" } },
    { "rain",     { "rain", "chuva", "雨", "雨", "la pioggia", "la lluvia", "la pluie" } },
    { "sun",      { "sun", "sol", "太陽", "太阳", "il sole", "el sol", "le soleil" } },
    { "moon",     { "moon", "lua", "月", "月亮", "la luna", "la luna", "la lune" } },
    { "dance",    { "dance", "dança", "ダンス", "舞", "il ballo", "el baile", "la danse" } },
    { "sound",    { "sound", "som", "音", "声音", "il suono", "el sonido", "le son" } },
    { "dream",    { "dream", "sonho", "夢", "梦", "il sogno", "el sueño", "le rêve" } },
    { "god",      { "Jah", "Deus", "神", "神", "Dio", "Dios", "Dieu" } },
    { "life",     { "life", "vida", "命", "生命", "la vita", "la vida", "la vie" } },
    { "street",   { "street", "rua", "路地", "街头", "la strada", "la calle", "la rue" } },
    { "road",     { "road", "estrada", "道", "路", "la strada", "el camino", "la route" } },
    { "sky",      { "sky", "céu", "空", "天空", "il cielo", "el cielo", "le ciel" } },
    { "sea",      { "sea", "mar", "海", "大海", "il mare", "el mar", "la mer" } },
    { "ocean",    { "sea", "oceano", "海", "大海", "l'oceano", "el océano", "l'océan" } },
    { "blood",    { "blood", "sangue", "血", "血", "il sangue", "la sangre", "le sang" } },
    { "peace",    { "peace", "paz", "平和", "和平", "la pace", "la paz", "la paix" } },
    { "war",      { "war", "guerra", "戦争", "战争", "la guerra", "la guerra", "la guerre" } },
    { "faith",    { "faith", "fé", "信仰", "信念", "la fede", "la fe", "la foi" } },
    { "memory",   { "memory", "memória", "記憶", "记忆", "la memoria", "la memoria", "la mémoire" } },
    { "tomorrow", { "tomorrow", "amanhã", "明日", "明天", "domani", "mañana", "demain" } },
    { "morning",  { "mawnin", "manhã", "朝", "早晨", "il mattino", "la mañana", "le matin" } },
    { "bass",     { "bass", "grave", "低音", "低音", "il basso", "el bajo", "la basse" } },
    { "rhythm",   { "riddim", "ritmo", "リズム", "节奏", "il ritmo", "el ritmo", "le rythme" } },
    { "riddim",   { "riddim", "ritmo", "リズム", "节奏", "il ritmo", "el ritmo", "le rythme" } },
    { "voice",    { "voice", "voz", "声", "声音", "la voce", "la voz", "la voix" } },
    { "fear",     { "fraid", "medo", "恐れ", "恐惧", "la paura", "el miedo", "la peur" } },
    { "hope",     { "hope", "esperança", "希望", "希望", "la speranza", "la esperanza", "l'espoir" } },
    { "power",    { "powa", "poder", "力", "力量", "il potere", "el poder", "le pouvoir" } },
    { "people",   { "people", "povo", "人々", "人们", "la gente", "la gente", "les gens" } },
    { "earth",    { "earth", "terra", "大地", "大地", "la terra", "la tierra", "la terre" } },
    { "room",     { "room", "sala", "部屋", "房间", "la stanza", "el cuarto", "la pièce" } },
    { "drum",     { "drum", "tambor", "太鼓", "鼓", "il tamburo", "el tambor", "le tambour" } },
    { "floor",    { "floor", "pista", "フロア", "舞池", "la pista", "la pista", "la piste" } },
    { "home",     { "yaad", "casa", "家", "家", "casa", "la casa", "la maison" } },
    { "patience", { "patience", "paciência", "忍耐", "耐心", "la pazienza", "la paciencia", "la patience" } },
    { "gold",     { "gold", "ouro", "金", "金子", "l'oro", "el oro", "l'or" } },
    { "wind",     { "breeze", "vento", "風", "风", "il vento", "el viento", "le vent" } },
    { "smoke",    { "smoke", "fumaça", "煙", "烟", "il fumo", "el humo", "la fumée" } },
    { "summer",   { "summer", "verão", "夏", "夏天", "l'estate", "el verano", "l'été" } },
    { "winter",   { "winter", "inverno", "冬", "冬天", "l'inverno", "el invierno", "l'hiver" } },
};

/** l'inglese digitato -> la lingua scelta (se c'è nel dizionario); "the night" vale come "night" */
juce::String translateWord (const juce::String& word, int lang)
{
    if (lang <= 0) return word;
    auto key = word.trim().toLowerCase();
    for (auto* lead : { "the ", "a ", "an " }) if (key.startsWith (lead)) { key = key.substring ((int) std::strlen (lead)); break; }
    for (auto& r : dict)
        if (key == r.en) return juce::String::fromUTF8 (r.t[juce::jlimit (0, 6, lang - 1)]);
    return word.trim();
}

/** le preposizioni articolate che la parola inserita richiede (di la notte -> della notte, de le temps -> du temps) */
juce::String fixGrammar (juce::String s, int lang)
{
    const auto L = juce::String (langs()[(size_t) lang].name);
    if (L == "ITALIAN")
    {
        for (auto* pre : { "di", "Di" })
        {
            const juce::String p (pre);
            s = s.replace (p + " il ", p == "Di" ? "Del " : "del ").replace (p + " lo ", p == "Di" ? "Dello " : "dello ")
                 .replace (p + " la ", p == "Di" ? "Della " : "della ").replace (p + " l'", p == "Di" ? "Dell'" : "dell'")
                 .replace (p + " i ", p == "Di" ? "Dei " : "dei ").replace (p + " le ", p == "Di" ? "Delle " : "delle ");
        }
    }
    else if (L == "FRENCH")
        s = s.replace (" de le ", " du ").replace (" de les ", " des ");
    else if (L == "SPANISH")
        s = s.replace (" de el ", " del ").replace (" a el ", " al ");
    else if (L == "BRAZILIAN")
        s = s.replace (" de o ", " do ").replace (" de a ", " da ");
    return s;
}

juce::String writeOtherLanguage (const WriterRequest& rq, int lang, bool dialogue, const juce::String& moodStart,
                                 const char* moodMid, const char* moodEnd)
{
    juce::Random r (rq.seed);
    const auto& L = langs()[(size_t) lang];
    auto word = translateWord (rq.word.trim().isEmpty() ? juce::String ("night") : rq.word, lang);
    auto fillL = [&] (const char* tpl) { return fixGrammar (fill (tpl, word), lang); };
    const int length = juce::jlimit (0, 2, rq.length);
    juce::StringArray lines;

    if (dialogue)
    {
        auto all = L.scenes;
        std::vector<const char*> seq;
        const int n = length == 2 ? 2 : 1;
        for (int k = 0; k < n && ! all.empty(); ++k)
        {
            // la prima scena deve contenere la parola
            std::vector<int> ok;
            for (int i = 0; i < (int) all.size(); ++i)
            {
                bool slot = false; for (auto* x : all[(size_t) i]) slot = slot || hasSlot (x);
                if (k > 0 || slot) ok.push_back (i);
            }
            if (ok.empty()) for (int i = 0; i < (int) all.size(); ++i) ok.push_back (i);
            const int pick = ok[(size_t) r.nextInt ((int) ok.size())];
            auto sc = all[(size_t) pick]; all.erase (all.begin() + pick);
            if (length == 0 && sc.size() > 2)
            {
                // due battute di fila, con dentro quella che ha la parola
                int at = 0;
                for (int i = 0; i < (int) sc.size(); ++i) if (hasSlot (sc[(size_t) i])) { at = i; break; }
                const int from = juce::jlimit (0, (int) sc.size() - 2, at - (at % 2));
                sc = { sc[(size_t) from], sc[(size_t) from + 1] };
            }
            seq.insert (seq.end(), sc.begin(), sc.end());
        }
        bool firstA = true, firstB = true;
        for (auto* l : seq)
        {
            const bool isA = l[0] == 'A';
            juce::String line = isA ? "A: " : "B: ";
            if (isA && firstA)   { line << moodStart << " "; firstA = false; }
            if (! isA && firstB) { line << moodStart << " "; firstB = false; }
            line << fillL (l + 1);
            lines.add (line);
        }
        return lines.joinIntoString ("\n");
    }

    std::vector<const char*> seq;
    if (length == 0)
    {
        Pool with; for (auto* l : L.body) if (hasSlot (l)) with.push_back (l);
        seq.push_back (with[(size_t) r.nextInt ((int) with.size())]);
    }
    else
    {
        Picker open (r, L.open), body (r, L.body), close (r, L.close);
        const int nBody = length == 1 ? 2 : 5 + r.nextInt (2);
        int slots = 0;
        if (auto* o = open.take (-1)) { seq.push_back (o); slots += hasSlot (o) ? 1 : 0; }
        for (int i = 0; i < nBody; ++i)
            if (auto* b = body.take (slots >= (nBody + 3) / 2 ? 0 : -1)) { seq.push_back (b); slots += hasSlot (b) ? 1 : 0; }
        if (auto* c = close.take (slots == 0 ? 1 : -1)) seq.push_back (c);
    }
    for (size_t i = 0; i < seq.size(); ++i)
    {
        juce::String line;
        if (i == 0) line << moodStart << " ";
        else if (moodMid != nullptr && seq.size() >= 4 && i == seq.size() / 2) line << moodMid << " ";
        else if (moodEnd != nullptr && seq.size() >= 3 && i == seq.size() - 1) line << moodEnd << " ";
        line << fillL (seq[i]);
        lines.add (line);
    }
    return lines.joinIntoString ("\n");
}
}

//======================================================================================
juce::StringArray Writer::styleNames()   { juce::StringArray a; for (auto& s : styles()) a.add (s.name); return a; }
juce::StringArray Writer::moodNames()    { juce::StringArray a; for (auto& m : moods) a.add (m.name); return a; }
juce::StringArray Writer::lengthNames()  { return { "LINE", "VERSE", "SPEECH" }; }
juce::StringArray Writer::languageNames() { juce::StringArray a; for (auto& l : langs()) a.add (l.name); return a; }
juce::String Writer::styleHint (int i)   { return styles()[(size_t) juce::jlimit (0, (int) styles().size() - 1, i)].hint; }
bool Writer::isDialogue (int i)          { return juce::jlimit (0, (int) styles().size() - 1, i) == (int) styles().size() - 1; }
float Writer::moodIntensity (int m)      { return moods[juce::jlimit (0, numMoods - 1, m)].intensity; }
juce::String Writer::moodTag (int m)     { return moods[juce::jlimit (0, numMoods - 1, m)].start; }

//======================================================================================
// IN METRICA
// Ogni riga deve avere un numero preciso di sillabe (quante sono le note della frase della melodia, o i colpi della
// metrica scelta). Le righe vengono composte con le frasi dello stile, intere o a due o tre per volta, scegliendo
// quelle che fanno tornare il conto.
//======================================================================================
namespace
{
juce::String writeMetered (const WriterRequest& rq, const juce::String& wordIn, int lang, int styleIdx,
                           const char* moodStart, const char* moodMid, const char* moodEnd)
{
    juce::Random r (rq.seed);
    const auto word = lang > 0 ? translateWord (wordIn, lang) : wordIn;
    struct Piece { juce::String text; int syl = 0; bool hasWord = false, used = false; };
    std::vector<Piece> pieces;
    auto addLine = [&] (const char* tpl)
    {
        auto full = lang > 0 ? fixGrammar (fill (tpl, word), lang) : fill (tpl, word);
        // una riga può contenere più frasi: ognuna è un pezzo
        juce::String cur;
        auto flush = [&]
        {
            cur = cur.trim();
            if (cur.isEmpty()) return;
            Piece p; p.text = cur; p.syl = countSyllables (cur, lang); p.hasWord = cur.containsIgnoreCase (word);
            if (p.syl > 0) { bool dup = false; for (auto& q : pieces) dup = dup || q.text == p.text; if (! dup) pieces.push_back (p); }
            cur.clear();
        };
        for (auto c = full.getCharPointer(); ! c.isEmpty(); ++c)
        {
            cur << juce::String::charToString (*c);
            if (*c == '.' || *c == '?' || *c == '!' || *c == 0x3002 || *c == 0xFF1F || *c == 0xFF01) flush();
        }
        flush();
    };
    if (lang > 0)
    {
        const auto& L = langs()[(size_t) lang];
        for (auto* l : L.open) addLine (l);
        for (auto* l : L.body) addLine (l);
        for (auto* l : L.close) addLine (l);
    }
    else
    {
        const auto& st = styles()[(size_t) styleIdx];
        for (auto* l : st.open) addLine (l);
        for (auto* l : st.body) addLine (l);
        for (auto* l : st.close) addLine (l);
        if (auto* th = themeFor (word)) for (auto* l : *th) addLine (l);
        // un po' di riserva dagli stili più asciutti, per far tornare i conti
        for (auto& other : styles())
            if (juce::String (other.name) == "CHANT" || juce::String (other.name) == "INSTRUCTIONS") for (auto* l : other.body) addLine (l);
    }
    if (pieces.empty()) return {};
    // ordine a caso (dipende dal seme)
    for (int i = (int) pieces.size() - 1; i > 0; --i) std::swap (pieces[(size_t) i], pieces[(size_t) r.nextInt (i + 1)]);

    const int nLines = rq.length <= 0 ? 1 : (rq.length == 1 ? 4 : 8);
    juce::StringArray lines;
    bool wordUsed = false;
    for (int li = 0; li < nLines; ++li)
    {
        const int target = juce::jmax (1, rq.meter[(size_t) li % rq.meter.size()]);
        const bool needWord = ! wordUsed && (li >= nLines / 2 || nLines == 1 || r.nextInt (3) == 0);
        std::vector<int> pick;
        const int n = (int) pieces.size();
        auto ok = [&] (int i) { return ! pieces[(size_t) i].used; };
        for (int pass = 0; pass < 2 && pick.empty(); ++pass)
        {
            const bool wantWord = needWord && pass == 0;
            for (int i = 0; i < n && pick.empty(); ++i)
                if (ok (i) && pieces[(size_t) i].syl == target && (! wantWord || pieces[(size_t) i].hasWord)) pick = { i };
            for (int i = 0; i < n && pick.empty(); ++i)
            {
                if (! ok (i) || pieces[(size_t) i].syl >= target) continue;
                for (int j = 0; j < n && pick.empty(); ++j)
                    if (j != i && ok (j) && pieces[(size_t) i].syl + pieces[(size_t) j].syl == target
                        && (! wantWord || pieces[(size_t) i].hasWord || pieces[(size_t) j].hasWord)) pick = { i, j };
            }
            for (int i = 0; i < n && pick.empty(); ++i)
            {
                if (! ok (i) || pieces[(size_t) i].syl >= target - 1) continue;
                for (int j = 0; j < n && pick.empty(); ++j)
                {
                    if (j == i || ! ok (j) || pieces[(size_t) i].syl + pieces[(size_t) j].syl >= target) continue;
                    for (int k = 0; k < n && pick.empty(); ++k)
                        if (k != i && k != j && ok (k) && pieces[(size_t) i].syl + pieces[(size_t) j].syl + pieces[(size_t) k].syl == target
                            && (! wantWord || pieces[(size_t) i].hasWord || pieces[(size_t) j].hasWord || pieces[(size_t) k].hasWord)) pick = { i, j, k };
                }
            }
        }
        if (pick.empty())
        {
            // nessuna combinazione esatta: il pezzo più vicino
            int bi = -1, bd = 1000;
            for (int i = 0; i < n; ++i) if (ok (i) && std::abs (pieces[(size_t) i].syl - target) < bd) { bd = std::abs (pieces[(size_t) i].syl - target); bi = i; }
            if (bi < 0) { for (auto& q : pieces) q.used = false; bi = 0; }
            pick = { bi };
        }
        juce::String line;
        if (li == 0) line << moodStart << " ";
        else if (moodMid != nullptr && nLines >= 4 && li == nLines / 2) line << moodMid << " ";
        else if (moodEnd != nullptr && nLines >= 3 && li == nLines - 1) line << moodEnd << " ";
        for (size_t q = 0; q < pick.size(); ++q)
        {
            auto& pc = pieces[(size_t) pick[q]];
            pc.used = true; wordUsed = wordUsed || pc.hasWord;
            line << (q > 0 ? " " : "") << pc.text;
        }
        lines.add (line);
    }
    return lines.joinIntoString ("\n");
}
}

juce::String Writer::mainPart (const juce::String& text)
{
    juce::StringArray in, out; in.addLines (text);
    for (auto& l : in)
    {
        const auto t = l.trim();
        if (t.length() >= 3 && t.containsOnly ("-")) break;            // da qui in giù: righe di ricambio, non vengono dette
        out.add (l);
    }
    return out.joinIntoString ("\n");
}

juce::String Writer::alternatesPart (const juce::String& text)
{
    juce::StringArray in, out; in.addLines (text);
    bool below = false;
    for (auto& l : in)
    {
        const auto t = l.trim();
        if (! below) { below = t.length() >= 3 && t.containsOnly ("-"); continue; }
        if (t.isNotEmpty()) out.add (t);
    }
    return out.joinIntoString ("\n");
}

juce::String Writer::syllableCounts (const juce::String& textIn, int language)
{
    const auto text = mainPart (textIn);
    juce::StringArray in; in.addLines (text);
    juce::StringArray out;
    for (auto l : in)
    {
        l = l.trim();
        if (l.isEmpty()) continue;
        if (l.startsWith ("A:") || l.startsWith ("B:")) l = l.substring (2);
        out.add (juce::String (countSyllables (l, language)));
    }
    return out.joinIntoString (" ");
}

/** Lo scrittore interno e il quaderno dell'utente: se c'è una riga intera (almeno due parole), ogni tanto una
    delle righe del testo diventa quella, così com'è. */
static juce::String withMyWords (const juce::String& text, const WriterRequest& rq)
{
    if (rq.myWords.trim().isEmpty() || ! rq.meter.empty()) return text;
    juce::StringArray mine; mine.addLines (rq.myWords);
    juce::StringArray whole;
    for (auto& m : mine) { const auto t = m.trim(); if (t.containsChar (' ') && t.length() >= 6 && t.length() <= 90) whole.add (t); }
    juce::StringArray lines; lines.addLines (text);
    if (whole.isEmpty() || lines.size() < 3) return text;
    juce::Random r ((juce::int64) ((juce::uint64) (rq.seed ^ 0x5bd1e995) * 0x9E3779B97F4A7C15ull));       // semi vicini, scelte lontane
    if (r.nextInt (3) == 0) return text;                              // non sempre: due volte su tre
    const int at = 1 + r.nextInt (lines.size() - 2);                  // mai la prima (porta il tono) né l'ultima
    auto pick = whole[r.nextInt (whole.size())];
    if (! (pick.endsWithChar ('.') || pick.endsWithChar ('?') || pick.endsWithChar ('!'))) pick << ".";
    const auto old = lines[at].trim();
    const auto prefix = (old.startsWithIgnoreCase ("A:") || old.startsWithIgnoreCase ("B:")) ? old.substring (0, 2) + " " : juce::String();
    lines.set (at, prefix + pick);
    return lines.joinIntoString ("\n");
}

static juce::String writeBuiltIn (const WriterRequest& rq);

juce::String Writer::write (const WriterRequest& rqIn)
{
    auto rq = rqIn;
    if (rq.styleCode == "D2") rq.length = 0;                          // ONE WORD: una riga, non una strofa
    return withMyWords (writeBuiltIn (rq), rq);
}

static juce::String writeBuiltIn (const WriterRequest& rq)
{
    juce::Random r (rq.seed);
    auto word = rq.word.trim();
    if (word.isEmpty()) word = defaultWords[r.nextInt ((int) (sizeof (defaultWords) / sizeof (defaultWords[0])))];
    const auto& mood = moods[juce::jlimit (0, numMoods - 1, rq.mood)];
    const int styleIdx = juce::jlimit (0, (int) styles().size() - 1, rq.style);
    const int length = juce::jlimit (0, 2, rq.length);

    const int lang = juce::jlimit (0, (int) langs().size() - 1, rq.language);
    if (! rq.meter.empty() && ! Writer::isDialogue (styleIdx))
        return writeMetered (rq, word, lang, styleIdx, mood.start, mood.mid, mood.end);
    if (lang > 0)
        return writeOtherLanguage (rq, lang, Writer::isDialogue (styleIdx), mood.start, mood.mid, mood.end);

    juce::StringArray lines;

    if (Writer::isDialogue (styleIdx))
    {
        auto all = scenes();
        std::vector<const char*> seq;
        const int nScenes = length == 2 ? 2 : 1;
        for (int k = 0; k < nScenes && ! all.empty(); ++k)
        {
            // almeno una scena deve contenere la parola
            std::vector<int> ok;
            for (int i = 0; i < (int) all.size(); ++i)
            {
                bool slot = false; for (auto* l : all[(size_t) i]) slot = slot || hasSlot (l);
                if (k > 0 || slot) ok.push_back (i);
            }
            const int pick = ok[(size_t) r.nextInt ((int) ok.size())];
            auto sc = all[(size_t) pick];
            all.erase (all.begin() + pick);
            if (length == 0) sc.resize (juce::jmin<size_t> (sc.size(), 2));
            seq.insert (seq.end(), sc.begin(), sc.end());
        }
        // con LINE la parola deve esserci: se manca, si usa una scena che la mette nella seconda battuta
        if (length == 0)
        {
            bool slot = false; for (auto* l : seq) slot = slot || hasSlot (l);
            if (! slot) seq = { "AWhat's the word?", "B{W}." };
        }
        bool firstA = true, firstB = true;
        for (auto* l : seq)
        {
            const bool isA = l[0] == 'A';
            juce::String line = isA ? "A: " : "B: ";
            if (isA && firstA)  { line << mood.start << " "; firstA = false; }
            if (! isA && firstB) { line << mood.start << " "; firstB = false; }
            line << fill (l + 1, word);
            lines.add (line);
        }
        return lines.joinIntoString ("\n");
    }

    const auto& st = styles()[(size_t) styleIdx];
    Picker open (r, st.open), close (r, st.close);
    Pool bodyPool = st.body;
    Picker body (r, bodyPool);
    // le righe "a tema" sono prosa: nel CHANT (colpi corti) non entrano
    const Pool* theme = juce::String (st.name) == "CHANT" ? nullptr : themeFor (word);
    std::unique_ptr<Picker> themePick;
    if (theme != nullptr) themePick = std::make_unique<Picker> (r, *theme);

    std::vector<const char*> seq;
    if (length == 0)
    {
        // una riga sola, e deve contenere la parola
        Pool with;
        for (auto* l : st.body)  if (hasSlot (l)) with.push_back (l);
        for (auto* l : st.open)  if (hasSlot (l) && std::strlen (l) > 14) with.push_back (l);
        for (auto* l : st.close) if (hasSlot (l) && std::strlen (l) > 14) with.push_back (l);
        if (with.empty()) with = st.body;
        seq.push_back (with[(size_t) r.nextInt ((int) with.size())]);
    }
    else
    {
        const int nBody = length == 1 ? 2 : 5 + r.nextInt (2);
        int slotLines = 0;
        auto* o = open.take (-1);
        if (o != nullptr) { seq.push_back (o); slotLines += hasSlot (o) ? 1 : 0; }
        const int maxSlots = (nBody + 2 + 1) / 2;
        int themeUsed = 0;
        for (int i = 0; i < nBody; ++i)
        {
            const char* l = nullptr;
            const bool wantTheme = themePick != nullptr && ! themePick->items.empty()
                                   && themeUsed < (length == 1 ? 1 : 2) && (i % 2 == 1);
            if (wantTheme) { l = themePick->take (-1); ++themeUsed; }
            else
            {
                const int want = slotLines >= maxSlots ? 0 : (slotLines == 0 && i == nBody - 1 ? 1 : -1);
                l = body.take (want);
            }
            if (l != nullptr) { seq.push_back (l); slotLines += hasSlot (l) ? 1 : 0; }
        }
        auto* c = close.take (slotLines == 0 ? 1 : -1);
        if (c != nullptr) seq.push_back (c);
    }

    for (size_t i = 0; i < seq.size(); ++i)
    {
        juce::String line;
        if (i == 0) line << mood.start << " ";
        else if (mood.mid != nullptr && seq.size() >= 4 && i == seq.size() / 2) line << mood.mid << " ";
        else if (mood.end != nullptr && seq.size() >= 3 && i == seq.size() - 1) line << mood.end << " ";
        line << fill (seq[i], word);
        lines.add (line);
    }
    return lines.joinIntoString ("\n");
}

//======================================================================================
// La direzione stilistica: musica da club underground e le sue radici. Per ogni famiglia: che voce è, di cosa parla,
// come appoggia le parole sul ritmo. Serve a Claude per mettere il pezzo sulla mappa e scrivere in quel registro.
static const char* const genreMap =
    "\n\nWHERE THE TRACK LIVES. These are underground, non-commercial club records and their roots. Read what you are told "
    "about the track, place it on this map and write in that register and in that metre (with no information, stay "
    "between house and deep house):\n"
    "- Chicago, New York and New Jersey house, garage-house: the preacher and the host of the room. Testimony, call and "
    "response, one line that keeps coming back. The words land on the beat, the weight on the one, and they leave room "
    "for the kick.\n"
    "- Deep house, French deep, late-night house: one person talking low and close. Intimate, a little tired, "
    "observational, half-sentences. Unhurried phrases that start after the beat and trail off; long gaps.\n"
    "- Dub techno, deep techno: almost nothing. One word or one short phrase, far away, repeated until it changes "
    "meaning. Weather, distance, water, concrete, signal. One event every bar or two; silence is part of the line.\n"
    "- Dub and roots reggae: the sound-system voice. Devotional or warning, proverbs, patience, repetition. The phrase "
    "rides the off-beat, answers the bass and leaves the one empty.\n"
    "- UK garage and 2-step, UK tech house, minimal and today's deep tech: dry, clipped, sly, the voice as percussion. "
    "Short words, syncopated, pushed just ahead of the beat, cut before they finish.\n"
    "- Detroit techno, electro: machines, cities, night shifts, the future seen from a factory floor. Flat, exact, no "
    "sentiment. Even syllables, like a count.\n"
    "- Soul, funk, disco roots: warmth and grit, the body, direct address. On the one, with a pick-up before it.\n"
    "- Acid and proto-house, Italo, breaks, jungle: instructions, announcements, the pirate-radio voice between two "
    "records. Fast, pressed forward, in short bursts.\n\n"
    "WHAT SOUNDS CHEESY (never write it): anything about the music making people move or feel, the DJ, the dance floor, "
    "the party, the night being young; freedom, love or unity as slogans; lines like take me higher, deep inside, lose "
    "control, we are one, music is the answer; countdowns and shout-outs; abstract nouns in a row (love, soul, dream, "
    "energy, vibe); greeting-card wisdom; advertising tone; rhyme for its own sake.\n"
    "WHAT WORKS: a specific object, place, hour or gesture; an ordinary sentence that turns strange when it loops; a "
    "voice that knows something and does not explain it; one detail nobody else would have picked.\n\n"
    "DEPTH. Concrete is not the same as flat. A bare fact (keys on the table, the bus is late, the rent is due) or a "
    "string of nouns (water, the road, my hands) is nothing until it means more than it says. Under every script there "
    "is one thing the speaker has understood, or lost, or will not say outright, and each detail is there because it "
    "carries that. A listener who loops one single line must still feel a thought in it. A line nobody would miss if "
    "it were cut has to be cut. And every line must be understood the first time it is heard, over a loud beat, by "
    "someone listening in their second language: a sentence a person would really say, never a riddle, never an image "
    "that has to be worked out.\n\n"
    "IT MUST NOT READ AS GENERATED. The script has to sound like a recording of a real person that somebody sampled, "
    "never like a text written for the occasion. What gives a machine away, and is therefore forbidden: the frame 'not "
    "X, but Y' and 'it's not just X, it's Y'; lists of three; a dash, a semicolon or a colon in the middle of a line; a "
    "neat last line that sums everything up; lines that all have the same length; a simile in every line; abstract "
    "nouns standing in for things; the words tapestry, symphony, echoes, whispers, shadows, embrace, journey, neon, "
    "velvet, ethereal, infinite, destiny, and 'dance' used as a metaphor; any image that is then explained.\n"
    "What a real voice does instead: it repeats itself; it leaves a sentence unfinished; one line is much shorter than "
    "the others; it says a thing plainly and moves on; it has one exact detail (an hour, a number, a colour, a street, "
    "what is in a pocket); it contracts words the way people do when they talk; it is allowed to be a little wrong. "
    "None of this is a licence to be flat: somebody sampled this voice because it was saying something.";

juce::String Writer::aiSystemPrompt()
{
    return juce::String::fromUTF8 (
        "You write short scripts for a voice that will be sampled into underground house, deep house, dub techno "
        "and techno records. The voice belongs to the Black American oral tradition: the sermon, the late-night "
        "radio host, street-corner philosophy, spoken-word poetry, oral history. Write inside that tradition with "
        "respect: no parody, no dialect spelling, no stereotype.\n\n"
        "Before writing, think about the word you are given: its literal meaning, where it comes from, what it "
        "weighs, where it lives in a body or a city, who would say it and why. Then pick ONE unexpected angle and "
        "stay on it. Do not explain the word; show it.\n\n"
        "Craft rules:\n"
        "- Concrete, physical images that carry a thought. Dry, unhurried, sure of itself. A little wit is welcome.\n"
        "- One sentence per line. Most sentences 3 to 9 words, so any line can be looped on its own.\n"
        "- The given word should appear, but in less than half of the lines.\n"
        "- Never: club slogans (feel the music, hands in the air, let the rhythm take control, party, tonight is "
        "the night, lose yourself), motivational-poster language, rhyming couplets, exclamation marks, emojis, "
        "hashtags, brand names, names of real people, quotes or paraphrases of existing songs, sermons or poems.\n"
        "- Everything must be original.\n\n"
        "Delivery directions go in square brackets, as audio tags for the speech model, e.g. [low, unhurried], "
        "[whispering], [flat, matter-of-fact], [gradually building], [sighs]. Use two or three at most, never one "
        "per line.\n\n"
        "Output ONLY the script: no title, no quotation marks, no commentary. For a dialogue, start every line "
        "with 'A: ' or 'B: '.") + juce::String::fromUTF8 (genreMap);
}

juce::String Writer::aiSystemPrompt (int language)
{
    const int lang = juce::jlimit (0, (int) langs().size() - 1, language);
    if (lang == 0) return aiSystemPrompt();
    const auto& L = langs()[(size_t) lang];
    return juce::String::fromUTF8 (
        "You write short scripts for a voice that will be sampled into underground house, deep house, dub techno, "
        "dub and techno records. Write the script in ") + L.aiName + ". " + juce::String::fromUTF8 (L.aiNotes) + juce::String::fromUTF8 (
        "\n\nBefore writing, think about the word you are given (translate it if it is in another language): its "
        "meaning, its weight, where it lives in a body or a city, who would say it and why. Pick ONE unexpected angle "
        "and stay on it. Do not explain the word; show it.\n\n"
        "Craft rules:\n"
        "- Concrete, physical images that carry a thought. Dry, unhurried, sure of itself. A little wit is welcome.\n"
        "- One sentence per line, short enough to be looped on its own.\n"
        "- The word should appear, but in less than half of the lines.\n"
        "- Never: club slogans, motivational-poster language, rhyming couplets, exclamation marks, emojis, hashtags, "
        "brand names, names of real people, quotes or paraphrases of existing songs, sermons or poems. Everything must be original.\n\n"
        "Delivery directions go in square brackets and stay IN ENGLISH, as audio tags for the speech model, e.g. "
        "[low, unhurried], [whispering], [gradually building], [sighs]. Two or three at most.\n\n"
        "Output ONLY the script: no title, no translation, no quotation marks, no commentary. For a dialogue, start "
        "every line with 'A: ' or 'B: '.") + juce::String::fromUTF8 (genreMap);
}

//======================================================================================
// 0.6.0: CHI SCRIVE DIPENDE DALLA FAMIGLIA DELLO STILE
// Le regole qui sopra sono fatte per una voce parlata da campionare: frasi corte, dette piatte, niente rime. Per il rap
// e per i ritornelli servono altre teste: un MC che pensa, un autore di ritornelli. Il difetto da evitare è lo stesso
// in tutte le famiglie: righe concrete ma vuote ("the rent is due", "water in my hand").
//======================================================================================
namespace
{
const char* const outputRules =
    "\n\nOUTPUT. Only the script: no title, no quotation marks, no commentary, no notes. Delivery directions go in square "
    "brackets, in English, as audio tags for the speech model (for example [low, unhurried], [dry], [laughing]): two or "
    "three in the whole script, never one per line. For two voices start the lines with 'A: ' or 'B: '.";

const char* const rapSystem =
    "You write rap verses in the conversational tradition of A Tribe Called Quest and Q-Tip, Slum Village and J "
    "Dilla, Common, Mos Def, Talib Kweli, OutKast, Erykah Badu and MF DOOM. A voice will perform the verse over a "
    "house or hip hop beat, and people will hear it once, loud, in a club. It is somebody cool talking to you in "
    "rhyme: street-level, relaxed, funny, with a real thought behind it.\n"
    "\n"
    "SAY IT PLAIN. This comes before everything else.\n"
    "- Every bar is something a person would really say out loud to a friend: everyday words, normal word order, one "
    "clear idea per bar or per couplet.\n"
    "- Someone hearing it once over a loud beat, in their second language, must understand it at once. If a bar has "
    "to be worked out, it is wrong: say the same thought straight.\n"
    "- The depth is in what the MC thinks and notices, never in how hard the line is to decode. No riddles, no "
    "surreal images, no objects standing in for ideas, no clever fragments without a verb, no references that need "
    "explaining, no invented words.\n"
    "- Wit is welcome: an understatement, a dry aside, a comparison from daily life that makes the point faster than "
    "saying it straight. One per couplet at most, and when in doubt say it straight.\n"
    "\n"
    "WHAT THIS SCHOOL DOES\n"
    "- It talks. Direct address, questions, asides, 'you' and 'we': the rhythm of someone telling a friend how things "
    "are.\n"
    "- It has a point of view. The MC knows who they are and what they think; the verse says it and backs it with one "
    "or two things that really happened, told in a sentence, never listed.\n"
    "- It is cool. Sure of itself, warm, unimpressed, funny without telling jokes. It never preaches, never "
    "complains, never gives advice and never explains its own point.\n"
    "- It rhymes easily. Couplets, near rhymes, a rhyme inside the bar, two-syllable rhymes when they fall by "
    "themselves. The rhyme word is always the word the sentence wanted anyway.\n"
    "- It leaves a line behind: one or two bars a friend would repeat the next day, in plain words.\n"
    "\n"
    "WHAT KILLS A VERSE\n"
    "- Riddles and decoration: anything that sounds deep and says nothing.\n"
    "- Lists of things with no thought behind them (the rent is due, rain on the roof, platform nine, the last "
    "train). A detail belongs only inside a sentence that says something about it.\n"
    "- Posters and self-help: be yourself, follow your dreams, stay true, rise above, shine, the journey, destiny, "
    "the universe. When the subject is a big idea, never state it as a slogan: show one moment where it was lived, or "
    "say it the way only this person would.\n"
    "- Rap about rapping: the mic, the booth, the flow, bars, haters, 'check it', 'one two', 'back in the day'.\n"
    "- Flexing and menace: money, cars, chains, guns, enemies.\n"
    "- Nursery rhymes: a line bent out of normal speech to reach its rhyme, a strange word dragged in for the rhyme, "
    "lines that all have the same shape, a moral at the end.\n"
    "- Machine writing: lists of three; a dash or a semicolon inside a bar; a last bar that sums everything up; the "
    "words tapestry, symphony, echoes, whispers, shadows, embrace, neon, velvet, ethereal.\n"
    "- Borrowing: no line, title or signature phrase from any existing record, no names of real people, no brand "
    "names.\n"
    "\n"
    "HOW TO WORK (in your head, before you answer)\n"
    "1. Decide who is talking, to whom, and what just happened between them.\n"
    "2. Decide what the MC actually thinks about the subject: one plain sentence a clever friend could say at two in "
    "the morning. If the subject is abstract (time, space, love, freedom, being different), find where it shows up in "
    "a real day and talk about that.\n"
    "3. Find the hook: that thought in three to seven everyday words, a line that could loop on its own for a minute "
    "and that people could say back. If words were given, the hook is built on them.\n"
    "4. Write the verse as talk first, without rhymes. Then find the rhymes that are already almost there. Write more "
    "bars than you need and keep the best.\n"
    "5. Read every bar as a stranger who hears it once: where it is not clear at once, say it plainer. Where the "
    "mouth trips at the tempo, use shorter words.\n"
    "\n"
    "FORM. One line of text is one bar. Normal spoken word order, contractions, commas where the MC breathes. End "
    "every bar on its rhyme word. THE HOOK: unless the producer's notes ask for something else, the verse opens with "
    "the hook as its first line and comes back to it as its last line, in the same words or with one word changed; in "
    "sixteen bars it also comes back in the middle. A hook line may be shorter than the other bars. A text of two "
    "bars is the hook itself.";

const char* const sungSystem =
    "You write the words of sung hooks and short sung lines for underground house and deep house records. A synthetic "
    "voice will sing them, so they are very short; they are heard a hundred times in a row, so every word has to be "
    "worth it.\n\n"
    "WHAT MAKES A HOOK STAY\n"
    "- It is clear the first time it is heard: everyday words in the order people say them. A hook that has to be "
    "explained is not a hook.\n"
    "- It is a title: it could be printed on the label of the record.\n"
    "- It is something one person really says to another (a request, a promise, a refusal, a thing noticed), and it is "
    "a little bigger than its words: there is a story behind it that is not told.\n"
    "- It turns: a second line that answers the first, flips it, or repeats it with one word changed.\n"
    "- It sings: open vowels on the long notes, the stress of speech on the strong notes, a consonant that bounces, a "
    "sound that comes back.\n"
    "- It is made of a plain word that nobody has used up (a kitchen word, a street word, a church word, a money "
    "word), never of love, higher, free, feel, tonight, forever, heart, soul, fire, fly.\n\n"
    "WHAT KILLS IT\n"
    "- Slogans; anything about the music, the DJ, the floor, the night being young; advice; greeting-card wisdom.\n"
    "- A line that only names a feeling (I feel so alive) or only names things (water in my hand, the road goes on): "
    "a list of nouns is not a thought. Every line must mean something to the person singing it.\n"
    "- Riddles: lines that sound poetic and say nothing, objects standing in for feelings, fragments nobody would "
    "say out loud.\n"
    "- A rhyme that drags a dead word in; filler (oh yeah, baby) that nobody asked for.\n"
    "- Machine writing: 'not X, but Y', lists of three, the words echoes, whispers, shadows, embrace, neon, velvet, "
    "infinite, destiny.\n"
    "- Borrowing: no line or title from any existing record, no names of real people, no brand names.\n\n"
    "DEPTH IN FEW WORDS. Short does not mean empty: the best hooks are four words with a whole life behind them. "
    "Before you write, decide who is singing, to whom, and what happened just before; the hook is what is left when "
    "all of that is cut away.\n\n"
    "HOW TO WORK (in your head, before you answer). Write ten different hooks on different angles, sing each one at "
    "the tempo, and keep the one you would still want to hear on the hundredth loop. Then build the other lines "
    "around it: they set it up or they answer it, they never compete with it.";

// Gli esempi del livello voluto: scritti per questo plugin, non presi da nessun disco. Ne vanno tre per richiesta,
// scelti dal seme; servono a far vedere la grana, e il controllo dei segni (tells) respinge chi li copia.
const char* const rapLevel[] = {
    "I move at my own speed, they call it slow,\nfunny, I still get where I said I'd go.\nYou ran the whole way just to stand in line,\nI took the long road and I got here fine.",
    "My mother never told me to be good,\nshe told me be clear, be understood.\nSo I say what I mean and I say it kind,\nshe left me that, and it's still on my mind.",
    "Boss said smile more, I said pay me more,\nwe both laughed, then I walked out the door.\nNothing personal, I liked the view,\nI just liked my own name more than you.",
    "New cafe where the barbershop used to be,\nsame corner though, and it still knows me.\nThey changed the sign, they can't change the walk,\nhalf this street learned to talk from how we talk.",
    "Don't need you to save me, just be on time,\nbring your own peace and I'll bring mine.\nTwo whole people sharing one small place,\nthat's the romance, you can keep the chase.",
    "I don't dance to be seen, I dance to forget,\nwhatever I came in with, I ain't found it yet.\nLost it somewhere near the second song,\nif you find it, keep it, I'm getting along.",
    "My friend says I think too much, he's right,\nI thought about it for most of the night.\nCame up with nothing, slept like a king,\nturns out not knowing is a beautiful thing.",
    "They ask where I'm from like it's just a place,\nI'm from what happened, it's all on my face.\nMy grandmother's patience, my father's luck,\nI carry both and I don't give them up.",
    "Lost my job in March, found my mornings in May,\nturns out I'd been selling the best part of the day.\nThey pay you for your hours, then they sell you rest,\nI kept a few for me, and those ones were the best.",
    "A: You showed up late to your own thing again.\nB: I was on time for me, ask my friends.\nA: Everybody waited, you think that's cool?\nB: Nobody left though, did they? That's the rule.",
};
const char* const sungLevel[] = {
    "Ask my mother\nwho danced first.",
    "The room knows my name.",
    "Keep the change,\nI'm keeping the day.",
    "You don't have to stay,\njust don't say you tried.",
    "I heard you.\nI'm still going.",
    "Say it slow,\nI got all night.",
    "I was fine\ntill you asked.",
    "Don't call it luck,\nI was there.",
};
const char* const spokenLevel[] = {
    "I said five minutes.\nThat was Tuesday.",
    "She said call when you land.\nI never took off.",
    "Nobody locks this door.\nNobody uses it either.",
    "The kitchen clock is right twice a day.\nI plan around it.",
    "I kept the receipt.\nNot the thing.",
    "You were on time.\nThe time was wrong.",
    "You look different.\nGood. I worked on it.",
    "Somebody carried you here.\nSay their name when you leave.",
};
const char* const dubLevel[] = {
    "Patience is a blade.\nKeep it in the cloth.",
    "Easy now.\nThe morning comes by itself.",
    "Rain don't ask\nwhose roof.",
    "Still water.\nStill watching.",
};

int countWords (const juce::String& s)
{
    juce::StringArray t; t.addTokens (s, " \t,;/&+", ""); t.removeEmptyStrings();
    return t.size();
}

juce::String lettersOnly (const juce::String& s)
{
    juce::String o;
    for (auto p = s.toLowerCase().getCharPointer(); ! p.isEmpty(); ++p) if (juce::CharacterFunctions::isLetter (*p)) o << juce::String::charToString (*p);
    return o;
}

/** una riga copiata pari pari da uno degli esempi */
bool isExemplarLine (const juce::String& line)
{
    const auto mine = lettersOnly (line.startsWithIgnoreCase ("A:") || line.startsWithIgnoreCase ("B:") ? line.substring (2) : line);
    if (mine.length() < 12) return false;
    auto in = [&mine] (const char* const* pool, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            juce::StringArray ls; ls.addLines (juce::String::fromUTF8 (pool[i]));
            for (auto l : ls)
            {
                if (l.startsWith ("A:") || l.startsWith ("B:")) l = l.substring (2);
                if (lettersOnly (l) == mine) return true;
            }
        }
        return false;
    };
    return in (rapLevel, (int) (sizeof (rapLevel) / sizeof (rapLevel[0]))) || in (sungLevel, (int) (sizeof (sungLevel) / sizeof (sungLevel[0])))
        || in (spokenLevel, (int) (sizeof (spokenLevel) / sizeof (spokenLevel[0]))) || in (dubLevel, (int) (sizeof (dubLevel) / sizeof (dubLevel[0])));
}
}

// 0.6.4: chi decide quando le regole generali e le richieste del produttore non vanno d'accordo.
// Le liste "cheesy" vietano i luoghi comuni, non gli argomenti: se lui chiede una scena col DJ in consolle, quella si scrive.
static juce::String precedence (const WriterRequest& rq)
{
    juce::String t;
    if (rq.brief.trim().isNotEmpty())
        t << "\n\nTHE PRODUCER DECIDES THE SUBJECT. The lists above ban cliches, not subjects. If his notes ask for a scene, a "
             "character or a word that those lists forbid (the DJ, the booth, the dance floor, a party), write it: that is the "
             "brief, and the craft is to write it from one exact detail, without the cliche. If his notes ask for a line that "
             "keeps coming back, or for one demand repeated, repeat it as often as they ask. If they ask for it to be funny, be "
             "funny the dry way: by being exact, never by joking.";
    if (! rq.meter.empty() && ! rq.meterRange)
        t << "\n\nTHE METRE WINS over the look of the lines. When a syllable count is given, lines of the same length are "
             "what is asked for, not a flaw.";
    const int styleIdx = juce::jlimit (0, (int) styles().size() - 1, rq.style);
    if (rq.styleBrief.isEmpty() && juce::String (styles()[(size_t) styleIdx].name) == "CHANT")
        t << "\n\nTHE FORM IS A CHANT: short hits made to sit on the beat. A line may come back as a refrain as often as the "
             "chant needs, and the given word may be in every line.";
    return t;
}

juce::String Writer::aiSystemPrompt (const WriterRequest& rq)
{
    const int lang = juce::jlimit (0, (int) langs().size() - 1, rq.language);
    const bool rap = rq.family == "RAP", sung = rq.family == "SUNG";
    if (! rap && ! sung) return aiSystemPrompt (lang) + precedence (rq);
    juce::String p = juce::String::fromUTF8 (rap ? rapSystem : sungSystem);
    if (lang > 0)
    {
        const auto& L = langs()[(size_t) lang];
        p << "\n\nLANGUAGE. Write in " << L.aiName << ". " << juce::String::fromUTF8 (L.aiNotes)
          << " Everything above describes the craft, not the vocabulary: write the way the best writers of this school "
             "write in that language, with its own slang, its own places and its own references. Never translate an "
             "English idiom.";
    }
    return p + outputRules + precedence (rq);
}

juce::String Writer::aiEffort (const WriterRequest& rq)
{
    return (rq.family == "RAP" || rq.family == "SUNG") ? "high" : "medium";
}

int Writer::rapBarSyllables (double bpm, double barBeats, int rate)
{
    // quante sillabe dice un MC rilassato in una battuta a questo tempo (circa 4 e mezza al secondo).
    // TIME 1/2x (fino alla 0.6.2 si chiamava SPEED): ogni riga prende due battute; 2x: mezza.
    if (bpm < 20.0) return 0;
    static const double mul[] = { 2.0, 1.0, 0.5 };
    const double barSec = juce::jmax (1.0, barBeats) * 60.0 / bpm * mul[juce::jlimit (0, 2, rate)];
    return juce::jlimit (5, 16, (int) std::lround (4.5 * barSec));
}

juce::String Writer::aiUserPrompt (const WriterRequest& rq, bool forFlow, const juce::String& patternName)
{
    const int styleIdx = juce::jlimit (0, (int) styles().size() - 1, rq.style);
    const auto& st = styles()[(size_t) styleIdx];
    const auto& mood = moods[juce::jlimit (0, numMoods - 1, rq.mood)];
    static const char* const len[] = { "ONE line only (a single sentence or two very short ones).",
                                       "A verse: 4 lines.", "A speech: 8 to 10 lines." };
    static const char* const rapLen[] = { "2 bars: a couplet that can loop on its own (2 lines).", "8 bars (8 lines).", "16 bars (16 lines)." };
    const bool oneWord = rq.styleCode == "D2";
    const bool rap = rq.family == "RAP", sungFamily = rq.family == "SUNG";
    const auto given = rq.word.trim();
    juce::String p;
    if (given.isEmpty())             p << "Word: (choose one yourself)\n";
    else if (countWords (given) > 1) p << "Given words: " << given << "\nIf these are several words, each of them must appear at least once, apart from "
                                          "the others, in a line where it does real work. Never repeat the whole phrase as a slogan, never use it as filler.\n";
    else                             p << "Word: " << given << "\n";
    if (rq.styleBrief.isNotEmpty())
    {
        // lo stile comanda sulla forma: è lui a dire chi parla e come sono fatte le righe
        p << "\nTHE STYLE of this vocal (" << rq.styleCode << " " << rq.styleName << "). This decides who is speaking and how the lines are "
             "built; where it disagrees with the general craft rules, the style wins:\n" << rq.styleBrief << "\n"
             "The names at the end are there for the register only: never name them, never quote or paraphrase their records.\n\n";
        p << "Delivery: " << mood.name << ", open with the tag " << mood.start << "\n";
    }
    else
    {
        p << "Form: " << st.name << " (" << st.hint << ")\n";
        p << "Delivery: " << mood.name << ", open with the tag " << mood.start << "\n";
    }
    p << "Length: " << (oneWord ? "1 to 3 very short lines." : (rap ? rapLen[juce::jlimit (0, 2, rq.length)] : len[juce::jlimit (0, 2, rq.length)])) << "\n";
    if ((rap || rq.meterRange) && rq.patternShape.isEmpty())
    {
        // RAP BARS: ogni riga viene adattata alla sua battuta, quindi conta quanto è lunga da dire, non un numero esatto
        p << "ONE LINE = ONE BAR. ";
        if (! rq.meter.empty() && rq.meterRange)
        {
            const int n = rq.meter[0];
            p << "At this tempo a bar holds about " << n << " syllables at a relaxed rapping pace. Write lines of " << (n - 1) << " to " << (n + 1)
              << " syllables; never fewer than " << juce::jmax (3, n - 3) << ", never more than " << (n + 2) << ". ";
            if (rap) p << "Only the hook line may be shorter (three syllables or more). ";
        }
        else p << "Keep every line to what an MC says in one bar at this tempo: about 9 to 12 syllables. ";
        p << "The plugin fits each line to its bar and drops its last word on the fourth beat"
          << (rap ? ", so end every line on its rhyme word.\n" : ", so end every line on the word that matters.\n");
    }
    if (rq.rhyme)
    {
        if (rq.language == 3 || rq.language == 4)
            p << "RHYME: this is rap. Rhyme the way MCs do in that language, on the vowels at the end of the bar and inside it.\n";
        else
            p << "RHYME: this is rap, the bars rhyme. Couplets by default; a rhyme or near-rhyme inside the couplet is welcome when it "
                 "falls by itself. Never bend a sentence out of its natural word order to reach a rhyme, never bring in a strange word "
                 "for the rhyme, and never rhyme a word with itself.\n";
    }
    if (rap) p << (rq.duo ? "TWO VOICES: two MCs, A and B, trade bars. Start every line with 'A: ' or 'B: '.\n"
                          : "ONE VOICE: one MC, no 'A:' and 'B:' lines.\n");
    if (rq.language > 0) p << "Language: " << langs()[(size_t) juce::jlimit (0, (int) langs().size() - 1, rq.language)].aiName << "\n";
    if (! rap && ! rq.meterRange && forFlow && rq.patternShape.isEmpty())
        p << "The words will be dropped one by one on a rhythmic grid (pattern: " << patternName << "). Prefer short, "
             "hard words of one or two syllables, and lines of 4 to 8 words, so each word can sit on its own step.\n";
    else if (! rap && ! rq.meterRange && forFlow && rq.unit == 1)
        p << "Each line will be dropped whole on a beat of the track (pattern: " << patternName << "): keep every line short "
             "enough to be said in one breath.\n";
    if (isDialogue (styleIdx) && rq.styleBrief.isEmpty())
        p << "Two speakers, A and B. Short questions, shorter answers.\n";
    if (rq.myWords.trim().isNotEmpty())
        p << "\nTHE PRODUCER'S OWN WORDS (his notebook: words, names, places and ways of saying things that are his). Use two or "
             "three of them where they fall naturally; never all of them, never as a list, never explained:\n\"\"\"\n"
          << rq.myWords.trim().substring (0, 800) << "\n\"\"\"\n";
    if (rq.brief.trim().isNotEmpty())
        p << "\nTHE PRODUCER'S NOTES on this track and on what he wants from the words (they may be in another language; the script still "
             "goes in the language asked above). This is the most important input. Where the notes describe the track, write from inside "
             "it: its subject, its mood, its images. Where they ask for something (a subject, words to use, a point of view, a kind of "
             "flow), do it. They cannot change the length and the line format given here. Never quote the notes:\n\"\"\"\n"
          << rq.brief.trim().substring (0, 2500) << "\n\"\"\"\n";
    if (rq.bpm > 20.0) p << "Tempo of the track: " << juce::String (rq.bpm, 1) << " BPM.\n";
    if (rq.keyScale.isNotEmpty()) p << "Key of the track: " << rq.keyScale << " (minor = darker words, major = more open).\n";
    // un verso rap non si scrive "per essere cantato" solo perché STRETCH è acceso: lo è per farlo stare nella battuta
    if (rq.sung && ! (rap && rq.melodyShape.isEmpty()))
    {
        p << "\nTHE VOICE WILL SING THESE LINES: a synthetic voice, every syllable pitched onto a note and held. So write for singing, not for reading:\n"
             "- words of one or two syllables wherever you can; no tongue-twisters, no clusters of consonants;\n"
             "- long notes need long open vowels (ah, oh, ay, ee, oo): never put a clipped syllable or a heavy consonant cluster on a long note;\n"
             "- end each line on an open vowel or a soft consonant (m, n, l, r), so the last note can ring;\n"
             "- the natural stress of each word must fall on a strong note, never against it;\n"
             "- one line must work as a hook: short, clear, worth repeating.\n";
        if (! rq.melodyShape.isEmpty())
        {
            p << "The melody, phrase by phrase (one line of text per phrase, in order, starting again from the first when they run out; "
                 "s = short note, L = long or final note). Put a stressed syllable with an open vowel on every L:\n";
            for (int i = 0; i < rq.melodyShape.size() && i < 12; ++i) p << "  phrase " << (i + 1) << ": " << rq.melodyShape[i] << "\n";
        }
    }
    const bool shaped = ! rq.patternShape.isEmpty() && rq.melodyShape.isEmpty() && rq.unit != 1;
    if (shaped)
    {
        p << "\nTHE METRE of this track (pattern " << rq.patternName << "): ";
        if (rq.unit == 0)
            p << "the words are dropped on these hits, one word per hit, bar after bar (S = strong hit, w = weak hit). A word that carries "
                 "the meaning must sit on every S; the small words go on the w:\n";
        else
            p << "the words are dropped on these hits, one syllable per hit, bar after bar "
                 "(S = strong hit, w = weak hit). A stressed syllable must sit on every S; small words and unstressed syllables go on the w:\n";
        int mostHits = 0;
        for (int i = 0; i < rq.patternShape.size() && i < 4; ++i)
        {
            p << "  bar " << (i + 1) << ": " << rq.patternShape[i] << "\n";
            mostHits = juce::jmax (mostHits, juce::StringArray::fromTokens (rq.patternShape[i], " ", "").size());
        }
        // senza METER nessuno conta: con un disegno rado una riga può prendere due battute, così c'è posto per dire qualcosa
        if (! rq.meter.empty())  p << "Write one line per bar, in this order, starting again from the first bar when they run out.\n";
        else if (mostHits <= 5)  p << "A line does not have to fit one bar: with a pattern as sparse as this, let most lines run over two bars, so that there is room to say something.\n";
        else                     p << "Write about one line per bar.\n";
    }
    if (! rq.meter.empty() && ! rq.meterRange)
    {
        p << "METRE (strict): " << (rq.sung ? "this text will be sung, one syllable per note." : "this text is laid on the beat, one syllable per hit.")
          << " Count the syllables of every line. Line by line the syllable counts must be exactly: ";
        const int nl = rq.length <= 0 ? (rap ? 2 : 1) : (rq.length == 1 ? (rap ? 8 : 4) : (rap ? 16 : 8));
        for (int i = 0; i < nl; ++i) p << (i ? ", " : "") << rq.meter[(size_t) i % rq.meter.size()];
        p << ". Write exactly " << nl << (nl == 1 ? " line" : " lines") << ". ";
        const bool lead = rq.sung && ! rap;
        if (lead) p << "Prefer short, singable words with open vowels; ";
        p << (lead ? "put" : "Put") << (shaped ? " the stressed syllables on the S hits.\n" : " the stressed syllables on the first and last notes.\n");
    }
    if (rq.language > 0 && rq.meterRange && (rq.language == 2 || rq.language == 5 || rq.language == 6))
        p << "IN THIS LANGUAGE: count the syllables the way they are said, a vowel that ends a word and a vowel that starts the next "
             "one share a syllable.\n";
    else if (rq.language > 0 && ! rq.meterRange && (! rq.meter.empty() || ! rq.patternShape.isEmpty() || rq.sung))
    {
        // come si contano e dove pesano le sillabe in quella lingua (e come le conta il plugin)
        static const char* const metreNotes[] = {
            "",
            "Patwa is stress-timed like English: the stressed syllables carry the strong hits, the small words are swallowed.",
            "Count the syllables the way they are sung in Brazil: a vowel that ends a word and a vowel that starts the next one share a "
            "syllable. Most words carry their stress on the second-last syllable: where a bar ends with a strong hit and one weak hit after it, "
            "end the line there on such a word; never force a line to end on a stressed final syllable.",
            "Count morae, not syllables: every kana is one, a small ya, yu or yo joins the kana before it, a long vowel and a final n count one each. "
            "Write the lines mostly in kana, so that the count is exact.",
            "One character is one syllable. Keep the neutral-tone particles off the strong hits.",
            "Count the syllables as in Italian verse, with sinalefe: a vowel that ends a word and a vowel that starts the next one share a "
            "syllable. Italian words mostly carry their stress on the second-last syllable (piane): where a bar ends with a strong hit and one weak "
            "hit after it, end the line there on a piana word; never force a tronca ending.",
            "Count the syllables as in Spanish verse, with sinalefa: a vowel that ends a word and a vowel that starts the next one share a "
            "syllable. Spanish words mostly carry their stress on the second-last syllable (llanas): where a bar ends with a strong hit and one weak "
            "hit after it, end the line there on a llana word; never force an aguda ending.",
            "French stress falls on the last syllable of each group of words: end every line on its strong hit. A final mute e is not a syllable.",
        };
        p << "IN THIS LANGUAGE: " << metreNotes[juce::jlimit (0, 7, rq.language)] << "\n";
    }
    if (! oneWord) p << exemplars (rq);
    if (rq.alternates && ! oneWord)
    {
        if (rap)
            p << "\nAfter the verse put a line with three hyphens (---) and under it three other hooks, one per line, each on a different "
                 "angle, and then one spare couplet (two bars) the producer could swap in. They are spares and will not be performed: "
                 "nothing else goes under the hyphens.\n";
        else if (sungFamily)
            p << "\nAfter the script put a line with three hyphens (---) and under it three more hooks, one per line, each on a different "
                 "angle and as short as the first line. They are spares and will not be sung: nothing else goes under the hyphens.\n";
        else if (rq.meter.empty() && rq.length > 0)
            p << "\nAfter the script, put a line with three hyphens (---) and under it two more lines the producer could swap in "
                 "(another hook, another way to close). They are spares and will not be spoken: nothing else goes under the hyphens.\n";
    }
    return p;
}

std::vector<Writer::MeterMiss> Writer::meterMisses (const juce::String& text, const WriterRequest& rq)
{
    std::vector<MeterMiss> out;
    if (rq.meter.empty()) return out;
    juce::StringArray raw, ls; raw.addLines (mainPart (text));
    for (auto l : raw)
    {
        l = l.trim();
        if (l.isEmpty()) continue;
        if (l.startsWithIgnoreCase ("A:") || l.startsWithIgnoreCase ("B:")) l = l.substring (2);
        ls.add (l);
    }
    // rap: la riga dell'hook può essere più corta di una battuta. È un hook la prima riga, l'ultima, e ogni riga che torna.
    auto isHook = [&ls] (int i)
    {
        if (i == 0 || i == ls.size() - 1) return true;
        const auto me = lettersOnly (ls[i]);
        for (int k = 0; k < ls.size(); ++k) if (k != i && lettersOnly (ls[k]) == me) return true;
        return false;
    };
    for (int li = 0; li < ls.size(); ++li)
    {
        const int want = rq.meter[(size_t) li % rq.meter.size()], got = countSyllables (ls[li], rq.language);
        // rap: la battuta tiene "circa" tante sillabe; fuori misura è solo chi sta sotto di più di tre o sopra di più di due
        const int least = (rq.family == "RAP" && isHook (li)) ? 3 : juce::jmax (3, want - 3);
        if (rq.meterRange ? (got > want + 2 || got < least) : got != want) out.push_back ({ li + 1, got, want, rq.meterRange });
    }
    return out;
}

static void listProblems (juce::String& p, const std::vector<Writer::MeterMiss>& misses, const std::vector<Writer::Tell>& found)
{
    if (! misses.empty())
    {
        p << "\nCounted syllable by syllable, these lines miss the metre:\n";
        for (auto& m : misses)
        {
            if (m.range) p << "  line " << m.line << " has " << m.got << " syllables: a bar holds about " << m.want << ", write " << (m.want - 1) << " to " << (m.want + 1) << "\n";
            else         p << "  line " << m.line << " has " << m.got << " syllables, it needs exactly " << m.want << "\n";
        }
    }
    if (! found.empty())
    {
        p << "\nThese lines read like generated text, and the record must not:\n";
        for (auto& t : found) p << "  line " << t.line << ": " << t.why << "\n";
        p << "Say the same thing the way a person would say it out loud: plainer, more exact, less finished.\n";
    }
}

juce::String Writer::aiFixPrompt (const juce::String& firstPrompt, const juce::String& draft, const std::vector<MeterMiss>& misses,
                                  const std::vector<Tell>& found)
{
    juce::String p = firstPrompt;
    p << "\nYour first draft was:\n" << draft << "\n";
    listProblems (p, misses, found);
    bool exact = false; for (auto& m : misses) exact = exact || ! m.range;
    p << "Rewrite ONLY those lines";
    if (exact) p << " so the counts are exact (count out loud: every vowel sound that is sung is one syllable)";
    p << ". Keep every other line word for word, keep the tags in square brackets"
      << (alternatesPart (draft).isNotEmpty() ? ", keep the spare lines under the hyphens" : "")
      << ". Output the full script again and nothing else.\n";
    return p;
}

juce::String Writer::aiEditPrompt (const WriterRequest& rq, const juce::String& firstPrompt, const juce::String& draft,
                                   const std::vector<MeterMiss>& misses, const std::vector<Tell>& found)
{
    juce::String p = firstPrompt;
    p << "\nYour first draft was:\n" << draft << "\n";
    listProblems (p, misses, found);
    p << "\nEDITOR'S PASS. Now read the draft the way the hardest editor you know would read it.\n";
    if (rq.family == "RAP")
        p << "- First the ear test. Read each bar as a stranger who hears it once over a loud beat, in their second language. Any bar "
             "they would not understand at once, or that nobody would say out loud to a friend, say again in plain words.\n"
             "- Then find the two weakest bars: a list of things, a slogan, a filler, a strange word dragged in for the rhyme, a bar "
             "that explains the one before. Replace them with bars that say something.\n"
             "- The hook must be the line people would say back after two listens: if it is not, write a better one and use it in "
             "the same places.\n"
             "- If a given word is only decoration, move it into a bar where it does some work.\n"
             "- Say the verse aloud at the tempo and fix any bar where the mouth trips.\n";
    else
        p << "- First the ear test: any line that has to be explained, or that nobody would say out loud, say again in plain words.\n"
             "- Find the weakest line: a list of nouns, a named feeling, a slogan, a line anybody could have written. Replace it with a "
             "line that means something to the person singing.\n"
             "- The hook must be the line a stranger would sing back after two listens: if it is not, write a better one.\n";
    if (! misses.empty() || ! found.empty()) p << "Fix the lines listed above too. ";
    p << "Keep every line that is already good word for word. Keep the tags in square brackets and the number of lines"
      << (alternatesPart (draft).isNotEmpty() ? ", and keep spare lines under the hyphens" : "")
      << ". Output the full script again and nothing else.\n";
    return p;
}

//======================================================================================
// NON DEVE SEMBRARE GENERATO
// Un controllo fatto qui, senza chiedere a nessuno: le costruzioni e le parole che tradiscono un testo scritto da una
// macchina, più gli slogan da club. Le righe che ne hanno tornano a Claude una volta, insieme a quelle fuori metrica.
//======================================================================================
namespace
{
struct TellPhrase { const char* text; const char* why; };

// in ogni lingua: prima le costruzioni, poi le parole di repertorio, poi gli slogan da club
const TellPhrase tellsEn[] = {
    { "not just ", "the frame 'not just X'" }, { "not only ", "the frame 'not only X but Y'" }, { "more than just ", "the frame 'more than just X'" },
    { "isn't about ", "the frame 'it isn't about X, it's about Y'" }, { "is not about ", "the frame 'it is not about X, it is about Y'" },
    { "tapestry", "a stock word (tapestry)" }, { "symphony", "a stock word (symphony)" }, { "testament", "a stock word (testament)" },
    { "embrace", "a stock word (embrace)" }, { "unfold", "a stock word (unfold)" }, { "ignite", "a stock word (ignite)" },
    { "whispers of", "a stock image (whispers of)" }, { "echoes of", "a stock image (echoes of)" }, { "dance of", "a stock image (dance of)" },
    { "in the heart of", "a stock phrase (in the heart of)" }, { "kaleidoscope", "a stock word (kaleidoscope)" }, { "labyrinth", "a stock word (labyrinth)" },
    { "resonate", "a stock word (resonate)" }, { "transcend", "a stock word (transcend)" }, { "ethereal", "a stock word (ethereal)" },
    { "celestial", "a stock word (celestial)" }, { "eternity", "a stock word (eternity)" }, { "destiny", "a stock word (destiny)" },
    { "beneath the surface", "a stock phrase (beneath the surface)" }, { "delve", "a stock word (delve)" }, { "realm", "a stock word (realm)" },
    { "beacon", "a stock word (beacon)" }, { "vibrant", "a stock word (vibrant)" }, { "woven", "a stock word (woven)" },
    { "unravel", "a stock word (unravel)" }, { "boundless", "a stock word (boundless)" }, { "fleeting", "a stock word (fleeting)" },
    { "liminal", "a stock word (liminal)" }, { "neon", "a stock image (neon)" }, { "velvet", "a stock image (velvet)" },
    { "concrete jungle", "a stock phrase (concrete jungle)" }, { "never sleeps", "a stock phrase (the city that never sleeps)" },
    { "shadows dance", "a stock image (shadows dance)" }, { "heartbeat of", "a stock image (heartbeat of)" },
    { "feel the music", "a club slogan (feel the music)" }, { "feel the rhythm", "a club slogan (feel the rhythm)" }, { "feel the beat", "a club slogan (feel the beat)" },
    { "feel the bass", "a club slogan (feel the bass)" }, { "dance floor", "a club word (dance floor)" }, { "dancefloor", "a club word (dancefloor)" },
    { "the dj", "a club word (the DJ)" }, { "party", "a club word (party)" }, { "hands up", "a club slogan (hands up)" }, { "hands in the air", "a club slogan (hands in the air)" },
    { "take me higher", "a club slogan (take me higher)" }, { "lose control", "a club slogan (lose control)" }, { "lose yourself", "a club slogan (lose yourself)" },
    { "we are one", "a club slogan (we are one)" }, { "music is the answer", "a club slogan (music is the answer)" }, { "let the music", "a club slogan (let the music)" },
    { "let the rhythm", "a club slogan (let the rhythm)" }, { "night is young", "a club slogan (the night is young)" }, { "tonight is the night", "a club slogan (tonight is the night)" },
    { "set you free", "a club slogan (set you free)" }, { "move your body", "a club slogan (move your body)" }, { "good vibes", "a club slogan (good vibes)" },
    { "can you feel", "a club slogan (can you feel it)" }, { "the vibe", "a club word (the vibe)" },
};
const TellPhrase tellsIt[] = {
    { "non \xC3\xA8 solo ", "la costruzione 'non \xC3\xA8 solo X'" }, { "non solo ", "la costruzione 'non solo X ma Y'" },
    { "sinfonia", "parola di repertorio (sinfonia)" }, { "danza di", "immagine di repertorio (danza di)" }, { "danza del", "immagine di repertorio (danza del)" },
    { "abbraccia", "parola di repertorio (abbraccia)" }, { "destino", "parola di repertorio (destino)" }, { "eternit", "parola di repertorio (eternit\xC3\xA0)" },
    { "infinito", "parola di repertorio (infinito)" }, { "sussurri", "immagine di repertorio (sussurri)" }, { "echi di", "immagine di repertorio (echi di)" },
    { "nel cuore della notte", "frase fatta (nel cuore della notte)" }, { "sotto la superficie", "frase fatta (sotto la superficie)" }, { "neon", "immagine di repertorio (neon)" },
    { "senti la musica", "slogan da club (senti la musica)" }, { "senti il ritmo", "slogan da club (senti il ritmo)" }, { "pista da ballo", "parola da club (pista da ballo)" },
    { "il dj", "parola da club (il DJ)" }, { "la festa", "parola da club (la festa)" }, { "perdi il controllo", "slogan da club (perdi il controllo)" },
    { "siamo una cosa sola", "slogan da club (siamo una cosa sola)" }, { "lasciati andare", "slogan da club (lasciati andare)" },
};
const TellPhrase tellsEs[] = {
    { "no es solo ", "la frase hecha 'no es solo X'" }, { "no solo ", "la frase hecha 'no solo X sino Y'" },
    { "sinfon", "palabra de repertorio (sinfon\xC3\xAD""a)" }, { "danza de", "imagen de repertorio (danza de)" }, { "abraza", "palabra de repertorio (abraza)" },
    { "destino", "palabra de repertorio (destino)" }, { "eternidad", "palabra de repertorio (eternidad)" }, { "infinito", "palabra de repertorio (infinito)" },
    { "susurros", "imagen de repertorio (susurros)" }, { "ecos de", "imagen de repertorio (ecos de)" }, { "en el coraz\xC3\xB3n de", "frase hecha (en el coraz\xC3\xB3n de)" },
    { "ne\xC3\xB3n", "imagen de repertorio (ne\xC3\xB3n)" }, { "siente la m\xC3\xBAsica", "lema de club (siente la m\xC3\xBAsica)" }, { "siente el ritmo", "lema de club (siente el ritmo)" },
    { "pista de baile", "palabra de club (pista de baile)" }, { "el dj", "palabra de club (el DJ)" }, { "la fiesta", "palabra de club (la fiesta)" },
    { "pierde el control", "lema de club (pierde el control)" }, { "somos uno", "lema de club (somos uno)" },
};
const TellPhrase tellsPt[] = {
    { "n\xC3\xA3o \xC3\xA9 s\xC3\xB3 ", "a frase feita 'n\xC3\xA3o \xC3\xA9 s\xC3\xB3 X'" }, { "n\xC3\xA3o s\xC3\xB3 ", "a frase feita 'n\xC3\xA3o s\xC3\xB3 X mas Y'" },
    { "sinfonia", "palavra de repert\xC3\xB3rio (sinfonia)" }, { "dan\xC3\xA7""a de", "imagem de repert\xC3\xB3rio (dan\xC3\xA7""a de)" }, { "abra\xC3\xA7""a", "palavra de repert\xC3\xB3rio (abra\xC3\xA7""a)" },
    { "destino", "palavra de repert\xC3\xB3rio (destino)" }, { "eternidade", "palavra de repert\xC3\xB3rio (eternidade)" }, { "infinito", "palavra de repert\xC3\xB3rio (infinito)" },
    { "sussurros", "imagem de repert\xC3\xB3rio (sussurros)" }, { "ecos de", "imagem de repert\xC3\xB3rio (ecos de)" }, { "no cora\xC3\xA7\xC3\xA3o de", "frase feita (no cora\xC3\xA7\xC3\xA3o de)" },
    { "neon", "imagem de repert\xC3\xB3rio (neon)" }, { "sinta a m\xC3\xBAsica", "lema de clube (sinta a m\xC3\xBAsica)" }, { "sente a m\xC3\xBAsica", "lema de clube (sente a m\xC3\xBAsica)" },
    { "sinta o ritmo", "lema de clube (sinta o ritmo)" }, { "pista de dan\xC3\xA7""a", "palavra de clube (pista de dan\xC3\xA7""a)" }, { "o dj", "palavra de clube (o DJ)" },
    { "a festa", "palavra de clube (a festa)" }, { "perde o controle", "lema de clube (perde o controle)" }, { "somos um", "lema de clube (somos um)" },
};
const TellPhrase tellsFr[] = {
    { "pas seulement ", "la tournure 'pas seulement X'" }, { "n'est pas juste ", "la tournure 'ce n'est pas juste X'" },
    { "symphonie", "mot de r\xC3\xA9pertoire (symphonie)" }, { "danse de", "image de r\xC3\xA9pertoire (danse de)" }, { "embrasse", "mot de r\xC3\xA9pertoire (embrasse)" },
    { "destin", "mot de r\xC3\xA9pertoire (destin)" }, { "\xC3\xA9ternit", "mot de r\xC3\xA9pertoire (\xC3\xA9ternit\xC3\xA9)" }, { "infini", "mot de r\xC3\xA9pertoire (infini)" },
    { "murmures", "image de r\xC3\xA9pertoire (murmures)" }, { "\xC3\xA9""chos de", "image de r\xC3\xA9pertoire (\xC3\xA9""chos de)" }, { "au c\xC5\x93ur de", "tournure toute faite (au c\xC5\x93ur de)" },
    { "n\xC3\xA9on", "image de r\xC3\xA9pertoire (n\xC3\xA9on)" }, { "sens la musique", "slogan de club (sens la musique)" }, { "sens le rythme", "slogan de club (sens le rythme)" },
    { "piste de danse", "mot de club (piste de danse)" }, { "le dj", "mot de club (le DJ)" }, { "la f\xC3\xAAte", "mot de club (la f\xC3\xAAte)" },
    { "perds le contr\xC3\xB4le", "slogan de club (perds le contr\xC3\xB4le)" }, { "nous sommes un", "slogan de club (nous sommes un)" },
};

// rap, in inglese: le frasi fatte del genere (quelle che la scuola di Tribe, Dilla e DOOM non usa)
const TellPhrase tellsRapEn[] = {
    { "time flies", "a stock phrase (time flies)" }, { "lost in space", "a stock phrase (lost in space)" },
    { "keep it real", "a stock phrase (keep it real)" }, { "keeping it real", "a stock phrase (keeping it real)" },
    { "knowledge is power", "a stock phrase (knowledge is power)" }, { "back in the day", "a stock phrase (back in the day)" },
    { "mic check", "rap about rapping (mic check)" }, { "on the mic", "rap about rapping (on the mic)" }, { "in the booth", "rap about rapping (in the booth)" },
    { "the grind", "a stock word (the grind)" }, { "hustle", "a stock word (hustle)" }, { "haters", "a stock word (haters)" },
    { "stay true", "a stock phrase (stay true)" }, { "rise and shine", "a stock phrase (rise and shine)" },
    { "sky is the limit", "a stock phrase (the sky is the limit)" }, { "sky's the limit", "a stock phrase (the sky's the limit)" },
    { "dreams come true", "a stock phrase (dreams come true)" }, { "the universe", "a big empty word (the universe)" },
    { "the cosmos", "a big empty word (the cosmos)" }, { "infinity", "a big empty word (infinity)" }, { "the journey", "a big empty word (the journey)" },
    { "rent is due", "a flat fact with nothing behind it (the rent is due)" },
};

int wordsIn (const juce::String& s)
{
    juce::StringArray t; t.addTokens (s, " \t", ""); t.removeEmptyStrings();
    return t.size();
}

/** la frase c'è come parola intera (o inizio di parola)? "party" non deve scattare su "departy", "neon" non su "neonato" */
bool hasPhrase (const juce::String& line, const juce::String& phrase)
{
    int from = 0;
    for (;;)
    {
        const int at = line.indexOf (from, phrase);
        if (at < 0) return false;
        const bool startOk = at == 0 || ! juce::CharacterFunctions::isLetter (line[at - 1]);
        const int end = at + phrase.length();
        const bool endsOnLetter = juce::CharacterFunctions::isLetter (phrase.getLastCharacter());
        // la fine: se la frase finisce con una lettera, dopo può esserci solo una s, una e, o una desinenza corta
        bool endOk = true;
        if (endsOnLetter && end < line.length() && juce::CharacterFunctions::isLetter (line[end]))
        {
            int tail = 0; while (end + tail < line.length() && juce::CharacterFunctions::isLetter (line[end + tail])) ++tail;
            endOk = tail <= 3;                                        // unfold-s, unfold-ing, embrace-d; non "neon-ato"
        }
        if (startOk && endOk) return true;
        from = at + 1;
    }
}
}

std::vector<Writer::Tell> Writer::tells (const juce::String& textIn, int language, const juce::String& allowIn, bool metered,
                                         const juce::String& family)
{
    std::vector<Tell> out;
    const auto allow = allowIn.toLowerCase();
    const bool rap = family == "RAP";                       // nel rap similitudini, elenchi e righe pari sono mestiere, non un difetto
    juce::StringArray raw; raw.addLines (mainPart (textIn));
    juce::StringArray lines;                               // senza tag, senza A:/B:, senza segni davanti
    for (auto l : raw)
    {
        l = l.trim();
        if (l.isEmpty()) continue;
        juce::String clean; int depth = 0;
        for (auto p = l.getCharPointer(); ! p.isEmpty(); ++p)
        {
            if (*p == '[') { ++depth; continue; }
            if (*p == ']') { depth = juce::jmax (0, depth - 1); continue; }
            if (depth == 0) clean << juce::String::charToString (*p);
        }
        clean = clean.trim();
        if (clean.startsWithChar ('~')) clean = clean.substring (1).trim();
        if (clean.startsWithIgnoreCase ("A:") || clean.startsWithIgnoreCase ("B:")) clean = clean.substring (2).trim();
        lines.add (clean);
    }
    auto add = [&out] (int line, const juce::String& why)
    {
        for (auto& t : out) if (t.line == line) return;                // una ragione per riga basta
        out.push_back ({ line, why });
    };

    const TellPhrase* table = tellsEn; int n = (int) (sizeof (tellsEn) / sizeof (tellsEn[0]));
    if (language == 5)      { table = tellsIt; n = (int) (sizeof (tellsIt) / sizeof (tellsIt[0])); }
    else if (language == 6) { table = tellsEs; n = (int) (sizeof (tellsEs) / sizeof (tellsEs[0])); }
    else if (language == 2) { table = tellsPt; n = (int) (sizeof (tellsPt) / sizeof (tellsPt[0])); }
    else if (language == 7) { table = tellsFr; n = (int) (sizeof (tellsFr) / sizeof (tellsFr[0])); }
    else if (language == 3 || language == 4) n = 0;                    // giapponese e cinese: solo i controlli di forma

    int similes = 0, frames = 0;
    for (int i = 0; i < lines.size(); ++i)
    {
        const auto low = lines[i].toLowerCase();
        if (isExemplarLine (lines[i])) add (i + 1, "copied from the examples: they only show the level, write your own line");
        for (int k = 0; k < n; ++k)
        {
            const auto ph = juce::String::fromUTF8 (table[k].text);
            if (hasPhrase (low, ph.trim()) && ! allow.contains (ph.trim())) { add (i + 1, juce::String::fromUTF8 (table[k].why)); break; }
        }
        if (rap && (language == 0 || language == 1))
            for (auto& t : tellsRapEn)
                if (hasPhrase (low, t.text) && ! allow.contains (t.text)) { add (i + 1, t.why); break; }
        // una lineetta o un punto e virgola in mezzo alla riga
        if (low.containsChar (0x2014) || low.containsChar (0x2013) || low.contains (" - ") || low.containsChar (';'))
            add (i + 1, "a dash or a semicolon in the middle of the line: nobody talks like that");
        if (language == 0 || language == 1)
        {
            // "not X, but Y" / "It's not X. It's Y."
            // (nel rap "it ain't X, it's Y" è un modo di dire del genere: passa una volta, dalla seconda è un vizio)
            const int notAt = low.indexOf ("not "), butAt = low.indexOf (", but ");
            if (notAt >= 0 && butAt > notAt && (! rap || ++frames > 1)) add (i + 1, "the frame 'not X, but Y'");
            if ((low.contains ("isn't ") || low.contains ("is not ") || low.contains ("ain't ")) && (low.contains (". it's ") || low.contains (", it's ") || low.contains (". it is "))
                && (! rap || ++frames > 1))
                add (i + 1, "the frame 'it isn't X, it's Y'");
            // elenco di tre: "a, b, and c" / "a, b and c"
            {
                const int c1 = low.indexOfChar (','), c2 = c1 >= 0 ? low.indexOfChar (c1 + 1, ',') : -1;
                const int andAt = c1 >= 0 ? low.indexOf (c1, " and ") : -1;
                if (! rap && c1 >= 0 && andAt > c1 && (c2 > c1 || andAt - c1 < 24) && wordsIn (low.substring (0, c1)) <= 3 && wordsIn (low.substring (andAt + 5)) <= 3)
                    add (i + 1, "a list of three");
            }
            if (! rap && (hasPhrase (low, "like a") || hasPhrase (low, "like an") || hasPhrase (low, "as if"))) { if (++similes > 1) add (i + 1, "a second simile: one in the whole script is the limit"); }
            // l'ultima riga che tira le somme
            if (i == lines.size() - 1 && lines.size() >= 3
                && (low.startsWith ("and that's ") || low.startsWith ("and that is ") || low.startsWith ("in the end") || low.startsWith ("after all")
                    || low.startsWith ("because in the end") || low.startsWith ("and maybe that") || low.startsWith ("that's all ") || low.startsWith ("that is all ")))
                add (i + 1, "a last line that sums everything up");
            // nomi astratti in fila
            {
                int abstracts = 0;
                for (auto* w : { "love", "soul", "dream", "dreams", "energy", "freedom", "spirit", "passion", "desire", "hope", "darkness", "light", "truth", "pain" })
                    if (hasPhrase (low, w) && ! allow.contains (w)) ++abstracts;
                if (abstracts >= 3) add (i + 1, "abstract nouns in a row instead of things");
            }
        }
    }
    // righe tutte lunghe uguali (non in metrica: lì le lunghezze le decide la musica)
    if (! metered && ! rap && lines.size() >= 4 && language != 3 && language != 4)
    {
        int lo = 1000, hi = 0;
        for (auto& l : lines) { const int w = wordsIn (l); lo = juce::jmin (lo, w); hi = juce::jmax (hi, w); }
        if (hi - lo <= 1 && hi >= 4)
        {
            // si chiede di accorciarne una: la più lunga che non ha già un altro difetto
            int pick = -1, best = 0;
            for (int i = 1; i < lines.size(); ++i)
            {
                bool taken = false; for (auto& t : out) taken = taken || t.line == i + 1;
                if (! taken && wordsIn (lines[i]) >= best) { best = wordsIn (lines[i]); pick = i; }
            }
            if (pick >= 0) add (pick + 1, "every line has the same length: make this one much shorter (two or three words)");
        }
    }
    return out;
}

juce::String Writer::tidy (const juce::String& raw)
{
    juce::StringArray in, out;
    in.addLines (raw.replace ("```", ""));
    for (auto l : in)
    {
        l = l.trim();
        if (l.isEmpty() || l.startsWithChar ('#')) continue;
        if (l.length() >= 3 && l.containsOnly ("-")) { if (! out.contains ("---") && ! out.isEmpty()) out.add ("---"); continue; }      // sotto: le righe di ricambio
        while (l.startsWithChar ('*') || l.startsWithChar ('-') || l.startsWithChar ('>')) l = l.substring (1).trim();
        l = l.replace ("**", "").replace ("*", "");
        if (l.length() > 1 && (l.startsWithChar ('"') || l.startsWith (juce::String::fromUTF8 ("\xe2\x80\x9c")))) l = l.substring (1);
        if (l.length() > 1 && (l.endsWithChar ('"') || l.endsWith (juce::String::fromUTF8 ("\xe2\x80\x9d")))) l = l.dropLastCharacters (1);
        l = l.replace ("!", ".");
        if (l.isNotEmpty()) out.add (l);
    }
    return out.joinIntoString ("\n");
}

juce::String Writer::exemplars (const WriterRequest& rq)
{
    const char* const* pool = spokenLevel; int n = (int) (sizeof (spokenLevel) / sizeof (spokenLevel[0]));
    juce::String head = "THE LEVEL. Three short examples written for other tracks. They show the grain (a plain sentence with a thought under "
                        "it) and nothing else: never reuse their words or their images.";
    if (rq.family == "RAP")
    {
        pool = rapLevel; n = (int) (sizeof (rapLevel) / sizeof (rapLevel[0]));
        head = "THE LEVEL. Three short examples written for other tracks. They show the grain (plain talk with a thought in it, rhymes "
               "that fall easily) and nothing else: never reuse their subjects or their words, and do not copy their line lengths.";
    }
    else if (rq.family == "SUNG")
    {
        pool = sungLevel; n = (int) (sizeof (sungLevel) / sizeof (sungLevel[0]));
        head = "THE LEVEL. Three hooks written for other tracks. They show the grain (a few plain words, something one person says to "
               "another, a story behind it) and nothing else: never reuse their words or their images.";
    }
    else if (rq.family == "DUB") { pool = dubLevel; n = (int) (sizeof (dubLevel) / sizeof (dubLevel[0])); }
    if (rq.language > 0) head << " They are in English only to show the level.";

    // mai un esempio che contiene una delle parole date: finirebbe copiato
    juce::StringArray given; given.addTokens (rq.word.toLowerCase(), " \t,;/&+", ""); given.removeEmptyStrings();
    for (auto* small : { "and", "the", "for", "with", "not", "but", "you", "your", "con", "per", "una", "che", "non", "les", "des", "los", "las", "une" }) given.removeString (small);
    juce::Random r (rq.seed ^ (juce::int64) 0x5DEECE66DLL);
    std::vector<int> order; for (int i = 0; i < n; ++i) order.push_back (i);
    for (int i = n - 1; i > 0; --i) std::swap (order[(size_t) i], order[(size_t) r.nextInt (i + 1)]);
    juce::StringArray picked;
    if (rq.duo)                                                             // con due voci l'esempio a due voci va per primo
        for (int i = 0; i < n; ++i) if (juce::String::fromUTF8 (pool[i]).startsWith ("A:")) { picked.add (juce::String::fromUTF8 (pool[i])); break; }
    for (int idx : order)
    {
        const auto ex = juce::String::fromUTF8 (pool[idx]);
        const auto low = ex.toLowerCase();
        bool clash = false;
        for (auto& g : given) clash = clash || (g.length() >= 3 && hasPhrase (low, g));
        if (clash) continue;
        if (ex.startsWith ("A:") && ! rq.duo) continue;                    // l'esempio a due voci solo se la voce B è accesa
        if (picked.contains (ex)) continue;
        picked.add (ex);
        if (picked.size() >= 3) break;
    }
    if (picked.isEmpty()) return {};
    return "\n" + head + "\n\n" + picked.joinIntoString ("\n\n") + "\n";
}
}
