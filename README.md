# TinyHack2025
A 24 hour hackathon focused on computer vision for microcontrollers, held at Turin as part of Italian Tech Week

---

# MuseINO — Smart Museum Vision System (Tiny_Hack · Turin)

> Sistema di **visione on-device** per musei e gallerie: installi una **Arduino Nicla Vision** sul **bordo inferiore della cornice** e ottieni **segnali in tempo reale** su prossimità, flussi e attenzione dei visitatori — senza salvare né inviare video.

## Obiettivi

* **Sicurezza non intrusiva.** Segnala l’avvicinamento eccessivo alla cornice; tutto avviene **sull’edge**, con connettività Wi-Fi/BLE integrata sulla board per inviare solo **dati sintetici** al backend. ([docs.arduino.cc][1])
* **Insight “tipo Instagram”.** Conteggio passaggi, stima dell’attenzione (osservatore vs passante) e **dwell-time** per supportare curatori, allestitori e staff.
* **Estendibilità.** Stesse meccaniche applicabili a retail, centri culturali, totem informativi (heatmap e statistiche aggregate).

## Architettura (alto livello)

1. **On-edge (Nicla Vision).**

   * Acquisizione camera.
   * **Classificazione/detection leggera** *(person / no_person)* con modello ottimizzato.
   * Emissione eventi (“SAFE/ALERT”, contatori, tempi) verso il backend via Wi-Fi/BLE.
   * La board integra **camera 2MP**, MCU **STM32H747 dual-core** e connettività **Wi-Fi®/Bluetooth® LE** per invio dati; include anche sensori di supporto (IMU e distanza). 

2. **Backend (Python).**

   * Ingest degli eventi (socket/MQTT).
   * Post-processing: smoothing, stima **dwell-time**, distinzione osservatore vs passante, aggregazioni orarie/giornaliere.
   * API/stream per dashboard.

3. **Dashboard Web.**

   * UI **Gradio** per monitoraggio live (conteggio, stato, timeline) e pannello storico. ([gradio.app][2])

## Pipeline AI

* **Dataset & training.** Addestramento/finetuning su **Focoos AI** (libreria/SDK e modelli CV ottimizzati per cloud o edge). ([GitHub][3])
* **Ottimizzazione & quantizzazione.** Conversione ONNX → ottimizzazione per microcontrollori.
* **Deploy.** Packaging e deployment su Nicla con **Zant** (SDK open-source in **Zig** per NN su MCU; include toolchain di import/ottimizzazione/deploy). ([GitHub][4])

## Flussi dati

```
[Camera @ Nicla Vision] → [Inference on-device] → [Eventi sintetici]
   → (Wi-Fi/BLE) → [Backend Python] → [Aggregazioni/API] → [Dashboard Gradio]
```

## Output

* **Alert realtime** quando un visitatore è troppo vicino alla cornice.
* **Conteggio visitatori** e **stima attenzione** (osservatore vs passante).
* **Dashboard** con metriche live/storiche (dwell-time medio, picchi orari, aree più osservate).


## Demo

* 🎥 **Video di presentazione**: `docs/demo.mp4`
* 🖼️ **Foto setup**: `docs/img/museino_can.jpg` (lattina), `docs/img/dashboard.png` (UI)

> **Flow demo:** device → classificazione + prossimità → output su dashboard. Integrazione via **seriale** verso backend. La UI espone “SAFE/ALERT”, distanza e label *(person / no_person)*. 


## Team

Gruppo di progetto: *Crescenzo De Palma · Francesco Maestri · Stefano Roy Bisignano*.

## Ringraziamenti

**Arduino** (Nicla Vision, documentazione), **Focoos AI** (modelli/SDK per CV), **Zant Foundation** (SDK di deploy su MCU), **Toolbox Coworking / Italian Tech Week** (Tiny_Hack). ([docs.arduino.cc][1])

## Riferimenti

* **Nicla Vision — scheda e specifiche** (camera 2MP, STM32H747, Wi-Fi/BLE, IMU e sensore distanza). ([docs.arduino.cc][1])
* **Datasheet/Manuale Nicla Vision** (architettura e connettività). ([docs.arduino.cc][6])
* **Board info (Zephyr)** — MCU dual-core e note di flashing/bootloader. ([docs.zephyrproject.org][7])
* **Focoos AI — modelli/SDK per visione**. ([Focoos AI][8])
* **Zant — SDK open-source per deploy NN su microcontrollori**. ([GitHub][4])
* **Gradio — guida rapida e risorse** (dashboard). ([gradio.app][2])

## Licenza

Scegli licenza (MIT/Apache-2.0) e aggiungi `LICENSE` alla root.

---


[1]: https://docs.arduino.cc/hardware/nicla-vision/?utm_source=chatgpt.com "Nicla Vision | Arduino Documentation"
[2]: https://www.gradio.app/guides/quickstart?utm_source=chatgpt.com "Quickstart - gradio.app"
[3]: https://github.com/FocoosAI/focoos?utm_source=chatgpt.com "GitHub - FocoosAI/focoos: Lightning-fast computer vision models. Fine ..."
[4]: https://github.com/ZantFoundation/Z-Ant?utm_source=chatgpt.com "GitHub - ZantFoundation/Z-Ant: Zant simplifies the deployment and ..."
[5]: https://github.com/zephyrproject-rtos/zephyr/blob/main//boards/arduino/nicla_vision/doc/index.rst?utm_source=chatgpt.com "zephyr/boards/arduino/nicla_vision/doc/index.rst at main ..."
[6]: https://docs.arduino.cc/resources/datasheets/ABX00051-datasheet.pdf?utm_source=chatgpt.com "qs3wm-datasheet - Arduino Docs"
[7]: https://docs.zephyrproject.org/latest/boards/arduino/nicla_vision/doc/index.html?utm_source=chatgpt.com "Arduino Nicla Vision — Zephyr Project Documentation"
[8]: https://focoos.ai/?utm_source=chatgpt.com "Focoos AI"
