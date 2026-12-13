# 3DSTimeFinder

RNG Tool to assist in RNGing with the Citra emulator. Currently supports:
- Gen 6/7 Stationary
- Gen 6/7 Event
- Gen 7 Wild
- Gen 7 IDs

## Save profiles

In the Gen 6 or Gen 7 Profile Manager, create or edit a profile and choose **TSV / TRV** in the trainer information menu.
Enter the TSV in decimal (0–4095) and the TRV as one hexadecimal digit (0–F). Lowercase letters are accepted.

Existing profiles use **TID / SID**. You can switch a profile back to that mode to use its saved IDs.
Stationary and Wild searches use the selected profile's trainer information to determine shininess. Event searches use it
when **Your ID** is selected. Events with a fixed OT use the event's TID and SID.
