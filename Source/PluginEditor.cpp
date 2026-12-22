#include "PluginEditor.h"
#include "AiSetup.h"
#include "AppPaths.h"
#include "Lang.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace
{
namespace col
{
    const juce::Colour bg      { 0xff0f1115 }, header { 0xff151820 }, panel { 0xff171a21 }, tile { 0xff1c2029 };
    const juce::Colour border  { 0xff262b35 }, plot { 0xff12151b }, grid { 0xff232934 };
    const juce::Colour text    { 0xffe8eaed }, muted { 0xff9aa3af }, faint { 0xff7d8794 };
    const juce::Colour accent  { 0xfff5a524 }, ref { 0xff4cc3ff }, good { 0xff5fd068 };
    const juce::Colour warn    { 0xffffb74d }, bad { 0xffff8a65 };
}

using mixsight::tr;
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

juce::Font uiFont (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Font monoFont (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size,
                                          bold ? juce::Font::bold : juce::Font::plain));
}

juce::String fmt (double v, int decimals = 1, bool sign = false)
{
    if (v <= -150.0) return "--";
    if (std::abs (v) < 0.5 * std::pow (10.0, -decimals)) v = 0.0;      // no "-0.0"
    auto s = juce::String (v, decimals);
    return (sign && v > 0) ? "+" + s : s;
}

juce::String timeString (double sec)
{
    const int total = (int) sec;
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2)
         + "." + juce::String ((int) ((sec - total) * 10));
}

void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    g.setColour (col::panel);  g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (col::border); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    g.setColour (col::muted);  g.setFont (uiFont (11.0f, true));
    g.drawText (title, r.reduced (16, 12).removeFromTop (14), juce::Justification::centredLeft);
}

void drawTile (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& label, const juce::String& value, juce::Colour valueColour)
{
    g.setColour (col::tile); g.fillRoundedRectangle (r.toFloat(), 6.0f);
    auto in = r.reduced (10, 7);
    g.setColour (col::muted); g.setFont (uiFont (11.5f));
    g.drawText (label, in.removeFromTop (15), juce::Justification::centredLeft);
    g.setColour (valueColour); g.setFont (monoFont (15.5f));
    g.drawText (value, in, juce::Justification::centredLeft);
}

void drawBar (juce::Graphics& g, juce::Rectangle<int> r, float fraction, juce::Colour c)
{
    g.setColour (col::tile); g.fillRoundedRectangle (r.toFloat(), 4.0f);
    g.setColour (c); g.fillRoundedRectangle (r.toFloat().withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, fraction)), 4.0f);
}

// ---- beginner explanations (left-bottom panel)
enum HelpKey
{
    hStatus, hShort, hMomentary, hIntegrated, hTruePeak, hLra, hHistory,
    hPlr, hPsr, hCorrelation, hWidth, hBassMono,
    hSpectrum, hLegendAvg, hLegendLive, hLegendPeak, hLegendRef, hSpecMode,
    hBandSub, hBandBass, hBandLowMid, hBandMid, hBandHigh,
    hMode, hReference, hRefName, hLearn, hClear, hTabs, hCopy, hAllow, hNewChat, hChat,
    hAccount, hGenre, hUpdate, hLanguage, hOverview, hSaveVersion, hCompare, hReport,
    hNumKeys
};

struct HelpText { const char* title; const char* body; };

constexpr int fromFileId = 100000;      // "From a file…" in the reference list

const HelpText helpTextsSk[hNumKeys] =
{
    { "Stav prehrávania", "Či DAW hrá, aktuálny takt a čas. Meranie sa začína vždy znova od miesta, kde spustíš prehrávanie – hodnoty platia len pre toto prehrávanie." },
    { "Short-term (LUFS)", "Ako hlasno track znie za posledné 3 sekundy, tak ako to vníma ucho. Čím bližšie k 0, tým hlasnejšie. Premaster býva v drope okolo -14 až -10, hotový DnB master okolo -8 až -6." },
    { "Momentary", "Hlasitosť za posledných 0,4 sekundy. Skáče s každým úderom – vidíš na ňom jednotlivé údery, na celkové hodnotenie slúži short-term a integrated." },
    { "Integrated", "Priemerná hlasitosť od spustenia (úplné ticho sa nepočíta). Toto číslo porovnávajú streamovacie služby – Spotify či YouTube hlasnejšie tracky stišujú." },
    { "True peak max (dBTP)", "Najvyšší skutočný vrchol signálu od spustenia, aj medzi vzorkami. Nad 0 hrozí skreslenie v MP3 alebo v reproduktoroch. Premaster drž pod -1 dBTP, nech má mastering rezervu." },
    { "LRA (rozsah hlasitosti)", "O koľko sa líšia tiché a hlasné časti tracku – napríklad intro oproti dropu. Malé číslo = track je stále rovnako hlasný, veľké = výrazné rozdiely medzi časťami." },
    { "Graf hlasitosti", "Short-term hlasitosť od spustenia prehrávania. Vidíš, kde track zosilnie (drop) a kde zoslabne (breakdown), a či sú dropy rovnako hlasné." },
    { "PLR", "Rozdiel medzi najvyšším vrcholom a priemernou hlasitosťou celého prehrávania. Viac dB = údery majú priestor (dynamika), málo dB = mix je silno stlačený." },
    { "PSR", "To isté ako PLR, ale za posledné 3 sekundy. Pod ~6 dB znie mix stlačene a údery strácajú punch. V premastri je dobré mať aspoň ~8 dB." },
    { "Korelácia", "Nakoľko sú ľavý a pravý kanál rovnaké. +1 = mono, okolo 0 = veľmi široké, pod 0 = kanály idú proti sebe a v mone (klub, mobil) sa časť zvuku vyruší." },
    { "Šírka", "Koľko energie je v bokoch (rozdiel ľavého a pravého kanála). 0 % = úplne mono, približne 20–50 % je bežné stereo, veľmi vysoké hodnoty sú citlivé na prehrávanie v mone." },
    { "Bas pod 120 Hz", "Či sú najnižšie basy rovnaké v oboch kanáloch. Klubové aparatúry hrajú sub často mono – stereo bas tam môže zoslabnúť alebo sa rozmazať. Má svietiť „mono OK“." },
    { "Spektrum", "Ako je energia rozložená od basov (vľavo) po výšky (vpravo). Krivka je naklonená o 4,5 dB na oktávu, aby vyvážený mix vyzeral približne vodorovne." },
    { "Priemer od spustenia", "Priemerné spektrum celého prehrávania (hrubá oranžová čiara). Podľa neho posudzuj vyváženie basov, stredov a výšok." },
    { "Živé", "Spektrum práve v tejto chvíli. Rýchlo sa mení s hudbou – hodí sa na sledovanie jednotlivých zvukov." },
    { "Peak hold", "Najvyššia úroveň, ktorú každá frekvencia dosiahla od spustenia. Ukáže rezonancie a piskľavé miesta, ktoré v priemere zaniknú." },
    { "Referencia (prerušovaná čiara)", "Spektrum referenčného tracku zrovnané na rovnakú hlasitosť. Kde je tvoja krivka nad ňou, máš tých frekvencií viac ako referencia; kde je pod ňou, menej." },
    { "Stereo / Mid / Side", "Stereo = celý signál. Mid = stred, čo je rovnaké vľavo aj vpravo (kick, bas, vokál). Side = boky, rozdiel kanálov (šírka, reverby, pady)." },
    { "Sub 20–60 Hz", "Najhlbší bas, ktorý v klube skôr cítiš, ako počuješ. Bez referencie je číslo úroveň pásma voči celkovej hlasitosti; s referenciou rozdiel oproti nej (+ = viac)." },
    { "Bas 60–250 Hz", "Telo kicku a basu. Veľa = mix duní, málo = chýba váha. S referenciou ukazuje rozdiel oproti nej (+ = viac ako referencia)." },
    { "Nízke stredy 250–500 Hz", "Oblasť, kde mix najľahšie zahustne („bahno“). Priveľa = zahltené a nejasné, primálo = tenké. S referenciou ukazuje rozdiel oproti nej." },
    { "Stredy 0,5–4 kHz", "Väčšina nástrojov, snare a vokály; tu je ucho najcitlivejšie. Priveľa = tvrdé a unavujúce, primálo = zvuk je vzadu." },
    { "Výšky 4 kHz+", "Hi-haty, vzduch a iskra. Primálo = tupé, priveľa = ostré a syčivé. V intre bez hi-hatov je prirodzene nízko." },
    { "Premaster / Master", "Premaster = mix pôjde ešte na mastering: plugin hlasitosť nehodnotí, sleduje rezervu a dynamiku. Master = hotový track, posudzuje aj hlasitosť." },
    { "Referencia", "Vyber uložený referenčný track. Plugin s ním porovnáva pásma a spektrum tvojho mixu. Novú referenciu pridáš najrýchlejšie tak, že do okna potiahneš súbor WAV alebo MP3." },
    { "Názov referencie", "Sem napíš názov, pod ktorým sa nová referencia uloží (napr. meno tracku). Ak necháš prázdne, použije sa dátum." },
    { "Naučiť referenciu", "Daj na master hotový track, ktorý sa ti páči, stlač tlačidlo, pusti ho aspoň 30 s (ideálne drop) a stlač „Ukončiť a uložiť“. Plugin si zapamätá jeho vyváženie." },
    { "Vymazať", "Vymaže postrehy a súhrny úsekov v okne pluginu. Merania bežia ďalej." },
    { "Postrehy / Prehľad / AI chat", "Postrehy = upozornenia pluginu s číslom taktu. Prehľad = celý track na jeden pohľad a porovnanie verzií. AI chat = otázky pre Gemini, ktoré vidí merania a vie si vypočuť takty, ktoré práve hrali." },
    { "Kopírovať súhrny", "Skopíruje štatistiky po 8 taktoch (JSON) do schránky, aby si ich mohol vložiť do iného chatu s AI." },
    { "Nastavenie AI", "Ďalší krok, ktorý chýba, aby AI chat fungoval: nainštalovať Antigravity, pripojiť ho k pluginu, povoliť nástroje pluginu alebo sa prihlásiť cez Google." },
    { "Nový rozhovor", "Začne nový rozhovor s AI – zabudne predchádzajúce otázky. Hodí sa pri inom tracku." },
    { "AI chat", "Napíš otázku a stlač Enter. AI dostane aktuálne merania, pri otázkach na zvuk si nahrá a vypočuje takty. Počúvať sa dajú len takty, ktoré v tomto prehrávaní zazneli." },
    { "Účet Google", "Otvorí okno Antigravity na prihlásenie do Gemini cez Google účet. Na zmenu účtu v ňom napíš /logout a prihlás sa znova; okno zavrieš príkazom /quit." },
    { "Žáner", "Napíš, na akom žánri pracuješ (napr. minimal deep DnB, techno, lo-fi). Podľa neho sa nastavia limity upozornení (vidíš ich v paneli Dynamika) a hodnotí aj AI – čo je v jednom žánri chyba, môže byť v inom zámer." },
    { "Aktualizácia", "Na GitHube je novšia verzia MixSight. Po kliknutí uvidíš, čo je nové, a po potvrdení sa stiahne a nainštaluje. Nová verzia sa načíta po reštarte DAW." },
    { "Jazyk / Language", "Prepne plugin do angličtiny. V zvolenom jazyku potom odpovedá aj AI. Postrehy, ktoré už sú vypísané, ostanú v pôvodnom jazyku." },
    { "Prehľad tracku", "Každý stĺpec je 8 taktov, každý riadok jedna vlastnosť. Hneď vidíš, kde je track hlasnejší, užší alebo má viac basov. Prejdi po stĺpcoch a dole uvidíš presné hodnoty." },
    { "Uložiť verziu", "Zapamätá si celý prehratý track ako „Mix 1“, „Mix 2“… Po úpravách ho prehraj znova a porovnaj. Verzie sa ukladajú do projektu v DAW, preto projekt potom ulož." },
    { "Porovnať s verziou", "Tabuľka ukáže rozdiel oproti uloženej verzii na rovnakých taktoch: oranžová = teraz viac, modrá = teraz menej. O rozdieloch vie aj AI chat." },
    { "Nahlásiť problém", "Pripraví správu s verziou pluginu, DAW a systémom. Pred odoslaním ju celú uvidíš. Neobsahuje zvuk, merania ani názvy tvojich súborov." },
};

