#include "Styles.h"
#include "VoiceTypes.h"
#include <vector>

namespace ttm
{
namespace
{
// Ogni profilo: i comandi (dall'Atlante, capitolo dei profili) e il registro per chi scrive.
// I nomi fra parentesi in fondo a ogni "brief" sono bussole di tono: mai da citare, mai da parafrasare.
const StyleProfile table[] = {
    //------------------------------------------------------------------------------ PARLATO
    { "P1", "COLD TALK", "SPOKEN", "flat and close, a dry line and then a bar of nothing",
      "COLD TALK", 0, 0.0f, 1.0f, 0.30f, 0.20f, 0.0f, 0.20f,
      false, false, "", 0.3f, false, false, 0, 0.0f,
      "TAPE", "DEADPAN", 0.15f,
      "CONFESSION", false,
      "Somebody talking flat and close to the microphone, as if answering a question nobody asked. Detached, dry, faintly "
      "amused; the voice never rises and never explains itself. Subjects: small exact things seen from a distance, a room, "
      "a habit, something somebody said, an instruction given twice. Short unfinished statements of 2 to 6 words; one of "
      "them comes back unchanged. No image that needs decoding, no emotion named: a flat fact said calmly is stronger than "
      "a metaphor. (Tone anchors: Rework, the spoken records of Miss Kittin.)",
      "Voices: flat, close, a slight accent.",
      "Mm.|Anyway.|Right.|So.|Okay.|No.",
      "COOL & DRY|HYPNOTIC|INTIMATE|WHISPER|TIRED|CALM",
      "calm//|deep/male/|soft/female/|whisper//" },

    { "P2", "PREACHER", "SPOKEN", "the voice that holds the room: a line, a silence, an answer",
      "PREACHER", 0, 0.0f, 1.0f, 0.40f, 0.45f, 0.0f, 0.30f,
      false, false, "", 0.3f, false, false, 0, 0.0f,
      "CHURCH", "BUILDING", 0.75f,
      "SERMON", false,
      "The voice that holds the room: preacher, host, poet at a microphone. It speaks to 'you' and 'we', testifies, asks "
      "and answers its own questions, and comes back to one plain line like a refrain. It talks about an ordinary "
      "life in ordinary nouns, but every line is aimed at a point the room can feel coming; conviction without shouting "
      "on the page. Lines of 4 to 9 words that can each loop alone; build by repeating a line with one word changed. No hallelujah cliches, no sermon "
      "about house music, the DJ or the floor. (Tone anchors: the spoken tradition of Chicago and New Jersey house, "
      "Ursula Rucker.)",
      "Voices: preacher, deacon, poet.",
      "Yes.|Say it.|Listen.|Mm-hm.|That's right.|Come on.",
      "THE PREACHER|PASTOR|SERMON|OLD REVEREND|CHURCH MOTHER|POET",
      "deep/male/|authoritative/male/|warm/female/|/male/old" },

    { "P3", "LAZY FLOW", "SPOKEN", "low and late, half talked and half rapped, never in a hurry",
      "LAZY FLOW", 0, 0.10f, 1.0f, 0.35f, 0.55f, 18.0f, 0.35f,
      true, true, "MINOR PENTA", 0.35f, false, false, 0, 0.0f,
      "TAPE", "LOW & SLOW", 0.40f,
      "STREET", false,
      "Somebody talking low over the beat, half rapping, never in a hurry: late at night, in a car or walking home, "
      "observant and a little vain, funny without telling jokes. First person, present tense. Runs of short everyday "
      "words, then a gap; lines start late and trail off; now and then one exact detail that tells you who he is (what "
      "he wears, where he is parked, what time it is and why he is still up). A loose echo of sounds inside the lines instead of end rhymes. No "
      "boasting cliches, no slang that dates. (Tone anchors: Galcher Lustwerk, Channel Tres, Park Hye Jin.)",
      "Voices: low, young, relaxed, not trying.",
      "Yeah.|Uh.|Right.|Mm.|Okay.|Say less.",
      "LAID BACK|COOL|DEEP|STREETWISE|YOUNG & SHARP|HIP HOP  M",
      "deep/male/|/male/young|calm/male/|confident//" },

    { "P4", "MURMUR", "SPOKEN", "a voice found on a tape: overheard, warm, a little worn",
      "NATURAL 1/8", 1, 0.0f, 1.0f, 0.25f, 0.50f, 10.0f, 0.30f,
      false, false, "", 0.3f, false, false, 0, 0.0f,
      "AM RADIO", "TIRED", 0.50f,
      "MEMORY", false,
      "A voice found on a tape: someone talking near a microphone who does not know it will end up on a record. Pieces of "
      "a conversation, a phone message, a radio host between two songs, somebody remembering a night. Sentences left "
      "unfinished, a nameless 'she said', a filler that comes back ('you know', 'I mean'), a laugh written only as a "
      "tag. It must feel overheard, warm and slightly worn. Nothing poetic on purpose. (Tone anchors: the talk on "
      "Moodymann and Omar-S records, Norma Jean Bell.)",
      "Voices: older, warm, a little rough.",
      "You know.|Mm.|Ha.|I mean.|Yeah.|Alright.",
      "NIGHT HOST|WEATHERED|NOSTALGIC|GRAVEL|SMOKY|DETROIT",
      "/male/old|warm/male/|raspy//|calm/female/" },

    //------------------------------------------------------------------------------ CANTATO
    { "C1", "HOOK", "SUNG", "one short sung line you can hum, with a third above",
      "HOOK", 2, 0.0f, 1.0f, 0.30f, 0.60f, 0.0f, 0.25f,
      true, true, "MINOR PENTA", 0.85f, true, true, 1, 0.45f,
      "TAPE", "WARM", 0.50f,
      "CHANT", false,
      "A sung hook for a house record that somebody could hum after one listen, without being cheesy. One clear feeling "
      "said in plain talk from one person to another: an invitation, a small promise, something noticed about someone. "
      "Very short lines (the pattern says how many syllables), mostly words of one syllable, open vowels on the long "
      "notes; the title phrase comes back at least twice, unchanged. No slogan built on love, higher, free or tonight: take an unexpected everyday word and "
      "make that the hook, and let it mean something, the kind of sentence a person says at a turning point. (Tone anchors: ANOTR, Jayda G.)",
      "Voices: clear, young, bright, able to hold a vowel.",
      "Oh.|Yeah.|Ooh.|Hey.|Mm.|Again.",
      "SOUL SISTER|AFRICAN AMERICAN  F|WARM|VELVET|YOUNG & SHARP|MELLOW",
      "/female/young|warm/female/|soft/female/|/male/young" },

    { "C2", "SOUL", "SUNG", "a soul voice testifying over deep chords, third and fifth behind it",
      "MANTRA", 2, 0.0f, 1.0f, 0.30f, 0.70f, 8.0f, 0.35f,
      true, true, "MINOR PENTA", 0.70f, true, false, 3, 0.40f,
      "CHURCH", "WARM", 0.60f,
      "CONFESSION", false,
      "A soul singer testifying over deep house chords: devotion, longing, gratitude, a doubt that was overcome. First "
      "person, sung to one 'you'. Something particular happened to this singer and the song is what is left of it: a "
      "listener should be able to guess the story from one line. Long held vowels, short lines of 3 to 7 words, a call "
      "and its answer, and one line that works as a mantra because it means more each time it comes back. Church words "
      "and body words are welcome when they do work, never as a list. Warm, unhurried, grown-up; never sugary, never a "
      "slogan about freedom or love in general. (Tone anchors: Ron Trent, Chez Damier, Robert Owens, Larry Heard, Peven Everett, Kim English.)",
      "Voices: soul or gospel, full-bodied. AD-LIB adds the answers.",
      "Oh.|Yeah.|Mm-hm.|Lord.|Yes.|Ooh.",
      "SOUL MAN|SOUL SISTER|BARITONE|CHURCH MOTHER|DEEP|VELVET",
      "deep/male/|warm/male/|warm/female/|soft/female/" },

    { "C3", "FUNK", "SUNG", "pushed, playful, sung-talked: an octave under it and a falsetto over it",
      "FUNK PUSH", 2, 0.20f, 0.85f, 0.45f, 0.35f, 6.0f, 0.40f,
      true, true, "BLUES", 0.55f, false, true, 6, 0.40f,
      "DUSTY 12\"", "URGENT", 0.80f,
      "STREET", false,
      "A funk vocal: playful, rhythmic, a bit dirty, half sung and half talked, with attitude. The words are percussion: "
      "short syllables, hard consonants, a grunt written as a tag. Subject: the body, wanting something, getting ready, "
      "talking back to someone. Short lines pushed ahead of the beat (the pattern says how many syllables), and every "
      "second line is the answer, to be shouted or sung in falsetto. Humour is welcome, cuteness is not. No stock phrase about getting down or "
      "getting funky. (Tone anchors: Seven Davis Jr., Romanthony, Georgia Anne Muldrow.)",
      "Voices: raspy and playful. Voice B ON for the answers.",
      "Uh.|Ow.|Hey.|Come on.|Ha.|Yeah.",
      "RASPY|ROUGH|SASSY|HYPE MC|GRITTY|GROWL",
      "raspy//|energetic/male/|confident/female/|/male/young" },

    { "C4", "BREATH", "SUNG", "a breathy voice in small pieces that melt into each other",
      "DOTTED", 2, 0.0f, 0.80f, 0.20f, 0.85f, 0.0f, 0.30f,
      true, true, "MINOR PENTA", 0.30f, false, false, 0, 0.0f,
      "NIGHT BUS", "WHISPER", 0.40f,
      "SPOKEN WORD", false,
      "A breathy, intimate voice that will be cut into small pieces and repeated: half-words, a single syllable, a phrase "
      "started and dropped. Write short soft fragments full of vowels and soft consonants (m, n, l, s, h), 1 to 4 words a "
      "line; the same fragment may return three times. Tender and slightly strange, like someone talking in their sleep. "
      "No full sentence that explains anything. (Tone anchors: Luomo's Vocalcity, Dani Siciliano.)",
      "Voices: breathy, soft, close.",
      "Ah.|Mm.|Oh.|So.|Hah.|Shh.",
      "BREATHY|WHISPER|INTIMATE|SENSUAL|HYPNOTIC|MELANCHOLIC",
      "soft/female/|whisper//|calm/female/|/female/young" },

    //------------------------------------------------------------------------------ DUB
    { "D1", "DUB VOICE", "DUB", "the sound-system voice: chanted on the off-beat, in a long echo",
      "ONE DROP", 0, 0.0f, 1.0f, 0.35f, 0.50f, 14.0f, 0.35f,
      true, true, "MINOR PENTA", 0.55f, true, false, 0, 0.0f,
      "DUB PLATE", "LOW & SLOW", 0.45f,
      "SERMON", false,
      "The sound-system voice over a dub rhythm: half chanted, half spoken, devotional or a warning. It speaks to the "
      "listener directly: a proverb of its own making, a blessing, patience used as a weapon. The images of roots music "
      "(water, fire, the road, the morning) only where a line needs one, never strung together. Short lines that ride the off-beat and "
      "repeat with a small change; the first beat of the bar stays empty. Plain dignity: no caricature, no stacked Rasta "
      "cliches, no line borrowed from a record. If the language asked is Jamaican, write real Patwa the way it is "
      "written today. (Tone anchors: Paul St. Hilaire with Rhythm & Sound, Linton Kwesi Johnson.)",
      "Voices: Jamaican, with language PATOIS. Try DUB in the FLOW strip.",
      "Yes.|Seen.|Hear me.|Well.|Easy.|Mm.",
      "JAMAICAN  M|PATOIS|JAMAICAN  F|CARIBBEAN|THE ELDER|DEEP BASS",
      "deep/male/|/male/old|calm/male/|warm/female/" },

    { "D2", "ONE WORD", "DUB", "almost nothing: one word, far away, turning in the echo",
      "THE ONE", 0, 0.0f, 2.0f, 0.20f, 0.30f, 0.0f, 0.20f,
      false, false, "", 0.3f, false, false, 0, 0.0f,
      "NIGHT BUS", "DEADPAN", 0.20f,
      "ANNOUNCER", false,
      "Almost nothing: one word, or one phrase of two or three words, far away, made to be repeated in an echo until it "
      "changes meaning. Weather, distance, water, concrete, a signal, the name of a place nobody knows. Put the main word "
      "or phrase alone on the first line, then at most two more lines that are variations of it. No full sentence, no "
      "verb if you can avoid it. (Tone anchors: the distant voices of dub techno.)",
      "Voices: deep and calm, any language. LINE is the right length.",
      "Ah.|Mm.|Oh.|Again.|Far.|Slow.",
      "DEEP BASS|CALM|ANNOUNCER|HYPNOTIC|COLD MACHINE|DOCUMENTARY",
      "deep/male/|calm//|whisper//|/male/old" },

    //------------------------------------------------------------------------------ RAP
    { "R1", "JAZZ RAP", "RAP", "thoughtful conversational rap, one line to a bar, a little late",
      "RAP BARS", 0, 0.18f, 1.0f, 0.30f, 0.45f, 22.0f, 0.40f,
      true, false, "", 0.3f, true, true, 0, 0.0f,
      "SP-12", "WARM", 0.55f,
      "STREET", true,
      "Conversational underground rap over a dusty jazz loop: relaxed, warm, clever, an MC thinking out loud among "
      "friends. He is street-level and well-read at once: he notices what others walk past and says what it means in a "
      "way that sounds like a joke until it lands. Two voices may trade bars (A: and B:). Subjects: what the block has "
      "taught him, time and money, family, records, the city changing, the sky over the corner. Humour and self-irony; "
      "no bragging about money or violence, no sermon. (Tone anchors: A Tribe Called Quest and Q-Tip, Slum Village and "
      "J Dilla, Common, Mos Def, Talib Kweli, Bahamadia.)",
      "Voices: hip hop, warm, conversational. Voice B ON = a second MC.",
      "Yeah.|Uh.|Check it.|Word.|Right.|Come on.",
      "HIP HOP  M|RAPPER|LAID BACK|EAST COAST|BROOKLYN|HIP HOP  F|COOL|CORNER PHILOSOPHER",
      "/male/young|confident/male/|deep/male/|confident/female/" },

    { "R2", "RHYME CHAIN", "RAP", "dense deadpan rap: the rhymes interlock and spill over the bar",
      "RAP BARS", 0, 0.10f, 1.0f, 0.30f, 0.40f, 26.0f, 0.35f,
      true, false, "", 0.3f, true, true, 0, 0.0f,
      "DUSTY 12\"", "LOW & SLOW", 0.30f,
      "STREET", true,
      "Dense, deadpan, abstract rap: the rhymes interlock across the bar and spill over into the next one, the delivery "
      "is low and unbothered, the mind behind it is strange and exact. Build each couplet on one vowel pattern of two or "
      "three syllables and land it at least three times: inside the bar, at its end, and at the start of the next one. "
      "Odd concrete nouns (kitchen things, cartoons, tools, food, science) used to say something true about people; dry "
      "punchlines, an outsider's humour, a sudden cosmic or southern turn of imagination. No stock flexing. Write the "
      "lines at the long end of the range. (Tone anchors: MF DOOM, OutKast, Jean Grae.)",
      "Voices: hip hop, low, gravelly, deadpan.",
      "Uh.|Yeah.|Hm.|Right.|Ha.|Next.",
      "HIP HOP  M|RAPPER|GRAVEL|DEEP|COOL & DRY|VILLAIN|WEST COAST|ATLANTA",
      "deep/male/|raspy/male/|calm/male/|confident//" },
};
const int tableCount = (int) (sizeof (table) / sizeof (table[0]));

// esclamazioni nelle altre lingue (valgono per tutti i profili), nell'ordine delle lingue dello scrittore
const char* const adlibsByLanguage[] = {
    "",
    "Yes.|Seen.|Hear mi.|Easy.|Mm.|Come now.",
    "\xC3\x89.|Vai.|Isso.|\xC3\x93.|Hm.|Olha.",
    "\xE3\x81\x86\xE3\x82\x93\xE3\x80\x82|\xE3\x81\x9D\xE3\x81\x86\xE3\x80\x82|\xE3\x81\xAD\xE3\x81\x88\xE3\x80\x82|\xE3\x81\x82\xE3\x81\x82\xE3\x80\x82|\xE3\x81\xAF\xE3\x81\x84\xE3\x80\x82|\xE3\x81\xBB\xE3\x82\x89\xE3\x80\x82",
    "\xE5\x97\xAF\xE3\x80\x82|\xE5\xAF\xB9\xE3\x80\x82|\xE6\x9D\xA5\xE3\x80\x82|\xE5\x95\x8A\xE3\x80\x82|\xE5\xA5\xBD\xE3\x80\x82|\xE5\x90\xAC\xE3\x80\x82",
    "S\xC3\xAC.|Dai.|Ecco.|Mm.|Senti.|Vai.",
    "S\xC3\xAD.|Dale.|Eso.|Mm.|Oye.|Mira.",
    "Ouais.|Allez.|Voil\xC3\xA0.|Mm.|\xC3\x89""coute.|Tiens.",
};
}

namespace styles
{
int count()                              { return tableCount; }
const StyleProfile& get (int i)          { return table[juce::jlimit (0, tableCount - 1, i)]; }

juce::StringArray menuNames()
{
    juce::StringArray a { "STYLE OFF", "AUTO" };
    for (auto& p : table) a.add (juce::String (p.code) + "  " + p.name);
    return a;
}

int indexOfCode (const juce::String& code)
{
    const auto c = code.trim().toUpperCase();
    for (int i = 0; i < tableCount; ++i) if (c == table[i].code) return i;
    return -1;
}

juce::String caution (int profile, int language)
{
    if (profile < 0 || profile >= tableCount) return {};
    const juce::String code (table[profile].code);
    const bool sung = juce::String (table[profile].family) == "SUNG";
    switch (language)
    {
        case 1: if (code == "C1") return "in Patwa a sung hook slides into pop very fast: keep it dry and short"; break;
        case 2: if (code == "P1") return "Brazilian Portuguese warms up even cold talk: go flatter and shorter than feels natural"; break;
        case 3: if (code == "C2" || code == "C3") return "Japanese has no strong stress to lean on: keep the lines very short and expect to retouch"; break;
        case 4: if (sung || code == "R2") return "in Mandarin the tones of the words fight a tuned melody and a dense rhyme chain: the spoken styles hold better"; break;
        case 5:
            if (code == "P2") return "in Italian this easily sounds like a political rally: keep it low and close, no crescendo";
            if (code == "P3") return "in Italian use short phrases only: long lazy lines lose the groove";
            break;
        case 6: if (code == "P2") return "in Spanish this easily sounds like a political rally: keep it low and close, no crescendo"; break;
        case 7: if (code == "C3") return "French has few strong syllables to push on: lean on the last syllable of each group of words"; break;
        default: break;
    }
    return {};
}

//======================================================================================
int guess (const juce::String& briefIn, double bpm, int language, bool melodyLoaded, juce::String& why)
{
    const auto b = " " + briefIn.toLowerCase().replaceCharacters ("\n\t,.;:!?()", "          ") + " ";
    struct Rule { const char* code; const char* keys; };          // parole separate da |, in inglese e in italiano
    static const Rule rules[] = {
        { "D2", "dub techno|dubtechno|basic channel|una parola sola|one word|lontan|far away" },
        { "D1", "dub |reggae|roots|giamaic|jamaic|patois|patwa|sound system|soundsystem|tikiman|steppers" },
        { "R2", "doom|madvillain|incastr|multisyllab|wordplay|giochi di parole|abstract rap|rap astratto|andre 3000" },
        { "R1", "rap |rapp|hip hop|hip-hop|hiphop|boom bap|boombap| mc |rime |rhymes|tribe|q-tip|mos def|kweli|dilla|slum village|common |outkast|native tongues|conscious" },
        { "C2", "soul|gospel|chiesa|church|testimon|garage|ron trent|chez damier|prescription|robert owens|devozion|devotion" },
        { "C3", "funk|disco|boogie|falsett|romanthony|seven davis|p-funk" },
        { "C4", "microhouse|micro house|luomo|vocalcity|click|glitch|sussurr|whisper|breath|soffi|frammenti|fragments" },
        { "C1", "hook|ritornello|refrain|pop |anotr|cantabile|catchy|orecchiabil|radio edit" },
        { "P2", "sermon|preach|predic|spoken word|poet|poesia|chicago|jack|host|testify" },
        { "P4", "moodymann|omar-s|omar s|detroit|mormor|murmur|registrat|found|nastro|tape|telefon|phone|segreteria" },
        { "P1", "rework|cold|fredd|deadpan|tech house|tech-house|electro|distacc|detached|minimal" },
        { "P3", "lazy|pigr|low |bass|macchina|car |driving|guid|notte|night|late|tardi|deep|galcher|channel tres" },
    };
    for (auto& r : rules)
    {
        juce::StringArray keys; keys.addTokens (r.keys, "|", "");
        for (auto& k : keys)
            if (k.isNotEmpty() && b.contains (k))
            {
                why = "your notes say \"" + k.trim() + "\"";
                return juce::jmax (0, indexOfCode (r.code));
            }
    }
    if (language == 1)            { why = "the language is Jamaican";            return indexOfCode ("D1"); }
    if (melodyLoaded)             { why = "there is a melody to sing";           return indexOfCode ("C1"); }
    if (bpm > 20.0 && bpm < 104.0){ why = "the tempo is slow, around " + juce::String ((int) std::lround (bpm)) + " BPM"; return indexOfCode ("R1"); }
    if (bpm >= 128.0)             { why = "the tempo is up, around " + juce::String ((int) std::lround (bpm)) + " BPM";   return indexOfCode ("P1"); }
    why = briefIn.trim().isEmpty() ? "no notes about the track yet (write some with TRACK)" : "nothing in your notes points elsewhere";
    return indexOfCode ("P3");
}

juce::String chooserPrompt (const juce::String& word, const juce::String& brief, double bpm, const juce::String& keyScale,
                            const juce::String& languageName, bool melodyLoaded)
{
    juce::String p;
    p << "CHOOSE THE STYLE for the voice on this track. You are choosing between twelve ways a voice can sit on an "
         "underground house, deep house, dub or hip hop record.\n\n";
    if (brief.trim().isNotEmpty())
        p << "The track, in the producer's own words (it may be in another language):\n\"\"\"\n" << brief.trim().substring (0, 2500) << "\n\"\"\"\n";
    else
        p << "The producer has written no notes about the track.\n";
    if (bpm > 20.0) p << "Tempo: " << juce::String (bpm, 1) << " BPM.\n";
    if (keyScale.isNotEmpty()) p << "Key: " << keyScale << ".\n";
    p << "Language of the words: " << languageName << ".\n";
    if (word.trim().isNotEmpty()) p << "The word to write about: " << word.trim() << ".\n";
    if (melodyLoaded) p << "The producer has hummed a melody for the voice: a sung style fits better than a spoken one.\n";
    p << "\nThe styles:\n";
    for (auto& s : table) p << "  " << s.code << " " << s.name << " (" << juce::String (s.family).toLowerCase() << "): " << s.line << "\n";
    p << "\nReply with exactly two lines and nothing else. Line 1: the code of the one style that fits best (for example P3). "
         "Line 2: one short plain sentence, in English, saying what in the track made you choose it.";
    return p;
}

int parseChoice (const juce::String& reply, juce::String& why)
{
    juce::StringArray lines; lines.addLines (reply);
    lines.trim(); lines.removeEmptyStrings();
    int found = -1;
    for (int li = 0; li < lines.size() && found < 0; ++li)
    {
        juce::StringArray toks; toks.addTokens (lines[li].toUpperCase().retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 "), " ", "");
        for (auto& t : toks) { const int i = indexOfCode (t); if (i >= 0) { found = i; break; } }
        if (found >= 0)
        {
            why = li + 1 < lines.size() ? lines[li + 1] : juce::String();
            why = why.trim().substring (0, 160);
            if (why.endsWithChar ('.')) why = why.dropLastCharacters (1);
        }
    }
    return found;
}

//======================================================================================
std::vector<StyleVoice> voices (int profile, int language)
{
    std::vector<StyleVoice> out;
    if (profile < 0 || profile >= tableCount) return out;
    const auto& sp = table[profile];
    int n = 0; auto* types = voiceTypeTable (n);
    auto addType = [&] (const juce::String& name)
    {
        for (int i = 0; i < n; ++i)
            if (name == types[i].name)
            {
                out.push_back ({ name, types[i].query, types[i].gender, types[i].age, types[i].lang, types[i].fallback });
                return;
            }
    };
    if (language == 1)
    {
        // giamaicano: qualunque stile, servono voci giamaicane
        for (auto* t : { "JAMAICAN  M", "JAMAICAN  F", "PATOIS", "CARIBBEAN" }) addType (t);
        return out;
    }
    if (language <= 0)
    {
        juce::StringArray names; names.addTokens (sp.voices, "|", "");
        for (auto& nm : names) if (nm.isNotEmpty()) addType (nm);
        return out;
    }
    // le altre lingue: voci di quella lingua, cercate per carattere (profonda, calda, giovane...). Se la ricerca
    // precisa trova poco, si allarga a tutte le voci di quella lingua e di quel genere ("*").
    static const char* const code[] = { "en", "en", "pt", "ja", "zh", "it", "es", "fr" };
    static const char* const label[] = { "", "", "BRAZILIAN", "JAPANESE", "CHINESE", "ITALIAN", "SPANISH", "FRENCH" };
    const int l = juce::jlimit (2, 7, language);
    juce::StringArray items; items.addTokens (sp.voicesAny, "|", "");
    for (auto& it : items)
    {
        juce::StringArray f; f.addTokens (it, "/", "");
        while (f.size() < 3) f.add ({});
        juce::String name = label[l];
        if (f[0].isNotEmpty()) name << "  " << f[0].toUpperCase();
        if (f[2].isNotEmpty()) name << "  " << f[2].toUpperCase();
        if (f[1].isNotEmpty()) name << "  " << (f[1] == "male" ? "M" : "F");
        out.push_back ({ name, f[0], f[1], f[2], code[l], "*" });
    }
    return out;
}

juce::String deliveryTag (int profile)
{
    if (profile < 0 || profile >= tableCount || juce::String (table[profile].family) != "RAP") return {};
    return juce::String (table[profile].code) == "R2" ? "rapping, low and deadpan, steady rhythm"
                                                      : "rapping, relaxed and conversational, steady rhythm";
}

//======================================================================================
juce::String adlibs (int profile, int language, juce::int64 seed)
{
    juce::String src;
    if (language > 0 && language < (int) (sizeof (adlibsByLanguage) / sizeof (adlibsByLanguage[0])))
        src = juce::String::fromUTF8 (adlibsByLanguage[language]);
    else
        src = profile >= 0 ? juce::String (get (profile).adlibs) : juce::String ("Yeah.|Mm.|Uh.|Right.|Oh.|Hey.");
    juce::StringArray items; items.addTokens (src, "|", "");
    items.removeEmptyStrings();
    // ordine a caso, così due registrazioni non sono uguali
    juce::Random r (seed);
    for (int i = items.size() - 1; i > 0; --i)
    {
        const int j = r.nextInt (i + 1);
        const auto tmp = items[i]; items.set (i, items[j]); items.set (j, tmp);
    }
    return items.joinIntoString ("\n");
}

juce::String adlibPrompt (int profile, const juce::String& languageName, const juce::String& brief, const juce::String& script)
{
    juce::String p;
    p << "WRITE THE AD-LIBS for this vocal: the short things a second voice throws in behind the lead (a yes, a hum, one or "
         "two words that answer a line). They will be recorded one by one and played from a keyboard.\n";
    p << "Language: " << languageName << ".\n";
    if (profile >= 0) p << "Style of the lead vocal: " << get (profile).name << " (" << get (profile).line << ").\n";
    if (brief.trim().isNotEmpty()) p << "The track, in the producer's words:\n\"\"\"\n" << brief.trim().substring (0, 800) << "\n\"\"\"\n";
    if (script.trim().isNotEmpty()) p << "The lead says:\n\"\"\"\n" << script.trim().substring (0, 900) << "\n\"\"\"\n";
    p << "Write exactly 6 ad-libs, one per line, each 1 to 3 words and ending with a full stop. Two of them should answer "
         "words the lead actually says. Nothing a crowd-hyping MC would shout, no 'let's go', no 'make some noise'. "
         "Output only the 6 lines.";
    return p;
}

juce::String patternPrompt (int profile, const juce::String& brief, double bpm, const juce::String& languageName, const juce::String& script)
{
    juce::String p;
    p << "WRITE THE PATTERN: the rhythm on which the syllables of a voice will fall in this track. One bar is 16 steps "
         "(sixteenth notes). Use X for a strong hit, x for a weak hit and . for a rest.\n";
    if (profile >= 0) p << "Style of the vocal: " << get (profile).name << " (" << get (profile).line << ").\n";
    if (brief.trim().isNotEmpty()) p << "The track, in the producer's words:\n\"\"\"\n" << brief.trim().substring (0, 800) << "\n\"\"\"\n";
    if (bpm > 20.0) p << "Tempo: " << juce::String (bpm, 1) << " BPM.\n";
    p << "Language of the words: " << languageName << ".\n";
    if (script.trim().isNotEmpty()) p << "The words:\n\"\"\"\n" << script.trim().substring (0, 600) << "\n\"\"\"\n";
    p << "Rules: 3 to 9 hits a bar; leave real silence (at least four rests in a row somewhere); put the strong hits where "
         "the stressed syllables of a natural line in that language would fall; do not fill every eighth note. You may "
         "write one bar or two different bars.\n"
         "Reply with the pattern only: one line of 16 characters, or two lines of 16 characters.";
    return p;
}
}
}
