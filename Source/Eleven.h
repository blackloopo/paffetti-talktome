// TALKTOME – collegamento a ElevenLabs (voce) e, facoltativo, ad Anthropic (scrittore AI)
#pragma once
#include "Takes.h"
#include <juce_core/juce_core.h>
#include <functional>

namespace ttm
{
struct HttpResult
{
    int status = 0;
    juce::MemoryBlock body;
    bool ok() const { return status >= 200 && status < 300; }
    juce::String text() const { return body.toString(); }
};

struct VoiceInfo
{
    juce::String id, name, desc, previewUrl, ownerId, category;
    bool shared = false;            // viene dalla Voice Library (non ancora nel proprio account)
    bool isValid() const { return id.isNotEmpty(); }
    juce::var toVar() const;
    static VoiceInfo fromVar (const juce::var&);
};

struct Account
{
    bool ok = false;
    juce::String tier, error;
    int used = 0, limit = 0;
    int remaining() const { return juce::jmax (0, limit - used); }
};

struct SpeechLine { VoiceInfo voice; juce::String text; };

struct SpeechRequest
{
    std::vector<SpeechLine> lines;          // 1 riga = una voce; più righe con voci diverse = dialogo
    juce::String model = "eleven_v4";
    juce::String format = "mp3_44100_128";
    float stability = 0.5f, similarity = 0.75f;
    juce::int64 seed = -1;
};

struct SpeechResult
{
    bool ok = false;
    juce::MemoryBlock audio;
    Alignment alignment;
    juce::String error, modelUsed, formatUsed, route;
    std::vector<std::pair<juce::String, juce::String>> addedVoices;   // id di libreria → id nuovo nel proprio account
};

class Eleven
{
public:
    Eleven();
    void setKey (const juce::String& k)                { key = k.trim(); }
    bool hasKey() const                                { return key.isNotEmpty(); }

    Account account();
    std::vector<VoiceInfo> myVoices (juce::String& error);
    std::vector<VoiceInfo> searchLibrary (const juce::String& query, const juce::String& gender, const juce::String& age,
                                          const juce::String& language, int page, bool& hasMore, juce::String& error);
    juce::String addShared (const VoiceInfo&, juce::String& error);
    SpeechResult speak (const SpeechRequest&);
    juce::MemoryBlock download (const juce::String& url, juce::String& error);

    /** Scrittore AI (Anthropic). */
    juce::String aiWrite (const juce::String& apiKey, const juce::String& model, const juce::String& system,
                          const juce::String& user, juce::String& error, const juce::String& effort = "low");
    /** Prova vera della chiave e del modello: una richiesta minima (costa una frazione di centesimo). */
    bool aiTest (const juce::String& apiKey, const juce::String& model, juce::String& error);
    /** L'errore del servizio Anthropic detto in parole semplici, con cosa fare. */
    static juce::String aiErrorMessage (const HttpResult&);

    /** Interrompe la richiesta in corso (alla chiusura del plugin). */
    void cancel();

    std::function<void (const juce::String&)> log;

    static juce::String errorMessage (const HttpResult&);
    static bool modelTakesTags (const juce::String& model)   { return model.startsWith ("eleven_v3") || model.startsWith ("eleven_v4"); }

private:
    HttpResult request (const juce::String& method, const juce::URL& url, const juce::String& jsonBody,
                        const juce::StringPairArray& headers, int timeoutMs);
    HttpResult api (const juce::String& method, juce::URL url, const juce::String& jsonBody = {}, int timeoutMs = 30000);
    void note (const juce::String& s) { if (log) log (s); }
    bool parseSpeech (const HttpResult&, bool json, SpeechResult&);

    juce::String key, base, aiBase;
    juce::CriticalSection streamLock;
    juce::WebInputStream* active = nullptr;
    std::atomic<bool> cancelled { false };
};
}