const HelpText helpTextsEn[hNumKeys] =
{
    { "Playback status", "Whether the DAW is playing, the current bar and time. Measuring always starts fresh from where you press play – the values only describe this playback." },
    { "Short-term (LUFS)", "How loud the track has been over the last 3 seconds, the way the ear hears it. Closer to 0 = louder. A premaster drop usually sits around -14 to -10, a finished DnB master around -8 to -6." },
    { "Momentary", "Loudness of the last 0.4 seconds. It jumps with every hit, so it shows single hits – for the overall picture use short-term and integrated." },
    { "Integrated", "Average loudness since you pressed play (complete silence is ignored). This is the number streaming services compare – Spotify and YouTube turn louder tracks down." },
    { "True peak max (dBTP)", "The highest real peak since you pressed play, including between samples. Above 0 there is a risk of distortion in MP3s or speakers. Keep a premaster below -1 dBTP so mastering has headroom." },
    { "LRA (loudness range)", "How much the quiet and loud parts of the track differ, e.g. intro versus drop. Small number = equally loud all the way, large = big differences between parts." },
    { "Loudness graph", "Short-term loudness since playback started. It shows where the track gets louder (drop) or quieter (breakdown), and whether the drops are equally loud." },
    { "PLR", "Distance between the highest peak and the average loudness of the whole playback. More dB = hits have room (dynamics), few dB = the mix is heavily compressed." },
    { "PSR", "Same as PLR, but for the last 3 seconds. Below ~6 dB the mix sounds squashed and hits lose punch. In a premaster aim for at least ~8 dB." },
    { "Correlation", "How similar the left and right channels are. +1 = mono, around 0 = very wide, below 0 = the channels work against each other and part of the sound cancels in mono (club, phone)." },
    { "Width", "How much energy is in the sides (the difference between left and right). 0 % = fully mono, about 20–50 % is normal stereo, very high values are risky in mono playback." },
    { "Bass below 120 Hz", "Whether the lowest bass is the same in both channels. Club systems often play the sub in mono – stereo bass can get weak or blurry there. It should say “mono OK”." },
    { "Spectrum", "How energy is spread from bass (left) to treble (right). The curve is tilted by 4.5 dB per octave so that a balanced mix looks roughly level." },
    { "Average since start", "The average spectrum of the whole playback (thick orange line). Use this one to judge the balance of lows, mids and highs." },
    { "Live", "The spectrum at this very moment. It moves quickly with the music – useful for watching single sounds." },
    { "Peak hold", "The highest level each frequency has reached since the start. It reveals resonances and harsh spots that disappear in the average." },
    { "Reference (dashed line)", "The spectrum of the reference track, matched in loudness. Where your curve is above it, you have more of those frequencies than the reference; below it, less." },
    { "Stereo / Mid / Side", "Stereo = the whole signal. Mid = the centre, what is the same left and right (kick, bass, vocal). Side = the difference between the channels (width, reverbs, pads)." },
    { "Sub 20–60 Hz", "The deepest bass, felt in a club more than heard. Without a reference the number is the band's level against overall loudness; with one, the difference from it (+ = more)." },
    { "Bass 60–250 Hz", "The body of the kick and bass. Too much = boomy, too little = no weight. With a reference it shows the difference from it (+ = more than the reference)." },
    { "Low mids 250–500 Hz", "Where a mix gets muddy most easily. Too much = crowded and unclear, too little = thin. With a reference it shows the difference from it." },
    { "Mids 0.5–4 kHz", "Most instruments, snare and vocals; the ear is most sensitive here. Too much = hard and tiring, too little = the sound sits too far back." },
    { "Highs 4 kHz+", "Hi-hats, air and sparkle. Too little = dull, too much = sharp and hissy. Naturally low in an intro without hi-hats." },
    { "Premaster / Master", "Premaster = the mix still goes to mastering: the plugin does not judge loudness, it watches headroom and dynamics. Master = finished track, loudness is judged too." },
    { "Reference", "Pick a saved reference track. The plugin compares the bands and spectrum of your mix with it. The quickest way to add a new one: drag a WAV or MP3 file into the window." },
    { "Reference name", "Type the name the new reference is saved under (e.g. the track title). If you leave it empty, the date is used." },
    { "Learn reference", "Put a finished track you like on the master, press the button, play it for at least 30 s (ideally the drop) and press “Finish and save”. The plugin remembers its balance." },
    { "Clear", "Clears the insights listed in the plugin window. Measuring continues." },
    { "Insights / Overview / AI chat", "Insights = the plugin's notes with bar numbers. Overview = the whole track at a glance and version comparison. AI chat = questions for Gemini, which sees the measurements and can listen to the bars that have just played." },
    { "Copy summaries", "Copies the statistics for every 8 bars (JSON) to the clipboard, so you can paste them into another AI chat." },
    { "AI setup", "The next step still missing before the AI chat works: install Antigravity, connect it to the plugin, allow the plugin's tools, or sign in with Google." },
    { "New chat", "Starts a new conversation with the AI – it forgets earlier questions. Useful when you move to another track." },
    { "AI chat", "Type a question and press Enter. The AI gets the current measurements and, for questions about sound, records and listens to bars. Only bars heard in this playback are available." },
    { "Google account", "Opens the Antigravity window to sign in to Gemini with a Google account. To switch accounts type /logout there and sign in again; close the window with /quit." },
    { "Genre", "Type the genre you are working on (e.g. minimal deep DnB, techno, lo-fi). It sets the limits of the alerts (shown in the Dynamics panel) and the AI judges by it too – a mistake in one genre can be intentional in another." },
    { "Update", "A newer version of MixSight is on GitHub. Click to see what is new; once you confirm, it is downloaded and installed. The new version loads after you restart the DAW." },
    { "Language / Jazyk", "Switches the plugin to Slovak. The AI then answers in the chosen language too. Insights that are already listed stay in their original language." },
    { "Track overview", "Each column is 8 bars, each row one property. You see at a glance where the track is louder, narrower or has more bass. Move over the columns for exact values below." },
    { "Save version", "Remembers the whole playback as “Mix 1”, “Mix 2”… Make changes, play it again and compare. Versions are stored in the DAW project, so save the project afterwards." },
    { "Compare with a version", "The table shows the difference from the saved version over the same bars: orange = more now, blue = less now. The AI chat knows about the differences too." },
    { "Report a problem", "Prepares a message with the plugin version, DAW and system. You see all of it before anything is sent. It contains no audio, measurements or names of your files." },
};

const HelpText& helpText (int key)
{
    return kmf::getLanguage() == kmf::Language::en ? helpTextsEn[key] : helpTextsSk[key];
}

juce::Colour severityColour (kmf::Severity s)
{
    return s == kmf::Severity::problem ? col::bad : s == kmf::Severity::warning ? col::warn : col::ref;
}
} // namespace

