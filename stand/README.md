# LCARS 47 – otevřený stolní stojánek, prototyp 2

Nemíchat rám ani držáky s v1. Nejde o uzavřenou krabičku. Zatím nevytištěno. Model: Waveshare ESP32-S3-Touch-LCD-2.1, nikoli B. Výkres a STEP: https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.1/ESP32-S3-Touch-LCD-2.1_structure.zip

1. Vytiskni jen stl/fit_ring.stl (mm, 100 %). Sklo Ø75 musí jít do Ø75,6 bez tlaku. Potom zkontroluj v náhledu sliceru stl/frame.stl (líc dolů), stl/tabs.stl (všechny tři úchytky, rovnou stranou dolů) a stl/base.stl. assembly_check.stl je jen pro náhled. Zkontroluj případnou potřebu podpor u sedla a vhodnost materiálu pro tenké výstupky.
2. Pohled zezadu: dvojice šroubů rámu nahoře, jeden dole, konektory J2 a J3 desky šikmo dolů. Vyzkoušej konektor i s kabelem. Ověř prostor pro ovládání, napájení i přístup k SD. Podstavec má otevřený střed, neověřeno s konkrétním kabelem.
3. Patky směřují dovnitř k rubu skla, NIKDY na PCB nebo konektor. První sestavení vleže, před dotažením přeměř mezeru. CAD ukázal u obvodu větší mezeru než uprostřed: cca 1,75 mm. Doplň podle změřené mezery měkké nevodivé podložky bez předpětí na skle. Bez vymezení vůle modul může v rámu cestovat. Otvory Ø1,8 pro tři šrouby M2×6 do plastu jsou orientační, ověř na vzorku, neutahuj silou. Při tlaku na sklo, kolizi nebo nejistém držení nepoužívej.
4. Kontrola: clearance.json – vzdálenost obálek patek a těla v konkrétních úhlech proti dílům STEP u okraje (OpenCASCADE). Nejmenší vypočtený odstup od desky cca 0,69 mm. Není započten posuv uvnitř vůle, tolerance tiskárny ani kabely. stl/report.json – kontrola zjednodušeného modelu a sestavy, ne boolean všech součástek. Nejde o záruku fyzického osazení.

Generátor: python -I make_stand.py <adresář s numpy, trimesh a manifold3d> stl. Kontrola nominální v2: python -I check_tabs.py <adresář s numpy a cadquery-ocp 8.0.1.1> <soubor.stp> make_stand.py . (rozměry obálek uprav po změně modelu). Používej pouze přiložený vlastní generátor, kontrola načítá jeho parametry jako Python.
