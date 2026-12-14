# LCARS 47 – offline podepsaná OTA (servisní AP)

Verze 1 nasazena přes USB. Ve firmwaru je veřejný klíč, privátní klíč je mimo repo, heslo chrání Windows DPAPI. Pro další release nejprve zvyš OTA47_RUNNING_VERSION v OtaPublic.h, sestav čistý obraz stejného zdroje, potom `python ota_tools/local_sign.py app.bin app.ota47`. Nepoužívej init znovu. Před nasazením ověř balíček proti verzi na zařízení. Ověřen podpis na PC, ne fyzický přechod na druhý slot.

## Jak to funguje
- Jen `POST /ota` (multipart pole `fw`) na již ručně otevřeném AP: stejná brána jako `/command`
  (`allowed()`: služba otevřená, < 5 min, Host `192.168.4.1`, hlavička `X-LCARS: 47`). Žádné stahování, žádná STA cesta.
- Balíček `.ota47` = hlavička 128 B | podpis 64 B (ECDSA P-256, raw r||s přes SHA-256 hlavičky) | aplikační `.bin`.
  Hlavička nese desku (`LCARS47-WS-ESP32S3`), čip (ESP32-S3), flash 16 MiB, velikost slotu 0x300000, velikost a SHA-256 obrazu, verzi.
- Pořadí: podpis hlavičky → deska/čip/flash/slot → velikost (4096..3 MiB) → verze > `OTA47_RUNNING_VERSION` →
  kontrola hlaviček obrazu (0xE9, chip id 9) **před prvním zápisem** → zápis do neaktivního slotu přes `esp_ota_*`
  (ne `Update`) → SHA-256 shodná s podepsanou → `esp_ota_end` + stejný `project_name` jako běžící FW →
  teprve pak `esp_ota_set_boot_partition` a restart. Cokoli selže = `esp_ota_abort`, aktivní slot se nemění.
- Zavření okna AP během uploadu = přerušení bez aktivace.

## Klíč (offline, mimo repo)
```
python ota_tools/ota47_tool.py genkey --private D:/klice/lcars47.pem --header WaveshareDeskBot/OtaPublic.h --running-version 1 --pass-env OTA47_PASS
```
(`--pass-env` = jméno proměnné s heslem; heslo se nikam nevypisuje. Nástroj odmítne přepsat klíč a odmítne cestu uvnitř gitu.)
Do repa patří jen `OtaPublic.h` (veřejný klíč); soukromý `.pem` nikdy. Ekvivalent bez nástroje: OpenSSL `ecparam -name prime256v1 -genkey`,
veřejný bod jako 65 B `0x04||X||Y` do `kOta47PublicKey[65]`.

## Vydání
1. Zvyš `OTA47_RUNNING_VERSION` v `OtaPublic.h` na číslo N a sestav (`build.py --clean` při prvním přidání `OtaPublic.h` – chybějící soubor nesleduje cache závislostí).
2. `python ota_tools/ota47_tool.py sign --key lcars47.pem --version N --in WaveshareDeskBot.ino.bin --out app.ota47`
   (použij aplikační `.bin`, ne `merged`/bootloader; nástroj ho zkontroluje a výsledek sám ověří).
3. Offline kontrola: `ota47_tool.py verify --pub WaveshareDeskBot/OtaPublic.h --running-version N-1 app.ota47`.
4. Na displeji ručně otevři SETUP, připoj se k `LCARS-Setup`, na `http://192.168.4.1/` sekce „Aktualizace firmwaru“.
Verze musí být vždy vyšší než ta v běžícím FW (ochrana proti downgradu); `--version` a makro musí odpovídat buildu.

## Návratové kódy (`OTA <kód> <JMÉNO>`, HTTP)
0 OK 200 · 1 NO_KEY 501 · 2 NOT_ALLOWED 403 · 3 BUSY 409 · 10 BAD_MAGIC 400 · 11 BAD_HEADER 400 · 12 BAD_SIGNATURE 403 ·
13 BOARD_MISMATCH 422 · 14 BAD_SIZE 413 · 15 OLD_VERSION 409 · 20 TRUNCATED 400 · 21 TRAILING 400 · 22 BAD_HASH 422 ·
23 BAD_IMAGE 422 · 24 NO_FILE 400 · 25 ABORTED 400 · 30 NO_SLOT 500 · 31 FLASH_ERROR 500 · 32 ACTIVATE_ERROR 500

## Testy (host, bez zařízení)
`python ota_tools/run_tests.py` – 17 Python testů (skutečné ECDSA podpisy; vadný podpis, obsah, velikosti, deska, verze,
hlavička, bez klíče, shoda konstant/kódů s `Ota47.h`) a, pokud je `g++`/`clang++` (nebo `CXX`), kompilace a běh
`ota47_host_test.cpp` nad skutečným `ota47::Session` (mock podpisu + kontrola formátu proti balíčku z nástroje).

## Zapojení, které děláš ty
- Přidat `OtaPublic.h` (nebo nechat bez něj = vypnuto). Nová souběžná změna: `DeskBotWeb.cpp` (include, route, formulář + JS `ota()`), `Ota47.h/.cpp`.
- Partition scheme `app3M_fat9M_16MB` (už v `build.py`) – kód to vyžaduje (slot 0x300000).

## Omezení (neověřeno / mimo rozsah)
- `Ota47.cpp` a změny v `DeskBotWeb.cpp` nebyly kompilovány (na stroji není host ani ESP kompilátor mimo tvůj build); názvy mbedTLS/IDF API jsou podle IDF 5.1, ověří až tvůj build.
- Bez secure boot a bez ověření v bootloaderu chrání podpis jen cestu přes web, ne fyzický přístup přes USB/serial.
- Podepsaný, ale nefunkční obraz se po restartu spustí; automatický návrat na starý slot nezaručuji (závisí na `CONFIG_APP_ROLLBACK_ENABLE` v Arduino knihovnách – neověřeno). Záchrana = sériový flash.
- Upload (~3 MiB) blokuje síťový task na desítky sekund; ostatní web příkazy v té době neodpovídají.