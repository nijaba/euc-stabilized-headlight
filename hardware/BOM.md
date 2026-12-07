# EUC Stabilized Headlight – Bill of Materials (v4)

Version: layout v4 (adopted 2026-11-21): XIAO ESP32-S3, 3D-printed ASA housing with two aluminium heatsinks and one thermoformed polycarbonate piece wrapping the front and both sides, external USB-C PD power bank, two mirrors on 2-axis gimbals driven by four servos side by side, optional road-slope lidar (TFS20-L low in the nose).  
Prices: approximate USD street prices, Nov 2026. **Check the live pages before ordering.** Links marked *search* go to a marketplace search because those parts are commodity items with many equivalent sellers.

## Changes since the last design

- **150 mm body and a smaller lidar (owner, 2026-11-21):** the Benewake TFS20-L (21 × 15 × 7.9 mm, 1.35 g, 3.3 V I²C) replaces the TF02-Pro and moves out of the middle of the front (first to a roof pod, then, the same day, low in the nose under the beams), so the two mirror modules sit side by side and the body narrows to about 151 mm. One clear piece now wraps the whole front. About $39 less with the lidar.
- **Layout v4 (2026-11-21):** two mirrors on 2-axis gimbals and four servos replace the single mirror and servo. The cornering lights, their drivers and optics, the toe-out wedges and the brow are gone. The flat window becomes two thermoformed polycarbonate wraparound pieces. Net about +$26 per unit.
- **LED driver:** the Mean Well LDD-1500H is discontinued, so it's replaced by the **LEDdynamics BuckBlock A009-D-V-2100**. It's dimmable and rated 2.1 A. Firmware caps it at about 1.5 A in normal mode and allows 2.1 A in a time-limited boost mode.
- **Dimming flicker:** BuckBlock PWM is specified at 200 Hz, which would flicker visibly on a moving wheel. Instead, the 2N3904 interface runs at about 20 kHz with a 10 µF cap on DIM, which turns it into smooth analog dimming. Verify this on the bench.
- **Spot LED:** the SFT-40 is a 5050 package and doesn't fit the 20 mm XP-footprint optic holders, so it's swapped for the **Cree XP-L HI (3535)**.
- **Cornering lights and toe-out (2026-11-21):** two IMU-switched cornering lights (XP-L HI + Carclo 10003-L25) with their own 700 mA drivers, and 4° aluminium wedges that toe the FILIPPA optics outward.
- **Low beam (2026-11-21):** the Nichia 519A + Carclo 10003-L25 elliptical flood had no cutoff, so it's replaced by two **LEDiL FILIPPA-STVZO** cutoff optics with XP-L HI LEDs. All four LEDs are now XP-L HI; only the two spot optics use Carclo holders. The mirror, heatsink and window grow to fit the 33 mm optics.
- **IMU:** the LSM6DSO32 (±32 g) is used, so crash detection doesn't saturate. Its on-chip temperature sensor replaces the internal NTC.
- **Lidar:** a new optional section H. It shares the I²C bus, so it needs no extra pins.