MixSightEditor::MixSightEditor (MixSightProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    fifoL.resize (1 << 15); fifoR.resize (1 << 15);
    spectrum.setSampleRate (proc.getSampleRateForUi());

    auto styleButton = [this] (juce::TextButton& b)
    {
        b.setColour (juce::TextButton::buttonColourId, col::tile);
        b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2a2f3a));
        b.setColour (juce::TextButton::textColourOffId, col::muted);
        b.setColour (juce::TextButton::textColourOnId, col::text);
        addAndMakeVisible (b);
    };

    for (auto* b : { &modeStereo, &modeMid, &modeSide })
    {
        styleButton (*b);
        b->setClickingTogglesState (true);
        b->setRadioGroupId (1);
    }
    modeStereo.setToggleState (true, juce::dontSendNotification);
    modeStereo.onClick = [this] { spectrum.setMode (kmf::SpectrumAnalyzer::Mode::stereo); };
    modeMid.onClick    = [this] { spectrum.setMode (kmf::SpectrumAnalyzer::Mode::mid); };
    modeSide.onClick   = [this] { spectrum.setMode (kmf::SpectrumAnalyzer::Mode::side); };

    styleButton (learnButton);
    learnButton.onClick = [this] { toggleLearning(); };
    styleButton (languageButton);
    languageButton.onClick = []
    {
        mixsight::saveLanguage (kmf::getLanguage() == kmf::Language::en ? kmf::Language::sk : kmf::Language::en);
    };
    styleButton (copyButton);
    copyButton.onClick = [this] { copySummaries(); };
    styleButton (clearButton);
    clearButton.onClick = [this] { proc.clearLog(); repaint(); };

    modeBox.addItem ("Premaster", 1);
    modeBox.addItem ("Master", 2);
    modeBox.setColour (juce::ComboBox::backgroundColourId, col::tile);
    modeBox.setColour (juce::ComboBox::textColourId, col::text);
    modeBox.setColour (juce::ComboBox::outlineColourId, col::border);
    modeBox.setSelectedId (proc.getMode() == kmf::MasterMode::master ? 2 : 1, juce::dontSendNotification);
    modeBox.onChange = [this] { proc.setMode (modeBox.getSelectedId() == 2 ? kmf::MasterMode::master : kmf::MasterMode::premaster); };
    addAndMakeVisible (modeBox);

    referenceBox.setColour (juce::ComboBox::backgroundColourId, col::tile);
    referenceBox.setColour (juce::ComboBox::textColourId, col::text);
    referenceBox.setColour (juce::ComboBox::outlineColourId, col::border);
    referenceBox.onChange = [this] { onReferenceChosen(); };
    addAndMakeVisible (referenceBox);

    referenceName.setColour (juce::TextEditor::backgroundColourId, col::tile);
    referenceName.setColour (juce::TextEditor::textColourId, col::text);
    referenceName.setColour (juce::TextEditor::outlineColourId, col::border);
    addAndMakeVisible (referenceName);

    refreshReferenceList();

    // ---- AI chat
    for (auto* b : { &tabInsights, &tabOverview, &tabChat })
    {
        styleButton (*b);
        b->setClickingTogglesState (true);
        b->setRadioGroupId (2);
    }
    tabInsights.setToggleState (true, juce::dontSendNotification);
    tabInsights.onClick = [this] { showTab (Tab::insights); };
    tabOverview.onClick = [this] { showTab (Tab::overview); };
    tabChat.onClick     = [this] { showTab (Tab::chat); };

    chatView.setMultiLine (true, true);
    chatView.setReadOnly (true);
    chatView.setCaretVisible (false);
    chatView.setScrollbarsShown (true);
    chatView.setColour (juce::TextEditor::backgroundColourId, col::plot);
    chatView.setColour (juce::TextEditor::outlineColourId, col::border);
    chatView.setColour (juce::TextEditor::focusedOutlineColourId, col::border);
    chatView.setColour (juce::TextEditor::highlightColourId, col::ref.withAlpha (0.3f));
    addChildComponent (chatView);

    chatInput.setColour (juce::TextEditor::backgroundColourId, col::tile);
    chatInput.setColour (juce::TextEditor::textColourId, col::text);
    chatInput.setColour (juce::TextEditor::outlineColourId, col::border);
    chatInput.setFont (uiFont (14.0f));
    chatInput.onReturnKey = [this] { sendChat(); };
    addChildComponent (chatInput);

    styleButton (sendButton);    sendButton.onClick = [this] { if (proc.getAiChat().isBusy()) proc.getAiChat().cancel(); else sendChat(); };
    styleButton (newChatButton); newChatButton.onClick = [this] { proc.getAiChat().newConversation(); refreshChatView (true); };
    styleButton (allowButton);
    allowButton.setColour (juce::TextButton::textColourOffId, col::accent);
    allowButton.onClick = [this] { onSetupButton(); };
    styleButton (accountButton);
    accountButton.onClick = [this]
    {
        juce::String err;
        if (! proc.getAiChat().openSignIn (err))
            proc.getAiChat().refreshSetup();
        refreshChatView (true);
        updateChatControls();
    };

    genreEditor.setColour (juce::TextEditor::backgroundColourId, col::tile);
    genreEditor.setColour (juce::TextEditor::textColourId, col::text);
    genreEditor.setColour (juce::TextEditor::outlineColourId, col::border);
    genreEditor.setText (proc.getGenre(), juce::dontSendNotification);
    genreEditor.onTextChange = [this] { proc.setGenre (genreEditor.getText()); };
    addChildComponent (genreEditor);

    for (auto* c : { (juce::Component*) &sendButton, (juce::Component*) &newChatButton,
                     (juce::Component*) &allowButton, (juce::Component*) &accountButton })
        c->setVisible (false);

    // ---- overview, versions, problem report
    styleButton (reportButton);        reportButton.onClick = [this] { onReportProblem(); };
    styleButton (saveVersionButton);
    saveVersionButton.onClick = [this]
    {
        const auto name = proc.saveVersion();
        proc.addNote (name.isNotEmpty() ? tr ("Uložené: ", "Saved: ") + name + tr (". Ulož aj projekt v DAW.", ". Save the DAW project too.")
                                        : tr ("Najprv prehraj aspoň 8 taktov, potom sa dá verzia uložiť.", "Play at least 8 bars first, then the version can be saved."));
        refreshVersionList();
    };
    styleButton (deleteVersionButton);
    deleteVersionButton.onClick = [this] { proc.deleteVersion (proc.getCompareIndex()); refreshVersionList(); };
    compareBox.setColour (juce::ComboBox::backgroundColourId, col::tile);
    compareBox.setColour (juce::ComboBox::textColourId, col::text);
    compareBox.setColour (juce::ComboBox::outlineColourId, col::border);
    compareBox.onChange = [this] { proc.setCompareIndex (compareBox.getSelectedId() - 2); refreshVersionList(); };
    addChildComponent (compareBox);
    referenceListShown = proc.getReferenceListVersion();

    // ---- updates
    styleButton (updateButton);
    updateButton.setColour (juce::TextButton::buttonColourId, col::accent.withAlpha (0.18f));
    updateButton.setColour (juce::TextButton::textColourOffId, col::accent);
    updateButton.onClick = [this] { onUpdateButton(); };
    updateButton.setVisible (false);
    proc.getUpdater().checkIfDue();
    const auto updatedNote = proc.getUpdater().getInstalledNote();
    if (updatedNote.isNotEmpty()) proc.addNote (updatedNote);

    applyLanguage();
    showTab (Tab::insights);
    setResizable (true, true);
    setResizeLimits (980, 760, 2000, 1400);
    setSize (1180, 880);
    addMouseListener (this, true);          // hover help also over buttons and text fields
    lastTick = juce::Time::getMillisecondCounterHiRes() * 0.001;
    startTimerHz (30);
}

MixSightEditor::~MixSightEditor()
{
    stopTimer();
}

void MixSightEditor::applyLanguage()
{
    languageShown = (int) kmf::getLanguage();
    learnButton.setButtonText (learning ? tr ("Ukončiť a uložiť", "Finish and save") : tr ("Naučiť referenciu", "Learn reference"));
    copyButton.setButtonText (tr ("Kopírovať JSON", "Copy JSON"));
    tabChat.setButtonText ("AI chat");
    tabOverview.setButtonText (tr ("Prehľad", "Overview"));
    reportButton.setButtonText (tr ("Nahlásiť problém", "Report a problem"));
    saveVersionButton.setButtonText (tr ("Uložiť verziu", "Save version"));
    deleteVersionButton.setButtonText (tr ("Zmazať", "Delete"));
    refreshVersionList();
    clearButton.setButtonText (tr ("Vymazať", "Clear"));
    tabInsights.setButtonText (tr ("Postrehy", "Insights"));
    newChatButton.setButtonText (tr ("Nový rozhovor", "New chat"));
    accountButton.setButtonText (tr ("Účet Google", "Google account"));
    languageButton.setButtonText (tr ("EN", "SK"));              // the language it switches to
    referenceName.setTextToShowWhenEmpty (tr ("názov ref.", "ref. name"), col::faint);
    genreEditor.setTextToShowWhenEmpty (tr ("žáner (napr. deep DnB)", "genre (e.g. deep DnB)"), col::faint);
    chatInput.setTextToShowWhenEmpty (tr ("Napíš otázku, napr. „Vypočuj si takty 33–48, udrie drop dosť?“  (Enter = odoslať)",
                                          "Ask a question, e.g. “Listen to bars 33–48, does the drop hit hard enough?”  (Enter = send)"), col::faint);
    refreshReferenceList();
    updateChatControls();
    refreshChatView (true);
    repaint();
}

// ------------------------------------------------------------------ data

void MixSightEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double dt = juce::jlimit (0.001, 0.5, now - lastTick);
    lastTick = now;

    m = proc.getAnalyzer().getMeters();

    if (m.playing && ! wasPlaying)              // new playback: fresh session in the UI too
    {
        history.clear(); lastHistorySec = -1.0;
        if (! learning) spectrum.reset();
        spectrum.setSampleRate (proc.getSampleRateForUi());
    }
    wasPlaying = m.playing;

    const int got = proc.readSpectrumAudio (fifoL.data(), fifoR.data(), (int) fifoL.size());
    if (got > 0) spectrum.push (fifoL.data(), fifoR.data(), got);
    if (m.playing) spectrum.update (dt, true);

    if (m.playing && m.seconds - lastHistorySec >= 0.1)
    {
        history.push_back ((float) m.shortTerm);
        lastHistorySec = m.seconds;
    }

    if (languageShown != (int) kmf::getLanguage()) applyLanguage();   // also when another instance switched it

    if (referenceListShown != proc.getReferenceListVersion())
    {
        referenceListShown = proc.getReferenceListVersion();
        refreshReferenceList();
    }

    if (tab == Tab::chat)
    {
        if (++setupRefreshTicks >= 60) { setupRefreshTicks = 0; proc.getAiChat().refreshSetup(); }   // every 2 s
        refreshChatView (false);
        updateChatControls();
    }
    updateUpdateButton();

    // The AI or the host may change the mode; keep the box in sync.
    const int modeId = proc.getMode() == kmf::MasterMode::master ? 2 : 1;
    if (modeBox.getSelectedId() != modeId) modeBox.setSelectedId (modeId, juce::dontSendNotification);

    repaint();
}

void MixSightEditor::refreshReferenceList()
{
    referenceBox.clear (juce::dontSendNotification);
    referenceBox.addItem (tr ("Bez referencie", "No reference"), 1);
    const auto names = ReferenceStore::listNames();
    for (int i = 0; i < names.size(); ++i)
        referenceBox.addItem (names[i], i + 2);
    referenceBox.addSeparator();
    referenceBox.addItem (tr ("Zo súboru…", "From a file…"), fromFileId);

    const auto current = juce::String::fromUTF8 (proc.getReference().profile.name.c_str());
    const int idx = proc.hasReference() ? names.indexOf (current) : -1;
    referenceBox.setSelectedId (idx >= 0 ? idx + 2 : 1, juce::dontSendNotification);
}

void MixSightEditor::chooseReferenceFile()
{
    chooser = std::make_unique<juce::FileChooser> (tr ("Vyber referenčný track", "Choose a reference track"), juce::File(), ReferenceImporter::wildcard());
    juce::Component::SafePointer<MixSightEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& c)
    {
        if (safe != nullptr && c.getResult().existsAsFile()) safe->proc.importReference (c.getResult());
    });
}

bool MixSightEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && ! proc.isImporting() && ReferenceImporter::canOpen (files[0]);
}

void MixSightEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    if (files.size() == 1) proc.importReference (juce::File (files[0]));
    repaint();
}

void MixSightEditor::onReferenceChosen()
{
    if (referenceBox.getSelectedId() == fromFileId) { refreshReferenceList(); chooseReferenceFile(); return; }
    if (referenceBox.getSelectedId() <= 1) { proc.clearReference(); return; }
    StoredReference r;
    if (ReferenceStore::load (referenceBox.getText(), r))
        proc.applyReference (r);
}

void MixSightEditor::toggleLearning()
{
    auto& an = proc.getAnalyzer();
    if (! learning)
    {
        learning = true;
        spectrum.reset();
        an.startLearning();
        learnButton.setButtonText (tr ("Ukončiť a uložiť", "Finish and save"));
        proc.addNote (tr ("Učím sa referenciu: pusti referenčný track (aspoň 30 s, ideálne celý drop) a potom stlač Ukončiť.", "Learning the reference: play the reference track (at least 30 s, ideally the whole drop), then press Finish."));
        return;
    }

    learning = false;
    learnButton.setButtonText (tr ("Naučiť referenciu", "Learn reference"));
    auto name = referenceName.getText().trim();
    if (name.isEmpty()) name = tr ("Referencia ", "Reference ") + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M");

    StoredReference r;
    r.profile = an.stopLearning (name.toStdString());
    if (! r.profile.valid)
    {
        proc.addNote (tr ("Referencia sa neuložila: počul som menej ako 10 s hudby.", "Reference not saved: less than 10 s of music was heard."), kmf::Severity::warning);
        return;
    }
    r.spectrumCurve = spectrum.getAverage();
    ReferenceStore::save (r);
    proc.applyReference (r);
    referenceName.clear();
    refreshReferenceList();
    proc.addNote (tr ("Referencia „", "Reference “") + name + tr ("“ uložená a zapnutá.", "” saved and switched on."));
}

