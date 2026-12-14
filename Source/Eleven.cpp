#include "Eleven.h"

namespace ttm
{
static juce::String toJson (juce::DynamicObject* o) { return juce::JSON::toString (juce::var (o), true); }

juce::var VoiceInfo::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", id); o->setProperty ("name", name); o->setProperty ("desc", desc);
    o->setProperty ("preview", previewUrl); o->setProperty ("owner", ownerId);
    o->setProperty ("category", category); o->setProperty ("shared", shared);
    return juce::var (o);
}

VoiceInfo VoiceInfo::fromVar (const juce::var& v)
{
    VoiceInfo i;
    i.id = v["id"].toString(); i.name = v["name"].toString(); i.desc = v["desc"].toString();
    i.previewUrl = v["preview"].toString(); i.ownerId = v["owner"].toString();
    i.category = v["category"].toString(); i.shared = (bool) v["shared"];
    return i;
}

//======================================================================================
Eleven::Eleven()
{
    base   = juce::SystemStats::getEnvironmentVariable ("TALKTOME_API_BASE", "https://api.elevenlabs.io");
    aiBase = juce::SystemStats::getEnvironmentVariable ("TALKTOME_AI_BASE",  "https://api.anthropic.com");
}

void Eleven::cancel()
{
    cancelled.store (true);
    const juce::ScopedLock sl (streamLock);
    if (active != nullptr) active->cancel();
}

HttpResult Eleven::request (const juce::String& method, const juce::URL& url, const juce::String& jsonBody,
                            const juce::StringPairArray& headers, int timeoutMs)
{
    HttpResult r;
    if (cancelled.load()) return r;

    juce::URL u = url;
    const bool hasBody = jsonBody.isNotEmpty();
    if (hasBody) u = u.withPOSTData (jsonBody);

    juce::String hs;
    for (auto& k : headers.getAllKeys()) hs << k << ": " << headers[k] << "\r\n";
    if (hasBody) hs << "Content-Type: application/json\r\n";
    hs << "Accept: */*\r\n" << "User-Agent: TALKTOME/" << TTM_VERSION << "\r\n";

    juce::WebInputStream stream (u, false);
    stream.withExtraHeaders (hs).withConnectionTimeout (timeoutMs).withNumRedirectsToFollow (5);
    if (method != "GET" && ! (method == "POST" && hasBody)) stream.withCustomRequestCommand (method);

    { const juce::ScopedLock sl (streamLock); active = &stream; }
    const bool connected = stream.connect (nullptr);
    r.status = stream.getStatusCode();
    if (connected)
    {
        juce::MemoryOutputStream mo (r.body, false);
        mo.writeFromInputStream (stream, -1);
    }
    { const juce::ScopedLock sl (streamLock); active = nullptr; }
    if (cancelled.load()) { r.status = 0; r.body.reset(); }
    return r;
}

HttpResult Eleven::api (const juce::String& method, juce::URL url, const juce::String& jsonBody, int timeoutMs)
{
    juce::StringPairArray h;
    h.set ("xi-api-key", key);
    return request (method, url, jsonBody, h, timeoutMs);
}

juce::String Eleven::errorMessage (const HttpResult& r)
{
    if (r.status == 0) return "No connection. Check the internet and try again.";
    juce::String msg, code;
    auto v = juce::JSON::parse (r.text());
    if (v.isObject())
    {
        auto d = v["detail"];
        if (d.isObject())      { msg = d["message"].toString(); code = d["status"].toString(); }
        else if (d.isString()) msg = d.toString();
        else if (auto* arr = d.getArray()) { if (arr->size() > 0) msg = (*arr)[0]["msg"].toString(); }
        if (msg.isEmpty() && v["error"].isObject())  msg = v["error"]["message"].toString();
        if (msg.isEmpty() && v["error"].isString())  msg = v["error"].toString();
        if (msg.isEmpty() && v["message"].isString()) msg = v["message"].toString();
    }
    if (msg.isEmpty()) msg = r.text().substring (0, 160).trim();
    juce::String out = "(" + juce::String (r.status) + ") " + msg;
    if (code.isNotEmpty() && ! msg.containsIgnoreCase (code)) out << " [" << code << "]";
    if (out.containsIgnoreCase ("permission"))
        out << "  >> On elevenlabs.io edit this API key: allow Text to Speech, Voices (Write) and User (Read), or switch Restrict Key off.";
    return out;
}

