// TALKTOME – interfaccia
#pragma once
#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace ui
{
namespace col
{
    const juce::Colour bg0    { 0xff15100c };   // fondo
    const juce::Colour bg1    { 0xff211812 };   // pannelli
    const juce::Colour bg2    { 0xff30231a };   // elementi in rilievo
    const juce::Colour line   { 0xff4d3a29 };
    const juce::Colour cream  { 0xfff4e8d0 };
    const juce::Colour dim    { 0xffb09a7c };
    const juce::Colour amber  { 0xfff7b733 };
    const juce::Colour orange { 0xfff07a1e };
    const juce::Colour red    { 0xffe5492d };
    const juce::Colour green  { 0xff9ad65a };
    const juce::Colour aqua   { 0xff5fd6c4 };
}

juce::Font bebas (float height);
juce::Font courier (float height, bool bold = false);

/** I font incorporati. Vivono finché è aperta almeno un'interfaccia e vengono liberati alla chiusura
    dell'ultima: mai in variabili statiche, che verrebbero distrutte all'uscita del programma, quando
    JUCE ha già smontato le sue strutture (ed è un crash alla chiusura di Live). */
struct Fonts
{
    Fonts();
    juce::Typeface::Ptr bebas, courier, courierBold;
};

struct Refreshable
{
    virtual ~Refreshable() = default;
    virtual void refresh() = 0;
};

//======================================================================================
class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Font getPopupMenuFont() override                               { return bebas (18.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override     { return bebas (juce::jmin (18.0f, (float) h * 0.66f)); }
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool, int, int, bool, bool) override;
private:
    juce::SharedResourcePointer<Fonts> fonts;
};

//======================================================================================
/** Manopola con etichetta: passandoci sopra mostra il valore. */
class Knob : public juce::Component
{
public:
    using Format = std::function<juce::String (double)>;
    Knob (TalkProcessor&, const char* paramId, const juce::String& label, juce::Colour accent, Format fmt = {});
    Knob (const juce::String& label, juce::Colour accent, double min, double max, double def, Format fmt = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override   { repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { repaint(); }
    juce::Slider slider;
private:
    void init (juce::Colour accent);
    juce::String label;
    Format format;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** ◀ NOME ▶ : frecce per scorrere, clic sul nome per l'elenco completo. */
class Stepper : public juce::Component, public Refreshable
{
public:
    std::function<int()> getIndex;
    std::function<void (int)> setIndex;
    juce::StringArray items;
    juce::Colour textColour { col::amber };
    float fontHeight = 18.0f;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh() override { const int i = getIndex ? getIndex() : 0; if (i != shown) { shown = i; repaint(); } }
private:
    int shown = -1;
};

/** Pulsanti a scelta singola affiancati. */
class Seg : public juce::Component, public Refreshable
{
public:
    std::function<int()> getIndex;
    std::function<void (int)> setIndex;
    juce::StringArray items;
    juce::Colour onColour { col::amber };
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh() override { const int i = getIndex ? getIndex() : 0; if (i != shown) { shown = i; repaint(); } }
private:
    int shown = -1;
};

/** Casella della voce (A o B). */
class VoiceSlot : public juce::Component
{
public:
    juce::String letter, name, desc, note;
    bool active = true;
    bool hasSwitch = false, switchOn = false;            // voce B: interruttore ON / OFF a destra
    std::function<void()> onClick, onSwitch;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override   { repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition())) return;
        if (hasSwitch && switchRect().expanded (3).contains (e.getPosition())) { if (onSwitch) onSwitch(); return; }
        if (onClick) onClick();
    }
    juce::Rectangle<int> switchRect() const               { return { getWidth() - 50, (getHeight() - 20) / 2, 42, 20 }; }
};

/** Forma d'onda del take con le parole: zoom (rotella / pizzico / pulsanti), tagli spostabili a mano. */
class WaveView : public juce::Component
{
public:
    explicit WaveView (TalkProcessor& p) : proc (p) {}
    void setTake (ttm::Take::Ptr);
    void setPlayhead (float pos01);
    void paint (juce::Graphics&) override;
    void resized() override                               { rebuild(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override     { hoverCut = -1; hoverBtn = -1; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scaleFactor) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void modeChanged()                                    { repaint(); }
    void zoomBy (float factor, float atX);
    void zoomFit();
    double viewStart() const                              { return v0; }
    double viewEnd() const                                { return v1; }
private:
    void rebuild();
    void setView (double a, double b);
    int wordAt (float pos01) const;
    float xOfPos (double pos01) const                     { return (float) ((pos01 - v0) / juce::jmax (1.0e-9, v1 - v0) * getWidth()); }
    double posOfX (float x) const                         { return v0 + (double) x / juce::jmax (1, getWidth()) * (v1 - v0); }
    int cutAt (float x, float y) const;                   // indice*2 (+1 se fine) del taglio sotto il mouse, -1 se nessuno
    int buttonAt (juce::Point<int>) const;                // 0 = meno, 1 = più, 2 = tutto
    juce::Rectangle<int> buttonRect (int i) const;
    TalkProcessor& proc;
    ttm::Take::Ptr take;
    std::vector<float> lo, hi;
    float playhead = -1.0f;
    double v0 = 0.0, v1 = 1.0;                            // parte visibile (frazione del take)
    int dragging = 0;       // 1 = inizio ritaglio, 2 = fine ritaglio, 3 = taglio di una parola, 4 = scorrimento
    int dragCut = -1, hoverCut = -1, hoverBtn = -1;
    double dragViewStart = 0;
};

/** Disegno della metrica: un punto per passo. Con CUSTOM i punti si cliccano (colpo, colpo forte, niente);
    un clic sulle altre metriche apre il menu per farne una propria o farsela scrivere da Claude. */
class PatternView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PatternView (TalkProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void update();
    /** Per le prove: un clic sul passo k della battuta bar. */
    void testClick (int bar, int k);
private:
    void layout (int len, int perBar, float& padX, float& top, float& rowH, float& cw) const;
    void clickStep (int index);
    TalkProcessor& proc;
    int shownPattern = -1, shownStep = -2;
    juce::String shownSteps;
};

/** La melodia riconosciuta, disegnata nota per nota; ci si trascina sopra il file canticchiato. */
class MelodyView : public juce::Component
{
public:
    explicit MelodyView (TalkProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update();
    bool dragOver = false;
private:
    TalkProcessor& proc;
    const void* shown = nullptr; int shownStep = -2, shownFit = -1;
    std::unique_ptr<juce::FileChooser> chooser;
};

/** Maniglia da trascinare dentro Live. */
class DragHandle : public juce::Component
{
public:
    explicit DragHandle (TalkProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override   { repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { repaint(); }
    void mouseDown (const juce::MouseEvent&) override    { started = false; }
    void mouseDrag (const juce::MouseEvent&) override;
private:
    TalkProcessor& proc;
    bool started = false;
};

//======================================================================================
/** Pannello delle voci: le tue + ricerca nella libreria ElevenLabs. */
class VoiceBrowser : public juce::Component, private juce::ListBoxModel
{
public:
    explicit VoiceBrowser (TalkProcessor&);
    void open (bool forB);
    /** Apre la libreria sulle voci adatte allo stile scelto (la prima ricerca parte subito). */
    void openForStyle (bool forB);
    void showLibrary (bool lib)     { library = lib; resized(); sync(); }
    void sync();
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onClose;
private:
    int getNumRows() override;
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override;
    const std::vector<ttm::VoiceInfo>& current() const;
    void choose (int row);
    void search (int page);
    void pickRow (int row);
    /** Rifà l'elenco di sinistra: in cima le voci adatte allo stile scelto (se c'è), poi tutti i tipi. */
    void rebuildRows();

    /** elenco dei tipi di voce (ricerche pronte), con le intestazioni dei gruppi */
    struct TypeModel : juce::ListBoxModel
    {
        explicit TypeModel (VoiceBrowser& o) : owner (o) {}
        int getNumRows() override                                   { return (int) rows.size(); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
        void listBoxItemClicked (int, const juce::MouseEvent&) override;
        VoiceBrowser& owner;
        /** una riga dell'elenco: un'intestazione, oppure una ricerca pronta (un tipo di voce, o una voce adatta allo stile) */
        struct Row { bool header = false, forStyle = false; juce::String label, query, gender, age, lang, fallback; };
        std::vector<Row> rows;
    };

    TalkProcessor& proc;
    bool targetB = false, library = false;
    int page = 0;
    Seg tabs, genderSeg, ageSeg;
    juce::TextEditor searchEd;
    juce::TextButton searchBtn { "SEARCH" }, moreBtn { "MORE" }, closeBtn { "CLOSE" }, englishBtn { "ENGLISH ONLY" };
    TypeModel typeModel { *this };
    juce::ListBox list, typeList;
    int gender = 0, age = 0, activeType = -1;      // activeType: la riga dell'elenco di sinistra che ha fatto la ricerca
    juce::String activeLang, activeFallback;        // lingua e ripiego di quella ricerca
    int rowsProfile = -2, rowsLanguage = -1;        // per quale stile e quale lingua è fatto l'elenco
    int styleRows = 0;                              // quante righe in cima sono "per lo stile"
};

/** Pannello impostazioni: chiavi, modello, cartella, registro. */
class SetupPanel : public juce::Component
{
public:
    explicit SetupPanel (TalkProcessor&);
    void open();
    void sync();
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onClose;
    /** I campi vanno nel processore e nel file delle impostazioni (anche senza premere SAVE). */
    void commit();
    /** Per le prove: scrive nel campo della chiave AI come farebbe l'utente. */
    void testTypeAiKey (const juce::String& k)   { aiKeyEd.setText (k, false); }
    void testClose()                             { closeBtn.onClick(); }
    void testAi()                                { aiTestBtn.onClick(); }
private:
    TalkProcessor& proc;
    juce::TextEditor keyEd, aiKeyEd, aiModelEd, logEd;
    juce::TextButton saveBtn { "SAVE & TEST" }, folderBtn { "CHOOSE FOLDER" }, showBtn { "SHOW IN FINDER" },
                     copyBtn { "COPY LOG" }, closeBtn { "CLOSE" }, aiTestBtn { "SAVE & TEST AI" };
    Seg modelSeg;
    std::unique_ptr<juce::FileChooser> chooser;
};

/** Un foglio da scrivere a parole proprie. kind 0 = THE TRACK (il pezzo raccontato: resta nel progetto);
    kind 1 = MY WORDS (il quaderno: parole, nomi e modi di dire dell'utente, valgono in tutti i progetti). */
class TrackPanel : public juce::Component
{
public:
    explicit TrackPanel (TalkProcessor&, int kind = 0);
    void open();
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onClose;
    void testType (const juce::String& t)        { ed.setText (t, true); }
    void testClose()                             { closeBtn.onClick(); }
private:
    juce::String& target() const;
    TalkProcessor& proc;
    const int kind;
    juce::TextEditor ed;
    juce::TextButton closeBtn { "CLOSE" }, clearBtn { "CLEAR" };
};
}

//======================================================================================
class TalkEditor : public juce::AudioProcessorEditor,
                   public juce::FileDragAndDropTarget,
                   private juce::Timer,
                   private juce::ListBoxModel
{
public:
    explicit TalkEditor (TalkProcessor&);
    ~TalkEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragMove (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    /** solo per il banco di prova: 0 chiude, 1 voci, 2 libreria, 3 setup, 5 track, 6 my words */
    void testOpen (int which);
    ui::SetupPanel& testSetup()   { return setup; }
    ui::TrackPanel& testTrack()   { return track; }
    ui::TrackPanel& testWords()   { return words; }
    ui::PatternView& testPattern(){ return patView; }
    juce::String testHitB();
    /** per le prove: mette il cursore del copione sulla riga data e preme SAY (0), WHISPER (1) o SING (2) */
    void testMarkLine (int line, int kind);

private:
    void timerCallback() override;
    void sync();
    int getNumRows() override;
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void deleteKeyPressed (int) override;
    void backgroundClicked (const juce::MouseEvent&) override {}
    void panel (juce::Graphics&, juce::Rectangle<int>, const juce::String& title, juce::Colour accent);

    TalkProcessor& proc;
    ui::Look look;
    juce::TooltipWindow tips { this, 700 };
    int lastChange = -1;
    float lamp = 0.0f;
    int spin = 0;
    juce::String shownStatus;

    juce::TextButton setupBtn { "SETUP" };
    // STYLE: i profili dell'Atlante
    ui::Stepper styleStep;
    juce::TextButton undoBtn { "UNDO" }, keepBtn { "KEEP MINE" }, wordsBtn { "MY WORDS" }, voicesBtn { "VOICES" };
    juce::String shownStyleLine;
    // 1 · parola
    juce::TextEditor wordEd;
    juce::OwnedArray<juce::TextButton> styleBtns;
    ui::Stepper moodStep, langStep;
    ui::Seg lengthSeg;
    juce::TextButton writeBtn { "WRITE" }, aiBtn { "AI" };
    // 2 · copione
    juce::TextEditor scriptEd;
    juce::TextButton sayBtn { "SAY" }, whisperBtn { "WHISPER" }, singLineBtn { "SING ~" };
    void markScriptLines (int kind);
    // 3 · voce
    ui::VoiceSlot slotA, slotB;
    ui::Knob intensity;
    ui::Seg takesSeg;
    juce::TextButton talkBtn { "TALK" }, adlibBtn { "AD-LIB" };
    // take
    juce::ListBox takeList;
    ui::Seg modeSeg;
    ui::WaveView wave;
    juce::TextButton playBtn { "PLAY" }, revBtn { "REVERSE" }, wetBtn { "DRAG WITH FX" };
    ui::Seg slicePlaySeg;
    int shownMode = -1;
    void updateModeControls();
    ui::DragHandle dragHandle;
    ui::Knob pitchKnob, releaseKnob;
    ui::Knob speedKnob, wordKnob;             // SPEED: tutta la voce; WORD: la parola scelta
    int lastSliceSeq = 0, shownSelWord = -2;
    float shownWordSpeed = -1.0f, shownSpeed = -1.0f;
    /** Fa sentire la parola scelta (dopo che WORD è stato girato). */
    void auditionPickedWord();
    // flow
    ui::Stepper patStep;
    ui::PatternView patView;
    ui::Seg unitSeg, rateSeg, breathSeg;
    juce::TextButton loopBtn { "LOOP" }, fitBtn { "WHOLE WORDS" }, dubBtn { "DUB" }, softBtn { "SOFT END" };
    ui::Knob swingKnob, gateKnob, accentKnob, fluidKnob, feelKnob, humanKnob;
    // SING
    juce::TextButton stretchBtn { "STRETCH" }, tuneBtn { "TUNE" }, meterBtn { "METER" }, chantBtn { "CHANT" }, melodyBtn { "MELODY" };
    ui::Stepper keyStep, scaleStep, fitStep, rhythmStep, harmStep;
    ui::Knob lockKnob, formantKnob, harmKnob;
    ui::MelodyView melodyView;
    int lastSingKey = -1;
    // carattere
    ui::Stepper charStep, noiseStep, echoStep;
    ui::Knob loKnob, hiKnob, gritKnob, driveKnob, wobbleKnob, squashKnob, noiseKnob, echoKnob, fbKnob, spaceKnob, sizeKnob, outKnob;

    std::vector<ui::Refreshable*> refreshables;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtts;
    ui::VoiceBrowser browser;
    ui::SetupPanel setup;
    ui::TrackPanel track, words;
    juce::TextButton trackBtn { "TRACK" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkEditor)
};
