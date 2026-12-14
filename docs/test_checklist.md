# Test checklist

Open the Serial Monitor at **115200** on the UART (CH343) port. Times below are the normal values;
with `DEMO_MODE = true` in `config.h` the door auto-closes after **15 s**, the master light stays on
**10 s** and the PIR warms up in **10 s**.

Before testing: `secrets.h` filled in, sketch uploaded, `tools/upload_fs.sh` run, real cards in
`data/users.local.json`.

## 0. Boot
- [ ] Serial: `=== Smart Access Hub v1.0.0 ===`, `[WDT] reset reason: ...`
- [ ] `[I2C] devices found: 0x20 0x3C`, `[KEYPAD] ready (polling)`, `[RFID] RC522 ready (version 0x..)`
- [ ] `[STORAGE] LittleFS ok`, `[AUTH] users loaded from LittleFS: N users` (not the DEMO banner)
- [ ] `[RGB] ready on R 5, G 6, B 7` and `[BUZZER] ready on GPIO 20`
- [ ] `[WDT] watching task '...'` for security, keypad, rfid, display, feedback, network, telegram
- [ ] OLED: boot screen with `firmware v1.0.0`, then **LOCKED**; RGB LED red, green, blue, then red; three rising tones
- [ ] Servo goes to 0 deg

## 1. PIN unlock (keypad + OLED)
- [ ] Each key prints `[KEYPAD] 'x'` once and clicks
- [ ] Master PIN + `#` -> **OPEN** "Welcome, Owner", rising tones, LED fades to green, servo opens
- [ ] `*` deletes a digit; `*` on an empty PIN cancels to LOCKED
- [ ] A PIN shorter than 4 digits + `#` does nothing (keep typing)
- [ ] Type one digit and wait: exactly 60 s after the FIRST digit -> LOCKED, `PIN entry expired` (not a failure)

## 2. RFID with roles
- [ ] Master card -> **OPEN** "Welcome, Owner"
- [ ] Guest card inside its hours -> **OPEN** "Welcome, Guest"
- [ ] Guest PIN -> **OPEN** with the guest's name
- [ ] Holding a card on the reader = one tap only
- [ ] Unknown card -> **UNKNOWN CARD** + UID on the OLED and Serial (used to enrol cards)
- [ ] Guest outside its hours (edit `hours`, upload) -> "DENIED / Outside schedule", not a failure

## 3. Servo door + door button
- [ ] Door open -> button -> **CLOSING...** (blue breathing LED, close sound), servo closes in ~1.5 s, then **LOCKED** (red)
- [ ] Door locked -> button -> **OPEN** "Exit (button)" without a PIN
- [ ] Button during CLOSING -> the door re-opens ("Re-opened")
- [ ] Leave the door open: last 10 s "Auto-close in Xs" + soft beep each second, then it closes by itself
- [ ] Keys and cards do nothing while OPEN or CLOSING
- [ ] The servo does not twitch while the buzzer plays

## 4. Staged lockout
- [ ] 1st wrong PIN -> **WRONG PIN** "2 tries left", fail tone, two red blinks; typing a digit retries at once
- [ ] 2nd wrong PIN -> **COOLDOWN** "Wait 10s - 1 try left"; keys and cards ignored until it ends
- [ ] 3rd wrong PIN -> **BLOCKED**, warning sound, LED blinking red, `[SEC] ALERT: system BLOCKED`
- [ ] While BLOCKED: keypad ignored; guest card -> MASTER ONLY; unknown card -> UID, back to BLOCKED
- [ ] RST while BLOCKED -> boots straight back to **BLOCKED** (saved in Preferences)
- [ ] Exit button while BLOCKED -> door opens (safety), Serial warning, BLOCKED again after it closes
- [ ] Master card -> **OPEN** "Unblocked: Owner"; the next wrong PIN shows "2 tries left" again

## 5. Buzzer + RGB status LED
- [ ] LOCKED red, OPEN green, CLOSING blue breathing, BLOCKED red blinking, denied = two quick red blinks
- [ ] Key click, card chirp, success (rising), fail (falling), BLOCKED warning, auto-close tick, close sound
- [ ] Dashboard / Telegram Open and Close give the same light and sound as the keypad / button
- [ ] Typing fast never lags the OLED or keypad
- [ ] `BUZZER_ENABLED = false` -> silent, LED still works

## 6. Master light (PIR)
- [ ] Boot: `[PIR] warming up (30 s)`; motion in that time is ignored
- [ ] Wave -> `[PIR] motion`, white LED fades on in ~0.5 s, idle OLED bulb **ON**
- [ ] Keep moving -> stays on; stop -> 30 s after `motion stopped` it fades off in ~2 s, OLED **OFF**
- [ ] Works while the door is OPEN and while BLOCKED
- [ ] The light brightness does not jump while the buzzer plays