## A. Control

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| MCU | Seeed Studio XIAO ESP32-S3 (non-Sense, SKU 113991114) | 1 | 7.49 | 7.49 | [link](https://www.seeedstudio.com/XIAO-ESP32S3-p-5627.html) | Dual-core 240 MHz, FPU, BLE 5 |
| IMU | Adafruit LSM6DSO32 6-DoF, ±32 g (#4692) | 1 | 12.50 | 12.50 | [link](https://www.adafruit.com/product/4692) | ±32 g range handles crash detection; 2 INT pins |
| IMU cable | STEMMA QT / Qwiic JST-SH 4-pin, 50 mm (Adafruit #4399) | 1 | 0.95 | 0.95 | [link](https://www.adafruit.com/product/4399) | Or solder wires directly |
| **Subtotal** | | | | **20.94** | | |

## B. Power electronics

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| LED driver ×2 (spot, flood) | LEDdynamics BuckBlock A009-D-V-2100 (10–32 V in, 2.1 A, dimmable) | 2 | 21.77 | 43.54 | [link](https://www.ledsupply.com/led-drivers/buckblock-dc-led-driver) | Replaces the discontinued Mean Well LDD-1500H. Firmware caps at ~1.5 A normal, 2.1 A boost. LEDSupply (LEDdynamics' own store; pick 2100mA, part 0A009-D-V-2100), 2026-11-22: DigiKey quoted an 8-week lead time. Also at DigiKey |
| 5 V regulator | Pololu D30V30F5 (5 V 3.4 A, 5–45 V in, 17.8 × 20.3 mm) | 1 | 29.95 | 29.95 | [link](https://www.pololu.com/product/4892) | Replaces the D36V28F5 (out of stock, 2026-11-22): same footprint, a little more current. Feeds servo + XIAO. Cheaper option: generic MP1584 5 V module (~$2) for prototyping |
| Dim / ring-LED transistors | 2N3904 NPN, TO-92 | 3 | 0.15 | 0.45 | [search](https://www.digikey.com/en/products/result?keywords=2N3904+TO-92) | 2 for BuckBlock DIM (datasheet's MCU interface), 1 for button ring LED. Single transistors, not arrays (e.g. onsemi 2N3904BU); buy ~10, they're cheap |
| DIM smoothing caps | 10 µF 25 V ceramic or electrolytic | 2 | 0.30 | 0.60 | [search](https://www.digikey.com/en/products/result?keywords=10uF+25V+radial+capacitor) | Turns 20 kHz PWM into smooth analog dimming (no 200 Hz flicker) – confirm on bench |
| Reverse-polarity diode | 1N5822 Schottky 3 A 40 V | 1 | 0.35 | 0.35 | [search](https://www.digikey.com/en/products/result?keywords=1N5822) |  |
| 5 V OR-ing diode | 1N5817 Schottky | 1 | 0.25 | 0.25 | [search](https://www.digikey.com/en/products/result?keywords=1N5817) | Safe to plug in USB for flashing while powered |
| Input TVS | P6KE27A (through-hole) | 1 | 0.45 | 0.45 | [search](https://www.digikey.com/en/products/result?keywords=P6KE27A) |  |
| Input fuse | Littelfuse RXEF250 PTC, 2.5 A hold | 1 | 0.60 | 0.60 | [search](https://www.digikey.com/en/products/result?keywords=RXEF250) | Resettable |
| Bulk caps | 220 µF 35 V (input) + 470 µF 10 V (servo rail), low-ESR electrolytic | 2 | 0.50 | 1.00 | [search](https://www.digikey.com/en/products/result?keywords=220uF+35V+low+ESR+radial) |  |
| Thermistor | Vishay NTCLE100E3103JB0, 10 k NTC | 1 | 0.55 | 0.55 | [search](https://www.digikey.com/en/products/result?keywords=NTCLE100E3103JB0) | Heatsink only (internal temperature comes from the IMU); fix with paste + Kapton |
| Foldback thermistor | Vishay NTCLE100E3103JB0, 10 k NTC | 1 | 0.55 | 0.55 | [search](https://www.digikey.com/en/products/result?keywords=NTCLE100E3103JB0) | LED failsafe foldback (design §7, option E, 2026-12-06): a second NTC, independent of the MCU's, a leaded bead bonded with thermal epoxy (or clamped under a tab with paste + Kapton) on the hotter heatsink |
| Foldback op-amp | Dual op-amp, 36 V, rail-to-rail output sinking 2 mA within 0.1 V of ground, −40 to 125 °C: TI OPA2171 (SOIC-8) | 1 | 2.50 | 2.50 | [search](https://www.digikey.com/en/products/result?keywords=OPA2171AIDR) | Powered from the LED rail; drives the floor reference's low side. Not an LM358/LM2904, whose output can't sink to near ground (design §7). Second section spare. Price to confirm at ordering |
| Foldback 5 V regulator | 78L05, TO-92 (e.g. onsemi MC78L05ACP) | 1 | 0.40 | 0.40 | [search](https://www.digikey.com/en/products/result?keywords=MC78L05ACP) | Feeds the foldback's two dividers from the LED rail, so the stage doesn't depend on the head's 5 V rail |
| Floor reference | LM4040, 2.048 V shunt reference, TO-92 (e.g. TI LM4040C20ILP) | 1 | 1.30 | 1.30 | [search](https://www.digikey.com/en/products/result?keywords=LM4040+2.048+TO-92) | Sets the failsafe floor (about 10–12%); fixed, not adjustable. Price to confirm at ordering |
| Floor diodes | 1N4148, DO-35 | 2 | 0.10 | 0.20 | [search](https://www.digikey.com/en/products/result?keywords=1N4148+DO-35) | One per DIM line (anode at DIM); a low-leakage BAS116 on the custom PCB |
| Foldback decoupling | 100 nF 50 V ceramic | 3 | 0.10 | 0.30 | [search](https://www.digikey.com/en/products/result?keywords=100nF+50V+ceramic+radial) | At the op-amp's supply pin and at the 78L05's input and output (330 nF at the input if it sits far from the LED rail's bulk capacitor) |
| Resistors | 1/4 W kit (need 120 k, 15 k, 10 k, 1 k ×3, 100 Ω; foldback: 10 k ×2, 22 k, 150 k ×2, 1.8 k, 1.2 k, 220 Ω, 1 k, values set on the bench) | 1 | 8.00 | 8.00 | [search](https://www.amazon.com/s?k=1/4W+metal+film+resistor+kit) | Skip if you have a kit |
| Protoboard | Adafruit Perma-Proto full-size (#1606), cut in half across the rows (two ~78 × 51 mm boards: one for the head, one spare) | 1 | 10.95 | 10.95 | [link](https://www.adafruit.com/product/1606) | Replaces the half-size #1609, out of stock (2026-11-22). Same strips and rails. Custom PCB later |
| Wire | Silicone wire 22 AWG + 26 AWG | 1 | 10.00 | 10.00 | [search](https://www.amazon.com/s?k=silicone+wire+22+awg+26+awg+kit) |  |
| **Subtotal** | | | | **111.94** | | |

## C. Optics & mechanism

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| Spot LEDs | Cree XP-L HI (3535) on 20 mm DTP copper, 5000–6500 K | 2 | 6.50 | 13.00 | [link](https://kaidomain.com/XP-L-HI-10W-3A-1095-Lumens-SMD-3535-LED) | Choose the '20mm DTP Copper' option (+$1.20). Swapped in for SFT-40 (5050 doesn't fit the XP holder) |
| Low-beam LEDs | Cree XP-L HI (3535) on 20 mm DTP copper, about 5000 K | 2 | 6.50 | 13.00 | [link](https://kaidomain.com/XP-L-HI-10W-3A-1095-Lumens-SMD-3535-LED) | For the FILIPPA optics. Replaces the Nichia 519A, which isn't on LEDiL's compatible list |
| Spot optics | Carclo 10003 narrow spot, 20 mm (~8–12°) | 2 | 2.46 | 4.92 | [link](https://www.mouser.com/en/ProductDetail/Carclo-Technical-Plastics/10003?qs=iofSZqe50rnmOPzAcfytrg%3D%3D) | Mouser 962-10003 (owner's choice, 2026-11-22; same order as the FILIPPA optics). Also at LEDSupply |
| Low-beam optics | LEDiL FILIPPA-STVZO (C18612_FILIPPA-STVZO), Ø 32.9 mm cutoff optic | 2 | 3.52 | 7.04 | [link](https://www.mouser.com/en/ProductDetail/Ledil/C18612_FILIPPA-STVZO?qs=2SLPxufLcgCat%2F0uKWgVhA%3D%3D) | Mouser, Nov 2026: $3.52 each, $2.06 each for 10. LEDiL's own MOQ is 252. Flange mount; orienting rib toward the front of the housing (LEDs face up) |
| Optic holders | Carclo 10734, 20 mm, XP footprint | 2 | 0.80 | 1.60 | [link](https://www.digikey.com/en/products/detail/carclo-technical-plastics/10734/2641685) | Spot optics |
| Mirrors | Front-surface (first-surface) glass mirror, enhanced Al, 1.1 mm, cut to 2 × ~57×55 mm, flat | 2 | 12.00 | 24.00 | [link](https://www.edmundoptics.com/f/first-surface-mirrors/12017/) | Edmund: precise, pricier. Budget: https://www.aliexpress.com/w/wholesale-front-surface-mirror-glass.html (glass, not acrylic). Score on the back face to cut. Price was for ~90×35 mm; recheck for the larger size. Flatness matters for a sharp cutoff. US source for thin glass (2026-11-22): 1.1 mm is hard to find in the US, but opticalmirror.com and firstsurfacemirror.com (Ohio) sell 1.0 mm enhanced-Al glass and cut custom rectangles; 1.0 mm is ~10% lighter and keeps the model's clearances, flatness to be confirmed in phase 4 |
| Pivot bearings | MR63ZZ (3×6×2.5 mm), pack of 10 | 1 | 8.00 | 8.00 | [search](https://www.amazon.com/s?k=MR63ZZ+bearing) |  |
| Pivot shafts | 3 mm stainless steel rod, 100 mm (pitch shafts and yaw pins for both gimbals) | 2 | 6.00 | 12.00 | [search](https://www.amazon.com/s?k=3mm+stainless+steel+rod+100mm) |  |
| Linkages | RC pushrod set: 1.2 mm Z-bend wire + clevis / EZ connector | 2 | 7.00 | 14.00 | [search](https://www.amazon.com/s?k=rc+pushrod+clevis+kit+1.2mm) | Four linkages, each about 4:1 |
| Servos | Digital micro servo, ~5 g class, metal gears preferred, ≥ 0.8 kg·cm | 4 | 10.00 | 40.00 | [search](https://www.amazon.com/s?k=5g+digital+micro+servo+metal+gear) | Lean package (2026-11-21): replaces the 12 g EMAX ES08MD II, which stays the fallback if B-MIR-01/02 show too much jitter. Price is an estimate |
| Heatsinks (= floor) | Finned aluminium heatsink extrusion, cut into 2 × ~54×26 mm, ~2.5 mm base, 6 fins each ~14 mm, fins running fore-aft | 1 | 9.00 | 9.00 | [search](https://www.amazon.com/s?k=aluminum+heatsink+extrusion+50mm+wide) | Cut from extrusion; LED stars screw to the flat side; drill/tap M3. Fins must run front-to-back |
| Thermal paste | Arctic MX-4 (or similar) | 1 | 7.00 | 7.00 | [search](https://www.amazon.com/s?k=Arctic+MX-4) | Skip if you have it |
| **Subtotal** | | | | **153.56** | | |

## D. Housing & sealing

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| Filament | ASA 1 kg (Polymaker / Prusament) – ~150 g used | 1 | 25.00 | 25.00 | [search](https://www.amazon.com/s?k=ASA+filament+1kg) | Black interior parts can be same spool |
| Clear sides | Polycarbonate sheet 1–1.5 mm, ~300×200 mm, thermoformed into one piece across the front and round both sides (~200 mm developed length), plus the small lidar window | 1 | 12.00 | 12.00 | [search](https://www.amazon.com/s?k=polycarbonate+sheet+1.5mm) | Dry it before forming (about 120 °C for a few hours) or it bubbles. Forms at ~170–190 °C |
| Forming buck | Plaster of Paris or casting resin, for the mould (ASA softens below the forming temperature) | 1 | 8.00 | 8.00 | [search](https://www.amazon.com/s?k=plaster+of+paris) | Or MDF or aluminium; or coat an ASA buck with high-temperature epoxy |
| Anti-fog | Rain-X Anti-Fog (inside of window) | 1 | 6.00 | 6.00 | [search](https://www.amazon.com/s?k=Rain-X+anti+fog) |  |
| O-ring | Silicone O-ring cord, 2 mm, 2 m | 1 | 8.00 | 8.00 | [search](https://www.amazon.com/s?k=silicone+o-ring+cord+2mm) | Glue the ends with CA glue |
| Heat-set inserts | CNC Kitchen M3 short (M3×3.0), 100 pcs | 1 | 10.00 | 10.00 | [link](https://www.3djake.com/cnc-kitchen/threaded-inserts-m3-short) | Also at prusa3d.com |
| Screws | M3 A2 stainless assortment (6–16 mm, button head) | 1 | 10.00 | 10.00 | [search](https://www.amazon.com/s?k=M3+stainless+button+head+screw+assortment) |  |
| Mount insert | 1/4"-20 brass heat-set insert (or captive 1/4"-20 nut) | 1 | 6.00 | 6.00 | [search](https://www.amazon.com/s?k=1/4-20+heat+set+insert+brass) | Main structural anchor |
| Pressure vent | Amphenol LTW VT-BPM08BK-NO8001, M8 ePTFE vent, IP68 | 1 | 4.00 | 4.00 | [link](https://www.masterelectronics.com/en/amphenol-ltw/vtbpm08bkno8001-64689643.html) | Also search the same part number at Mouser/DigiKey |
| Cable gland | M8 nylon IP68 gland, 2–5 mm cable | 1 | 4.00 | 4.00 | [search](https://www.amazon.com/s?k=M8+cable+gland+IP68) | Only if not using a panel connector |
| Button | Adafruit Rugged Metal Pushbutton, 16 mm, LED ring, momentary (#560 green / #481 blue) | 1 | 4.95 | 4.95 | [link](https://www.adafruit.com/product/560) | Includes rubber gasket; 6 V LED – run from 5 V via 2N3904 |
| Desiccant | 1–2 g silica gel packs | 1 | 6.00 | 6.00 | [search](https://www.amazon.com/s?k=silica+gel+packets+1+gram) |  |
| Sealant | Sensor-safe neutral-cure RTV (e.g. Permatex Ultra Black 82180) | 1 | 8.00 | 8.00 | [search](https://www.amazon.com/s?k=Permatex+82180) | Do NOT use acetoxy (vinegar-smell) silicone near the mirror/LEDs |
| Surface sealer (optional) | Smooth-On XTC-3D epoxy coating | 1 | 25.00 | 25.00 | [search](https://www.amazon.com/s?k=XTC-3D) | Skip if acetone-vapour smoothing the ASA |
| **Subtotal** | | | | **136.95** | | |

## E. Mounting

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| Adhesive bases | GoPro Curved + Flat Adhesive Mounts (AACFT-001, 6 pcs) | 1 | 19.99 | 19.99 | [link](https://www.bhphotovideo.com/c/product/895457-REG/GoPro_130_02095_000_Flat_Curved_Adhesive_Mounts.html) |  |
| Adapter | 1/4"-20 tripod screw to GoPro adapter | 1 | 6.00 | 6.00 | [search](https://www.amazon.com/s?k=1/4-20+to+gopro+mount+adapter) |  |
| Bar clamp | GoPro-compatible tube clamp, 15–35 mm (trolley handle) | 1 | 10.00 | 10.00 | [search](https://www.amazon.com/s?k=gopro+handlebar+clamp+aluminum) | Strongest mounting option |
| Leash | Coiled lanyard / tether with mini carabiner | 1 | 8.00 | 8.00 | [search](https://www.amazon.com/s?k=coiled+tether+lanyard+carabiner) |  |
| **Subtotal** | | | | **43.99** | | |

## F. External power

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| Power bank | Baseus Adaman 65 W 20,000 mAh (15 V / 3 A on USB-C) | 1 | 50.00 | 50.00 | [link](https://www.baseus.com/products/adaman-power-bank-65w-20000mah) | Any 20 Ah bank with 15 V ≥ 2 A PD works (alt: JSAUX PB6501, Anker A1383). $0 if you own one |
| PD trigger board | Adafruit USB-C PD dummy breakout, HUSB238 (#5807), set to a fixed 15 V | 1 | 5.95 | 5.95 | [link](https://www.adafruit.com/product/5807) | Replaces the Pimoroni trigger cable (~$49 shipped to the US), 2026-11-22. Cut the 5 V jumper and close the 15 V one. Rides in the pouch, sealed in heat-shrink; the lead to the head goes into its screw terminal |
| USB-C cable | Short USB-C to USB-C cable, 3 A (60 W), 0.3–0.5 m | 1 | 6.00 | 6.00 | [search](https://www.amazon.com/s?k=short+usb+c+to+usb+c+cable+3A) | Bank to trigger board. No e-marker needed: the head draws 2 A at most |
| Waterproof connector | IP68 2-pin inline connector pair (SP13 / M12 style) | 1 | 7.00 | 7.00 | [search](https://www.amazon.com/s?k=IP68+2+pin+waterproof+connector) |  |
| Pouch | Waterproof pouch/bag for the power bank | 1 | 12.00 | 12.00 | [search](https://www.amazon.com/s?k=waterproof+dry+pouch+power+bank) |  |
| Breakaway (optional) | IP67 magnetic 2-pin connector | 1 | 10.00 | 10.00 | [search](https://www.amazon.com/s?k=waterproof+magnetic+connector+2+pin) | Pops apart in a fall |
| **Subtotal** | | | | **90.95** | | |

## G. Remote (DIY)

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| Remote MCU | Seeed Studio XIAO nRF52840 (non-Sense) | 1 | 9.90 | 9.90 | [link](https://www.seeedstudio.com/Seeed-XIAO-BLE-nRF52840-p-5201.html) | Has LiPo charging built in |
| Battery | LiPo 3.7 V 150 mAh (Adafruit #1317) | 1 | 5.95 | 5.95 | [link](https://www.adafruit.com/product/1317) |  |
| Buttons | IP67 sealed tactile switch (e.g. C&K KSC series) | 2 | 1.20 | 2.40 | [search](https://www.digikey.com/en/products/result?keywords=IP67+tactile+switch) |  |
| Strap | Hook-and-loop strap, 20 mm | 1 | 5.00 | 5.00 | [search](https://www.amazon.com/s?k=velcro+strap+20mm) | Case printed from the ASA spool |
| **Subtotal** | | | | **23.25** | | |

## H. Road-slope lidar (optional)

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| Lidar | Benewake TFS20-L, 21 × 15 × 7.9 mm, 1.35 g, 0.2–9 m @10% reflectivity in 100 klux sun (12 m in the dark), I²C/UART, 3.3 V | 1 | 55.00 | 55.00 | [link](https://en.benewake.com/TFS20L/index.html) | Owner's choice, 2026-11-21 (replaces the TF02-Pro). Price estimated from an AU$85 listing; also sold by GetFPV, DFRobot (SEN0672), Mouser. Not IP-rated: it sits inside the sealed body, behind its own window in the nose. 3.3 V only, on the shared I²C bus |
| Lidar window gasket + screws | EPDM foam gasket strip 3 mm + M2 stainless screws (window cut from the clear-side sheet) | 1 | 4.00 | 4.00 | [search](https://www.amazon.com/s?k=EPDM+foam+gasket+tape+3mm) | Seals the lidar window; a divider between the lenses stops the window reflecting the laser back |
| **Subtotal** | | | | **59.00** | | |

### Cheaper remote alternative (replaces section G)

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Notes |
|---|---|---|---|---|---|---|
| BLE shutter / page-turner ring | Generic BLE HID remote | 1 | 6.00 | 6.00 | [search](https://www.amazon.com/s?k=bluetooth+camera+shutter+remote) | Replaces all of section G. May lose the first press after it sleeps |

## Bench kit (order first, build-plan phase 2)

For firmware and bench testing before the protoboard or any PCB. Most of it is the real parts from the sections above and goes into the final build. Quantities are for v4 (four servos, two LED channels). It is a one-off purchase list, so it is not in `BOM.csv` or the per-unit cost summary.

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Reused in the build? |
|---|---|---|---|---|---|---|
| MCU | Seeed XIAO ESP32-S3 (section A) | 2 | 7.49 | 14.98 | [link](https://www.seeedstudio.com/XIAO-ESP32S3-p-5627.html) | One; the other is a spare |
| IMU + cable | Adafruit LSM6DSO32 + STEMMA QT cable (section A) | 1 | 13.45 | 13.45 | [link](https://www.adafruit.com/product/4692) | Yes |
| Servos | 5 g-class digital micro servo (section C) | 4 | 10.00 | 40.00 | [search](https://www.amazon.com/s?k=5g+digital+micro+servo+metal+gear) | Yes (v4 uses all four) |
| Fallback servo | EMAX ES08MD II, 12 g metal gear | 1 | 14.00 | 14.00 | [link](https://www.readymaderc.com/products/details/emax-es08mdii-12g-digital-metal-gear-servo) | If the 5 g servos jitter |
| Mirror test pieces | 1 mm glass front-surface mirror, 6″ × 6″ sample from [opticalmirror.com](https://opticalmirror.com/first-surface-mirror/) ($9.95, enough for both v4 mirrors), MR63ZZ bearings, 3 mm rod, pushrod kit (section C) | 1 | 28.95 | 28.95 | see section C | Bearings, rod and kit yes; the mirror glass may be too, if 1 mm proves flat enough |
| Laser module | 5 V 650 nm dot laser, wired: brass barrel (12 mm is easiest to clamp) with two leads, adjustable focus, ≤ 5 mW. Not the board-mounted KY-008 type, which can't be aimed apart from the breadboard | 1 | 5.00 | 5.00 | [search](https://www.amazon.com/s?k=5V+650nm+laser+dot+module+12mm+brass+adjustable+focus) | No (test tool). Never look into the beam or its reflection off the mirror |
| Breadboard + jumpers | Full-size breadboard and jumper wire kit | 1 | 10.00 | 10.00 | [search](https://www.amazon.com/s?k=breadboard+jumper+wire+kit) | No (test tool) |
| Optics bench | 2 BuckBlocks (phase 3 tests both channels), 2 XP-L HI on stars, 1 FILIPPA-STVZO, 1 Carclo 10003 + holder, the heatsink (sections B, C) | 1 | 72.25 | 72.25 | see sections B, C | Yes |
| Lidar | Benewake TFS20-L (section H), to test its range through a window early | 1 | 55.00 | 55.00 | [link](https://en.benewake.com/TFS20L/index.html) | Yes |
| Power | PD trigger board 15 V + USB-C cable, Pololu D30V30F5 5 V regulator, passives (section B, F); RXEF300 as well as RXEF250 to compare | 1 | 57.40 | 57.40 | see sections B, F | Yes |
| USB-C power meter | Inline USB-C voltage/current meter | 1 | 20.00 | 20.00 | [search](https://www.amazon.com/s?k=usb+c+power+meter) | No (test tool) |
| Lux meter | Basic digital lux meter | 1 | 20.00 | 20.00 | [search](https://www.amazon.com/s?k=digital+lux+meter) | No (test tool) |
| LED failsafe foldback | Second NTC (0.55), OPA2171 (2.50), 78L05 (0.40), LM4040 2.048 V TO-92 (1.30), 2 × 1N4148 (0.20), 3 × 100 nF (0.30) from section B, plus a SOIC-8-to-DIP adapter (about 2.95) and a 10 k multi-turn trimmer (Bourns 3296W, about 2.55) to set the start point on the bench; adapter and trimmer prices to confirm at ordering | 1 | 10.75 | 10.75 | see section B; [trimmer](https://www.digikey.com/en/products/result?keywords=3296W-1-103LF), [adapter](https://www.adafruit.com/product/1212) | Yes, except the trimmer and adapter (added 2026-12-06, design §7) |
| Spare floor reference | TI LM4040C20ILP, 2.048 V shunt reference, TO-92 | 1 | 1.30 | 1.30 | [search](https://www.digikey.com/en/products/result?keywords=LM4040C20ILP) | No: a spare in case B-DRV-06's bridged-diode case moves the first one (owner, 2026-12-07) |
| **Total** | | | | **363.08** | | about $265 of it goes into the build |

**Bench tools (skip what you own, added 2026-11-22).** The phase 2–3 bench tests need these too. They are general workshop tools, so they are not in the kit total above. Prices are estimates.

| Item | Part / spec | Qty | Unit $ | Ext $ | Source | Needed for |
|---|---|---|---|---|---|---|
| Bench power supply | Adjustable DC supply, 0–30 V, 5 A, with current limit | 1 | 60.00 | 60.00 | [search](https://www.amazon.com/s?k=adjustable+dc+bench+power+supply+30V+5A) | Reverse polarity, overvoltage, the 12 V / 9 V bank fallback (B-PWR-02 to B-PWR-04) |
| Multimeter | Digital multimeter with a 10 A range | 1 | 25.00 | 25.00 | [search](https://www.amazon.com/s?k=digital+multimeter) | Wiring checks, DIM voltage, driver current |
| Thermometer | K-type thermocouple meter or IR thermometer | 1 | 20.00 | 20.00 | [search](https://www.amazon.com/s?k=k+type+thermocouple+thermometer) | Fuse at about 50 °C, diode temperature (B-PWR-01, B-PWR-02) |
| USB-C data cable | USB-C data cable (not charge-only) | 1 | 8.00 | 8.00 | [search](https://www.amazon.com/s?k=usb+c+data+cable) | Flashing the XIAO, serial telemetry |
| Soldering iron | Temperature-controlled iron and solder | 1 | 40.00 | 40.00 | [search](https://www.amazon.com/s?k=temperature+controlled+soldering+iron) | The protoboard (phase 3) |
| **Total** | | | | **153.00** | | |

## 3D-printed parts (no purchase)

| Part | Notes |
|---|---|
| Body | ASA, 5 perimeters, open top, O-ring groove, vent + button + gland bosses |
| Clear-side clamps | ASA, clamp the wraparound piece with its gasket; centre post and two outer posts carry the pitch shafts |
| Gimbals (×2) | ASA outer frame pitching on MR63 bearings, mirror cradle yawing inside it on pins; each balanced about both axes |
| Servo brackets + lever arms (×2) | ASA, two servos per side stacked in the back slot, each linkage about 4:1 |
| Optic plates (×2) | ASA, one per module, locate a Carclo holder and a FILIPPA optic on each heatsink. Slots key the FILIPPA ribs toward the front; spacers set the FILIPPA focus height |
| Electronics tray | ASA, holds the protoboard, BuckBlocks, Pololu |
| Desiccant holder | ASA clip just inside the service cover, holds the 1–2 g silica gel pack so it can be swapped whenever the cover is off (design §5) |
| Mount boss | ASA, on the back of the body, holds the 1/4"-20 insert |
| Remote case | ASA or TPU, 2 buttons + strap slots |
| Lidar seat and chin (if section H) | Seat on the floor in the nose, between the modules and below the clear piece; a shallow rounded chin (~42 mm wide, 2 mm below the underside) keeps its window face flat. TFS20-L aimed ~3–5° below the beam axis behind a gasketed window; printed as part of the body |

## Cost summary

| | USD |
|---|---|
| Core build, cash outlay (sections A–G, excluding the 2 optional items) | **547** |
| Optional extras (XTC-3D coating, magnetic breakaway) | +35 |
| Road-slope lidar (section H) | +59 |
| Subtract if you already own a power bank, filament, resistor kit, wire, paste | −100 |
| Packs and spools left over after one unit (inserts, screws, O-ring cord, bearings, mounts, sheet, plaster, half the protoboard…) | ≈ 141 |
| **Material actually used per unit, without lidar or power bank** | **≈ 355** |
| **With the lidar (the $450 limit applies here)** | **≈ 414** |

Tools not included: 3D printer, soldering iron with a heat-set insert tip, multimeter, glass cutter, drill and M3 tap.

## Pin map (XIAO ESP32-S3)

| Pin | GPIO | Function |
|---|---|---|
| D0 | 1 | Input voltage sense (120 k / 15 k) |
| D1 | 2 | Heatsink NTC |
| D2 | 3 | IMU INT1 (wake-on-motion) |
| D3 | 4 | Left mirror yaw servo PWM |
| back pad | 41 | Right mirror pitch servo PWM (MTDI; confirm on Seeed's pinout) |
| back pad | 42 | Right mirror yaw servo PWM (MTMS; confirm on Seeed's pinout) |
| D4 | 5 | I²C SDA (IMU + lidar) |
| D5 | 6 | I²C SCL |
| D6 | 43 | Status / button ring LED (via 2N3904) |
| D7 | 44 | Button (to GND, internal pull-up) |
| D8 | 7 | Spot BuckBlock DIM (via 2N3904 + 10 µF) |
| D9 | 8 | Low-beam (flood channel) BuckBlock DIM (via 2N3904 + 10 µF) |
| D10 | 9 | Left mirror pitch servo PWM |

The internal temperature comes from the LSM6DSO32's on-chip sensor. USB-C on the XIAO is used for flashing and serial logging.
