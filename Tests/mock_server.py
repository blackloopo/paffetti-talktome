#!/usr/bin/env python3
"""Finto server ElevenLabs/Anthropic per provare TALKTOME senza rete e senza chiave.
Risponde con le stesse forme della documentazione ufficiale. Uso: mock_server.py [porta]"""
import time
import base64, json, re, subprocess, sys, tempfile, os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs
import numpy as np

SR = 44100
LOG = []

def synth(text):
    """Un colpo di 'voce' per ogni parola; restituisce (audio, allineamento per carattere)."""
    chars, starts, ends = [], [], []
    audio = [np.zeros(int(0.08 * SR))]
    t = 0.08
    depth = 0
    i = 0
    rng = np.random.default_rng(len(text))
    while i < len(text):
        c = text[i]
        if c == '[': depth += 1
        if depth > 0 or c in ' \n\t':
            chars.append(c); starts.append(t); ends.append(t)
            if c == ']': depth -= 1
            i += 1
            continue
        if not (c.isalnum() or c in "'’"):
            pause = 0.32 if c in '.!?。！？' else (0.16 if c in ',;:、，；：' else 0.0)
            chars.append(c); starts.append(t); ends.append(t)
            if pause:
                audio.append(np.zeros(int(pause * SR))); t += pause
            i += 1
            continue
        j = i
        cjk = lambda ch: '\u3040' <= ch <= '\u30ff' or '\u4e00' <= ch <= '\u9fff'
        if cjk(c): j = i + 1                       # giapponese / cinese: ogni carattere è una sillaba a sé
        else:
            while j < len(text) and (text[j].isalnum() or text[j] in "'’-") and not cjk(text[j]): j += 1
        word = text[i:j]
        dur = max(0.13, 0.062 * len(word))
        n = int(dur * SR)
        x = np.arange(n) / SR
        f0 = 110 + rng.integers(0, 60)
        sig = sum(np.sin(2 * np.pi * f0 * k * x) / k for k in range(1, 12))
        sig += 0.4 * np.sin(2 * np.pi * (700 + rng.integers(0, 900)) * x)
        env = np.minimum(1, x / 0.012) * np.minimum(1, (dur - x) / 0.04)
        audio.append(0.22 * sig * env)
        for k, ch in enumerate(word):
            chars.append(ch); starts.append(t + dur * k / len(word)); ends.append(t + dur * (k + 1) / len(word))
        t += dur
        gap = 0.035
        audio.append(np.zeros(int(gap * SR))); t += gap
        i = j
    audio.append(np.zeros(int(0.25 * SR)))
    return np.concatenate(audio), {"characters": chars, "character_start_times_seconds": starts, "character_end_times_seconds": ends}

_ES = {}
def espeak_word(word):
    """Una parola vera (eSpeak), a 44.1 kHz, senza silenzi in testa e in coda."""
    if word in _ES: return _ES[word]
    import wave
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, 'w.wav')
        subprocess.run(['espeak-ng', '-v', 'en-us', '-s', '145', '-w', f, word], check=True)
        w = wave.open(f); raw = w.readframes(w.getnframes()); sr = w.getframerate(); w.close()
    x = np.frombuffer(raw, dtype='<i2').astype(np.float64) / 32768.0
    n = int(len(x) * SR / sr)
    x = np.interp(np.arange(n) * sr / SR, np.arange(len(x)), x)
    loud = np.where(np.abs(x) > 0.02 * max(1e-9, np.abs(x).max()))[0]
    if len(loud): x = x[max(0, loud[0] - 40): loud[-1] + 200]
    x = 0.5 * x / max(1e-9, np.abs(x).max())
    _ES[word] = x
    return x