void MixSightEditor::copySummaries()
{
    juce::SystemClipboard::copyTextToClipboard (proc.getSectionsJson().replace ("},{\"bars\"", "},\n{\"bars\""));
    proc.addNote (tr ("Skopírovaných ", "Copied ") + juce::String (proc.getSectionCount()) + tr (" súhrnov úsekov do schránky.", " section summaries to the clipboard."));
}

// ------------------------------------------------------------------ layout & paint

void MixSightEditor::resized()
{
    auto r = getLocalBounds();
    headerArea = r.removeFromTop (52);
    r.reduce (20, 16);

    auto left = r.removeFromLeft (300);
    r.removeFromLeft (16);

    // Left column lines up with the right one: loudness = spectrum height,
    // dynamics starts with the insights/chat panel, help fills down to its bottom.
    const int topH = juce::jmax (260, (int) (r.getHeight() * 0.44f));
    auto top = r.removeFromTop (topH);
    r.removeFromTop (12);
    alertsArea = r;

    loudArea   = left.removeFromTop (topH);  left.removeFromTop (12);
    dynArea    = left.removeFromTop (144);   left.removeFromTop (12);
    stereoArea = left.removeFromTop (138);   left.removeFromTop (12);
    helpArea   = left;

    spectrumArea = top;
    auto spIn = top.reduced (16, 12);
    auto modeRow = spIn.removeFromTop (24).removeFromRight (210);
    modeSide.setBounds (modeRow.removeFromRight (66)); modeRow.removeFromRight (6);
    modeMid.setBounds (modeRow.removeFromRight (66));  modeRow.removeFromRight (6);
    modeStereo.setBounds (modeRow.removeFromRight (66));
    bandsArea = spIn.removeFromBottom (50);

    auto h = headerArea.reduced (20, 11);
    languageButton.setBounds (h.removeFromRight (34)); h.removeFromRight (8);
    clearButton.setBounds (h.removeFromRight (64)); h.removeFromRight (8);
    learnButton.setBounds (h.removeFromRight (130)); h.removeFromRight (8);
    // Narrow window: the update button is more important than the name of a new reference.
    const bool dropName = updateButton.isVisible() && getWidth() < 1180;
    referenceName.setVisible (! dropName);
    if (! dropName) { referenceName.setBounds (h.removeFromRight (98)); h.removeFromRight (8); }
    referenceBox.setBounds (h.removeFromRight (132)); h.removeFromRight (8);
    modeBox.setBounds (h.removeFromRight (112));     h.removeFromRight (10);
    // On the left: logo 28 + 12 + title 128, then the status pill (at least 100) in whatever is left.
    if (updateButton.isVisible())
        { updateButton.setBounds (h.removeFromRight (juce::jlimit (0, 160, h.getWidth() - 168 - 100 - 8))); h.removeFromRight (8); }
    statusWidth = juce::jlimit (0, 200, h.getWidth() - 168);

    auto alIn = alertsArea.reduced (16, 10);
    auto al = alIn.removeFromTop (22);
    for (auto* b : { &tabInsights, &tabOverview, &tabChat }) { b->setBounds (al.removeFromLeft (84)); al.removeFromLeft (6); }
    al.removeFromLeft (6);
    auto right = [&al] (juce::Component& c, int w)
    {
        if (! c.isVisible()) return;
        c.setBounds (al.removeFromRight (juce::jmin (w, al.getWidth()))); al.removeFromRight (8);
    };
    if (tab == Tab::chat)
    {
        const bool roomy = ! allowButton.isVisible() || al.getWidth() >= 520;      // narrow: only the next setup step
        newChatButton.setVisible (roomy); accountButton.setVisible (roomy);
        right (newChatButton, 110); right (accountButton, 104); right (allowButton, 210);
    }
    else if (tab == Tab::overview)
    {
        right (deleteVersionButton, 70); right (compareBox, 200); right (saveVersionButton, 110);
    }
    else
    {
        right (reportButton, 124); right (copyButton, 110);
    }
    const bool genreFits = tab != Tab::overview && al.getWidth() >= 80;
    genreEditor.setVisible (genreFits);
    if (genreFits) genreEditor.setBounds (al.removeFromLeft (juce::jmin (200, al.getWidth())));

    alIn.removeFromTop (8);
    auto inputRow = alIn.removeFromBottom (30);
    sendButton.setBounds (inputRow.removeFromRight (96)); inputRow.removeFromRight (8);
    chatInput.setBounds (inputRow);
    alIn.removeFromBottom (4);
    chatStatusArea = alIn.removeFromBottom (18);
    alIn.removeFromBottom (4);
    chatView.setBounds (alIn);
}

void MixSightEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    helpZones.clear();
    auto zoneOf = [this] (juce::Component& c, int key) { if (c.isVisible()) addZone (c.getBounds(), key); };
    zoneOf (modeBox, hMode); zoneOf (referenceBox, hReference); zoneOf (referenceName, hRefName);
    zoneOf (languageButton, hLanguage); zoneOf (learnButton, hLearn); zoneOf (clearButton, hClear);
    zoneOf (modeStereo, hSpecMode); zoneOf (modeMid, hSpecMode); zoneOf (modeSide, hSpecMode);
    zoneOf (tabInsights, hTabs); zoneOf (tabOverview, hTabs); zoneOf (reportButton, hReport);
    zoneOf (saveVersionButton, hSaveVersion); zoneOf (compareBox, hCompare); zoneOf (deleteVersionButton, hCompare);
    zoneOf (tabChat, hTabs); zoneOf (copyButton, hCopy);
    zoneOf (allowButton, hAllow); zoneOf (newChatButton, hNewChat);
    zoneOf (accountButton, hAccount); zoneOf (genreEditor, hGenre); zoneOf (updateButton, hUpdate);
    zoneOf (chatView, hChat); zoneOf (chatInput, hChat); zoneOf (sendButton, hChat);

    paintHeader (g, headerArea);
    paintLoudness (g, loudArea);
    paintDynamics (g, dynArea);
    paintStereo (g, stereoArea);
    paintSpectrum (g, spectrumArea);
    paintBands (g, bandsArea);
    if (tab == Tab::chat) paintChat (g, alertsArea);
    else if (tab == Tab::overview) paintOverview (g, alertsArea);
    else paintAlerts (g, alertsArea);
    paintHelp (g, helpArea);
    if (proc.isImporting())
    {
        auto bar = headerArea.withTrimmedTop (headerArea.getHeight() - 4);
        g.setColour (col::ref); g.fillRect (bar.withWidth (juce::roundToInt ((float) bar.getWidth() * proc.getImportProgress())));
    }
}

void MixSightEditor::paintOverChildren (juce::Graphics& g)
{
    if (! dragOver) return;
    g.fillAll (col::bg.withAlpha (0.8f));
    g.setColour (col::ref); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (12.0f), 12.0f, 2.0f);
    g.setFont (uiFont (22.0f, true));
    g.drawText (tr ("Pusti súbor sem – naučím sa ho ako referenciu", "Drop the file here to learn it as the reference"), getLocalBounds(), juce::Justification::centred);
}

void MixSightEditor::mouseMove (const juce::MouseEvent& e)
{
    const auto pos = e.getEventRelativeTo (this).getPosition();
    hoverColumn = tab == Tab::overview && gridColumns > 0 && gridArea.contains (pos)
                ? juce::jlimit (0, gridColumns - 1, (pos.x - gridArea.getX()) * gridColumns / juce::jmax (1, gridArea.getWidth())) : -1;
    for (auto it = helpZones.rbegin(); it != helpZones.rend(); ++it)
        if (it->area.contains (pos))
        {
            if (hoverHelp != it->key) { hoverHelp = it->key; repaint (helpArea); }
            return;
        }
}

void MixSightEditor::paintHelp (juce::Graphics& g, juce::Rectangle<int> r)
{
    if (r.getHeight() < 48) return;
    drawPanel (g, r, {});
    auto in = r.reduced (14, 12);

    juce::AttributedString as;
    as.setWordWrap (juce::AttributedString::byWord);
    if (hoverHelp >= 0 && hoverHelp < hNumKeys)
    {
        as.append (u8 (helpText (hoverHelp).title) + "\n", uiFont (13.0f, true), col::accent);
        as.append (u8 (helpText (hoverHelp).body), uiFont (12.0f), col::text);
    }
    else
        as.append (tr ("Prejdi myšou na ľubovoľný údaj, graf alebo tlačidlo – tu sa zobrazí, čo znamená.", "Move the mouse over any value, graph or button – its meaning appears here."),
                   uiFont (12.0f), col::muted);
    juce::TextLayout layout;
    layout.createLayout (as, (float) in.getWidth());
    g.saveState();
    g.reduceClipRegion (in);
    layout.draw (g, in.toFloat());
    g.restoreState();
}

void MixSightEditor::paintHeader (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour (col::header); g.fillRect (r);
    g.setColour (col::border); g.drawHorizontalLine (r.getBottom() - 1, 0.0f, (float) getWidth());

    auto in = r.reduced (20, 0);
    auto logo = in.removeFromLeft (28).withSizeKeepingCentre (28, 28);
    g.setColour (col::accent); g.fillRoundedRectangle (logo.toFloat(), 6.0f);
    juce::Path wave; const auto lf = logo.toFloat().reduced (6.0f);
    wave.startNewSubPath (lf.getX(), lf.getBottom() - 3); wave.lineTo (lf.getX() + lf.getWidth() * 0.25f, lf.getY() + 5);
    wave.lineTo (lf.getCentreX(), lf.getBottom() - 6); wave.lineTo (lf.getX() + lf.getWidth() * 0.75f, lf.getY() + 1);
    wave.lineTo (lf.getRight(), lf.getCentreY());
    g.setColour (col::bg); g.strokePath (wave, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    in.removeFromLeft (12);

    g.setColour (col::text); g.setFont (uiFont (15.0f, true));
    auto titleArea = in.removeFromLeft (128).withSizeKeepingCentre (128, 34);
    auto titleRow = titleArea.removeFromTop (19);
    g.drawText ("MixSight", titleRow.removeFromLeft (76), juce::Justification::bottomLeft);
    g.setColour (col::faint); g.setFont (monoFont (10.5f));
    g.drawText ("v" + mixsight::versionString(), titleRow, juce::Justification::bottomLeft);
    // signature: light italic, like a handwritten note under the name
    g.setColour (col::muted.withAlpha (0.75f));
    g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::italic)).withExtraKerningFactor (0.02f));
    g.drawText ("by Keeco", titleArea.withTrimmedLeft (1), juce::Justification::topLeft);

    // Status pill
    auto pill = in.removeFromLeft (statusWidth).withSizeKeepingCentre (statusWidth, 28);
    addZone (pill, hStatus);
    const bool on = m.playing;
    g.setColour (learning ? juce::Colour (0xff12283a) : on ? juce::Colour (0xff1e2a1f) : col::tile);
    g.fillRoundedRectangle (pill.toFloat(), 14.0f);
    g.setColour (learning ? col::ref : on ? col::good : col::faint);
    g.fillEllipse (pill.getX() + 12.0f, pill.getCentreY() - 4.0f, 8.0f, 8.0f);
    juce::String status = learning ? tr ("UČÍM SA", "LEARNING") : on ? "PLAYING" : "STOPPED";
    if (on && m.bar > 0) status += tr ("  ·  takt ", "  ·  bar ") + juce::String (m.bar);
    if (on && (statusWidth >= 195 || m.bar <= 0)) status += u8 ("  ·  ") + timeString (m.seconds);
    if (on && ! learning && statusWidth < 150 && m.bar > 0) status = tr ("takt ", "bar ") + juce::String (m.bar);
    g.setFont (monoFont (11.0f));
    g.drawText (status, pill.withTrimmedLeft (26), juce::Justification::centredLeft);
}

