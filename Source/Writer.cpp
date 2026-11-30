#include "Writer.h"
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
}

//======================================================================================
juce::StringArray Writer::styleNames()   { juce::StringArray a; for (auto& s : styles()) a.add (s.name); return a; }
juce::StringArray Writer::moodNames()    { juce::StringArray a; for (auto& m : moods) a.add (m.name); return a; }
juce::StringArray Writer::lengthNames()  { return { "LINE", "VERSE", "SPEECH" }; }
juce::String Writer::styleHint (int i)   { return styles()[(size_t) juce::jlimit (0, (int) styles().size() - 1, i)].hint; }
bool Writer::isDialogue (int i)          { return juce::jlimit (0, (int) styles().size() - 1, i) == (int) styles().size() - 1; }
float Writer::moodIntensity (int m)      { return moods[juce::jlimit (0, numMoods - 1, m)].intensity; }

juce::String Writer::write (const WriterRequest& rq)
{
    juce::Random r (rq.seed);
    auto word = rq.word.trim();
    if (word.isEmpty()) word = defaultWords[r.nextInt ((int) (sizeof (defaultWords) / sizeof (defaultWords[0])))];
    const auto& mood = moods[juce::jlimit (0, numMoods - 1, rq.mood)];
    const int styleIdx = juce::jlimit (0, (int) styles().size() - 1, rq.style);
    const int length = juce::jlimit (0, 2, rq.length);

    juce::StringArray lines;

    if (isDialogue (styleIdx))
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
        "- Plain, concrete, physical images. Dry, unhurried, sure of itself. A little wit is welcome.\n"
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
        "with 'A: ' or 'B: '.");
}

juce::String Writer::aiUserPrompt (const WriterRequest& rq, bool forFlow, const juce::String& patternName)
{
    const int styleIdx = juce::jlimit (0, (int) styles().size() - 1, rq.style);
    const auto& st = styles()[(size_t) styleIdx];
    const auto& mood = moods[juce::jlimit (0, numMoods - 1, rq.mood)];
    static const char* const len[] = { "ONE line only (a single sentence or two very short ones).",
                                       "A verse: 4 lines.", "A speech: 8 to 10 lines." };
    juce::String p;
    p << "Word: " << (rq.word.trim().isEmpty() ? juce::String ("(choose one yourself)") : rq.word.trim()) << "\n";
    p << "Form: " << st.name << " (" << st.hint << ")\n";
    p << "Delivery: " << mood.name << ", open with the tag " << mood.start << "\n";
    p << "Length: " << len[juce::jlimit (0, 2, rq.length)] << "\n";
    if (forFlow)
        p << "The words will be dropped one by one on a rhythmic grid (pattern: " << patternName << "). Prefer short, "
             "hard words of one or two syllables, and lines of 4 to 8 words, so each word can sit on its own step.\n";
    if (isDialogue (styleIdx))
        p << "Two speakers, A and B. Short questions, shorter answers.\n";
    return p;
}

juce::String Writer::tidy (const juce::String& raw)
{
    juce::StringArray in, out;
    in.addLines (raw.replace ("```", ""));
    for (auto l : in)
    {
        l = l.trim();
        if (l.isEmpty() || l.startsWithChar ('#')) continue;
        while (l.startsWithChar ('*') || l.startsWithChar ('-') || l.startsWithChar ('>')) l = l.substring (1).trim();
        l = l.replace ("**", "").replace ("*", "");
        if (l.length() > 1 && (l.startsWithChar ('"') || l.startsWith (juce::String::fromUTF8 ("\xe2\x80\x9c")))) l = l.substring (1);
        if (l.length() > 1 && (l.endsWithChar ('"') || l.endsWith (juce::String::fromUTF8 ("\xe2\x80\x9d")))) l = l.dropLastCharacters (1);
        l = l.replace ("!", ".");
        if (l.isNotEmpty()) out.add (l);
    }
    return out.joinIntoString ("\n");
}
}
