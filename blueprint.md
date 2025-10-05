## 🎨 **Progetto: MuseINO — Smart Museum Vision System**

### 🔍 **Concept generale**

Installare una **Arduino Nicla Vision** sulla **cornice inferiore di un quadro o opera d’arte** per creare un sistema di **sorveglianza intelligente e analisi comportamentale dei visitatori**.

### 🎯 **Obiettivi principali**

1. **Sorveglianza e sicurezza:**

   * Utilizzare il **sensore di profondità (ToF)** per misurare la distanza dei visitatori dal quadro.
   * Stabilire una **distanza di sicurezza** come “baseline” e generare un **alert** se qualcuno si avvicina troppo.
   * Rilevare e **contare le persone** nell’area di interesse.

2. **Analisi statistica dei visitatori:**

   * Riconoscere **quante persone guardano effettivamente il quadro**, non solo quante passano davanti.
   * Stimare **il tempo medio di permanenza** per ogni visitatore.
   * Usare un **modello di classificazione o detection (Focoos AI)** per differenziare tra “passanti” e “osservatori”.

3. **Estensioni future:**

   * Applicazione in **negozi o supermercati** per analisi comportamentali e “shopping analytics”.
   * Totem nei **centri commerciali** per heatmap e dati di interazione.

---

## ⚙️ **Architettura tecnica**

### 🧠 **1. Elaborazione on-edge (Nicla Vision)**

La Nicla Vision (dual-core STM32H747, camera da 2MP, sensore ToF e IMU integrati):

* Acquisisce frame dalla **camera** e dal **sensore ToF**.
* Esegue **object detection o classification** in locale.
* Invia **dati sintetici** (posizione, distanza, ID oggetto) tramite **WiFi o BLE** al server.
* In caso di anomalia (e.g. troppa vicinanza al quadro), può trasmettere anche **l’immagine**.

### 💻 **2. Server (PC o mini-server Python)**

* Riceve i dati via **WiFi/IP**.
* Effettua **post-processing**:

  * Tracking delle persone nel tempo.
  * Calcolo del tempo di permanenza medio.
  * Generazione di **heatmap** per la posizione e direzione di osservazione.
* (Opzionale) **Database** per analisi storiche o dashboard real-time.
* Dashboard web: mostra numero di visitatori, durata media, aree più osservate.

### 🔁 **3. Comunicazione e sincronizzazione**

* Nicla → Server via **WiFi (ESP32/Murata 1DX)** o **BLE**.
* Protocollo leggero (es. MQTT o socket Python).
* Eventuale modulo di segnalazione (buzzer o LED) gestito da Arduino.

---

## 🧩 **Pipeline AI**

### 📸 **Sketch del modello Computer Vision (on-edge)**

1. **Dataset collection**

   * Acquisizione immagini di persone davanti al quadro, diverse distanze e pose.
2. **Preprocessing e data augmentation**

   * Cropping, resizing, rotazione, variazioni di luce.
3. **Training del modello** su **Focoos AI** (es. `fai-det-s-coco` per detection o `fai-cls-m-coco` per classificazione).
4. **Testing e validation**
5. **Quantizzazione** e **compilazione**

   * Conversione del modello in **formato ottimizzato (C++ static library)**.
6. **Deploy su Nicla Vision** tramite **Zant** e **Zig compiler**.
7. **Calibrazione post-quantizzazione** (se necessario).

---

## 🌐 **Integrazione completa**

| Componente    | Funzione                            | Linguaggio / Tool                  |
| ------------- | ----------------------------------- | ---------------------------------- |
| Nicla Vision  | Acquisizione + inferenza on-edge    | C++ / OpenMV / MicroPython         |
| Focoos AI     | Training e ottimizzazione modelli   | Python / SDK Focoos                |
| Server PC     | Ricezione, tracking, dashboard      | Python (Flask, OpenCV, Matplotlib) |
| Dashboard Web | Visualizzazione dati in tempo reale | HTML / JS / Plotly / Streamlit     |

---

## 🔦 **Output attesi**

* Avvisi in tempo reale quando un visitatore si avvicina troppo.
* Conteggio visitatori e tempi medi di permanenza per quadro.
* Heatmap visiva dei punti di osservazione.
* Dashboard interattiva per curatori e personale museale.
* Estensione futura: retail analytics (zone di interesse, densità persone).