## 7. HOME / AWAY mode
- [ ] Idle bottom line `HOME`, hint `A = set AWAY`
- [ ] `A` -> "SET AWAY / Tap master card"; master card -> "AWAY MODE", inverted AWAY box on the idle screen
- [ ] `A` then digits -> ignored (card only); `A` then `*` -> cancelled; `A` and wait 10 s -> back to LOCKED
- [ ] `A` + guest card -> MASTER ONLY (not a failure); `A` + unknown card -> counts as a failure
- [ ] RST -> `[MODE] restored: AWAY`
- [ ] Guest opens while AWAY -> door opens, "Mode stays AWAY", Telegram "Guest ... entered while AWAY"
- [ ] Master opens while AWAY -> "Welcome home", mode HOME
- [ ] Motion while AWAY -> one alert per minute (Serial + Telegram with [View status] [Set HOME])
- [ ] Exit button never changes the mode

## 8A. Wi-Fi, NTP, log, dashboard
- [ ] `[WIFI] connected, IP ...`, OLED **ONLINE** + IP for 3 s, then `[NTP] time synced: ... WIB`
- [ ] Idle bottom row shows `WiFi` and the clock
- [ ] `http://smartaccess.local` (or the IP) asks for the login; correct login shows the dashboard
- [ ] Tiles match the hardware (door, mode, security, light, clock, firmware)
- [ ] Open / Close / Set AWAY / Set HOME work; Close while LOCKED does nothing
- [ ] Web Open while BLOCKED -> refused, log `DENIED open refused: BLOCKED`
- [ ] Unblock button clears BLOCKED (door stays closed); after 1-2 failures it reads "Reset failed attempts"
- [ ] PIR off -> light fades out, crossed bulb `PIR-` on the OLED, motion ignored; PIR on -> works again
- [ ] Recent activity shows the newest 20 entries; **download CSV** gives the whole file
- [ ] Wi-Fi off -> `offline` on the OLED, PIN / cards / button / PIR still work; Wi-Fi on -> reconnects
- [ ] Reboot -> the log table still shows the last entries

## 8B. Telegram bot
- [ ] Boot: `[TG] bot ready`; phone gets **System online** with the menu buttons
- [ ] **Status** matches the OLED (door, mode, security, light, time, firmware)
- [ ] **Open door** -> "Open the door?" -> **Yes, open** -> door opens; **Cancel** -> nothing
- [ ] **Close door**, **Set AWAY**, **Set HOME**, `/log` (10 entries) all work
- [ ] 3 wrong PINs -> "System BLOCKED"; Telegram Open -> "Refused"; unblock -> "System unblocked"
- [ ] Door left open -> "closed automatically after 60 s"
- [ ] Another Telegram account gets no reply; log `DENIED`
- [ ] Hotspot off, trigger an alert, hotspot on -> the alert arrives with its original time

## 9. Watchdog
- [ ] Runs several minutes with Telegram polling: no unexpected reboot
- [ ] Set AWAY and get BLOCKED, then `/hang` -> **Yes, hang** -> OLED "WDT DEMO", keypad frozen
- [ ] ~10 s later the board reboots by itself
- [ ] After boot: OLED **WATCHDOG RESET**, then BLOCKED, mode still AWAY; Telegram "restarted automatically by the watchdog"; log `WDT RESET`
- [ ] `/hang` -> **Cancel** -> nothing happens

## 10. OTA firmware update
- [ ] `tools/build_bin.sh 1.0.1` builds `build/esp32.esp32.esp32s3/SmartAccessHub.ino.bin`
- [ ] Dashboard -> **Firmware update (OTA)**, choose the .bin, OTA password -> progress on page and OLED (**UPDATING x%**)
- [ ] An open door closes first; keypad and cards ignored during the upload
- [ ] Reboot -> boot screen `firmware v1.0.1`; ~30 s later Telegram "Firmware updated: 1.0.0 -> 1.0.1"
- [ ] Wrong OTA password -> "Failed: wrong OTA password", nothing written
- [ ] Wrong file -> **UPDATE FAILED / Old firmware kept**
- [ ] (optional) RST within 30 s of the new firmware's first boot -> rolled back, Telegram reports it
- [ ] Flash 1.0.0 again over USB afterwards

## Before the demo
- [ ] `DEMO_MODE` set as wanted, sketch uploaded
- [ ] Hotspot / router on, phone and laptop on the same network
- [ ] Telegram chat open, master and guest cards at hand
- [ ] System not BLOCKED, mode HOME, door LOCKED