void MixSightEditor::paintLoudness (juce::Graphics& g, juce::Rectangle<int> r)
{
    drawPanel (g, r, tr ("HLASITOSŤ", "LOUDNESS"));
    auto in = r.reduced (16, 12); in.removeFromTop (22);

    auto big = in.removeFromTop (38);
    addZone (big, hShort);
    g.setColour (col::muted); g.setFont (uiFont (13.0f));
    g.drawText ("Short-term", big, juce::Justification::centredLeft);
    g.setColour (col::text); g.setFont (monoFont (30.0f, true));
    g.drawText (fmt (m.shortTerm) + " LUFS", big, juce::Justification::centredRight);
    in.removeFromTop (8);

    auto row1 = in.removeFromTop (48); in.removeFromTop (8);
    auto row2 = in.removeFromTop (48); in.removeFromTop (10);
    const int w = (row1.getWidth() - 8) / 2;
    addZone (row1.withWidth (w), hMomentary); addZone (row1.withTrimmedLeft (w + 8), hIntegrated);
    addZone (row2.withWidth (w), hTruePeak);  addZone (row2.withTrimmedLeft (w + 8), hLra);
    drawTile (g, row1.removeFromLeft (w), "Momentary", fmt (m.momentary), col::text);  row1.removeFromLeft (8);
    drawTile (g, row1, "Integrated", fmt (m.integrated), col::text);
    const auto tpColour = m.truePeakMaxDb > 0.0 ? col::bad : m.truePeakMaxDb > -1.0 ? col::warn : col::text;
    drawTile (g, row2.removeFromLeft (w), "True peak max", fmt (m.truePeakMaxDb, 1, true) + " dBTP", tpColour); row2.removeFromLeft (8);
    drawTile (g, row2, "LRA", fmt (m.lra) + " LU", col::text);

    // Short-term history since playback start.
    auto plot = in.withHeight (juce::jmax (40, in.getHeight()));
    addZone (plot, hHistory);
    g.setColour (col::plot); g.fillRoundedRectangle (plot.toFloat(), 4.0f);
    if (history.size() > 1)
    {
        const float lo = -30.0f, hi = 0.0f;
        juce::Path p; bool started = false;
        const size_t n = history.size();
        for (size_t i = 0; i < n; ++i)
        {
            if (history[i] < -100.0f) { started = false; continue; }      // silence / not measured yet
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (n - 1);
            const float v = juce::jlimit (lo, hi, history[i]);
            const float y = plot.getBottom() - (v - lo) / (hi - lo) * plot.getHeight();
            if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
        }
        g.setColour (col::accent); g.strokePath (p, juce::PathStrokeType (1.8f));
    }
    g.setColour (col::faint); g.setFont (uiFont (10.0f));
    g.drawText (tr ("short-term od spustenia (-30…0 LUFS)", "short-term since start (-30…0 LUFS)"), plot.reduced (6, 3), juce::Justification::topLeft);
}

void MixSightEditor::paintDynamics (juce::Graphics& g, juce::Rectangle<int> r)
{
    drawPanel (g, r, tr ("DYNAMIKA", "DYNAMICS"));
    auto in = r.reduced (16, 12); in.removeFromTop (24);
    g.setFont (uiFont (12.0f));

    auto line = [&] (const juce::String& label, double v, juce::Colour c, int key)
    {
        addZone (in.withHeight (40), key);
        auto row = in.removeFromTop (18);
        g.setColour (col::muted); g.drawText (label, row, juce::Justification::centredLeft);
        g.setColour (c); g.setFont (monoFont (12.5f));
        g.drawText (m.playing || std::abs (v) > 1e-9 ? juce::String (v, 1) + " dB" : "--", row, juce::Justification::centredRight);
        g.setFont (uiFont (12.0f));
        in.removeFromTop (4);
        drawBar (g, in.removeFromTop (8), (float) (v / 15.0), c);
        in.removeFromTop (10);
    };
    const double psrLimit = proc.getAnalyzer().getPsrLimit();
    line (tr ("PLR (celé prehrávanie)", "PLR (whole playback)"), m.plrDb, col::ref, hPlr);
    line (tr ("PSR (posledné 3 s)", "PSR (last 3 s)"), m.psrDb, m.psrDb > 0 && m.psrDb < psrLimit ? col::warn : col::ref, hPsr);

    g.setColour (col::faint); g.setFont (uiFont (11.0f));
    auto refText = tr ("Limit PSR ", "PSR limit ") + juce::String (juce::roundToInt (psrLimit)) + " dB";
    if (proc.hasReference())
        refText += tr ("  ·  referencia ", "  ·  reference ") + juce::String (proc.getReference().profile.psrDb, 1) + " dB";
    else
        refText += u8 ("  ·  ") + u8 (kmf::genrePresets[proc.getAnalyzer().getGenrePreset()].name());
    g.drawText (refText, in.removeFromTop (16), juce::Justification::centredLeft);
}

void MixSightEditor::paintStereo (juce::Graphics& g, juce::Rectangle<int> r)
{
    drawPanel (g, r, "STEREO");
    auto in = r.reduced (16, 12); in.removeFromTop (24);
    g.setFont (uiFont (12.0f));

    addZone (in.withHeight (42), hCorrelation);
    addZone (in.withTrimmedTop (42).withHeight (26), hWidth);
    addZone (in.withTrimmedTop (68).withHeight (24), hBassMono);
    auto row = in.removeFromTop (18);
    g.setColour (col::muted); g.drawText (tr ("Korelácia", "Correlation"), row, juce::Justification::centredLeft);
    g.setColour (col::text); g.setFont (monoFont (12.5f)); g.drawText (fmt (m.correlation, 2, true), row, juce::Justification::centredRight);
    in.removeFromTop (6);
    auto meter = in.removeFromTop (8);
    g.setColour (col::tile); g.fillRoundedRectangle (meter.toFloat(), 4.0f);
    g.setColour (col::border); g.drawVerticalLine (meter.getCentreX(), meter.getY() - 3.0f, meter.getBottom() + 3.0f);
    const float x = meter.getX() + (float) (m.correlation + 1.0) * 0.5f * meter.getWidth();
    g.setColour (m.correlation < 0 ? col::bad : col::good);
    g.fillRoundedRectangle (x - 2.0f, meter.getY() - 2.0f, 4.0f, 12.0f, 2.0f);
    in.removeFromTop (10);

    g.setFont (uiFont (12.0f));
    row = in.removeFromTop (18);
    g.setColour (col::muted); g.drawText (tr ("Šírka (podiel side)", "Width (side share)"), row, juce::Justification::centredLeft);
    g.setColour (col::text); g.setFont (monoFont (12.5f)); g.drawText (juce::String (juce::roundToInt (m.width * 100)) + " %", row, juce::Justification::centredRight);
    in.removeFromTop (8);

    g.setFont (uiFont (12.0f));
    row = in.removeFromTop (22);
    g.setColour (col::muted); g.drawText (tr ("Bas pod 120 Hz", "Bass below 120 Hz"), row, juce::Justification::centredLeft);
    const bool mono = m.bassCorrelation >= 0.7;
    auto badge = row.removeFromRight (96).reduced (0, 2);
    g.setColour (mono ? juce::Colour (0xff1e2a1f) : juce::Colour (0xff3a2a12)); g.fillRoundedRectangle (badge.toFloat(), 4.0f);
    g.setColour (mono ? col::good : col::warn);
    g.drawText (mono ? juce::String ("mono OK") : tr ("nie je mono", "not mono"), badge, juce::Justification::centred);
}

void MixSightEditor::paintSpectrum (juce::Graphics& g, juce::Rectangle<int> r)
{
    drawPanel (g, r, tr ("SPEKTRUM  ·  1/6 okt.  ·  sklon 4,5 dB/okt.", "SPECTRUM  ·  1/6 oct.  ·  4.5 dB/oct. tilt"));
    auto in = r.reduced (16, 12); in.removeFromTop (30);
    in.removeFromBottom (58);                      // band tiles
    auto legend = in.removeFromBottom (18); in.removeFromBottom (6);
    auto plot = in;

    addZone (plot, hSpectrum);
    g.setColour (col::plot); g.fillRect (plot);
    const double fMin = kmf::SpectrumAnalyzer::minHz, fMax = kmf::SpectrumAnalyzer::maxHz;
    const float dbTop = -10.0f, dbBottom = -100.0f;
    auto xOf = [&] (double f) { return plot.getX() + (float) (std::log (f / fMin) / std::log (fMax / fMin)) * plot.getWidth(); };
    auto yOf = [&] (double db) { return plot.getY() + (float) ((dbTop - juce::jlimit ((double) dbBottom, (double) dbTop, db)) / (dbTop - dbBottom)) * plot.getHeight(); };

    g.setFont (uiFont (10.0f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        g.setColour (col::grid); g.drawVerticalLine ((int) xOf (f), (float) plot.getY(), (float) plot.getBottom());
        g.setColour (col::faint);
        g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f),
                    juce::Rectangle<float> (xOf (f) + 3, (float) plot.getBottom() - 14, 40, 12), juce::Justification::left);
    }
    for (float db = -20.0f; db > dbBottom; db -= 20.0f)
        { g.setColour (col::grid); g.drawHorizontalLine ((int) yOf (db), (float) plot.getX(), (float) plot.getRight()); }

    auto curve = [&] (const std::vector<double>& v)
    {
        juce::Path p;
        for (size_t i = 0; i < v.size(); ++i)
        {
            const float x = xOf (kmf::SpectrumAnalyzer::frequencyOf ((int) i)), y = yOf (v[i]);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };

    if (proc.hasReference() && proc.getReference().spectrumCurve.size() == (size_t) kmf::SpectrumAnalyzer::numPoints)
    {
        // Loudness-match the reference curve to the current average around 1 kHz…4 kHz.
        const auto& refC = proc.getReference().spectrumCurve; const auto& avg = spectrum.getAverage();
        double offset = 0.0; int cnt = 0;
        for (int i = 0; i < kmf::SpectrumAnalyzer::numPoints; ++i)
        {
            const double f = kmf::SpectrumAnalyzer::frequencyOf (i);
            if (f >= 500 && f <= 4000 && avg[(size_t) i] > -130) { offset += avg[(size_t) i] - refC[(size_t) i]; ++cnt; }
        }
        std::vector<double> shifted (refC);
        if (cnt > 0) for (auto& v : shifted) v += offset / cnt;
        juce::Path rp = curve (shifted), dashed;
        const float dashes[] = { 6.0f, 5.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, rp, dashes, 2);
        g.setColour (col::ref); g.fillPath (dashed);
    }

    g.setColour (col::text.withAlpha (0.35f)); g.strokePath (curve (spectrum.getPeak()), juce::PathStrokeType (1.0f));
    g.setColour (col::accent.withAlpha (0.45f)); g.strokePath (curve (spectrum.getLive()), juce::PathStrokeType (1.2f));
    g.setColour (col::accent); g.strokePath (curve (spectrum.getAverage()), juce::PathStrokeType (2.4f));

    g.setFont (uiFont (11.5f)); g.setColour (col::muted);
    auto item = [&] (juce::Colour c, const juce::String& t, bool dashedLine, int key)
    {
        auto a = legend.removeFromLeft (170);
        addZone (a, key);
        auto sw = a.removeFromLeft (18).withSizeKeepingCentre (16, 2);
        g.setColour (c);
        if (dashedLine) { g.fillRect (sw.withWidth (6)); g.fillRect (sw.withTrimmedLeft (10)); } else g.fillRect (sw);
        a.removeFromLeft (6); g.setColour (col::muted); g.drawText (t, a, juce::Justification::centredLeft);
    };
    item (col::accent, tr ("Priemer od spustenia", "Average since start"), false, hLegendAvg);
    item (col::accent.withAlpha (0.45f), tr ("Živé", "Live"), false, hLegendLive);
    item (col::text.withAlpha (0.35f), "Peak hold", false, hLegendPeak);
    if (proc.hasReference()) item (col::ref, juce::String::fromUTF8 (proc.getReference().profile.name.c_str()), true, hLegendRef);
}

