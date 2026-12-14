# LCARS 47 · R3

Palubní počítač na kulatém dotykovém displeji **Waveshare ESP32-S3-Touch-LCD-2.1** (480 × 480, ST7701, 16 MB flash, 8 MB OPI PSRAM). Nejde o variantu 2.1B ani AMOLED.

[Ovládání](docs/ovladani.md) · [Firmware](WaveshareDeskBot/) · [Aktualizace OTA](ota_tools/README.md) · [Stojánek V2](stand/README.md)

## První použití

- Tahem nahoru otevři kruhové menu, tahem dolů stolní hodiny. Vlevo a vpravo přepínáš sedm stránek.
- V SYSTEM nastav vzhled, noční jas a přes SETUP připojení k Wi-Fi. Přístupové údaje nepatří do zdrojových souborů.
- TRICORDER měří pohyb a náklon. ASTROMETRICS zobrazuje počasí, Slunce a Měsíc. SUBSPACE SCAN ukazuje obsazení Wi-Fi kanálů a BLE zařízení. Radar znázorňuje sílu signálu, ne skutečný směr.
- ENG → BASE čte stav domácího serveru. Adresa a omezení na domácí síť jsou v `WaveshareDeskBot/Base47.cpp`. Před použitím mimo původní síť je zkontroluj.

## Sestavení

Arduino CLI, `esp32:esp32@3.0.7`, LVGL 8.3.10, ArduinoJson 7.4.2 a Python 3. Ve Windows uprav cesty k Arduino CLI a pracovnímu adresáři v `build.py`, poté spusť `python build.py --clean`. Skript nastavuje 16MB flash, OPI PSRAM, oddíly app3M_fat9M_16MB, USB CDC a příznaky LVGL pro C i C++. Samotný build na zařízení nezapisuje.

Kontroly: `python check.py`, `node webtest.cjs`, `python ota_tools/test_ota47.py` (vyžaduje `cryptography`). Testy gest a navigace jsou v `hosttest.cpp` a `navigation_test.py`. Firmware R3 byl ověřen přes USB na zařízení se startovní maskou `1048575`. Přechod mezi OTA sloty není ověřen na hardwaru. Repozitář obsahuje pouze veřejný ověřovací klíč.

## Tisk stojánku

[3MF na jednu podložku](stand/LCARS47-v2-plate.3mf) · [Alternativní STL](stand/LCARS47-v2-plate.stl)

Tiskni jen jeden z těchto souborů, v měřítku 100 %. Rám, základna a tři úchytky zabírají 121,4 × 171,6 mm. Jde o fyzicky neověřený prototyp. Před montáží si přečti [pokyny k vůlím a úchytkám](stand/README.md).

![Rozložení pěti dílů na tiskové podložce](stand/LCARS47-v2-plate.png)