//======================================================================================
Account Eleven::account()
{
    Account a;
    if (! hasKey()) { a.error = "No ElevenLabs key yet."; return a; }
    auto r = api ("GET", juce::URL (base + "/v1/user/subscription"));
    if (! r.ok()) { a.error = errorMessage (r); note ("account: " + a.error); return a; }
    auto v = juce::JSON::parse (r.text());
    a.tier  = v["tier"].toString();
    a.used  = (int) v["character_count"];
    a.limit = (int) v["character_limit"];
    a.ok = true;
    note ("account: " + a.tier + ", " + juce::String (a.remaining()) + " credits left");
    return a;
}

static juce::String describe (const juce::var& labels, const juce::String& extra)
{
    juce::StringArray parts;
    for (auto* k : { "gender", "age", "accent", "descriptive", "use_case" })
    {
        auto s = labels[k].toString().replace ("_", " ").trim();
        if (s.isNotEmpty()) parts.addIfNotAlreadyThere (s);
    }
    auto d = parts.joinIntoString (", ");
    if (extra.trim().isNotEmpty()) d << (d.isEmpty() ? "" : " | ") << extra.trim().replace ("\n", " ");
    return d;
}

std::vector<VoiceInfo> Eleven::myVoices (juce::String& error)
{
    std::vector<VoiceInfo> out;
    juce::String token;
    for (int page = 0; page < 4; ++page)
    {
        auto url = juce::URL (base + "/v2/voices").withParameter ("page_size", "100").withParameter ("include_total_count", "false");
        if (token.isNotEmpty()) url = url.withParameter ("next_page_token", token);
        auto r = api ("GET", url);
        if (! r.ok()) { error = errorMessage (r); note ("voices: " + error); return out; }
        auto v = juce::JSON::parse (r.text());
        if (auto* arr = v["voices"].getArray())
            for (auto& x : *arr)
            {
                VoiceInfo i;
                i.id = x["voice_id"].toString(); i.name = x["name"].toString();
                i.category = x["category"].toString();
                i.previewUrl = x["preview_url"].toString();
                i.desc = describe (x["labels"], x["labels"]["description"].toString().substring (0, 80));
                if (i.isValid()) out.push_back (i);
            }
        token = v["next_page_token"].toString();
        if (! (bool) v["has_more"] || token.isEmpty()) break;
    }
    note ("voices: " + juce::String ((int) out.size()) + " in your account");
    return out;
}

std::vector<VoiceInfo> Eleven::searchLibrary (const juce::String& query, const juce::String& gender, const juce::String& age,
                                              const juce::String& language, int page, bool& hasMore, juce::String& error)
{
    std::vector<VoiceInfo> out;
    hasMore = false;
    auto url = juce::URL (base + "/v1/shared-voices").withParameter ("page_size", "30").withParameter ("page", juce::String (page))
                   .withParameter ("sort", "usage_character_count_1y");
    if (query.trim().isNotEmpty()) url = url.withParameter ("search", query.trim());
    if (gender.isNotEmpty())       url = url.withParameter ("gender", gender);
    if (age.isNotEmpty())          url = url.withParameter ("age", age);
    if (language.isNotEmpty())     url = url.withParameter ("language", language);
    auto r = api ("GET", url);
    if (! r.ok()) { error = errorMessage (r); note ("library: " + error); return out; }
    auto v = juce::JSON::parse (r.text());
    hasMore = (bool) v["has_more"];
    if (auto* arr = v["voices"].getArray())
        for (auto& x : *arr)
        {
            VoiceInfo i;
            i.id = x["voice_id"].toString(); i.name = x["name"].toString();
            i.ownerId = x["public_owner_id"].toString();
            i.category = x["category"].toString();
            i.previewUrl = x["preview_url"].toString();
            i.desc = describe (x, x["description"].toString().substring (0, 140));
            // certe voci della libreria costano il doppio o il triplo dei crediti: meglio saperlo prima
            const double rate = (double) x["rate"];
            if (rate > 1.01) i.desc = "x" + juce::String (rate, std::abs (rate - std::round (rate)) < 0.05 ? 0 : 1) + " CREDITS | " + i.desc;
            i.shared = true;
            if (i.isValid()) out.push_back (i);
        }
    note ("library \"" + query + "\": " + juce::String ((int) out.size()) + " voices");
    return out;
}