void MixSightEditor::paintBands (juce::Graphics& g, juce::Rectangle<int> r)
{
    const int n = kmf::BandMeter::numBands, gap = 8;
    const int w = (r.getWidth() - gap * (n - 1)) / n;
    const bool hasRef = m.hasReference;
    for (int i = 0; i < n; ++i)
    {
        auto tile = r.removeFromLeft (w); r.removeFromLeft (gap);
        addZone (tile, hBandSub + i);
        const double v = hasRef ? m.deltaDb[(size_t) i] : m.balanceDb[(size_t) i];
        juce::Colour c = col::text;
        if (hasRef) c = std::abs (v) >= 3.0 ? col::warn : std::abs (v) >= 1.5 ? col::text : col::good;
        const juce::String value = ! m.playing && std::abs (v) < 1e-9 ? "--"
                                 : hasRef ? fmt (v, 1, true) + " dB" : fmt (v, 1, true) + " dB rel.";
        drawTile (g, tile, juce::String::fromUTF8 (kmf::BandMeter::bandName (i)), value, c);
        if (hasRef && std::abs (v) >= 3.0)
            { g.setColour (col::accent); g.drawRoundedRectangle (tile.toFloat().reduced (0.5f), 6.0f, 1.0f); }
    }
}

void MixSightEditor::paintAlerts (juce::Graphics& g, juce::Rectangle<int> r)
{
    drawPanel (g, r, {});
    auto in = r.reduced (16, 10);
    in.removeFromTop (22);
    const auto foot = in.removeFromBottom (18);
    in.removeFromBottom (4);
    g.setColour (col::faint); g.setFont (uiFont (11.0f));
    const int port = proc.getLinkPort();
    const auto linkText = port > 0 ? tr ("AI (MCP): pripravené, port ", "AI (MCP): ready, port ") + juce::String (port)
                                     + (proc.getLinkRequests() > 0 ? tr (" · spojené", " · connected") : juce::String())
                                   : tr ("AI (MCP): nedostupné", "AI (MCP): not available");
    g.drawText (tr ("úseky po 8 taktov: ", "8-bar sections: ") + juce::String (proc.getSectionCount()) + u8 ("  ·  ") + linkText,
                foot, juce::Justification::centredLeft);
    in.removeFromTop (8);

    const auto items = proc.getLogNewestFirst (40);
    if (items.empty())
    {
        g.setColour (col::faint); g.setFont (uiFont (13.0f));
        g.drawText (m.playing ? tr ("Zatiaľ bez pripomienok.", "Nothing to report so far.") : tr ("Spusti prehrávanie v DAW – meranie začne od miesta spustenia.", "Press play in the DAW – measuring starts from there."),
                    in.removeFromTop (20), juce::Justification::centredLeft);
        return;
    }

    const juce::Colour aiCol { 0xffb388ff };
    for (const auto& a : items)
    {
        if (in.getHeight() < 20) break;
        const bool fromAi = a.source == MixSightProcessor::Source::ai;
        juce::AttributedString as;
        if (fromAi) as.append ("AI: ", uiFont (13.0f, true), aiCol);
        as.append (a.text, uiFont (13.0f), col::text);
        as.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout layout;
        const int badgeW = 72;
        layout.createLayout (as, (float) (in.getWidth() - badgeW - 10));
        const int h = juce::jmax (20, (int) std::ceil (layout.getHeight()));
        auto row = in.removeFromTop (h);
        const auto badgeText = a.toBar > a.bar ? tr ("t. ", "") + juce::String (a.bar) + u8 ("–") + juce::String (a.toBar)
                             : a.bar > 0 ? tr ("t. ", "bar ") + juce::String (a.bar) : a.seconds > 0 ? timeString (a.seconds) : juce::String ("info");
        const auto c = fromAi ? aiCol : severityColour (a.severity);
        auto badge = row.removeFromLeft (badgeW).removeFromTop (20);
        g.setColour (c.withAlpha (0.18f)); g.fillRoundedRectangle (badge.toFloat(), 4.0f);
        g.setColour (c); g.setFont (monoFont (11.0f));
        g.drawText (badgeText, badge, juce::Justification::centred);
        row.removeFromLeft (10);
        layout.draw (g, row.toFloat());
        in.removeFromTop (8);
    }
}

// ------------------------------------------------------------------ AI chat

void MixSightEditor::showTab (Tab t)
{
    tab = t;
    hoverColumn = -1;
    copyButton.setVisible (t == Tab::insights);
    reportButton.setVisible (t == Tab::insights);
    saveVersionButton.setVisible (t == Tab::overview);
    compareBox.setVisible (t == Tab::overview);
    deleteVersionButton.setVisible (t == Tab::overview && proc.getCompareIndex() >= 0);
    for (auto* c : { (juce::Component*) &chatView, (juce::Component*) &chatInput, (juce::Component*) &sendButton,
                     (juce::Component*) &newChatButton, (juce::Component*) &accountButton })
        c->setVisible (t == Tab::chat);
    if (t == Tab::chat)
    {
        proc.getAiChat().refreshSetup();
        refreshChatView (true);
        updateChatControls();
        if (isShowing()) chatInput.grabKeyboardFocus();
    }
    else
        allowButton.setVisible (false);
    resized();
    repaint();
}

void MixSightEditor::refreshVersionList()
{
    const auto versions = proc.getVersions();
    compareBox.clear (juce::dontSendNotification);
    compareBox.addItem (tr ("Bez porovnania", "No comparison"), 1);
    for (int i = 0; i < (int) versions.size(); ++i) compareBox.addItem (versions[(size_t) i].name, i + 2);
    compareBox.setSelectedId (proc.getCompareIndex() + 2, juce::dontSendNotification);
    const bool del = tab == Tab::overview && proc.getCompareIndex() >= 0;
    if (deleteVersionButton.isVisible() != del) { deleteVersionButton.setVisible (del); resized(); }
    repaint();
}

