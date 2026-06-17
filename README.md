# Spatial Metal Field Display

This repository contains the hardware architecture documentation and digital signal processing (DSP) source code for an LC oscillator-based spatial metal detector. Developed as a practicum project at the Department of Electrical Engineering, Universitas Padjadjaran.

## Project Team

| Name | Student ID |
| :--- | :--- |
| Muhammad Rasyid | 140910240010 |
| Aditya Cakti Chandrasa | 140910240012 |
| Athaillah Daffa Andara | 140910240015 |
| Trialdy Yudis Putra | 140910240042 |
| Ahmad Afif Valino | 140910240046 |
| Perry Melvin Sitepu | 140910240053 |

## System Description

The system quantifies dynamic electromagnetic field anomalies by measuring the frequency shift of an LC resonance circuit. The hardware translates physical magnetic interactions into a high-resolution digital readout via an ESP32 microcontroller utilizing its hardware Pulse Counter (PCNT) peripheral.

### Core Electromagnetic Principles
1. **Ampere's Circuit Law**: The alternating current (AC) in the 35-40 turn circular search coil induces a primary magnetic field in the surrounding space.
2. **LC Resonance**: The baseline frequency is locked by the continuous energy exchange between the coil (L) and the feedback capacitors (C), maintaining an equilibrium state of ~157 kHz.
3. **Lenz's Law & Eddy Currents**: Conductive materials interacting with the coil's flux induce surface eddy currents (sheet currents). This generates an opposing magnetic field, lowering the effective inductance (L) and causing a positive frequency shift.
4. **Ferromagnetic Core Effect**: Ferromagnetic objects inserted into the coil center increase magnetic permeability, raising the inductance (L) and causing a negative frequency shift.

## Hardware Architecture

```mermaid
graph LR
    A[Search Coil & Capacitors] -->|Resonance| B[BC547 LC Oscillator]
    B -->|Analog AC| C[LM339 Comparator]
    C -->|3.3V Digital Pulse| D[ESP32 PCNT]
    D -->|I2C| E[SSD1306 OLED Display]
```

## Pin Configuration

| Component | Pin / Designation | Function |
| :--- | :--- | :--- |
| LM339 Output | GPIO 27 | Hardware frequency pulse input |
| Push Button | GPIO 14 | Baseline calibration trigger (Internal Pull-up) |
| OLED SDA | GPIO 21 | I2C Data line |
| OLED SCL | GPIO 22 | I2C Clock line |
| Power Rails | 5V & 3.3V | Isolated logic levels to prevent ESP32 damage |

## Signal Processing

The raw frequency data exhibits static interference due to breadboard parasitic capacitance. The software implements an Exponential Moving Average (EMA) filter with an alpha constant of 0.10 to stabilize the final frequency readout and response indicator without significant latency.