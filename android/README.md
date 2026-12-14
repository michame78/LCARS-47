# LCARS47 Komunikátor (Android, Kotlin)

Sideload APK: `app/build/outputs/apk/debug/app-debug.apk`. UI česky. Kotlin only, no third-party libraries (own minimal MQTT 3.1.1 publisher).

## Frame (interop)
44 B = nonce(12, random) || AES-128-GCM ciphertext(16) || tag(16), no AAD.
Plaintext(16) = epoch-ms uint64 big endian (strictly increasing, persisted) + 8 x uint8 (0..99) in order
WhatsApp Outlook Teams Gmail Messenger Telegram Phone Calendar.
Key: 32 hex chars typed by the user; id = first 8 lowercase hex of SHA-256(raw 16-byte key).
BLE: service 47ca0001-1747-4000-8000-000000000047, characteristic 47ca0002-1747-4000-8000-000000000047,
MTU requested 185, connection dropped if MTU < 47, one write WITH response per frame. MQTT: `lcars47/<id>/phone`, QoS0, no retain.

## Test vector (synthetic key, do not use in production)
- key: `000102030405060708090a0b0c0d0e0f`  -> id `be45cb26`
- nonce: `a0a1a2a3a4a5a6a7a8a9aaab`
- timestamp: 1800000000123 ms
- counts: 3,0,12,7,0,1,2,99
- plaintext: `000001a3185c507b03000c0700010263`
- frame (44 B): `a0a1a2a3a4a5a6a7a8a9aaabaa86391866d563718978b9074613b2039e50dd31fd4fcbc3c5c5f79cfef865b0`

## Build / test
`gradle --offline :app:assembleDebug :app:testDebugUnitTest` (AGP 8.13.2, Kotlin 2.4.21, Gradle 8.14.8, JDK 17, SDK 36). `local.properties` points to C:/AI/Nastroje/AndroidSdk.