// The whole playback, one column per 8 bars. With a saved version selected it shows the difference from it.
void MixSightEditor::paintOverview (juce::Graphics& g, juce::Rectangle<int> r)
{
    drawPanel (g, r, {});
    auto in = r.reduced (16, 10);
    in.removeFromTop (30);
    const auto sections = proc.getSections();
    const int n = (int) sections.size();
    gridColumns = 0;
    addZone (in, hOverview);
    if (n == 0)
    {
        g.setColour (col::faint); g.setFont (uiFont (13.0f));
        g.drawText (tr ("Pusti track – po každých 8 taktoch pribudne jeden stĺpec.", "Play the track – one column is added every 8 bars."),
                    in.removeFromTop (20), juce::Justification::centredLeft);
        return;
    }

    const auto versions = proc.getVersions();
    const int ci = proc.getCompareIndex();
    const MixVersion* old = juce::isPositiveAndBelow (ci, (int) versions.size()) ? &versions[(size_t) ci] : nullptr;
    std::vector<kmf::SectionSummary> before ((size_t) n);
    std::vector<bool> matched ((size_t) n, false);
    if (old != nullptr)
        for (int i = 0; i < n; ++i) matched[(size_t) i] = mixversions::overlap (sections[(size_t) i], old->sections, before[(size_t) i]);

    const auto mean = mixversions::average (sections);
    double loudest = -200.0;
    for (const auto& s : sections) loudest = juce::jmax (loudest, s.shortTermLufs);
    const double psrLimit = proc.getAnalyzer().getPsrLimit();
    const bool hasRef = old == nullptr && sections.back().hasReference;

    const int rows = 3 + kmf::BandMeter::numBands;
    auto info = in.removeFromBottom (34);
    auto axis = in.removeFromBottom (15);
    auto marks = in.removeFromTop (12);
    const int labelW = 96;
    axis.removeFromLeft (labelW); marks.removeFromLeft (labelW);
    const int rowH = juce::jlimit (12, 30, in.getHeight() / rows);
    auto labels = in.removeFromLeft (labelW);
    gridArea = in.withHeight (rowH * rows);
    gridColumns = n;
    axis.setY (gridArea.getBottom() + 1);
    const float cw = juce::jmin (60.0f, (float) gridArea.getWidth() / (float) n);
    gridArea.setWidth (juce::roundToInt (cw * (float) n));

    auto value = [] (const kmf::SectionSummary& s, int row)
    {
        return row == 0 ? s.shortTermLufs : row == 1 ? s.psrDb : row == 2 ? s.width * 100.0 : s.balanceDb[(size_t) (row - 3)];
    };
    auto bandShort = [] (int i)                           // "Low mids 250–500 Hz" -> "Low mids"
    {
        const auto s = u8 (kmf::BandMeter::bandName (i));
        return s.substring (0, juce::jmax (1, s.indexOfAnyOf ("0123456789") - 1));
    };
    auto diverging = [] (double v, double full)          // orange = more, blue = less
    {
        const float a = (float) juce::jlimit (0.0, 1.0, std::abs (v) / full);
        return col::tile.interpolatedWith (v > 0 ? col::accent : col::ref, a * 0.9f);
    };

    for (int row = 0; row < rows; ++row)
    {
        const auto label = row == 0 ? tr ("Hlasitosť", "Loudness") : row == 1 ? juce::String ("PSR") : row == 2 ? tr ("Šírka", "Width")
                         : bandShort (row - 3);
        g.setColour (col::muted); g.setFont (uiFont (11.0f));
        g.drawText (label, labels.removeFromTop (rowH), juce::Justification::centredLeft);
        for (int i = 0; i < n; ++i)
        {
            const auto& s = sections[(size_t) i];
            double v = value (s, row);
            juce::Colour c;
            bool text = true;
            if (old != nullptr)
            {
                v -= value (before[(size_t) i], row);
                c = matched[(size_t) i] ? diverging (v, row == 2 ? 20.0 : 3.0) : col::plot;
                text = matched[(size_t) i];
            }
            else if (row == 0) c = col::tile.interpolatedWith (col::accent, (float) juce::jlimit (0.0, 1.0, 1.0 - (loudest - v) / 14.0) * 0.85f);
            else if (row == 1) c = v < psrLimit - 2.0 ? col::bad.withMultipliedBrightness (0.75f) : v < psrLimit ? col::warn.withMultipliedBrightness (0.65f)
                                                                                                  : col::good.withMultipliedBrightness (0.45f);
            else if (row == 2) c = col::tile.interpolatedWith (col::ref, (float) juce::jlimit (0.0, 1.0, v / 50.0) * 0.8f);
            else { v = hasRef ? s.deltaToReferenceDb[(size_t) (row - 3)] : v - mean.balanceDb[(size_t) (row - 3)]; c = diverging (v, 6.0); }

            const auto cell = juce::Rectangle<float> ((float) gridArea.getX() + cw * (float) i, (float) (gridArea.getY() + row * rowH), cw, (float) rowH)
                                  .reduced (cw > 6 ? 1.0f : 0.0f, 1.0f);
            g.setColour (c); g.fillRect (cell);
            if (text && cw >= 34.0f && rowH >= 14)
            {
                g.setColour (c.getPerceivedBrightness() > 0.55f ? col::bg : col::text); g.setFont (monoFont (10.0f));
                const bool sign = old != nullptr || row >= 3;
                g.drawText (row == 2 ? (sign && v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) : fmt (v, 1, sign), cell, juce::Justification::centred);
            }
        }
    }

    // Problems above the columns, bar numbers below.
    for (const auto& a : proc.getLogNewestFirst (300))
        if (a.bar > 0 && a.source != MixSightProcessor::Source::plugin)
            for (int i = 0; i < n; ++i)
                if (a.bar >= sections[(size_t) i].fromBar && a.bar <= sections[(size_t) i].toBar)
                {
                    const float x = (float) marks.getX() + cw * ((float) i + 0.5f), y = (float) marks.getY();
                    juce::Path p; p.addTriangle (x - 4, y + 1, x + 4, y + 1, x, y + 8);
                    g.setColour (a.source == MixSightProcessor::Source::ai ? juce::Colour (0xffb388ff) : severityColour (a.severity));
                    g.fillPath (p);
                }
    g.setColour (col::faint); g.setFont (uiFont (10.0f));
    const int every = juce::jmax (1, (int) std::ceil (34.0f / cw));
    for (int i = 0; i < n; i += every)
    {
        const auto& s = sections[(size_t) i];
        g.drawText (s.fromBar > 0 ? juce::String (s.fromBar) : timeString (s.fromSec).upToFirstOccurrenceOf (".", false, false),
                    juce::Rectangle<float> ((float) axis.getX() + cw * (float) i, (float) axis.getY(), 44.0f, 14.0f), juce::Justification::centredLeft);
    }

    // Exact values of the column under the mouse, otherwise a summary.
    auto describe = [&] (const kmf::SectionSummary& a, const kmf::SectionSummary* b)
    {
        auto one = [b] (const juce::String& name, double x, double y, const juce::String& unit, int dec)
        {
            auto num = [dec] (double v) { return dec > 0 ? juce::String (v, dec) : juce::String (juce::roundToInt (v)); };
            auto t = name + " " + num (x) + unit;
            if (b != nullptr) t += " (" + juce::String (x - y >= 0 ? "+" : "") + num (x - y) + ")";
            return t + u8 ("   ");
        };
        const kmf::SectionSummary& o = b != nullptr ? *b : a;
        return one ({}, a.shortTermLufs, o.shortTermLufs, " LUFS", 1) + one ("PSR", a.psrDb, o.psrDb, " dB", 1)
             + one ("TP", a.maxTruePeakDb, o.maxTruePeakDb, " dB", 1)
             + one (tr ("šírka", "width"), a.width * 100.0, o.width * 100.0, " %", 0);
    };
    juce::String first, second;
    if (hoverColumn >= 0 && hoverColumn < n)
    {
        const auto& s = sections[(size_t) hoverColumn];
        const bool cmp = old != nullptr && matched[(size_t) hoverColumn];
        first = (s.fromBar > 0 ? tr ("Takty ", "Bars ") + juce::String (s.fromBar) + u8 ("–") + juce::String (s.toBar)
                               : timeString (s.fromSec) + u8 ("–") + timeString (s.toSec)) + ":  " + describe (s, cmp ? &before[(size_t) hoverColumn] : nullptr);
        for (int i = 0; i < kmf::BandMeter::numBands; ++i)
        {
            const double v = cmp ? s.balanceDb[(size_t) i] - before[(size_t) hoverColumn].balanceDb[(size_t) i]
                           : hasRef ? s.deltaToReferenceDb[(size_t) i] : s.balanceDb[(size_t) i] - mean.balanceDb[(size_t) i];
            second += bandShort (i) + " " + fmt (v, 1, true) + "   ";
        }
        second = tr ("Pásma (dB): ", "Bands (dB): ") + second;
    }
    else if (old != nullptr)
    {
        kmf::SectionSummary a, b;
        const int c = mixversions::common (sections, old->sections, a, b);
        first = c > 0 ? tr ("Teraz (rozdiel oproti ", "Now (difference from ") + old->name.upToFirstOccurrenceOf ("  (", false, false) + "):  " + describe (a, &b)
                      : tr ("Táto časť v uloženej verzii nie je – prehraj rovnaké takty.", "The saved version does not cover this part – play the same bars.");
        second = tr ("Oranžová = teraz viac, modrá = teraz menej. Porovnané sú len rovnaké takty.", "Orange = more now, blue = less now. Only the same bars are compared.");
    }
    else
    {
        first = tr ("Priemer:  ", "Average:  ") + describe (mean, nullptr);
        second = hasRef ? tr ("Pásma: rozdiel od referencie (oranžová = viac, modrá = menej).", "Bands: difference from the reference (orange = more, blue = less).")
                        : tr ("Pásma: rozdiel od priemeru tracku (oranžová = viac, modrá = menej).", "Bands: difference from the track average (orange = more, blue = less).");
    }
    g.setFont (uiFont (12.0f));
    g.setColour (col::text);  g.drawText (first, info.removeFromTop (17), juce::Justification::centredLeft);
    g.setColour (col::muted); g.drawText (second, info, juce::Justification::centredLeft);
}

void MixSightEditor::onReportProblem()
{
    static const char* steps[] { "ready", "agy missing", "not connected", "tools not allowed", "not signed in" };
    auto& up = proc.getUpdater();
    juce::String body;
    body << "MixSight " << mixsight::versionString() << "\n"
         << "DAW: " << juce::PluginHostType().getHostDescription() << "\n"
         << "System: " << juce::SystemStats::getOperatingSystemName() << (juce::SystemStats::isOperatingSystem64Bit() ? " 64-bit" : "") << "\n"
         << "Sample rate: " << juce::String (proc.getSampleRateForUi(), 0) << " Hz\n"
         << "Window: " << getWidth() << " x " << getHeight() << ", scale " << juce::String (juce::Component::getApproximateScaleFactorForComponent (this), 2) << "\n"
         << "Language: " << (kmf::getLanguage() == kmf::Language::en ? "en" : "sk") << ", mode: "
         << (proc.getMode() == kmf::MasterMode::master ? "master" : "premaster") << "\n"
         << "AI: " << steps[(int) proc.getAiChat().getSetupStep()] << ", update: " << (up.getState() == Updater::State::failed ? "failed" : "ok") << "\n";
    const auto full = tr ("Čo sa stalo:\n\n\nČo si čakal:\n\n\n---\n", "What happened:\n\n\nWhat you expected:\n\n\n---\n") + body;

    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
        .withIconType (juce::MessageBoxIconType::InfoIcon)
        .withTitle (tr ("Nahlásiť problém", "Report a problem"))
        .withMessage (tr ("K hláseniu sa pridajú tieto údaje:\n\n", "This information is added to the report:\n\n") + body
                      + tr ("\nGitHub otvorí formulár, kde problém opíšeš a sám odošleš. Hlásenie je verejné a treba účet na GitHube. "
                            "Bez účtu text skopíruj a pošli ho autorovi.",
                            "\nGitHub opens a form where you describe the problem and send it yourself. The report is public and needs a GitHub account. "
                            "Without one, copy the text and send it to the author."))
        .withButton (tr ("Otvoriť GitHub", "Open GitHub"))
        .withButton (tr ("Kopírovať", "Copy"))
        .withButton (tr ("Zavrieť", "Close"))
        .withAssociatedComponent (this),
        [full] (int result)
        {
            if (result == 1)
                juce::URL (juce::String ("https://github.com/") + mixsight::githubRepo + "/issues/new").withParameter ("body", full).launchInDefaultBrowser();
            else if (result == 2)
                juce::SystemClipboard::copyTextToClipboard (full);
        });
}

void MixSightEditor::sendChat()
{
    auto& chat = proc.getAiChat();
    const auto text = chatInput.getText().trim();
    if (text.isEmpty() || chat.isBusy() || ! AiChat::hasConsent()) return;
    chat.send (text, proc.buildAiContext(), proc.getGenre());
    chatInput.setText ({}, juce::dontSendNotification);
    chatInput.repaint();
    refreshChatView (true);
    updateChatControls();
}

void MixSightEditor::updateChatControls()
{
    auto& chat = proc.getAiChat();
    const bool busy = chat.isBusy();
    sendButton.setEnabled (busy || AiChat::hasConsent());
    chatInput.setEnabled (AiChat::hasConsent());
    sendButton.setButtonText (busy ? tr ("Zastaviť", "Stop") : tr ("Odoslať", "Send"));
    juce::String text;
    switch (chat.getSetupStep())
    {
        case AiChat::SetupStep::installAgy: text = tr ("Nainštalovať Antigravity", "Install Antigravity"); break;
        case AiChat::SetupStep::connect:    text = tr ("Pripojiť AI k pluginu", "Connect AI to the plugin"); break;
        case AiChat::SetupStep::allowTools: text = tr ("Povoliť nástroje pluginu", "Allow the plugin's tools"); break;
        case AiChat::SetupStep::signIn:     text = tr ("Prihlásiť sa cez Google", "Sign in with Google"); break;
        case AiChat::SetupStep::ready:      break;
    }
    if (chat.isSigningIn()) text = tr ("Čakám na prihlásenie…", "Waiting for sign-in…");
    if (! AiChat::hasConsent()) text = tr ("Rozumiem, zapnúť AI chat", "I understand, turn on AI chat");
    const bool show = tab == Tab::chat && text.isNotEmpty();
    if (show && allowButton.getButtonText() != text) allowButton.setButtonText (text);
    allowButton.setEnabled (! chat.isSigningIn());
    accountButton.setEnabled (chat.getAgyExecutable().existsAsFile());
    if (allowButton.isVisible() != show) { allowButton.setVisible (show); resized(); }
}

