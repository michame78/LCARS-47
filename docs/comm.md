# R4 · COMM CENTER (vývojová verze)

![Ukázkové počty ze simulace R4](images/r4.png)

Výchozí stav je vypnuto. Displej nepotřebuje přihlašovací údaje k poště. Přenášejí se jen počty aktivních oznámení, nikoliv počet nepřečtených zpráv. Pracovní profil může přístup zakázat. V Androidu povol přístup k oznámením jen aplikaci, které důvěřuješ.

## Přímo v aplikaci 1.1 (Android 10+)

Na SYSTEM klepni na jas → SETUP. V aplikaci otevři **Palubní terminál / SETUP**, zadej kód z displeje a potvrď připojení k LCARS-Setup. Nezadávej sem heslo domácí sítě. Pro BLE stačí **Spárovat tento telefon** bez adresy brokeru. Aplikace uloží nový klíč do šifrovaného úložiště a zastaví předchozí přenos. Po restartu zapni přenos na hlavní obrazovce. Testovací snímek nepotřebuje přístup k oznámením.

Terminál nabízí i stav, WARP+, ALERT, NORM, zprávu, úkoly, Wi-Fi, polohu a podepsané aktualizace .ota47. Změny párování, sítě či polohy a úspěšná aktualizace restartují desku. Pro další nastavení znovu otevři SETUP. Během aktualizace nezavírej aplikaci. HTTP požadavky směřují jen přes vyžádanou servisní Wi-Fi na 192.168.4.1. Na Androidu 8–9 použij web.

## Alternativa přes web

1. Zkontroluj čas v ASTRO. Pro kontrolu stáří dat musí souhlasit čas desky a telefonu. Na SYSTEM klepni na jas → SETUP a připoj telefon podle [návodu](ovladani.md).
2. V místním terminálu na `http://192.168.4.1/` otevři COMM / Android. Pro BLE ponech pole prázdné. Volitelně zadej privátní IPv4 adresu lokálního MQTT brokeru. Při změně se vytvoří nový klíč a starý přestane fungovat.
3. Zvol Spárovat. Zůstaň na stránce i po restartu. Přenes 32 hex znaků do aplikace v soukromí. Klíč nepatří do chatu, logu ani na GitHub. Zobrazení se po třech minutách smaže. Ztracený klíč nahraď novým. Vypnout COMM zruší klíč a restartuje desku.
4. Z můstku klepni na pravý údaj COMM nebo přejeď nahoru → ENG → COMM. Přehled ukazuje poslední přijatou cestu, nikoli stav párování systému Android. Při 95 sekundách bez nových dat se údaje skryjí. Klepnutí zavře přehled, oznámení se mažou v telefonu.

## Přenos

`LCARS47` nabízí službu `47ca0001-1747-4000-8000-000000000047`, charakteristiku `47ca0002-1747-4000-8000-000000000047`, zápis s odpovědí při MTU ≥ 47. GATT odpověď potvrzuje jen zařazení do fronty. Ochranu zajišťuje AES-128-GCM na úrovni aplikace, ne systémový Bluetooth bond. NVS není šifrovaná proti fyzickému čtení. Servisní AP používá HTTP uvnitř dočasné Wi-Fi chráněné heslem.

MQTT: `lcars47/<id>/phone`, id = prvních 8 malých hex číslic SHA-256 z 16 bajtů klíče, QoS 0 bez retain. Displej používá port 1883 bez přihlašovacích údajů. Obsah je šifrovaný, názvy témat a časování nikoli. Pouze pro důvěryhodnou síť s vyhrazeným omezeným přístupem. Nepovoluj anonymní přístup na hlavním brokeru. Bez vhodného brokeru používej BLE.

44 bajtů: nonce 12 | šifrovaná data 16 | tag 16, bez AAD. Zpráva obsahuje epochu v ms (uint64 big endian) a osm počtů 0–99: WhatsApp, Outlook, Teams, Gmail, Messenger, Telegram, Telefon, Kalendář. Obě cesty sdílejí poslední časovou značku v RAM. Po restartu chrání proti opakování pouze časové okno −60 až +15 s. Opakované nebo starší snímky během běhu nezvyšují počty. Bez BLE a bez MQTT stav vyprší. Pro Home Assistant je nutné samostatné napojení, nejde o obecný přijímač MQTT příkazů.

## Dálkové ovládání přes BLE (R8.1 · Android 1.3)

Stačí existující párování, zapnutý přenos a stav **Bluetooth: připojeno**. Servisní Wi-Fi není potřeba. Po restartu počkej alespoň 11 sekund a ověř čas na obou zařízeních. Během SETUP, čekání na SETUP a potvrzovacího dialogu deska povely ignoruje. Odeslání přes GATT není potvrzení provedení; výsledek kontroluj na displeji. Starší R4 povely ignoruje.

