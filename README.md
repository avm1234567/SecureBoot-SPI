<h1 align="center">SecureBoot-SPI</h1>

# Table of Contents
* [About the Project](#about-the-project)
    - [Aim](#aim)
    - [Description](#description)
    - [Tech Stack](#tech-stack)
* [Firmware Update Workflow](#firmware-update-workflow)

# About the Project

## Aim
To develop a secure bootloader for STM32 that enables reliable, encrypted firmware updates over SPI using an ESP32 as the firmware host.

## Description 
SecureBoot-SPI is a custom secure firmware update framework that uses an ESP32 to host and transmit firmware images to an STM32 over SPI. It implements a custom packet-based communication protocol with ACK/NACK flow control and CRC32 integrity verification to ensure reliable data transfer. Firmware packets are encrypted using a self-implemented AES-128 CTR mode before transmission and decrypted on the STM32 prior to flash programming. Upon successful verification and programming, the bootloader automatically transfers execution to the updated application.

## Tech Stack   

![C](https://img.shields.io/badge/C-00599C?style=for-the-badge&logo=c&logoColor=white)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![STM32 HAL](https://img.shields.io/badge/STM32-HAL-03234B?style=for-the-badge&logo=stmicroelectronics&logoColor=white)
![ESP32](https://img.shields.io/badge/ESP32-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![STM32](https://img.shields.io/badge/STM32-03234B?style=for-the-badge&logo=stmicroelectronics&logoColor=white)
![SPI](https://img.shields.io/badge/SPI-Protocol-blue?style=for-the-badge)
![SPIFFS](https://img.shields.io/badge/SPIFFS-File_System-green?style=for-the-badge)
![AES-128](https://img.shields.io/badge/AES--128-Encryption-red?style=for-the-badge)
![AES-CTR](https://img.shields.io/badge/AES--CTR-Mode-orange?style=for-the-badge)
![CRC32](https://img.shields.io/badge/CRC32-Integrity-yellow?style=for-the-badge)

# Firmware Update Workflow

```text
        Web Browser
             │
             ▼
     Upload Firmware (.bin)
             │
             ▼
     ESP32 Firmware Host
             │
             ▼
     Read Firmware Packet
             │
             ▼
   Calculate CRC32 (Plaintext)
             │
             ▼
     AES-128 CTR Encryption
             │
             ▼
     SPI Packet Transfer
             │
             ▼
      STM32 Bootloader
             │
             ▼
     AES-128 CTR Decryption
             │
             ▼
   Calculate CRC32 (Plaintext)
             │
             ▼
      CRC Verification
             │
      ┌──────┴──────┐
      │             │
    PASS          FAIL
      │             │
      ▼             ▼
 Flash Packet    Send NACK
      │
      ▼
 Receive CMD_END
      │
      ▼
 Jump to Application
```