def synth_real(text, jitter=0.0):
    """Parlato vero parola per parola, quasi senza pause fra le parole; restituisce anche la verità sui confini."""
    chars, starts, ends = [], [], []
    audio = [np.zeros(int(0.06 * SR))]
    t = 0.06; depth = 0; i = 0; truth = []
    rng = np.random.default_rng(7)
    while i < len(text):
        c = text[i]
        if c == '[': depth += 1
        if depth > 0 or c in ' \n\t':
            chars.append(c); starts.append(t); ends.append(t)
            if c == ']': depth -= 1
            i += 1; continue
        if not (c.isalnum() or c in "'’"):
            pause = 0.30 if c in '.!?' else (0.14 if c in ',;:' else 0.0)
            chars.append(c); starts.append(t); ends.append(t)
            if pause: audio.append(np.zeros(int(pause * SR))); t += pause
            i += 1; continue
        j = i
        cjk = lambda ch: '\u3040' <= ch <= '\u30ff' or '\u4e00' <= ch <= '\u9fff'
        if cjk(c): j = i + 1                       # giapponese / cinese: ogni carattere è una sillaba a sé
        else:
            while j < len(text) and (text[j].isalnum() or text[j] in "'’-") and not cjk(text[j]): j += 1
        word = text[i:j]
        x = espeak_word(word); dur = len(x) / SR
        audio.append(x)
        truth.append({"text": word, "start": t, "end": t + dur})
        js, je = (rng.uniform(-jitter, jitter), rng.uniform(-jitter, jitter)) if jitter else (0.0, 0.0)
        if os.environ.get('MOCK_LATE'):
            # come ElevenLabs: l'inizio dichiarato sta vicino alla vocale, quindi in ritardo (di più se la parola comincia con un soffio)
            late = rng.uniform(0.0, 0.09) + (0.07 if word[0].lower() in 'sfhckptqx' else 0.0)
            js += min(late, dur * 0.45)
        for k, ch in enumerate(word):
            chars.append(ch); starts.append(max(0.0, t + js + dur * k / len(word))); ends.append(max(0.0, t + je + dur * (k + 1) / len(word)))
        t += dur
        gap = 0.008
        audio.append(np.zeros(int(gap * SR))); t += gap
        i = j
    audio.append(np.zeros(int(0.25 * SR)))
    json.dump(truth, open('/tmp/mock_truth.json', 'w'))
    synth_real.count = getattr(synth_real, 'count', 0) + 1
    json.dump(truth, open('/tmp/mock_truth_%d.json' % synth_real.count, 'w'))
    return np.concatenate(audio), {"characters": chars, "character_start_times_seconds": starts, "character_end_times_seconds": ends}

def encode(audio, fmt):
    pcm = (np.clip(audio, -1, 1) * 32767).astype('<i2').tobytes()
    if fmt.startswith('pcm_'):
        return pcm
    with tempfile.TemporaryDirectory() as d:
        raw = os.path.join(d, 'a.raw'); out = os.path.join(d, 'a.mp3')
        open(raw, 'wb').write(pcm)
        br = '192k' if fmt.endswith('192') else '128k'
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', raw,
                        '-codec:a', 'libmp3lame', '-b:a', br, out], check=True)
        return open(out, 'rb').read()

VOICES = [
    {"voice_id": "v_deacon", "name": "Deacon", "category": "premade", "preview_url": "http://127.0.0.1:%PORT%/preview.mp3",
     "labels": {"gender": "male", "age": "middle_aged", "accent": "american", "description": "deep, warm", "use_case": "narration"}},
    {"voice_id": "v_odessa", "name": "Odessa", "category": "premade", "preview_url": "http://127.0.0.1:%PORT%/preview.mp3",
     "labels": {"gender": "female", "age": "old", "accent": "american", "description": "smoky", "use_case": "characters"}},
    {"voice_id": "v_notime", "name": "No Timing", "category": "premade", "preview_url": "",
     "labels": {"gender": "male", "age": "young", "accent": "british"}},
    {"voice_id": "v_nov4", "name": "Old Plan", "category": "premade", "preview_url": "", "labels": {"gender": "male"}},
]
SHARED = [
    {"public_owner_id": "owner1", "voice_id": "lib_reverend", "name": "The Reverend", "accent": "american", "gender": "male", "age": "old",
     "descriptive": "gravelly", "use_case": "narrative_story", "category": "professional", "language": "en",
     "description": "A deep, gravelly Southern voice with the patience of a Sunday morning.", "preview_url": "http://127.0.0.1:%PORT%/preview.mp3",
     "free_users_allowed": False},
    {"public_owner_id": "owner2", "voice_id": "lib_nightshift", "name": "Night Shift", "accent": "american", "gender": "female", "age": "middle_aged",
     "descriptive": "calm", "use_case": "radio", "category": "professional", "language": "en",
     "description": "Late night radio host, close to the microphone.", "preview_url": "", "free_users_allowed": True},
] + [
    {"public_owner_id": "owner%d" % (i + 3), "voice_id": "lib_extra%d" % i, "name": nm, "accent": ac, "gender": g, "age": ag,
     "descriptive": ds, "use_case": uc, "category": "professional", "language": "en", "description": txt,
     "preview_url": "http://127.0.0.1:%PORT%/preview.mp3", "free_users_allowed": True}
    for i, (nm, ac, g, ag, ds, uc, txt) in enumerate([
        ("Deacon Marcus", "american", "male", "old", "deep", "narrative_story", "Slow, patient baritone from the Mississippi Delta."),
        ("Miss Loretta", "american", "female", "old", "warm", "characters", "A grandmother's voice, full of Sunday kitchens."),
        ("Smoke", "american", "female", "middle_aged", "smoky", "conversational", "Husky and unhurried, half a laugh in every line."),
        ("Brother Elijah", "american", "male", "middle_aged", "soulful", "narrative_story", "Soulful, rising, made for the pulpit."),
        ("Kingston Dub", "jamaican", "male", "middle_aged", "raspy", "entertainment_tv", "Jamaican patois, sound-system selector energy."),
        ("Lagos Night", "nigerian", "male", "young", "confident", "social_media", "Nigerian English, sharp and bright."),
        ("Velvet Hours", "american", "female", "young", "sultry", "conversational", "Close, quiet, after midnight."),
        ("Old Gravel", "american", "male", "old", "gravelly", "characters", "A bluesman who has seen every road."),
        # 0.6.0: voci da rap (descritte come nella categoria "hip hop" della libreria vera)
        ("The Street Philosopher", "american", "male", "middle_aged", "gritty", "entertainment_tv", "A gritty male underground hip-hop artist with a Brooklyn accent, deliberate pace, conscious rap."),
        ("The Smooth Operator", "american", "male", "young", "smooth", "entertainment_tv", "A smooth-talking male hip-hop artist, laid-back and conversational, a rapper with a West Coast feel."),
        ("The Southern Queen", "american", "female", "young", "husky", "entertainment_tv", "A female hip-hop artist from Atlanta, husky and commanding, a rapper with an assertive flow."),
    ])
]