Příkazy 1–7 vybírají BRIDGE, TRI, ASTRO, OPS, LOG, SYSTEM a SCAN. 8 zvýší WARP, 9 nastaví červený poplach, 10 normální stav. Tyto tři příkazy otevřou můstek. Skenování se samo nespustí. Povely se přes MQTT nepřijímají.

| Příkaz | Co změní |
|---|---|
| 11 / 12 | Zvuk zapnout / vypnout |
| 13 / 14 | Noční limit jasu zapnout / vypnout (22–06 h, nejvýše 12 %) |
| 15 / 16 | Automatický návrat na můstek zapnout / vypnout |
| 17 | Otevřít stolní hodiny bez změny stylu |
| 20–29 | Denní jas 10–100 % po 10 % |
| 30–36 | Classic, Voyager, Deep Space, Tactical, Crimson, Night, Ice Blue |
| 37–39 | Hodiny, hvězdy nebo warp; rovnou zobrazí stolní hodiny |

Nastavení se ukládá do stejných položek jako při ovládání dotykem. Při stejné hodnotě se zápis přeskočí. Čísla 18 a 19 jsou rezervovaná. Android 1.2 může dál ovládat původních deset funkcí; nové ovládání potřebuje aktualizaci desky i telefonu, nikoli nové párování.

Formát: stejný 44B rámec AES-GCM jako počty, posledních osm bajtů otevřeného textu je `F8 47 01 cmd 00 00 00 00`. Časové okno ±5 s, společné vzestupné časové razítko s oznámeními. Záznam provedení na USB: `REMOTE47 cmd=3 page=2 overlay=0` (ASTRO), `REMOTE47 cmd=1 page=0 overlay=0` (BRIDGE). Verze pro podepsané OTA v R8.1 je 4; sériový prefix zůstává R4.

## Odpověď zařízení (R8.3, Android 1.5)

Po zápisu přes BLE telefon čte stejnou charakteristiku. Samotné přijetí zápisu není potvrzení. Až po zpracování v UI deska vrátí výsledek: 0 provedeno, 1 blokováno (např. SETUP), 2 chyba uložení. „Bez potvrzení“ neznamená neprovedeno, zvlášť u WARP+ povel neopakuj naslepo. Starší firmware neposkytne ověřený stav. MQTT odpovědi nepřenáší.

Stav se obnovuje po povelech a při přenosu počtů oznámení (běžně každých 30 s). Stáří je od přijetí na telefonu. Po 45 s bez nového vzorku se hodnoty skryjí. Denní jas je uložená hodnota před omezením nočním režimem. Přepnutí dotykem se projeví při dalším vzorku.

Odpověď: nový náhodný nonce 12 B, AES-128-GCM ciphertext 16 B a tag 16 B. AAD je ASCII `R83!` + 12 B nonce požadavku. Otevřený text: původní časové razítko v ms (8 B big-endian), dále po jednom bajtu povel (0 = počty), výsledek, stránka, překryv, denní jas, příznaky (bity 0 zvuk, 1 noc, 2 návrat), paleta a styl hodin. Neodpovídající rámce nejsou potvrzení. OTA verze 5.

## Barvy oznámení (R8.4, Android 1.6)

Na hlavní obrazovce zvol **Barvy oznámení**, vyber aplikaci a klepni na barvu. Počkej na „Provedeno“ s názvem aplikace a barvou. Popisek „Výchozí barva“ je doporučená volba, nikoli odečtená hodnota. Pro návrat k výchozí barvě ji vyber znovu. Volba barvy nemění oprávnění ani filtr aplikací. Na starším firmwaru se neuloží.

| Aplikace | Výchozí barva |
|---|---|
| WhatsApp | zelená |
| Outlook | modrá |
| Teams | fialová |
| Gmail | oranžová |
| Messenger | růžová |
| Telegram | tyrkysová |
| Telefon | červená |
| Kalendář | žlutá |

Při několika aktivních zdrojích se Warp střídá po 2,4 s, každý zdroj má také vlastní úsek obvodu. Poplach má přednost. Telefon se řídí aplikací, nerozlišuje konkrétní druh hovoru. Android neposílá text zprávy ani jméno odesílatele.

Mapování: BLE `64 + 8 × index aplikace + index barvy`, obě pořadí podle tabulky od nuly. ESP ukládá změněnou hodnotu do NVS `led0` až `led7`. Odpověď je potvrzení konkrétního povelu, nikoli výpis všech osmi nastavení. OTA verze 6.