juce::String Eleven::addShared (const VoiceInfo& v, juce::String& error)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("new_name", v.name.isEmpty() ? juce::String ("TALKTOME voice") : v.name.substring (0, 60));
    auto r = api ("POST", juce::URL (base + "/v1/voices/add/" + v.ownerId + "/" + v.id), toJson (o));
    if (! r.ok()) { error = errorMessage (r); note ("add voice: " + error); return {}; }
    auto id = juce::JSON::parse (r.text())["voice_id"].toString();
    note ("add voice: " + v.name + " -> " + id);
    return id;
}

juce::MemoryBlock Eleven::download (const juce::String& url, juce::String& error)
{
    auto r = request ("GET", juce::URL (url), {}, {}, 20000);
    if (! r.ok()) { error = errorMessage (r); return {}; }
    return r.body;
}

//======================================================================================
bool Eleven::parseSpeech (const HttpResult& r, bool json, SpeechResult& res)
{
    if (! json) { res.audio = r.body; return res.audio.getSize() > 256; }

    auto v = juce::JSON::parse (r.text());
    auto b64 = v["audio_base64"].toString();
    if (b64.isEmpty()) return false;
    {
        juce::MemoryOutputStream mo (res.audio, false);
        if (! juce::Base64::convertFromBase64 (mo, b64)) return false;
    }
    for (auto* field : { "alignment", "normalized_alignment" })
    {
        auto a = v[field];
        auto* ch = a["characters"].getArray();
        auto* st = a["character_start_times_seconds"].getArray();
        auto* en = a["character_end_times_seconds"].getArray();
        if (ch == nullptr || st == nullptr || en == nullptr || ch->isEmpty()) continue;
        const int n = juce::jmin (ch->size(), st->size(), en->size());
        Alignment al;
        for (int i = 0; i < n; ++i)
        {
            al.chars.add ((*ch)[i].toString());
            al.starts.push_back ((double) (*st)[i]);
            al.ends.push_back ((double) (*en)[i]);
        }
        if (al.isValid())
        {
            // nei dialoghi i caratteri delle battute arrivano attaccati ("...there?I'm here."): qui si segna dove cambia la voce
            if (auto* segs = v["voice_segments"].getArray())
                for (auto& g : *segs)
                {
                    const int idx = (int) g["character_start_index"];
                    if (idx > 0 && idx < al.chars.size()) al.lineStarts.push_back (idx);
                }
            res.alignment = al; break;
        }
    }
    return res.audio.getSize() > 256;
}

static juce::String plainLines (const juce::String& text)
{
    // per i modelli che leggerebbero i tag ad alta voce
    juce::StringArray in, out; in.addLines (text);
    for (auto& l : in) { auto s = stripTags (l); if (s.isNotEmpty()) out.add (s); }
    return out.joinIntoString ("\n");
}