class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def send(self, code, obj=None, raw=None, ctype='application/json'):
        body = raw if raw is not None else json.dumps(obj).encode()
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Connection', 'close')
        self.end_headers()
        self.wfile.write(body)

    def err(self, code, status, message): self.send(code, {"detail": {"status": status, "message": message}})

    def auth(self):
        k = self.headers.get('xi-api-key', '')
        if k == 'bad' or k == '':
            self.err(401, "invalid_api_key", "Invalid API key"); return False
        return True

    def do_GET(self):
        u = urlparse(self.path); q = parse_qs(u.query)
        LOG.append(('GET', self.path))
        port = self.server.server_address[1]
        fix = lambda o: json.loads(json.dumps(o).replace('%PORT%', str(port)))
        if u.path == '/preview.mp3':
            a, _ = synth("this is how I sound"); return self.send(200, raw=encode(a, 'mp3_44100_128'), ctype='audio/mpeg')
        if u.path == '/log': return self.send(200, LOG)
        if not self.auth(): return
        if u.path == '/v1/user/subscription':
            tier = 'creator' if self.headers.get('xi-api-key') == 'creator' else 'starter'
            return self.send(200, {"tier": tier, "character_count": 1200, "character_limit": 30000, "status": "active"})
        if u.path == '/v2/voices':
            return self.send(200, {"voices": fix(VOICES), "has_more": False, "total_count": len(VOICES), "next_page_token": None})
        if u.path == '/v1/shared-voices':
            s = q.get('search', [''])[0].lower()
            res = [v for v in fix(SHARED) if not s or any(w in json.dumps(v).lower() for w in s.split())]
            return self.send(200, {"voices": res, "has_more": False, "total_count": len(res)})
        self.send(404, {"detail": "Not Found"})

    def do_POST(self):
        u = urlparse(self.path); q = parse_qs(u.query)
        n = int(self.headers.get('Content-Length', '0'))
        raw = self.rfile.read(n) if n else b''
        try: body = json.loads(raw.decode() or '{}')
        except Exception: body = {}
        LOG.append(('POST', self.path, body))
        fmt = q.get('output_format', ['mp3_44100_128'])[0]

        if u.path == '/v1/messages':
            key = self.headers.get('x-api-key', '')
            def aierr(code, typ, msg): return self.send(code, {"type": "error", "error": {"type": typ, "message": msg}})
            if key in ('', 'bad'): return aierr(401, "authentication_error", "invalid x-api-key")
            if key == 'ai-nocredit': return aierr(400, "invalid_request_error", "Your credit balance is too low to access the Claude API. Please go to Plans & Billing to upgrade or purchase credits.")
            if key == 'ai-org': return aierr(400, "invalid_request_error", "This API key is not scoped to a workspace, so this request must include the anthropic-workspace-id header with the ID of the workspace to use. Add the header, or use an API key that is scoped to a workspace.")
            if body.get('model') == 'no-such-model': return aierr(404, "not_found_error", "model: no-such-model")
            oc = body.get('output_config')
            eff = (oc or {}).get('effort')
            if key == 'ai-noeffort' and oc is not None: return aierr(400, "invalid_request_error", "output_config: Extra inputs are not permitted")
            for k in ('temperature', 'top_p', 'top_k'):
                if k in body: return aierr(400, "invalid_request_error", k + ": this parameter is not supported on this model")
            mt = int(body.get('max_tokens', 0))
            # come Claude Sonnet 5.5: senza indicazioni pensa a fondo prima di scrivere, e il pensiero consuma max_tokens
            think = {'low': 300, 'medium': 2500, 'high': 6000}.get(eff, 6000)
            if key == 'ai-deep': think = 12000
            tb = {"type": "thinking", "thinking": "", "signature": "c2ln"}
            if mt <= think:
                return self.send(200, {"type": "message", "role": "assistant", "model": body.get('model'), "content": [tb], "stop_reason": "max_tokens",
                                       "usage": {"input_tokens": 900, "output_tokens": mt}})
            user = body.get('messages', [{}])[0].get('content', '')
            m = re.search(r'Word: (.*)', user); w = m.group(1).strip() if m else 'it'
            spare = "\n---\nLeave the door on the latch.\nCount the stairs again." if 'three hyphens' in user else ""
            if 'Reply with the single word' in user: text = "ready"
            elif "EDITOR'S PASS" in user:
                # 0.6.0, rap e ritornelli: la passata dell'editor. Torna la bozza con la seconda riga cambiata
                # (e, se c'erano righe fuori misura, con quelle accorciate); il resto parola per parola.
                m2 = re.search(r"Your first draft was:\n(.*?)\n\n?(?:Counted|These lines|EDITOR'S PASS)", user, re.S)
                draft = m2.group(1).strip('\n') if m2 else ''
                out = []; idx = 0; below = False
                for l in draft.split('\n'):
                    if l.strip().startswith('---'): below = True
                    if below or not l.strip(): out.append(l); continue
                    idx += 1
                    if 'toolongtest' in l: out.append("Short now, and it fits the bar."); continue
                    if 'noedit' in user: out.append(l)
                    elif idx == 2: out.append("An edited bar that carries the thought.")
                    else: out.append(l)
                text = '\n'.join(out)
                if 'dropline' in user: text = '\n'.join(out[:-1])
                if 'slowedit' in user: time.sleep(1.2)          # per vedere la riga di stato della seconda passata
            elif 'CHOOSE THE STYLE' in user:
                # AUTO: la scelta dello stile (due righe: codice e perché)
                if 'nochoice' in user: text = "I would rather not say."
                elif 'gospel' in user.lower(): text = "C2\nGospel chords and a slow tempo ask for a sung testimony."
                else: text = "P3\nLate night and a deep groove: low talk fits."
            elif 'WRITE THE PATTERN' in user:
                text = "Here it is:\nX..x..x.X.x.....\n..x.X.....x.X..."
            elif 'WRITE THE AD-LIBS' in user:
                text = "1. Mm-hm\n2. Say it.\n3. The stairs.\n4. Yeah.\n5. Still wet.\n6. Go on."
            elif 'read like generated text' in user:
                # la correzione: le righe che suonavano scritte da una macchina, dette come le direbbe una persona
                text = "[low, unhurried] The city keeps the lights on.\nA street, then the river.\nKeys on the table.\nWe wait." + spare
            elif 'Word: tapestrytest' in user:
                text = "[low, unhurried] The city is a tapestry of neon.\nNot a street, but a river.\nKeys on the table.\nWe wait." + spare
            elif 'RHYME: this is rap' in user:
                text = "[warm, close to the microphone] Corner store light, I count what I owe.\nRain on the glass, taking it slow.\nKeys in my coat, the bus on the hour.\nBread and a paper, no sugar, no flour."
            elif 'miss the metre' in user:
                # la correzione: le righe adesso hanno le sillabe giuste (8, 6, 8, 5)
                text = "[low, unhurried] I came to talk about the night.\nJust nod if you heard me.\nI'm not asking you to believe.\nHold the night for four."
            elif 'METRE (strict)' in user:
                # prima stesura: la seconda riga ha una sillaba di troppo
                text = "[low, unhurried] I came to talk about the night.\nJust nod if you really heard me.\nI'm not asking you to believe.\nHold the night for four."
            elif "THE PRODUCER'S NOTES" in user:
                text = f"[low, unhurried] The first tram knows your name.\nKeys in the door, the street still wet.\n{w} waits on the stairs." + spare
            else:
                text = f"[low, unhurried] They weighed {w} on a kitchen scale.\nIt came out heavier than the house.\n**Nobody** argued!\n\"Leave it where it fell.\"" + spare
            return self.send(200, {"type": "message", "role": "assistant", "model": body.get('model'), "content": [tb, {"type": "text", "text": text}],
                                   "stop_reason": "end_turn", "usage": {"input_tokens": 900, "output_tokens": think + 60}})

        if not self.auth(): return
        m = re.match(r'^/v1/voices/add/([^/]+)/([^/]+)$', u.path)
        if m:
            return self.send(200, {"voice_id": "added_" + m.group(2)})

        m = re.match(r'^/v1/text-to-speech/([^/]+)(/with-timestamps)?$', u.path)
        dm = re.match(r'^/v1/text-to-dialogue(/with-timestamps)?$', u.path)
        if not m and not dm: return self.send(404, {"detail": "Not Found"})
        model = body.get('model_id', '')
        timed = bool((m and m.group(2)) or (dm and dm.group(1)))
        if fmt == 'mp3_44100_192' and self.headers.get('xi-api-key') != 'creator':
            return self.err(403, "output_format_not_allowed", "The output_format mp3_44100_192 requires the Creator tier or above.")
        if m:
            voice = m.group(1); text = body.get('text', '')
            st = (body.get('voice_settings') or {}).get('stability')
            voices = [voice]
        else:
            inputs = body.get('inputs', [])
            if not inputs: return self.send(422, {"detail": [{"loc": ["body", "inputs"], "msg": "field required", "type": "missing"}]})
            voices = [i.get('voice_id', '') for i in inputs]
            text = "\n".join(i.get('text', '') for i in inputs)
            st = (body.get('settings') or {}).get('stability')
            if model not in ('eleven_v3', 'eleven_v4'):
                return self.err(400, "invalid_model", "The model is not supported for dialogue.")
        for v in voices:
            if v.startswith('lib_'):
                return self.err(404, "voice_not_found", f"A voice with the voice_id {v} was not found.")
            if 'nov4' in v and model == 'eleven_v4':
                return self.err(403, "model_access_denied", "The model eleven_v4 is not available on your plan.")
            if 'notime' in v and timed:
                return self.err(400, "bad_request", "Timestamps are not supported for this request.")
            if 'quota' in v:
                return self.err(401, "quota_exceeded", "This request exceeds your quota. You have 12 credits remaining, while 480 credits are required.")
        if model == 'eleven_v3' and st is not None and st not in (0, 0.5, 1, 0.0, 1.0):
            return self.err(400, "invalid_stability", "Invalid stability value for v3: must be one of 0.0, 0.5, 1.0")
        if not text.strip():
            return self.send(422, {"detail": [{"loc": ["body", "text"], "msg": "text must not be empty", "type": "value_error"}]})
        make = (lambda tx: synth_real(tx, float(os.environ.get('MOCK_JITTER', '0')))) if os.environ.get('MOCK_REAL') else synth
        extra = {}
        if dm:
            # come ElevenLabs: i caratteri delle battute arrivano attaccati, senza separatore; "voice_segments" dice dove
            # cambia la voce; e fra una voce e l'altra c'è una pausa che i tempi dichiarati NON contano
            parts, chars, st, en, segs = [], [], [], [], []
            tdecl = 0.0
            for k, inp in enumerate(inputs):
                a, al1 = make(inp.get('text', ''))
                c0 = len(chars)
                chars += al1["characters"]
                st += [tdecl + x for x in al1["character_start_times_seconds"]]
                en += [tdecl + x for x in al1["character_end_times_seconds"]]
                dur = len(a) / SR
                segs.append({"voice_id": inp.get('voice_id', ''), "start_time_seconds": tdecl, "end_time_seconds": tdecl + dur,
                             "character_start_index": c0, "character_end_index": len(chars), "dialogue_input_index": k})
                parts.append(a)
                if k < len(inputs) - 1: parts.append(np.zeros(int(0.45 * SR)))
                tdecl += dur
            audio = np.concatenate(parts)
            al = {"characters": chars, "character_start_times_seconds": st, "character_end_times_seconds": en}
            extra = {"voice_segments": segs}
        else:
            audio, al = make(text)
        data = encode(audio, fmt)
        if timed:
            return self.send(200, dict({"audio_base64": base64.b64encode(data).decode(), "alignment": al, "normalized_alignment": al}, **extra))
        return self.send(200, raw=data, ctype='audio/mpeg')

if __name__ == '__main__':
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    srv = ThreadingHTTPServer(('127.0.0.1', port), H)
    print('mock on', port, flush=True)
    srv.serve_forever()
