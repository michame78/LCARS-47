# LCARS 47 · Palubní počítač na stůl

**R3 | Waveshare ESP32-S3-Touch-LCD-2.1 | 480 × 480 px**

Na stole ukazuje čas a počasí. V ruce funguje jako vodováha, měřič pohybu nebo skener okolních sítí. Sedm dotykových obrazovek spojuje kruhové menu inspirované rozhraním LCARS ze Star Treku. Většinu funkcí včetně časovače, úkolů a senzorů můžeš používat bez internetu.

![Kruhová nabídka, animované warp jádro na můstku a stolní hodiny](docs/images/bridge.gif)

**↑ Nabídka** · **← → Přepínání stránek** · **↓ Stolní hodiny** · **Klepnutí na hodiny** vrátí původní stránku.

[Ovládání a gesta](docs/ovladani.md) · [Zdrojové kódy](WaveshareDeskBot/) · [Sestavení a Wi-Fi](#zprovoznění) · [Stojánek pro 3D tisk](stand/README.md)

*Náhledy vznikly na počítači pomocí [vykreslovacího kódu R3](WaveshareDeskBot/DeskBotWowRenderer.cpp) a fontů LVGL. Čas, počasí, signály a názvy zařízení jsou ukázkové. Nejde o fotografie displeje.*

## Co změří Tricorder a co ukáže radar

![Tricorder se třemi průběhy, počet přístupových bodů na kanálech Wi-Fi a radar Bluetooth LE](docs/images/sensors.png)

- **TRICORDER** kreslí zrychlení ve dvou osách displeje a rychlost otáčení. Klepnutím doprostřed přepneš na vodováhu nebo přehled pohybu. Polož desku na referenční plochu a klepni na nadpis vodováhy pro nastavení nuly.
- **WI-FI** spočítá přístupové body na jednotlivých kanálech pásma 2,4 GHz. Klepni na sloupec pro přesný počet. Výška sloupce neměří rušení ani přenesená data.
- **BLE** zobrazí až 12 zařízení bez párování. Čím silnější signál, tím blíž je bod ke středu. Úhel neudává směr. Jméno se objeví, pokud ho zařízení vysílá. **LIST** otevře seznam a umožní nový sken.

## Počasí, Měsíc a čas na soustředění

![Astrometrics s místním časem a počasím, fáze Měsíce a běžící časovač OPS](docs/images/time.png)

V **ASTROMETRICS** přepíná tlačítko **NEXT** výhled za dvě a šest hodin, atmosférické údaje, východ a západ Slunce a orientační fázi Měsíce. Počasí dodává [Open-Meteo](https://open-meteo.com/). Čas se synchronizuje přes NTP a uchovává ho modul RTC.

**OPS CYCLE** nabízí 25 minut práce a přestávky na 5 nebo 15 minut. Odpočet běží i při přepnutí na jinou stránku. V **COMPUTER LOG** najdeš zprávu z telefonu a čtyři úkoly. Úkoly zůstanou uložené i po restartu.

## Vzhled a domácí server

![Můstek v paletě Voyager, nastavení jasu a stolní hodiny s hvězdným pozadím](docs/images/style.png)

V **SYSTEM → STYLE / DESK** vyber jednu ze sedmi palet a scénu **CLOCK**, **STARS** nebo **WARP**. Volba **NIGHT** omezí jas od 22:00 do 06:00 na nejvýše 12 %. Na **BRIDGE CORE** klepnutím na jádro měníš Warp 1–9, tlačítkem **ALERT** přepínáš stav pohotovosti.

**Nabídka → ENG → BASE** otevře volitelný přehled domácího serveru: CPU, RAM, teplotu, kontejnery a stav Home Assistantu. Čte pouze stavový JSON, neslouží k ovládání domácnosti. Pro vlastní server uprav adresu, kontrolu podsítě a případně formát dat v [Base47.cpp](WaveshareDeskBot/Base47.cpp).

## Zprovoznění

Použij **Waveshare ESP32-S3-Touch-LCD-2.1** s řadičem ST7701, 16 MB flash a 8 MB OPI PSRAM. Firmware cílí na tuto desku, nikoli na variantu **2.1B** nebo **AMOLED**. Využívá dotyk CST820, IMU QMI8658, RTC PCF85063 a vestavěný bzučák.

1. Připrav Arduino CLI, Python 3, jádro `esp32:esp32@3.0.7`, `lvgl@8.3.10` a `ArduinoJson@7.4.2`.
2. V [build.py](build.py) uprav cestu k Arduino CLI a pracovnímu adresáři. V kořeni projektu spusť `python build.py --clean`. Skript nastaví displejové knihovny, rozdělení flash a USB CDC. **Kompilace na desku nic nezapisuje.**
3. První firmware nahraj přes USB se stejným nastavením desky jako v `build.py`. Po startu otevři **SYSTEM → procenta jasu → SETUP**.
4. Připoj telefon k **LCARS-Setup** heslem z displeje a otevři `http://192.168.4.1/`. Pro samotnou Wi-Fi nech město i souřadnice prázdné. Servisní síť se po pěti minutách vypne.

### Aktualizace a ověření

Přes servisní síť lze nahrát pouze novější podepsaný soubor `.ota47`. Repozitář obsahuje veřejný ověřovací klíč, nikoli soukromý klíč pro podpis. Pro vlastní vydání si připrav vlastní pár klíčů **před prvním nahráním přes USB**. Viz [postup OTA](ota_tools/README.md).

R3 prošla na desce startovací kontrolou `boot=1048575`. Přechod mezi OTA sloty zatím nebyl ověřen na hardwaru. Lokální kontroly: `python check.py`, `node webtest.cjs` a `python ota_tools/test_ota47.py` (vyžaduje `cryptography`). Testy gest a navigace najdeš v [hosttest.cpp](hosttest.cpp) a [navigation_test.py](navigation_test.py).

## Stojánek V2 na jednu tiskovou podložku

[Stáhnout 3MF](stand/LCARS47-v2-plate.3mf) · [Alternativní STL](stand/LCARS47-v2-plate.stl) · [Montáž a vůle](stand/README.md)

Rám, podstavec a tři úchytky zabírají **121,4 × 171,6 mm**. Vyber jeden formát a zachovej měřítko 100 %. Jde o prototyp bez ověření fyzickým tiskem. Před montáží zkontroluj vůle a přístup ke konektorům.

<img src="stand/LCARS47-v2-plate.png" width="420" alt="Rozložení pěti dílů stojánku V2 na podložce">