SpeechResult Eleven::speak (const SpeechRequest& rq)
{
    SpeechResult res;
    if (! hasKey())         { res.error = "Add your ElevenLabs key in SETUP first."; return res; }
    if (rq.lines.empty())   { res.error = "Nothing to say: write something first."; return res; }
    for (auto& l : rq.lines) if (! l.voice.isValid()) { res.error = "Choose a voice first."; return res; }

    auto lines = rq.lines;
    bool multi = false;
    for (auto& l : lines) multi = multi || l.voice.id != lines[0].voice.id;

    juce::StringArray models;
    models.add (rq.model);
    if (rq.model == "eleven_v4") models.add ("eleven_v3");
    if (! multi) models.addIfNotAlreadyThere ("eleven_multilingual_v2");
    juce::StringArray formats;
    formats.add (rq.format);
    formats.addIfNotAlreadyThere ("mp3_44100_128");

    enum Route { ttsTimed, ttsPlain, dlgTimed, dlgPlain };
    static const char* const routeNames[] = { "speech+timing", "speech", "dialogue+timing", "dialogue" };
    juce::String lastError = "Unknown error.";
    bool voiceFixTried = false;
    int total = 0;

    auto quantise = [] (float s) { return s < 0.34f ? 0.0f : (s < 0.67f ? 0.5f : 1.0f); };

    for (int mi = 0; mi < models.size(); ++mi)
    {
        const auto model = models[mi];
        const bool tags = modelTakesTags (model);
        int stabMode = model.startsWith ("eleven_v3") ? 1 : 0;     // v3 accetta solo 0 / 0.5 / 1
        std::vector<int> routes;
        if (multi) routes = { dlgTimed, dlgPlain };
        else { routes = { ttsTimed, ttsPlain }; if (tags) { routes.push_back (dlgTimed); routes.push_back (dlgPlain); } }
        bool nextModel = false;

        for (int fi = 0; fi < formats.size() && ! nextModel; ++fi)
        {
            const auto fmt = formats[fi];
            bool nextFormat = false;

            for (size_t ri = 0; ri < routes.size() && ! nextModel && ! nextFormat; ++ri)
            {
                const int route = routes[ri];
                for (int attempt = 0; attempt < 4; ++attempt)
                {
                    if (cancelled.load()) { res.error = "Cancelled."; return res; }
                    if (++total > 12)     { res.error = lastError; return res; }

                    const float stab = stabMode == 1 ? quantise (rq.stability) : juce::jlimit (0.0f, 1.0f, rq.stability);
                    auto* body = new juce::DynamicObject();
                    juce::String path;
                    const bool isDlg = route == dlgTimed || route == dlgPlain;
                    const bool timed = route == ttsTimed || route == dlgTimed;

                    if (isDlg)
                    {
                        juce::Array<juce::var> inputs;
                        for (auto& l : lines)
                        {
                            auto* in = new juce::DynamicObject();
                            in->setProperty ("text", tags ? l.text : plainLines (l.text));
                            in->setProperty ("voice_id", l.voice.id);
                            inputs.add (juce::var (in));
                        }
                        body->setProperty ("inputs", inputs);
                        if (stabMode < 2)
                        {
                            auto* st = new juce::DynamicObject();
                            st->setProperty ("stability", stab);
                            body->setProperty ("settings", juce::var (st));
                        }
                        path = juce::String ("/v1/text-to-dialogue") + (timed ? "/with-timestamps" : "");
                    }
                    else
                    {
                        juce::StringArray all;
                        for (auto& l : lines) all.add (tags ? l.text : plainLines (l.text));
                        body->setProperty ("text", all.joinIntoString ("\n"));
                        if (stabMode < 2)
                        {
                            auto* vs = new juce::DynamicObject();
                            vs->setProperty ("stability", stab);
                            vs->setProperty ("similarity_boost", juce::jlimit (0.0f, 1.0f, rq.similarity));
                            body->setProperty ("voice_settings", juce::var (vs));
                        }
                        path = "/v1/text-to-speech/" + lines[0].voice.id + (timed ? "/with-timestamps" : "");
                    }
                    body->setProperty ("model_id", model);
                    if (rq.seed >= 0) body->setProperty ("seed", (juce::int64) (rq.seed % 4294967295LL));

                    auto url = juce::URL (base + path).withParameter ("output_format", fmt);
                    auto r = api ("POST", url, toJson (body), 180000);

                    if (r.ok())
                    {
                        SpeechResult tmp;
                        if (parseSpeech (r, timed, tmp))
                        {
                            res.ok = true; res.audio = tmp.audio; res.alignment = tmp.alignment;
                            res.modelUsed = model; res.formatUsed = fmt; res.route = routeNames[route];
                            note ("speak ok: " + model + " / " + fmt + " / " + res.route
                                  + (res.alignment.isValid() ? " / word timing ok" : " / no word timing"));
                            return res;
                        }
                        lastError = "The audio came back empty.";
                        note ("speak: empty answer on " + juce::String (routeNames[route]));
                        break;
                    }

                    const auto msg = errorMessage (r);
                    const auto low = msg.toLowerCase();
                    lastError = msg;
                    note ("speak " + model + " / " + fmt + " / " + routeNames[route] + ": " + msg);

                    if (r.status == 0)    { res.error = msg; return res; }
                    if (r.status >= 500)  { res.error = "ElevenLabs is having trouble right now. " + msg; return res; }
                    if (r.status == 429)  { res.error = "Too many requests at once. Wait a moment and try again. " + msg; return res; }
                    if (low.contains ("quota") || low.contains ("credit"))
                        { res.error = "Not enough ElevenLabs credits for this text. " + msg; return res; }
                    if (low.contains ("api key") || low.contains ("api_key") || low.contains ("invalid_api"))
                        { res.error = "The ElevenLabs key was not accepted. " + msg; return res; }

                    if (low.contains ("permission")) { res.error = msg; return res; }

                    if (low.contains ("stability") && stabMode < 2) { ++stabMode; continue; }

                    const bool voiceProblem = low.contains ("voice_not_found")
                                              || (low.contains ("voice") && (low.contains ("not found") || low.contains ("not_found")
                                                                             || low.contains ("does not exist") || low.contains ("not available")));
                    if (voiceProblem && ! voiceFixTried)
                    {
                        // voce della libreria non ancora nel proprio account: la aggiungo e riprovo
                        voiceFixTried = true;
                        bool changed = false;
                        for (auto& l : lines)
                        {
                            if (! l.voice.shared || l.voice.ownerId.isEmpty()) continue;
                            bool done = false;
                            for (auto& p : res.addedVoices) if (p.first == l.voice.id) { l.voice.id = p.second; l.voice.shared = false; done = true; changed = true; }
                            if (done) continue;
                            juce::String err;
                            const auto oldId = l.voice.id;
                            const auto newId = addShared (l.voice, err);
                            if (newId.isNotEmpty())
                            {
                                res.addedVoices.push_back ({ oldId, newId });
                                l.voice.id = newId; l.voice.shared = false; changed = true;
                            }
                            else { res.error = "Could not add this voice to your ElevenLabs account. " + err; return res; }
                        }
                        if (changed) continue;
                        res.error = "This voice is not available. Choose another one. " + msg; return res;
                    }
                    if (voiceProblem) { res.error = "This voice is not available. Choose another one. " + msg; return res; }

                    if (low.contains ("output_format") || low.contains ("output format") || low.contains ("pcm_") || low.contains ("mp3_44100_192"))
                    {
                        if (fi + 1 < formats.size()) { nextFormat = true; break; }
                        res.error = msg; return res;
                    }
                    if (low.contains ("upgrade") || low.contains ("subscription") || low.contains ("free users") || low.contains ("payment"))
                        { res.error = "Your ElevenLabs plan does not allow this. " + msg; return res; }
                    if (low.contains ("model")) { nextModel = true; break; }
                    // richiesta rifiutata senza un motivo riconoscibile: riprovo una volta senza le regolazioni della voce
                    if ((r.status == 400 || r.status == 422) && stabMode < 2 && ! low.contains ("timestamp")) { stabMode = 2; continue; }
                    break;      // errore generico: provo la strada successiva
                }
            }
        }
    }
    res.error = lastError;
    return res;
}

