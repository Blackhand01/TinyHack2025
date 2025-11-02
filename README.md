# MuseINO — Smart Museum Vision System (Tiny_Hack · Turin)

A **24-hour hackathon on embedded computer vision**, held in Turin as a side event of the **Italian Tech Week**.

> **MuseINO** is an **on-device vision system** for museums and galleries.
> Mount an **Arduino Nicla Vision** board on the **lower edge of a painting’s frame**, and you’ll get **real-time signals** about proximity, visitor flow, and attention — **without saving or sending any video**.

---

## Goals

* **Non-intrusive safety.** Detect when a visitor gets too close to an artwork. Everything runs **on the edge**, using the board’s integrated **Wi-Fi/BLE** to transmit only **synthetic data** to the backend. ([docs.arduino.cc][1])
* **Instagram-style insights.** Visitor counts, “observer vs passer-by” attention estimation, and **dwell-time analytics** to help curators, exhibition designers, and staff.
* **Extensibility.** The same mechanics can be applied to **retail**, **cultural centers**, or **interactive displays**, using heatmaps and aggregated statistics.

---

## System Architecture (High-Level)

1. **On-Edge (Nicla Vision)**

   * Camera acquisition
   * Lightweight **classification/detection** *(person / no_person)* with optimized model
   * Event emission (“SAFE/ALERT”, counters, timing) via Wi-Fi/BLE
   * The board integrates a **2 MP camera**, dual-core **STM32H747 MCU**, and **Wi-Fi® / Bluetooth® LE** connectivity, plus auxiliary sensors (IMU and distance).

2. **Backend (Python)**

   * Event ingestion (socket/MQTT)
   * Post-processing: smoothing, **dwell-time estimation**, observer/pass-by distinction, hourly / daily aggregation
   * API or stream feeding the dashboard

3. **Web Dashboard**

   * **Gradio**-based UI for live monitoring (counts, state, timeline) and historical data visualization ([gradio.app][2])

---

## AI Pipeline

* **Dataset & Training.** Model trained and fine-tuned on **Focoos AI**, using optimized CV models and SDKs for both cloud and edge deployment. ([GitHub][3])
* **Optimization & Quantization.** ONNX conversion → microcontroller-level optimization.
* **Deployment.** Packaged and deployed to Nicla Vision with **Zant**, an open-source SDK written in **Zig** for neural-network deployment on MCUs, including import/optimize/deploy toolchain. ([GitHub][4])

---

## Data Flow

```
[Camera @ Nicla Vision] → [On-device inference] → [Synthetic events]
      → (Wi-Fi/BLE) → [Python Backend] → [Aggregation/API] → [Gradio Dashboard]
```

---

## Output

* **Real-time alerts** when a visitor gets too close to the frame
* **Visitor counts** and **attention estimation** (observer vs passer-by)
* **Dashboard** with live and historical metrics: average dwell-time, hourly peaks, most-observed areas

---

## Demo

![MuseINO](docs/img/MuseINo.jpg)
![Dashboard Gradio](docs/img/dashboard.jpg) <video controls src="docs/img/museino.mp4" title="Presentation video"></video>

> **Demo flow:** device → classification + proximity → dashboard output.
> Integration uses a **serial link** to the backend. The UI displays “SAFE/ALERT”, distance, and label *(person / no_person)*.

---

## Acknowledgements

**Arduino** (Nicla Vision board & docs), **Focoos AI** (CV models / SDK), **Zant Foundation** (Zig SDK for MCUs), **Toolbox Coworking / Italian Tech Week** (Tiny Hack venue and organization). ([docs.arduino.cc][1])

---

## References

* **Nicla Vision — specs:** 2 MP camera, STM32H747 dual-core MCU, Wi-Fi/BLE, IMU, distance sensors ([docs.arduino.cc][1])
* **Nicla Vision Datasheet** ([docs.arduino.cc][6])
* **Board info (Zephyr)** — dual-core MCU, flashing/bootloader notes ([docs.zephyrproject.org][7])
* **Focoos AI — Vision SDK & models** ([Focoos AI][8])
* **Zant — Open-source NN deploy SDK for MCUs** ([GitHub][4])
* **Gradio — Quickstart & resources** ([gradio.app][2])

---

## License

Choose your preferred license (MIT / Apache-2.0) and include a `LICENSE` file at the repository root.

---

[1]: https://docs.arduino.cc/hardware/nicla-vision/?utm_source=chatgpt.com
[2]: https://www.gradio.app/guides/quickstart?utm_source=chatgpt.com
[3]: https://github.com/FocoosAI/focoos?utm_source=chatgpt.com
[4]: https://github.com/ZantFoundation/Z-Ant?utm_source=chatgpt.com
[5]: https://github.com/zephyrproject-rtos/zephyr/blob/main/boards/arduino/nicla_vision/doc/index.rst?utm_source=chatgpt.com
[6]: https://docs.arduino.cc/resources/datasheets/ABX00051-datasheet.pdf?utm_source=chatgpt.com
[7]: https://docs.zephyrproject.org/latest/boards/arduino/nicla_vision/doc/index.html?utm_source=chatgpt.com
[8]: https://focoos.ai/?utm_source=chatgpt.com
