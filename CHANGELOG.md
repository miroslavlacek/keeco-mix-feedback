# Zmeny

## 0.7.0
- **Referencia zo súboru:** potiahni WAV alebo MP3 do okna, plugin sa ju naučí za pár sekúnd z najhlasnejších častí.
- **Prehľad:** celý track na jeden pohľad po 8 taktoch – hlasitosť, dynamika, šírka a pásma.
- **Verzie mixu:** ulož si stav a po úpravách uvidíš rozdiel na rovnakých taktoch.
- Limity upozornení podľa žánru; opakované postrehy sa spájajú do jedného (t. 33–64).
- AI si vie vypočuť zvlášť stereo boky; pred prvou otázkou plugin ukáže, čo sa posiela do Googlu.
- Tlačidlo **Nahlásiť problém**; opravená hlavička v úzkom okne.

### English
- **Reference from a file:** drag a WAV or MP3 into the window; the plugin learns it in seconds from the loudest parts.
- **Overview:** the whole track at a glance per 8 bars – loudness, dynamics, width and bands.
- **Mix versions:** save the current state and see the difference over the same bars after your changes.
- Alert limits by genre; repeated insights are merged into one (33–64).
- The AI can listen to the stereo sides on their own; before the first question the plugin shows what is sent to Google.
- **Report a problem** button; fixed header in a narrow window.

## 0.6.0
- Angličtina: celý plugin, vysvetlivky, postrehy, odpovede AI aj inštalátor. Prepína sa tlačidlom **EN / SK** v hlavičke.
- Samostatný `MixSight-Update.exe`: iba aktualizuje už nainštalovaný plugin, nič nenastavuje a nepýta sa na prihlásenie.

### English
- English version: the whole plugin, explanations, insights, AI answers and the installer. Switch with the **EN / SK** button in the header.
- Separate `MixSight-Update.exe`: only updates an installed plugin, with no setup or sign-in steps.

## 0.5.1
- Prihlásenie do Gemini priamo v inštalátore: kto je prihlásený, nevidí žiadne okno; nový používateľ klikne
  „Prihlásiť sa cez Google“ a okno Antigravity sa po prihlásení zavrie samo.
- Plugin rozpozná, či si prihlásený, ešte pred prvou otázkou; prihlásenie z pluginu sa tiež zavrie samo.
- Pod názvom „by Keeco“.

## 0.5.0
- Nový názov: **MixSight** (predtým Keeco Mix Feedback). Uložené projekty plugin nájdu aj pod novým menom.
- Inštalátor `MixSight-Setup.exe`: nainštaluje plugin, pripraví AI chat (Antigravity CLI) a ponúkne prihlásenie do Gemini.
- Aktualizácie priamo z pluginu: upozornenie v hlavičke, stiahnutie po potvrdení, kontrola kontrolného súčtu, výzva na reštart DAW.
- AI chat: sprievodca nastavením (inštalácia, pripojenie, povolenie nástrojov, prihlásenie), tlačidlo **Účet Google**, políčko **žáner**.
- Všetko v jednom priečinku `C:\Program Files\Common Files\VST3\MixSight`.

## 0.4.2
- Vysvetlivky pod kurzorom (panel vľavo dole), zarovnané panely.

## 0.4.1
- Rýchlejší AI chat: merania idú priamo s otázkou; v chate už nie je zoznam volaní nástrojov.

## 0.4.0
- AI chat v okne pluginu cez Antigravity CLI (Gemini).