//======================================================================================
juce::String Eleven::aiErrorMessage (const HttpResult& r)
{
    if (r.status == 0) return "No connection to Claude. Check the internet and try again.";
    juce::String type, msg;
    auto v = juce::JSON::parse (r.text());
    if (v.isObject() && v["error"].isObject()) { type = v["error"]["type"].toString(); msg = v["error"]["message"].toString(); }
    if (msg.isEmpty()) msg = r.text().substring (0, 200).trim();
    juce::String hint;
    if (msg.containsIgnoreCase ("anthropic-workspace-id") || msg.containsIgnoreCase ("not scoped to a workspace"))
        hint = "This Anthropic key works in several workspaces and TALKTOME cannot choose one. In the Claude Console create a key whose Scope is one workspace (Default) and paste that one.";
    else if (msg.containsIgnoreCase ("credit balance") || type == "billing_error")
        hint = "No credit left on the Anthropic account. Add credit in the Claude Console (Billing).";
    else if (r.status == 401 || type == "authentication_error")
        hint = "The Anthropic key was not accepted (mistyped, expired or deleted). Create a new key in the Claude Console and paste it in SETUP.";
    else if (r.status == 404 || type == "not_found_error")
        hint = "The model name in SETUP was not found. Clear that small field to use claude-sonnet-5-5.";
    else if (r.status == 403 || type == "permission_error")
        hint = "This Anthropic key is not allowed to do this. Create a new key in the Claude Console.";
    else if (r.status == 429 || type == "rate_limit_error")
        hint = "Too many requests, or the spending limit was reached. Wait a minute and try again.";
    else if (r.status >= 500 || type == "overloaded_error" || type == "api_error")
        hint = "Claude is busy right now. Try again in a moment.";
    juce::String out = hint.isNotEmpty() ? hint + "  " : juce::String();
    out << "(" << r.status << (type.isNotEmpty() ? " " + type : juce::String()) << ": " << msg.substring (0, 220) << ")";
    return out;
}