void MixSightEditor::onSetupButton()
{
    auto& chat = proc.getAiChat();
    if (! AiChat::hasConsent())
    {
        AiChat::giveConsent();
        refreshChatView (true);
        updateChatControls();
        return;
    }
    juce::String msg;
    switch (chat.getSetupStep())
    {
        case AiChat::SetupStep::installAgy:
        {
            juce::String err;
            msg = aisetup::openAgyInstaller (err)
                ? tr ("Otvoril som okno s inštaláciou Antigravity. Po jej dokončení okno zavri a klikni na „Pripojiť AI k pluginu“.", "The Antigravity installer is open. When it finishes, close that window and click “Connect AI to the plugin”.")
                : tr ("Inštaláciu sa nepodarilo spustiť (", "The installer could not be started (") + err + tr ("). Nainštaluj Antigravity ručne: irm https://antigravity.google/cli/install.ps1 | iex", "). Install Antigravity by hand: irm https://antigravity.google/cli/install.ps1 | iex");
            break;
        }
        case AiChat::SetupStep::connect:
        {
            juce::String log;
            msg = chat.connectBridge (log) ? tr ("AI je pripojená k pluginu a nástroje pluginu sú povolené. Ak si sa ešte neprihlásil, klikni na „Účet Google“.", "The AI is connected and the plugin's tools are allowed. If you have not signed in yet, click “Google account”.")
                                           : tr ("Pripojenie sa nepodarilo: ", "Connecting failed: ") + log;
            break;
        }
        case AiChat::SetupStep::allowTools:
        {
            juce::String err;
            msg = chat.allowTools (err) ? tr ("Nástroje pluginu sú povolené – Antigravity sa už nebude pýtať na potvrdenie.", "The plugin's tools are allowed – Antigravity will not ask for confirmation any more.")
                                        : tr ("Povolenie sa nepodarilo: ", "Allowing the tools failed: ") + err;
            break;
        }
        case AiChat::SetupStep::signIn:
        {
            juce::String err;
            if (! chat.openSignIn (err)) msg = tr ("Okno Antigravity sa nepodarilo otvoriť: ", "The Antigravity window could not be opened: ") + err;
            break;
        }
        case AiChat::SetupStep::ready: break;
    }
    if (msg.isNotEmpty()) proc.addNote (msg);
    chat.refreshSetup();
    refreshChatView (true);
    updateChatControls();
}

// ------------------------------------------------------------------ updates

void MixSightEditor::updateUpdateButton()
{
    auto& up = proc.getUpdater();
    juce::String text;
    switch (up.getState())
    {
        case Updater::State::available:   text = tr ("Nová verzia ", "New version ") + up.getRelease().version; break;
        case Updater::State::downloading: text = tr ("Sťahujem ", "Downloading ") + juce::String (juce::roundToInt (up.getProgress() * 100)) + " %"; break;
        case Updater::State::installing:  text = tr ("Inštalujem…", "Installing…"); break;
        case Updater::State::installed:   text = tr ("Reštartuj DAW", "Restart the DAW"); break;
        case Updater::State::failed:      text = tr ("Aktualizácia zlyhala", "Update failed"); break;
        default: break;
    }
    const bool show = text.isNotEmpty();
    if (up.getState() == Updater::State::available && ! updateNoted)
    {
        updateNoted = true;
        proc.addNote (tr ("Je dostupná nová verzia MixSight ", "A new version of MixSight is available: ") + up.getRelease().version
                      + tr (" – klikni na „Nová verzia“ v hlavičke.", " – click “New version” in the header."));
    }
    if (show && updateButton.getButtonText() != text) updateButton.setButtonText (text);
    if (updateButton.isVisible() != show) { updateButton.setVisible (show); resized(); }
}

void MixSightEditor::onUpdateButton()
{
    auto& up = proc.getUpdater();
    const auto r = up.getRelease();
    juce::Component::SafePointer<MixSightEditor> safe (this);

    if (up.getState() == Updater::State::available)
    {
        auto notes = AiChat::cleanMarkdown (Updater::notesForLanguage (r.notes, kmf::getLanguage() == kmf::Language::en));
        if (notes.length() > 900) notes = notes.substring (0, 900) + u8 ("…");
        auto options = juce::MessageBoxOptions()
            .withIconType (juce::MessageBoxIconType::InfoIcon)
            .withTitle (u8 ("MixSight ") + r.version + tr (" je dostupný", " is available"))
            .withMessage (tr ("Máš verziu ", "You have version ") + mixsight::versionString() + tr (".\n\nČo je nové:\n", ".\n\nWhat is new:\n") + (notes.isNotEmpty() ? notes : tr ("(bez popisu)", "(no description)"))
                          + tr ("\n\nAktualizácia sa stiahne z GitHubu a nainštaluje. Nová verzia sa načíta po reštarte DAW.", "\n\nThe update is downloaded from GitHub and installed. The new version loads after you restart the DAW."))
            .withButton (tr ("Stiahnuť a nainštalovať", "Download and install"))
            .withButton (tr ("Neskôr", "Later"))
            .withAssociatedComponent (this);
        juce::AlertWindow::showAsync (options, [safe] (int result)
        {
            if (safe != nullptr && result == 1) safe->proc.getUpdater().downloadAndInstall();
        });
        return;
    }

    juce::String title, message;
    if (up.getState() == Updater::State::installed)
    {
        title = tr ("Aktualizácia je nainštalovaná", "The update is installed");
        message = u8 ("MixSight ") + r.version + tr (" je nainštalovaný. Ulož projekt a reštartuj DAW (FL Studio) – "
                  "až potom sa načíta nová verzia. Vybratie a opätovné vloženie pluginu nestačí.",
                  " is installed. Save your project and restart the DAW (e.g. FL Studio) – only then is the new "
                  "version loaded. Removing and re-adding the plugin is not enough.");
    }
    else if (up.getState() == Updater::State::failed)
    {
        title = tr ("Aktualizácia zlyhala", "Update failed");
        message = up.getError() + tr ("\n\nSkús to neskôr znova, alebo si stiahni inštalátor z ", "\n\nTry again later, or download the installer from ") + r.pageUrl;
    }
    else return;
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle (title).withMessage (message).withButton ("OK").withAssociatedComponent (this),
                                  nullptr);
}

void MixSightEditor::refreshChatView (bool force)
{
    auto& chat = proc.getAiChat();
    const int v = chat.getVersion();
    if (! force && v == chatVersionShown) return;
    chatVersionShown = v;

    const auto msgs = chat.getMessages();
    const juce::Colour aiCol { 0xffb388ff };
    chatView.clear();
    chatView.setCaretPosition (0);

    auto put = [this] (const juce::String& t, juce::Font f, juce::Colour c)
    {
        chatView.setFont (f);
        chatView.setColour (juce::TextEditor::textColourId, c);
        chatView.insertTextAtCaret (t);
    };

    if (msgs.empty())
    {
        const auto problem = chat.getSetupProblem();
        if (! AiChat::hasConsent())
            put (tr ("Skôr než začneš: čo sa posiela do Googlu\n\n"
                     "AI chat používa Gemini od Googlu cez tvoj Google účet. S každou otázkou sa odošle:\n"
                     "  • text otázky a žáner,\n  • merania z pluginu a postrehy,\n"
                     "  • nahrávka vybraných taktov, ak si ich AI chce vypočuť.\n\n"
                     "Kým sa nič nespýtaš, neposiela sa nič. Nahrávky ostávajú aj na tomto počítači v priečinku captures.\n\n"
                     "Google môže tieto údaje použiť na zlepšovanie svojich služieb, ak máš v Antigravity zapnutú telemetriu. "
                     "Pri nevydanej hudbe si ju najprv vypni v nastaveniach Antigravity. Podmienky: antigravity.google/terms\n\n"
                     "Všetko ostatné v plugine funguje aj bez AI.",
                     "Before you start: what is sent to Google\n\n"
                     "The AI chat uses Google's Gemini through your Google account. Every question sends:\n"
                     "  • your question and the genre,\n  • the plugin's measurements and insights,\n"
                     "  • a recording of selected bars, if the AI wants to listen to them.\n\n"
                     "Nothing is sent until you ask something. Recordings also stay on this computer in the captures folder.\n\n"
                     "Google may use this data to improve its services if telemetry is on in Antigravity. "
                     "For unreleased music, turn it off in the Antigravity settings first. Terms: antigravity.google/terms\n\n"
                     "Everything else in the plugin works without the AI."), uiFont (13.5f), col::text);
        else if (problem.isNotEmpty())
            put (problem + "\n", uiFont (13.5f), col::warn);
        else
            put (tr ("Píš otázky k mixu, odpovedá Gemini cez Antigravity. Vidí merania z pluginu a na požiadanie si "
                     "vypočuje takty, ktoré práve hrali.\nPríklady:\n  • Aký je stav mixu?\n  • Vypočuj si takty 33–48, udrie drop dosť?\n"
                     "  • Ktorý nástroj v intre môže robiť zápornú koreláciu?\n\nPracovný priečinok: ",
                     "Ask questions about your mix; Gemini answers through Antigravity. It sees the plugin's measurements and "
                     "can listen to the bars that have just played.\nExamples:\n  • How is the mix doing?\n  • Listen to bars 33–48, does the drop hit hard enough?\n"
                     "  • Which instrument in the intro could cause negative correlation?\n\nWorking folder: ")
                 + chat.getWorkspace().getFullPathName() + "\n", uiFont (13.5f), col::muted);
    }

    using Role = AiChat::Message::Role;
    for (const auto& msg : msgs)
    {
        switch (msg.role)
        {
            case Role::user:  put (tr ("Ty:  ", "You:  "), uiFont (13.5f, true), col::accent); put (msg.text + "\n\n", uiFont (13.5f), col::text); break;
            case Role::ai:    put ("AI:  ", uiFont (13.5f, true), aiCol);          put (msg.text + "\n\n", uiFont (13.5f), col::text); break;
            case Role::tool:  put (u8 ("   ↳ ") + msg.text + "\n", monoFont (11.5f), col::faint); break;
            case Role::error: put (msg.text + "\n\n", uiFont (13.0f), col::bad); break;
            case Role::info:  put (msg.text + "\n\n", uiFont (13.0f), col::muted); break;
        }
    }
    chatView.moveCaretToEnd();
    chatView.scrollEditorToPositionCaret (0, chatView.getHeight() - 20);
}

void MixSightEditor::paintChat (juce::Graphics& g, juce::Rectangle<int> r)
{
    drawPanel (g, r, {});
    auto& chat = proc.getAiChat();
    g.setFont (uiFont (11.5f));
    auto st = chat.getStatus();
    if (st.isNotEmpty())
    {
        const int dots = (int) (juce::Time::getMillisecondCounter() / 400) % 4;
        g.setColour (juce::Colour (0xffb388ff));
        g.drawText ("AI: " + st.trimCharactersAtEnd (u8 ("…")) + juce::String::repeatedString (".", dots),
                    chatStatusArea, juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (col::faint);
        const int port = proc.getLinkPort();
        g.drawText ((port > 0 ? tr ("Plugin čaká na AI na porte ", "The plugin is waiting for the AI on port ") + juce::String (port) : tr ("Spojenie pluginu nie je dostupné", "The plugin connection is not available"))
                    + (chat.getConversationId().isNotEmpty() ? tr ("  ·  rozhovor pokračuje", "  ·  conversation continues") : juce::String()),
                    chatStatusArea, juce::Justification::centredLeft);
    }
}
