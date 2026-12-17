# SoundLockESP Simplified

This ESP8266 sketch connects a TM4C123 Sound Puzzle Box to a single owner's browser. The controller sets the sound target and grades the recording. The ESP8266 relays decisions over UART and serves the owner page over HTTP.

## Owner webpages

[Simple test page and simulated views of request 7](website/) · [Final page served by the sketch](SoundLockESP_Simplified/Day2Page.h)

## Build and run

1. Install the ESP8266 Arduino core (tested with 3.1.2). Open [SoundLockESP_Simplified.ino](SoundLockESP_Simplified/SoundLockESP_Simplified.ino) in the Arduino IDE. Keep the sketch and its headers together.
2. Create `Day1Hotspot.local.h` in the sketch folder with the following definitions. Replace both placeholders locally. This file is excluded by `.gitignore`. The included [Day1Hotspot.h](SoundLockESP_Simplified/Day1Hotspot.h) uses blank defaults so a clean checkout compiles without credentials.

   ```cpp
   #pragma once
   static const char DAY1_SSID[] = "YOUR_NETWORK_NAME";
   static const char DAY1_PASSWORD[] = "YOUR_NETWORK_PASSWORD";
   ```

3. Choose settings that match your ESP8266 module. The project build used the Generic ESP8266 Module target with 1 MB flash, 64 KB filesystem and DOUT flash mode.
4. Use the controller's V21 UART protocol at 115200 baud, 8N1. With the ESP8266 and phone on the same trusted network, open the IP address reported to the controller, using HTTP on port 80.

To compile the project target with Arduino CLI, run this from the repository root.

```sh
arduino-cli compile --fqbn esp8266:esp8266:generic:eesz=1M64,FlashMode=dout SoundLockESP_Simplified
```

## What the sketch handles

| Request | Behaviour |
| --- | --- |
| `GET /` | Serves the HTML, CSS and JavaScript in [Day2Page.h](SoundLockESP_Simplified/Day2Page.h). |
| `GET /api/state` | Sends a UART heartbeat and returns the current state as JSON. |
| `POST /api/decision` | Forwards an approval or denial for a pending request. |
| `POST /api/ready` | Tells the controller the owner is ready after seeing the target. |

The sketch checks board contact, request ID and phase before forwarding a browser action. A valid controller snapshot can restore the displayed state after a missed update. The page uses form fields for actions and reads JSON responses.

Use one browser on a trusted local network. This teaching version has no exclusive browser ownership or user authentication. The [integrated project](https://github.com/Junbo-Shi/Embedded-project-) includes the controller firmware, a browser ownership check and additional diagnostic fields.