//======================================================================================
// I modelli recenti (Claude Sonnet 5.5 e simili) "pensano" prima di scrivere, e quel pensiero conta dentro
// max_tokens: con poco spazio la risposta arriva senza testo. Quindi: spazio largo, e "effort" basso quando non
// serve ragionare (alto il giusto quando c'è la metrica da rispettare). Se un modello non conosce "effort" si
// riprova senza; se il pensiero ha comunque consumato tutto, si riprova con più spazio.
//======================================================================================
juce::String Eleven::aiWrite (const juce::String& apiKey, const juce::String& model, const juce::String& system,
                              const juce::String& user, juce::String& error, const juce::String& effort)
{
    const juce::String mdl = model.trim().isEmpty() ? juce::String ("claude-sonnet-5-5") : model.trim();
    bool withEffort = effort.isNotEmpty();
    // "high" (un verso rap, un ritornello): il ragionamento prende più spazio e più tempo
    const bool deep = effort == "high";
    int maxTokens = deep ? 16000 : 8000;
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        auto* body = new juce::DynamicObject();
        juce::var bodyVar (body);
        body->setProperty ("model", mdl);
        body->setProperty ("max_tokens", maxTokens);
        if (system.isNotEmpty()) body->setProperty ("system", system);
        juce::Array<juce::var> msgs;
        auto* m = new juce::DynamicObject();
        m->setProperty ("role", "user"); m->setProperty ("content", user);
        msgs.add (juce::var (m));
        body->setProperty ("messages", msgs);
        if (withEffort)
        {
            auto* oc = new juce::DynamicObject();
            oc->setProperty ("effort", effort);
            body->setProperty ("output_config", juce::var (oc));
        }

        juce::StringPairArray h;
        h.set ("x-api-key", apiKey.trim());
        h.set ("anthropic-version", "2023-06-01");
        auto r = request ("POST", juce::URL (aiBase + "/v1/messages"), juce::JSON::toString (bodyVar, true), h, deep ? 240000 : 150000);
        if (! r.ok())
        {
            const auto raw = r.text();
            if (r.status == 400 && withEffort && (raw.containsIgnoreCase ("output_config") || raw.containsIgnoreCase ("effort")))
            {
                note ("ai writer: this model does not take 'effort', trying again without it");
                withEffort = false; maxTokens = 16000;
                continue;
            }
            error = aiErrorMessage (r);
            note ("ai writer: " + error);
            return {};
        }
        auto v = juce::JSON::parse (r.text());
        juce::String out; juce::StringArray kinds;
        if (auto* arr = v["content"].getArray())
            for (auto& c : *arr)
            {
                kinds.add (c["type"].toString());
                if (c["type"].toString() == "text") out << c["text"].toString();
            }
        const auto stop = v["stop_reason"].toString();
        note ("ai writer: " + mdl + ", " + juce::String (out.length()) + " characters, stop " + (stop.isEmpty() ? juce::String ("?") : stop)
              + ", blocks " + (kinds.isEmpty() ? juce::String ("none") : kinds.joinIntoString ("+"))
              + ", tokens in " + v["usage"]["input_tokens"].toString() + " / out " + v["usage"]["output_tokens"].toString()
              + (withEffort ? ", effort " + effort : juce::String()));
        if (out.trim().isNotEmpty()) return out;
        if (stop == "max_tokens" && maxTokens < 24000)
        {
            note ("ai writer: the thinking used all the room, trying again with more");
            maxTokens = 24000;
            continue;
        }
        error = stop == "refusal" ? juce::String ("Claude declined to write this one. Try another word or style.")
                                  : "Claude answered with no text (stop: " + (stop.isEmpty() ? juce::String ("unknown") : stop) + ").";
        return {};
    }
    error = "Claude did not finish the text. Try again.";
    return {};
}

bool Eleven::aiTest (const juce::String& apiKey, const juce::String& model, juce::String& error)
{
    const auto t = aiWrite (apiKey, model, {}, "Reply with the single word: ready", error, "low");
    return t.trim().isNotEmpty();
}
}
