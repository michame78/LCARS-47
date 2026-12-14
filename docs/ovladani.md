# LCARS 47 R3 • Ovládání

**Přejeď nahoru** pro kruhovou nabídku. Klepni na cílovou stránku nebo ENG (volná paměť, chyby displeje a dotyku, Wi-Fi, RTC, doba běhu). Klepnutí na diagnostiku vrací nabídku. Střed nabídky nebo tah dolů vrátí původní stránku. Během SETUP je nabídka zablokovaná.

Přejetím vlevo a vpravo přepínáš sedm stránek. Z Bridge se jedním tahem doprava dostaneš na SUBSPACE SCAN, druhým na SYSTEM. Tlačítka se aktivují při uvolnění prstu. Pokud je návrat AUTO zapnutý, po 55 sekundách nečinnosti se ukáže Bridge (kromě běžícího OPS na stránce časovače a servisního režimu).

| Stránka | Jak ji ovládat |
|---|---|
| **BRIDGE CORE** | Klepnutím na nadpis cykluješ jádro → hodiny → služba. Klepnutí na jádro zvýší Warp 1–9. SCAN otevře Tricorder. ALERT přepíná žlutou, červenou a normální stav. Otřes vyvolá dočasný efekt. |
| **TRICORDER** | X a Y jsou zrychlení v osách displeje, G je velikost úhlové rychlosti. HOLD zmrazí průběh, LIVE obnoví měření. PEAK ukáže zaznamenaná maxima. Klepnutí doprostřed střídá průběh, vodováhu a pohyb. Nadpis na živé vodováze nastaví nulu, v pohybu vynuluje měření. RMS je orientační, ne kalibrovaná diagnostika. |
| **ASTROMETRICS** | NOW ukáže místní čas a počasí, NEXT přepíná výhled za 2 a 6 hodin. Bez platných dat se místo hodnoty ukáže pomlčka. |
| **OPS CYCLE** | Levé tlačítko střídá 25, 5 a 15 minut. ENGAGE spustí časovač, HOLD pozastaví. Reset potvrď druhým klepnutím na SURE? do 3,5 sekundy. Odpočet funguje i na pozadí. |
| **COMPUTER LOG** | NEXT listuje zprávou a úkoly. TASKS skočí na úkoly, DONE/UNDO přepne splnění. Úkoly se ukládají do NVS, poslední zpráva je jen v RAM. |
| **SYSTEM** | −/+ mění jas, SND zvuk, AUTO návrat na Bridge. Klepni na střed s procenty pro diagnostiku a přístup k nastavení. |
| **SUBSPACE SCAN** | WI-FI spustí pasivní sken, BLE aktivní sken včetně žádosti o doplňující data se jménem, bez párování. Výsledky jsou podle síly signálu (dBm), max. 12, po čtyřech. Klepnutím na seznam listuješ. BLE bez vysílaného jména zobrazí UNNAMED. |

## Místní terminál

1. Na **SYSTEM** klepni na procenta jasu a poté na **SETUP**. Deska dočasně opustí běžnou Wi-Fi. Pokud právě stahuje počasí, chvíli vyčkej.
2. Telefon připoj k **LCARS-Setup** pomocí aktuálního hesla z displeje. Zůstaň připojený i bez internetu. K jedné relaci se připojí jen jeden klient. Heslo nikomu neposílej.
3. V telefonu otevři **http://192.168.4.1/**. Stránka používá HTTP uvnitř této dočasné heslem chráněné sítě, nikoli HTTPS. Můžeš odeslat zprávu, přidat či smazat úkol, ovládat Warp a Alert nebo změnit Wi-Fi. Pro změnu místa vyplň město i obě souřadnice. Pro samotnou Wi-Fi nech město a souřadnice prázdné. Výsledek se zobrazí pod tlačítkem. Po ověření zápisu se deska restartuje.
4. **CLOSE** nebo odchod ze stránky ukončí režim. Po pěti minutách se vypne automaticky. Na telefonu se vrať na svoji běžnou síť.

Původní nechráněný web `lcars.local` už není dostupný. AI v této verzi není aktivní. Přehled domácího serveru najdeš v nabídce ENG → BASE. Palubní displej převádí češtinu na text bez diakritiky. Přijetí příkazu do fronty není potvrzení uložení; výsledek zkontroluj v obnoveném seznamu. Kapacita jsou čtyři úkoly, každý maximálně 47 bajtů v UTF-8. Zpráva může mít až 219 bajtů.
### SCAN – grafy
Po skenu s výsledky se otevře graf. BLE: klepni na bod nebo na jméno pro další zařízení. Silnější signál je blíž středu, úhel je pouze grafický. Jde o výsledek posledního skenu. Wi-Fi: klepni na kanál pro počet přístupových bodů, nikoli míru rušení. LIST vrátí seznam, klepnutí na jeho nadpis obnoví graf. Pro nové měření zvol v seznamu WI-FI nebo BLE.
### ASTRO a noční režim
NEXT: předpověď +2 h, +6 h, atmosféra, Slunce pro nastavené místo, orientační fáze Měsíce. NOW vrací hodiny. RH je relativní vlhkost, PRECIP +1H pravděpodobnost srážek. SYSTEM → NIGHT ON omezí jas od 22:00 do 06:00 na nejvýše 12 %. Denní jas se obnoví automaticky. Výchozí nastavení je vypnuto.
### Stolní režim
Z běžné stránky táhni dolů. Hodiny zůstanou zobrazené až do klepnutí, které jen zavře hodiny. Tah nahoru otevře menu. Ze SETUP nelze stolní režim zapnout.
### R3 • vzhled a domácí server
- SYSTEM → STYLE / DESK: sedm palet a tři scény stolních hodin (CLOCK, STARS, WARP). Nastavení se ukládá. Hodiny otevři tahem dolů.
- Tah nahoru → ENG → BASE: přehled CPU, RAM, teploty, kontejnerů a dostupnosti Home Assistantu. Pouze čtení v domácí síti 192.168.1.x, obnova po 15 s při otevřené stránce.
- SETUP → Aktualizace firmwaru: ručně otevřená servisní síť, pouze novější podepsaný soubor .ota47. Nainstalovaná verze 1 odmítne verzi 1. Během zápisu neodpojuj napájení. Při problému počítej s obnovou přes USB.
