# common: definitions shared by both boards

Definitions that both the ESP32 Bluetooth bridge and the NUCLEO robot firmware include, so the two sides always agree.

| File | Description |
|---|---|
| `inc/ctrl_frame.h` | Controller frame sent from the ESP32 to the NUCLEO: 23 bytes at 50 Hz, 115200 8N1. Header `AA 55`, sequence number, status, buttons, D-pad, sticks, triggers, tail ultrasonic distance, XOR checksum. Also defines the button and D-pad bits. |

If the frame format changes, update both sides together.
